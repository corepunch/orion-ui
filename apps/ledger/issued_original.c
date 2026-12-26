// Final document bytes belong to the book, not its current projection/template
// or a printer's output directory. Only an explicit native issue action writes.
#include "ledger.h"
#include <orion/user/file.h>
#include <time.h>
#include <ctype.h>
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <inttypes.h>

enum { ORIGINAL_MAX_BYTES = 1024 * 1024 };

static result_node_t *owned_rows(database_t *ib, int table, const char *field, int owner) {
  int index = db_schema_field_index(db_schema_table(ib->schema, table), field);
  return (void *)send_db_message(ib, dbFetch, MAKEDWORD(table,index), (void *)(intptr_t)owner);
}

int ledger_original_find(database_t *ib, int document_id, db_issued_original_t *out) {
  if (out) memset(out,0,sizeof(*out));
  // Older synthetic schemas used by the migration tests have no archive table.
  if (!ib || document_id<=0 || !db_schema_table_named(ib->schema,"issued_originals")) return 0;
  result_node_t *rows=owned_rows(ib,TABLE_ISSUED_ORIGINALS,"document_id",document_id);
  int id=0;
  if (!rows && ib->error[0]) id=-1;
  else if (rows) {
    const db_issued_original_t *a=*(db_issued_original_t **)rows->data;
    if (rows->next || !a || a->id<=0) id=-1;
    else { id=a->id; if (out) *out=*a; }
  }
  free_result_list(rows);
  return id;
}

static bool valid_hash(const char *hash) {
  if (strlen(hash)!=64) return false;
  for (const char *p=hash;*p;p++) if(!isdigit((unsigned char)*p) && !(*p>='a'&&*p<='f'))return false;
  return true;
}
static bool original_bytes(database_t *ib,const db_issued_original_t *a,unsigned char **bytes) {
  *bytes=NULL;
  if (!a || a->size<=0 || a->size>ORIGINAL_MAX_BYTES || !valid_hash(a->sha256) || !valid_hash(a->template_sha256))return false;
  size_t size=(size_t)a->size,count=(size+LEDGER_BLOB_BYTES-1)/LEDGER_BLOB_BYTES;
  unsigned char *data=malloc(size);
  const db_issued_original_chunk_t **ordered=calloc(count,sizeof(*ordered));
  if(!data||!ordered){free(data);free(ordered);return false;}
  result_node_t *rows=owned_rows(ib,TABLE_ISSUED_ORIGINAL_CHUNKS,"original_id",a->id);
  bool ok=rows!=NULL;
  for(result_node_t *n=rows;n&&ok;n=n->next){
    const db_issued_original_chunk_t *part=*(db_issued_original_chunk_t**)n->data;
    if(!part || part->ordinal<0 || (size_t)part->ordinal>=count || ordered[part->ordinal])ok=false;
    else ordered[part->ordinal]=part;
  }
  for(size_t i=0;i<count&&ok;i++){
    size_t off=i*LEDGER_BLOB_BYTES, remaining=size-off, decoded=0;
    if(remaining>LEDGER_BLOB_BYTES)remaining=LEDGER_BLOB_BYTES;
    const db_issued_original_chunk_t *part=ordered[i];
    ok=part&&ledger_blob_decode(part->data,strlen(part->data),data+off,remaining,&decoded)&&decoded==remaining;
  }
  free_result_list(rows);free(ordered);
  if(ok){char digest[65];ledger_sha256(data,size,digest);ok=!strcmp(digest,a->sha256);}
  if(ok)*bytes=data;else free(data);
  return ok;
}

bool ledger_original_export(database_t *ib,int original_id,const char *path) {
  if(!ib||original_id<=0||!path||!*path)return false;
  const db_issued_original_t *a=(const void*)send_db_message(ib,dbFind,TABLE_ISSUED_ORIGINALS,(void*)(intptr_t)original_id);
  unsigned char *data;
  if(!original_bytes(ib,a,&data))return false;
  bool ok=file_write_new(path,data,(size_t)a->size);free(data);return ok;
}

// Checks the actual document and immutable posting identity at open; byte hash
// and ordinal consistency are also checked immediately before every export.
bool ledger_originals_validate(database_t *ib) {
  if(!ib||!db_schema_table_named(ib->schema,"issued_originals"))return false;
  result_node_t *all=(void*)send_db_message(ib,dbFetch,TABLE_ISSUED_ORIGINALS,NULL);
  bool ok=all||!ib->error[0];
  for(result_node_t *n=all;n&&ok;n=n->next){
    const db_issued_original_t *a=*(db_issued_original_t**)n->data;
    const db_document_t *d=(const void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)a->document_id);
    const db_posting_revision_t *rev=(const void*)send_db_message(ib,dbFind,TABLE_POSTING_REVISIONS,(void*)(intptr_t)a->posting_revision_id);
    unsigned char *bytes=NULL;
    ok=a->id>0&&a->form_id>0&&a->configuration[0]&&a->filename[0]&&a->issued_utc[0]&&
       ledger_original_find(ib,a->document_id,NULL)==a->id&&d&&d->posted&&d->exact_money&&rev&&
       rev->exact_money&&rev->lines_captured&&rev->document_id==d->id&&rev->doc_type_id==d->doc_type_id&&
       rev->amount_minor==d->amount_minor&&rev->vat_minor==d->vat_minor&&rev->total_minor==d->total_minor&&
       !strcmp(rev->action,"post")&&!strcmp(a->document_number,rev->number)&&
       !strcmp(a->document_date,rev->date)&&!strcmp(a->document_number,d->number)&&
       !strcmp(a->document_date,d->date)&&original_bytes(ib,a,&bytes);
    free(bytes);
  }
  free_result_list(all);
  if(!ok)return false;
  result_node_t *chunks=(void*)send_db_message(ib,dbFetch,TABLE_ISSUED_ORIGINAL_CHUNKS,NULL);
  ok=chunks||!ib->error[0];
  for(result_node_t *n=chunks;n&&ok;n=n->next){
    const db_issued_original_chunk_t *part=*(db_issued_original_chunk_t**)n->data;
    ok=part&&send_db_message(ib,dbFind,TABLE_ISSUED_ORIGINALS,(void*)(intptr_t)part->original_id);
  }
  free_result_list(chunks);return ok;
}

static bool fail(char *error,size_t cap,const char *reason) {
  if(error&&cap)snprintf(error,cap,"%s",ui_tr(reason));return false;
}

bool ledger_original_issue(int document_id,int form_id,db_issued_original_t *out,char *error,size_t cap) {
  if(error&&cap)error[0]=0;
  if(!g_ledger||!out||!error||!cap)return false;
  database_t *ib=g_ledger->ib;
  if(!ib||ib->read_only||ib->edit_parent||ib->access_enabled)
    return fail(error,cap,"Issuing an original requires the interactive owner book.");
  int prior=ledger_original_find(ib,document_id,out);
  if(prior<0)return fail(error,cap,"The issued original could not be read.");
  if(prior>0){
    unsigned char *bytes=NULL; bool ok=original_bytes(ib,out,&bytes);free(bytes);
    return ok||fail(error,cap,"The issued original failed its integrity check.");
  }
  const db_document_t *d=(const void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)document_id);
  if(!d||!d->posted||!d->exact_money||ledger_document_imported(d)||ledger_reversal_linked(ib,d->id))
    return fail(error,cap,"Only a posted, unreversed document with verified exact amounts can be issued.");
  result_node_t *revisions=owned_rows(ib,TABLE_POSTING_REVISIONS,"document_id",document_id);
  const db_posting_revision_t *last=NULL;
  for(result_node_t *n=revisions;n;n=n->next){
    const db_posting_revision_t *r=*(db_posting_revision_t**)n->data;
    if(!last||r->id>last->id)last=r;
  }
  // Imported/synthesized history is not proof of issuance. Require the exact
  // native revision, not a document merely marked posted.
  bool posted=last&&last->exact_money&&last->lines_captured&&!strcmp(last->action,"post")&&
    !strcmp(last->number,d->number)&&!strcmp(last->date,d->date)&&
    last->doc_type_id==d->doc_type_id&&last->amount_minor==d->amount_minor&&last->vat_minor==d->vat_minor&&last->total_minor==d->total_minor;
  int revision=posted?last->id:0;
  free_result_list(revisions);
  if(!revision)return fail(error,cap,"No matching native posting revision was found.");
  // Store metadata once; use actual identity when Appwrite is authenticated.
  db_issued_original_t a={.document_id=document_id,.posting_revision_id=revision,.form_id=form_id};
  ledger_copy_text(a.configuration,sizeof(a.configuration),g_ledger->configuration);
  if(!a.configuration[0]) return fail(error,cap,"The active accounting configuration is unknown.");
  ledger_copy_text(a.document_number,sizeof(a.document_number),d->number);
  ledger_copy_text(a.document_date,sizeof(a.document_date),d->date);
  ledger_copy_text(a.actor,sizeof(a.actor),g_ledger->archive_actor);
  // A local standalone book has no verified actor identity: leave this field
  // empty instead of attributing the operation to a guessed account.
  const db_print_form_t *form=(const void*)send_db_message(g_ledger->cfg,dbFind,TABLE_PRINT_FORMS,(void*)(intptr_t)form_id);
  if(!form)return fail(error,cap,"Choose a verified document output.");
  ledger_copy_text(a.form_name,sizeof(a.form_name),form->name);
  time_t now=time(NULL);const struct tm *utc=gmtime(&now);
  if(!utc||!strftime(a.issued_utc,sizeof(a.issued_utc),"%Y-%m-%dT%H:%M:%SZ",utc))
    return fail(error,cap,"The issue time could not be established.");
  char *rendered=NULL;size_t length=0;
  if(!ledger_render_original(d,form_id,&rendered,&length,a.filename,a.template_sha256,error,cap))return false;
  if(!length||length>ORIGINAL_MAX_BYTES){free(rendered);return fail(error,cap,"The original is empty or exceeds the supported size.");}
  a.size=(int64_t)length;ledger_sha256((const unsigned char*)rendered,length,a.sha256);
  // Persist while the rollback scope remains open. On any failure no successful
  // issuance is reported. Lost cloud acknowledgement must be reconciled by
  // reopening before retrying; the provider never overwrites an existing revision.
  if(!db_schema_xml(ib,dbBeginChanges,0,NULL)){free(rendered);return fail(error,cap,"Could not begin the original archive.");}
  const int *id=(const void*)db_schema_xml(ib,dbInsert,TABLE_ISSUED_ORIGINALS,&a);
  bool ok=id!=NULL;if(ok)a.id=*id;
  for(size_t i=0;ok&&i<length;i+=LEDGER_BLOB_BYTES){
    db_issued_original_chunk_t part={.original_id=a.id,.ordinal=(int)(i/LEDGER_BLOB_BYTES)};
    size_t n=length-i;if(n>LEDGER_BLOB_BYTES)n=LEDGER_BLOB_BYTES;
    ledger_blob_encode((const unsigned char*)rendered+i,n,part.data);
    ok=db_schema_xml(ib,dbInsert,TABLE_ISSUED_ORIGINAL_CHUNKS,&part)!=0;
  }
  free(rendered);
  if(ok)ok=send_db_message(ib,dbSave,0,NULL)!=0;
  if(ok)ok=db_schema_xml(ib,dbCommitChanges,0,NULL)!=0;
  else db_schema_xml(ib,dbRevertChanges,0,NULL);
  if(!ok)return fail(error,cap,"The archive could not be confirmed. Reopen the book before retrying.");
  *out=a;return true;
}

// This preparation step never writes. Only the exact native, retained UBL
// can supply the parties, lines, monetary strings and previous invoice ID.
// Do not use this as a generic externally sourced UBL converter.
static const xmlChar *de_cbc=BAD_CAST "urn:oasis:names:specification:ubl:schema:xsd:CommonBasicComponents-2";
static const xmlChar *de_cac=BAD_CAST "urn:oasis:names:specification:ubl:schema:xsd:CommonAggregateComponents-2";
static bool de_element(xmlNodePtr node,const xmlChar *uri,const char *name) {
  return node&&node->type==XML_ELEMENT_NODE&&node->ns&&xmlStrEqual(node->ns->href,uri)&&
    xmlStrEqual(node->name,BAD_CAST name);
}
static xmlNodePtr de_one(xmlNodePtr parent,const xmlChar *uri,const char *name) {
  xmlNodePtr result=NULL;
  for(xmlNodePtr n=parent?parent->children:NULL;n;n=n->next){
    if(!de_element(n,uri,name))continue;
    if(result)return NULL;
    result=n;
  }
  return result;
}
static bool de_content(xmlNodePtr n,const char *expected) {
  xmlChar *s=n?xmlNodeGetContent(n):NULL;
  bool ok=s&&xmlStrEqual(s,BAD_CAST expected);
  xmlFree(s);
  return ok;
}
static bool de_minor(xmlNodePtr parent,const char *name,int64_t exact) {
  if(exact<0)return false;
  char expected[40];
  snprintf(expected,sizeof(expected),"%" PRId64 ".%02" PRId64,exact/100,exact%100);
  xmlNodePtr n=de_one(parent,de_cbc,name);
  xmlChar *currency=n?xmlGetProp(n,BAD_CAST "currencyID"):NULL;
  bool ok=currency&&xmlStrEqual(currency,BAD_CAST "EUR")&&de_content(n,expected);
  xmlFree(currency);return ok;
}
static xmlNodePtr de_copy(xmlDocPtr target,xmlNodePtr root,xmlNodePtr old) {
  xmlNodePtr node=old?xmlDocCopyNode(old,target,1):NULL;
  if(node&&xmlAddChild(root,node))return node;
  xmlFreeNode(node);return NULL;
}

bool ledger_de_credit_candidate(int source_id,const char *candidate_number,const char *date,const char *reason,
                               char **bytes,size_t *length,char *error,size_t cap) {
  if(bytes)*bytes=NULL;
  if(length)*length=0;
  if(!bytes||!length||!error||!cap)return false;
  error[0]=0;
  database_t *ib=g_ledger?g_ledger->ib:NULL,*cfg=g_ledger?g_ledger->cfg:NULL;
  if(!ib||!cfg||ib->read_only||ib->edit_parent||ib->access_enabled||!ib->source_path[0]||
     g_ledger->archive_actor[0]||strcmp(g_ledger->configuration,"de-2026"))
    return fail(error,cap,"A local German owner book is required.");
  const db_setting_t *settings=(const void*)send_db_message(cfg,dbFind,TABLE_SETTINGS,(void*)(intptr_t)1);
  if(!settings||strcmp(settings->code,"de-2026")||strcmp(settings->currency_code,"EUR"))
    return fail(error,cap,"The accounting configuration or functional currency changed.");
  if(!reason||!*reason||strlen(reason)>=256||!candidate_number||!*candidate_number||strlen(candidate_number)>=64||
     !ledger_valid_date(date)||strcmp(date,"2027-01-01")<0||strcmp(date,"2027-12-31")>0)
    return fail(error,cap,"The candidate requires a distinct number, documented reason and reviewed event date.");
  const db_document_t *d=(const void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)source_id);
  if(!d||!d->posted||!d->exact_money||d->correction_of||ledger_document_imported(d)||d->currency_id||
     strcmp(d->supply_kind,"services")||strcmp(d->tax_scheme,"ordinary")||d->advance_invoice_refs[0]||
     d->payment_reference[0]||d->discount_terms[0]||strcmp(d->date,d->supply_date)||strcmp(d->date,d->tax_date)||
     strcmp(d->date,"2027-01-01")<0||strcmp(date,d->date)<0||!strcmp(candidate_number,d->number)||
     d->amount_minor<=0||d->vat_minor<=0||d->total_minor<=d->vat_minor||d->total_minor-d->vat_minor!=d->amount_minor||
     ledger_period_closed(ib,date)||ledger_reversal_linked(ib,source_id))
    return fail(error,cap,"The exact reviewed source invoice is not eligible.");
  db_document_t source=*d;
  db_issued_original_t saved;
  const db_print_form_t *form=(const void*)send_db_message(cfg,dbFind,TABLE_PRINT_FORMS,(void*)(intptr_t)9);
  if(!form||form->doc_type_id!=source.doc_type_id||strcmp(form->template,"invoice-ubl.xml")||
     ledger_required_output(&source)!=form->id||
     ledger_original_find(ib,source.id,&saved)<=0||saved.form_id!=form->id||
     strcmp(saved.configuration,"de-2026")||strcmp(saved.document_number,source.number)||strcmp(saved.document_date,source.date))
    return fail(error,cap,"The exact native structured invoice must already be issued and retained.");
  const db_posting_revision_t *rev=(const void*)send_db_message(ib,dbFind,TABLE_POSTING_REVISIONS,(void*)(intptr_t)saved.posting_revision_id);
  if(!rev||rev->document_id!=source.id||rev->doc_type_id!=source.doc_type_id||!rev->exact_money||!rev->lines_captured||
     strcmp(rev->action,"post")||strcmp(rev->number,source.number)||strcmp(rev->date,source.date)||
     rev->amount_minor!=source.amount_minor||rev->vat_minor!=source.vat_minor||rev->total_minor!=source.total_minor)
    return fail(error,cap,"The retained invoice has no matching exact native posting revision.");
  result_node_t *allocations=owned_rows(ib,TABLE_REVISION_BANK_ALLOCATIONS,"invoice_id",source.id);
  bool has_payment_history=allocations||ib->error[0];
  free_result_list(allocations);
  double due=0,paid=0;
  if(has_payment_history||!ledger_document_settlement(ib,cfg,source.id,&due,&paid)||paid!=0||due!=(double)source.total_minor/100.0)
    return fail(error,cap,"Only a wholly unpaid invoice with no payment history is supported.");

  unsigned char *original=NULL;
  if(!original_bytes(ib,&saved,&original))return fail(error,cap,"The retained source failed its archive integrity check.");
  xmlDocPtr xml=xmlReadMemory((const char*)original,(int)saved.size,NULL,NULL,XML_PARSE_NONET|XML_PARSE_NOBLANKS);
  free(original);
  xmlDocPtr target=NULL;
  xmlChar *result=NULL;int size=0;
  xmlNodePtr root=xml?xmlDocGetRootElement(xml):NULL;
  if(!de_element(root,BAD_CAST "urn:oasis:names:specification:ubl:schema:xsd:Invoice-2","Invoice")||
     xml->intSubset||xml->extSubset||
     !de_content(de_one(root,de_cbc,"CustomizationID"),"urn:cen.eu:en16931:2017")||
     !de_content(de_one(root,de_cbc,"InvoiceTypeCode"),"380")||
     !de_content(de_one(root,de_cbc,"ID"),source.number)||!de_content(de_one(root,de_cbc,"IssueDate"),source.date)||
     !de_content(de_one(root,de_cbc,"DocumentCurrencyCode"),"EUR"))goto done;
  xmlNodePtr tax=de_one(root,de_cac,"TaxTotal"),subtotal=de_one(tax,de_cac,"TaxSubtotal");
  xmlNodePtr monetary=de_one(root,de_cac,"LegalMonetaryTotal"),line=de_one(root,de_cac,"InvoiceLine");
  xmlNodePtr category=de_one(subtotal,de_cac,"TaxCategory"),item=de_one(line,de_cac,"Item");
  xmlNodePtr line_category=de_one(item,de_cac,"ClassifiedTaxCategory");
  xmlNodePtr quantity=de_one(line,de_cbc,"InvoicedQuantity");
  xmlChar *unit=quantity?xmlGetProp(quantity,BAD_CAST "unitCode"):NULL;
  bool hourly=unit&&xmlStrEqual(unit,BAD_CAST "HUR");
  xmlFree(unit);
  if(!hourly||!de_content(de_one(category,de_cbc,"ID"),"S")||!de_content(de_one(category,de_cbc,"Percent"),"19.00")||
     !de_content(de_one(line_category,de_cbc,"ID"),"S")||!de_content(de_one(line_category,de_cbc,"Percent"),"19.00")||
     !de_minor(tax,"TaxAmount",source.vat_minor)||!de_minor(subtotal,"TaxAmount",source.vat_minor)||
     !de_minor(subtotal,"TaxableAmount",source.amount_minor)||
     !de_minor(monetary,"LineExtensionAmount",source.amount_minor)||!de_minor(monetary,"TaxExclusiveAmount",source.amount_minor)||
     !de_minor(monetary,"TaxInclusiveAmount",source.total_minor)||!de_minor(monetary,"PayableAmount",source.total_minor)||
     !de_minor(line,"LineExtensionAmount",source.amount_minor)||
     de_one(root,de_cac,"AllowanceCharge")||de_one(root,de_cac,"BillingReference"))goto done;
  xmlNodePtr required_party[]={de_one(root,de_cac,"AccountingSupplierParty"),de_one(root,de_cac,"AccountingCustomerParty")};
  xmlNodePtr period=de_one(root,de_cac,"InvoicePeriod");
  if(!required_party[0]||!required_party[1]||!de_content(de_one(period,de_cbc,"StartDate"),source.supply_date)||
     !de_content(de_one(period,de_cbc,"EndDate"),source.supply_date))goto done;
  target=xmlNewDoc(BAD_CAST "1.0");
  if(!target)goto done;
  xmlNodePtr credit=xmlNewDocNode(target,NULL,BAD_CAST "CreditNote",NULL);
  if(!credit)goto done;
  xmlDocSetRootElement(target,credit);
  xmlNsPtr ns=xmlNewNs(credit,BAD_CAST "urn:oasis:names:specification:ubl:schema:xsd:CreditNote-2",NULL);
  xmlNsPtr cbc=xmlNewNs(credit,de_cbc,BAD_CAST "cbc"),cac=xmlNewNs(credit,de_cac,BAD_CAST "cac");
  if(!ns||!cbc||!cac)goto done;
  xmlSetNs(credit,ns);
  if(!xmlNewTextChild(credit,cbc,BAD_CAST "CustomizationID",BAD_CAST "urn:cen.eu:en16931:2017")||
     !xmlNewTextChild(credit,cbc,BAD_CAST "ID",BAD_CAST candidate_number)||
     !xmlNewTextChild(credit,cbc,BAD_CAST "IssueDate",BAD_CAST date)||
     !xmlNewTextChild(credit,cbc,BAD_CAST "CreditNoteTypeCode",BAD_CAST "381"))goto done;
  xmlNodePtr legal_note=de_one(root,de_cbc,"Note");
  xmlChar *party_note=legal_note?xmlNodeGetContent(legal_note):NULL;
  char note[1024];
  int note_len=snprintf(note,sizeof(note),"Stornorechnung wegen vollständiger Entgeltminderung: %s. %s",reason,
                        party_note?(const char*)party_note:"");
  xmlFree(party_note);
  if(note_len<0||(size_t)note_len>=sizeof(note)||!xmlNewTextChild(credit,cbc,BAD_CAST "Note",BAD_CAST note)||
     !xmlNewTextChild(credit,cbc,BAD_CAST "DocumentCurrencyCode",BAD_CAST "EUR")||!de_copy(target,credit,period))goto done;
  xmlNodePtr billing=xmlNewChild(credit,cac,BAD_CAST "BillingReference",NULL);
  xmlNodePtr ref=billing?xmlNewChild(billing,cac,BAD_CAST "InvoiceDocumentReference",NULL):NULL;
  if(!ref||!xmlNewTextChild(ref,cbc,BAD_CAST "ID",BAD_CAST source.number)||
     !xmlNewTextChild(ref,cbc,BAD_CAST "IssueDate",BAD_CAST source.date)||
     !de_copy(target,credit,required_party[0])||!de_copy(target,credit,required_party[1])||
     !de_copy(target,credit,tax)||!de_copy(target,credit,monetary))goto done;
  xmlNodePtr own_line=de_copy(target,credit,line),qty=de_one(own_line,de_cbc,"InvoicedQuantity");
  if(!own_line||!qty)goto done;
  xmlNodeSetName(own_line,BAD_CAST "CreditNoteLine");
  xmlNodeSetName(qty,BAD_CAST "CreditedQuantity");
  if(xmlReconciliateNs(target,credit)<0)goto done;
  xmlDocDumpFormatMemoryEnc(target,&result,&size,"UTF-8",1);
done:
  xmlFreeDoc(xml);
  xmlFreeDoc(target);
  if(result&&size>0&&(size_t)size<=ORIGINAL_MAX_BYTES){
    *bytes=malloc((size_t)size+1);
    if(*bytes){memcpy(*bytes,result,(size_t)size);(*bytes)[size]=0;*length=(size_t)size;}
  }
  xmlFree(result);
  return *bytes||fail(error,cap,"The retained source is not the supported single-line hourly standard-rate structured invoice.");
}
