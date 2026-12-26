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
    if(ok&&d->correction_of>0){
      result_node_t *links=owned_rows(ib,TABLE_REVERSAL_LINKS,"reversal_id",d->id);
      const db_reversal_link_t *link=links&&!links->next?*(db_reversal_link_t**)links->data:NULL;
      db_issued_original_t source;
      ok=link&&link->original_id==d->correction_of&&ledger_original_find(ib,link->original_id,&source)>0&&
        source.posting_revision_id==link->revision_id&&!strcmp(source.configuration,a->configuration);
      free_result_list(links);
    }
  }
  free_result_list(all);
  if(!ok)return false;
  result_node_t *chunks=(void*)send_db_message(ib,dbFetch,TABLE_ISSUED_ORIGINAL_CHUNKS,NULL);
  ok=chunks||!ib->error[0];
  for(result_node_t *n=chunks;n&&ok;n=n->next){
    const db_issued_original_chunk_t *part=*(db_issued_original_chunk_t**)n->data;
    ok=part&&send_db_message(ib,dbFind,TABLE_ISSUED_ORIGINALS,(void*)(intptr_t)part->original_id);
  }
  free_result_list(chunks);return ok && ledger_supplier_originals_validate(ib);
}

static bool fail(char *error,size_t cap,const char *reason) {
  if(error&&cap)snprintf(error,cap,"%s",ui_tr(reason));return false;
}

static int native_archive_revision(database_t *ib, const db_document_t *d) {
  result_node_t *revisions=owned_rows(ib,TABLE_POSTING_REVISIONS,"document_id",d->id);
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
  return revision;
}

static bool archive_metadata(db_issued_original_t *a, const db_document_t *d,
                             const db_print_form_t *form, int revision) {
  *a = (db_issued_original_t){.document_id=d->id,.posting_revision_id=revision,.form_id=form->id};
  ledger_copy_text(a->configuration,sizeof(a->configuration),g_ledger->configuration);
  ledger_copy_text(a->document_number,sizeof(a->document_number),d->number);
  ledger_copy_text(a->document_date,sizeof(a->document_date),d->date);
  ledger_copy_text(a->actor,sizeof(a->actor),g_ledger->archive_actor);
  ledger_copy_text(a->form_name,sizeof(a->form_name),form->name);
  time_t now=time(NULL);
  const struct tm *utc=gmtime(&now);
  return a->configuration[0]&&utc&&strftime(a->issued_utc,sizeof(a->issued_utc),"%Y-%m-%dT%H:%M:%SZ",utc);
}

// Caller holds the transaction. The exact output and its linked accounting
// record are saved together, or neither is published.
static bool archive_stage(database_t *ib, db_issued_original_t *a, const char *rendered, size_t length) {
  if(!length||length>ORIGINAL_MAX_BYTES)return false;
  a->size=(int64_t)length;ledger_sha256((const unsigned char*)rendered,length,a->sha256);
  const int *id=(const void*)db_schema_xml(ib,dbInsert,TABLE_ISSUED_ORIGINALS,a);
  if(!id)return false;
  a->id=*id;
  for(size_t i=0;i<length;i+=LEDGER_BLOB_BYTES){
    db_issued_original_chunk_t part={.original_id=a->id,.ordinal=(int)(i/LEDGER_BLOB_BYTES)};
    size_t n=length-i;if(n>LEDGER_BLOB_BYTES)n=LEDGER_BLOB_BYTES;
    ledger_blob_encode((const unsigned char*)rendered+i,n,part.data);
    if(!db_schema_xml(ib,dbInsert,TABLE_ISSUED_ORIGINAL_CHUNKS,&part))return false;
  }
  return true;
}

static bool verified_archive(database_t *ib, const db_issued_original_t *a) {
  unsigned char *bytes=NULL;
  bool ok=original_bytes(ib,a,&bytes);
  free(bytes);
  return ok;
}

bool ledger_original_issue(int document_id,int form_id,db_issued_original_t *out,char *error,size_t cap) {
  if(error&&cap)error[0]=0;
  if(!g_ledger||!out||!error||!cap)return false;
  database_t *ib=g_ledger->ib;
  if(!ib||ib->read_only||ib->edit_parent||ib->access_enabled)
    return fail(error,cap,"Issuing an original requires the interactive owner book.");
  int prior=ledger_original_find(ib,document_id,out);
  if(prior<0)return fail(error,cap,"The issued original could not be read.");
  if(prior>0)return verified_archive(ib,out)||fail(error,cap,"The issued original failed its integrity check.");
  const db_document_t *d=(const void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)document_id);
  if(!d||!d->posted||!d->exact_money||ledger_document_imported(d)||ledger_reversal_linked(ib,d->id))
    return fail(error,cap,"Only a posted, unreversed document with verified exact amounts can be issued.");
  int revision=native_archive_revision(ib,d);
  if(!revision)return fail(error,cap,"No matching native posting revision was found.");
  const db_print_form_t *form=(const void*)send_db_message(g_ledger->cfg,dbFind,TABLE_PRINT_FORMS,(void*)(intptr_t)form_id);
  if(!form)return fail(error,cap,"Choose a verified document output.");
  db_issued_original_t a;
  if(!archive_metadata(&a,d,form,revision))return fail(error,cap,"The accounting configuration or issue time could not be established.");
  char *rendered=NULL;size_t length=0;
  if(!ledger_render_original(d,form_id,&rendered,&length,a.filename,a.template_sha256,error,cap))return false;
  if(!length||length>ORIGINAL_MAX_BYTES){free(rendered);return fail(error,cap,"The original is empty or exceeds the supported size.");}
  // Persist while the rollback scope remains open. On any failure no successful
  // issuance is reported. Lost cloud acknowledgement must be reconciled by
  // reopening before retrying; the provider never overwrites an existing revision.
  if(!db_schema_xml(ib,dbBeginChanges,0,NULL)){free(rendered);return fail(error,cap,"Could not begin the original archive.");}
  bool ok=archive_stage(ib,&a,rendered,length);
  free(rendered);
  if(ok)ok=send_db_message(ib,dbSave,0,NULL)!=0;
  if(ok)ok=db_schema_xml(ib,dbCommitChanges,0,NULL)!=0;
  if(!ok)db_schema_xml(ib,dbRevertChanges,0,NULL);
  if(!ok)return fail(error,cap,"The archive could not be confirmed. Reopen the book before retrying.");
  *out=a;return true;
}


typedef struct {
  const char *profile,*country,*currency,*window,*supply_kind,*original_template,*correction_template;
} correction_policy_t;
static const correction_policy_t nz_correction={
  "nz-2026","NZ","NZD","nz_full_unpaid_service_cancel","nz_b2b_tsi","taxable-supply-info.html","supply-correction-information.html"
},gb_credit={
  "gb-2026","GB","GBP","gb_full_unpaid_supply_offset","services","invoice.html","vat-credit-note.html"
},ie_credit={
  "ie-2026","IE","EUR","ie_full_unpaid_consultancy_credit","ie_mgmt","invoice.html","vat-credit-note.html"
},mt_credit={
  "mt-2026","MT","EUR","mt_full_unpaid_service_credit","mt_it_support","invoice.html","vat-credit-note.html"
};
static bool correction_context(const correction_policy_t *policy,bool trusted_transient) {
  database_t *ib=g_ledger?g_ledger->ib:NULL;
  return ib&&g_ledger->cfg&&!ib->read_only&&!ib->edit_parent&&!ib->access_enabled&&ib->source_path[0]&&
    (trusted_transient?(g_ledger->trusted_transient_intent&&g_ledger->archive_actor[0]!=0):g_ledger->archive_actor[0]==0)&&
    !strcmp(g_ledger->configuration,policy->profile);
}
static bool correction_available(const correction_policy_t *policy) { return correction_context(policy,false); }
bool ledger_nz_correction_available(void) { return correction_available(&nz_correction); }
bool ledger_gb_credit_available(void) { return correction_available(&gb_credit); }
bool ledger_ie_credit_available(void) { return correction_available(&ie_credit); }
bool ledger_mt_credit_available(void) { return correction_available(&mt_credit); }

// Serialized by the local book writer lock, allocated only inside the same
// change scope as the accounting and issued bytes. Journal numbers are not a
// legal credit-note series. Fail closed on missing, duplicate or unissued rows.
static bool next_legal_credit_number(database_t *ib,int form_id,const char *profile,const char *prefix,
                                     const char *date,char *number,size_t cap) {
  const size_t width=strlen(prefix);
  result_node_t *issued=owned_rows(ib,TABLE_ISSUED_ORIGINALS,"form_id",form_id);
  bool ok=!ib->error[0];
  int count=count_result_list(issued);
  if(count<0||count>=999999)ok=false;
  unsigned char *seen=ok?calloc((size_t)count+1,1):NULL;
  ok=ok&&seen;
  for(result_node_t *n=issued;n&&ok;n=n->next){
    const db_issued_original_t *a=*(db_issued_original_t**)n->data;
    const db_document_t *d=(const void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)a->document_id);
    const char *digits=a->document_number+width;
    int index=0;
    ok=d&&d->posted&&d->correction_of>0&&!strcmp(a->configuration,profile)&&
      !strncmp(a->document_number,prefix,width)&&strlen(digits)==6&&!strcmp(d->number,a->document_number)&&
      !strcmp(d->date,a->document_date)&&strcmp(date,a->document_date)>=0;
    for(int i=0;i<6&&ok;i++){
      if(digits[i]<'0'||digits[i]>'9')ok=false;
      else index=index*10+digits[i]-'0';
    }
    if(!ok||index<1||index>count||seen[index])ok=false;
    else seen[index]=1;
  }
  free(seen);
  free_result_list(issued);
  if(!ok)return false;
  int encoded=snprintf(number,cap,"%s%06d",prefix,count+1);
  if(encoded<0||(size_t)encoded>=cap)return false;
  result_node_t *docs=(void*)send_db_message(ib,dbFetch,TABLE_DOCUMENTS,NULL);
  ok=!ib->error[0];
  int found=0;
  for(result_node_t *n=docs;n&&ok;n=n->next){
    const db_document_t *d=*(db_document_t**)n->data;
    if(!strncmp(d->number,prefix,width)){
      found++;
      if(!strcmp(d->number,number))ok=false;
    }
  }
  free_result_list(docs);
  return ok&&found==count;
}

// Revenue: 15 days after the end of the month of supply. Our reviewed
// route uses the actual same-day reduction and issue, with no deferred issue.
static bool irish_credit_deadline(const char *supply,const char *issued) {
  if(!ledger_valid_date(supply)||!ledger_valid_date(issued)||strcmp(issued,supply)<0)return false;
  int year=0,month=0;
  if(sscanf(supply,"%4d-%2d",&year,&month)!=2)return false;
  if(++month==13){month=1;year++;}
  char latest[16];
  snprintf(latest,sizeof(latest),"%04d-%02d-15",year,month);
  return strcmp(issued,latest)<=0;
}


// Restricted full reductions only. The operator supplies the actual event
// date and attests the country-specific basis in the owning UI. This code
// never infers legal qualification from a generic journal alone.
static bool issue_full_supply_correction(const correction_policy_t *policy,int document_id,
                                          const char *date,const char *reason,
                                          db_issued_original_t *out,char *error,size_t cap,bool trusted_transient) {
  if(!g_ledger||!out||!error||!cap)return false;
  error[0]=0;
  memset(out,0,sizeof(*out));
  database_t *ib=g_ledger->ib,*cfg=g_ledger->cfg;
  if(!correction_context(policy,trusted_transient))
    return fail(error,cap,"This supply correction is only available in a matching local owner book.");
  const db_setting_t *settings=(const void*)send_db_message(cfg,dbFind,TABLE_SETTINGS,(void*)(intptr_t)1);
  if(!settings||strcmp(settings->code,policy->profile)||strcmp(settings->currency_code,policy->currency))
    return fail(error,cap,"The accounting configuration or functional currency changed.");
  if(!ledger_valid_date(date)||!reason||strlen(reason)>=sizeof(((db_document_t*)0)->comment))
    return fail(error,cap,"Enter the actual provision date and the reason for the full cancellation.");
  const unsigned char *p=(const unsigned char*)reason;
  while(*p&&isspace(*p))p++;
  if(!*p)return fail(error,cap,"Enter the reason for the full cancellation.");
  const db_document_t *d=(const void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)document_id);
  if(!d||!d->posted||!d->exact_money||d->correction_of||ledger_document_imported(d)||d->currency_id||
     strcmp(d->supply_kind,policy->supply_kind)||strcmp(d->tax_scheme,"ordinary")||d->advance_invoice_refs[0]||
     d->payment_reference[0]||strcmp(d->date,d->supply_date)||strcmp(d->date,d->tax_date)||d->discount_terms[0]||d->amount_minor<=0||d->vat_minor<=0||d->total_minor<=d->vat_minor||
     d->total_minor-d->vat_minor!=d->amount_minor||strcmp(date,d->date)<0)
    return fail(error,cap,"Only a reviewed exact issued domestic service can be fully cancelled here.");
  db_document_t source=*d;
  if(policy==&ie_credit&&!irish_credit_deadline(source.supply_date,date))
    return fail(error,cap,"The Irish credit note is outside the reviewed issue deadline.");

  const db_doc_type_t *type=(const void*)send_db_message(cfg,dbFind,TABLE_DOC_TYPES,(void*)(intptr_t)source.doc_type_id);
  if(!type||strcmp(type->code,"sale")||type->vat_book!=1)
    return fail(error,cap,"Only a supplier-issued taxable supply can be fully cancelled here.");
  result_node_t *windows=(void*)send_db_message(cfg,dbFetch,TABLE_WORKFLOW_REVIEWS,NULL);
  int reviewed=0;
  for(result_node_t *n=windows;n;n=n->next){
    const db_workflow_review_t *w=*(db_workflow_review_t**)n->data;
    if(!strcmp(w->code,policy->window)&&!strcmp(w->family,"supply_correction")&&
       w->form_source_id>0&&w->period_source_id>0&&strcmp(source.date,w->valid_from)>=0&&
       strcmp(date,w->reviewed_through)<=0)reviewed++;
  }
  free_result_list(windows);
  if(reviewed!=1)return fail(error,cap,"The original and correction dates are outside the reviewed workflow.");
  db_issued_original_t original;
  if(ledger_original_find(ib,document_id,&original)<=0||strcmp(original.configuration,policy->profile)||
     native_archive_revision(ib,&source)!=original.posting_revision_id||!verified_archive(ib,&original))
    return fail(error,cap,"The original invoice and its native evidence must be retained.");
  int source_form=original.form_id;
  const db_print_form_t *source_output=(const void*)send_db_message(cfg,dbFind,TABLE_PRINT_FORMS,(void*)(intptr_t)source_form);
  if(!source_output||source_output->doc_type_id!=source.doc_type_id||strcmp(source_output->template,policy->original_template))
    return fail(error,cap,"The retained source is not the verified original form for this correction.");
  result_node_t *forms=(void*)send_db_message(cfg,dbFetch,TABLE_PRINT_FORMS,NULL);
  const db_print_form_t *form=NULL;
  int form_count=0;
  for(result_node_t *n=forms;n;n=n->next){
    const db_print_form_t *f=*(db_print_form_t**)n->data;
    if(!strcmp(f->template,policy->correction_template)&&
       !strcmp(f->validate_script,"refuse_direct_supply_correction")&&
       strcmp(date,f->valid_from)>=0&&strcmp(date,f->valid_to)<=0){form=f;form_count++;}
  }
  db_print_form_t selected;
  if(form_count==1)selected=*form;
  free_result_list(forms);
  if(form_count!=1)return fail(error,cap,"No matching verified supply correction form.");

  result_node_t *links=owned_rows(ib,TABLE_REVERSAL_LINKS,"original_id",document_id);
  if(links||ib->error[0]){
    const db_reversal_link_t *link=links&&!links->next?*(db_reversal_link_t**)links->data:NULL;
    const db_document_t *prior=link?(const void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)link->reversal_id):NULL;
    bool same=prior&&prior->correction_of==source.id&&link->revision_id==original.posting_revision_id&&
      !strcmp(prior->date,date)&&!strcmp(prior->comment,reason)&&
      ledger_original_find(ib,prior->id,out)>0&&out->form_id==selected.id&&
      out->posting_revision_id==native_archive_revision(ib,prior)&&verified_archive(ib,out);
    free_result_list(links);
    return same||fail(error,cap,"A reversal already exists or could not be verified. No second correction was created.");
  }
  result_node_t *payments=owned_rows(ib,TABLE_REVISION_BANK_ALLOCATIONS,"invoice_id",document_id);
  bool has_payment_history=payments||ib->error[0];
  free_result_list(payments);
  if(has_payment_history)
    return fail(error,cap,"A booked payment was previously allocated. This unpaid cancellation workflow cannot be used.");
  double due=0,paid=0;
  if(!ledger_document_settlement(ib,cfg,document_id,&due,&paid)||paid!=0||due!=(double)source.total_minor/100.0)
    return fail(error,cap,"The source has a payment or unresolved settlement evidence. No correction was posted.");
  const db_organization_t *org=(const void*)send_db_message(ib,dbFind,TABLE_ORGANIZATIONS,(void*)(intptr_t)1);
  if(!org||!org->name[0]||!org->vat_id[0]||strcmp(org->registration_kind,policy==&mt_credit?"article10":"vat")||strcmp(org->country_code,policy->country))
    return fail(error,cap,"This correction requires the retained supplier and tax registration number.");
  // Recheck the rendered original against its retained bytes. If today's
  // master data or template differ, never guess which legal seller to print.
  char *rendered=NULL,filename[256],template_sha[65],sha[65];
  size_t len=0;
  if(!ledger_render_original(&source,source_form,&rendered,&len,filename,template_sha,error,cap))return false;
  ledger_sha256((const unsigned char*)rendered,len,sha);free(rendered);rendered=NULL;
  if((int64_t)len!=original.size||strcmp(sha,original.sha256)||strcmp(template_sha,original.template_sha256))
    return fail(error,cap,"The issued original no longer matches the current source identity; review it separately.");
  if(!send_db_message(ib,dbBeginChanges,0,NULL))return fail(error,cap,"Could not begin the linked correction.");
  char legal_number[32];
  if(policy==&mt_credit&&!next_legal_credit_number(ib,selected.id,mt_credit.profile,"MT-CN-",date,legal_number,sizeof(legal_number))){
    send_db_message(ib,dbRevertChanges,0,NULL);
    return fail(error,cap,"The Maltese credit-note sequence is inconsistent or the date precedes its latest issue.");
  }
  int id=policy==&mt_credit?ledger_reverse_posting_numbered(ib,cfg,document_id,date,reason,legal_number):
    ledger_reverse_posting(ib,cfg,document_id,date,reason);
  const db_document_t *reverse=id?(const void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)id):NULL;
  int revision=reverse?native_archive_revision(ib,reverse):0;
  db_issued_original_t a;
  bool ok=revision&&archive_metadata(&a,reverse,&selected,revision)&&
    ledger_render_supply_correction(reverse,&source,&selected,&rendered,&len,a.filename,a.template_sha256,error,cap)&&
    archive_stage(ib,&a,rendered,len);
  free(rendered);
  const bool save_attempted=ok;
  if(ok)ok=send_db_message(ib,dbSave,0,NULL)!=0;
  if(ok)ok=send_db_message(ib,dbCommitChanges,0,NULL)!=0;
  if(!ok){
    send_db_message(ib,dbRevertChanges,0,NULL);
    // A write can return an error after its rename. Never allocate or save
    // again from this in-memory generation until the book has been reopened.
    if(save_attempted&&policy==&mt_credit)ib->read_only=true;
    if(error[0])return false;
    return fail(error,cap,"The correction could not be confirmed. Reopen the book before retrying.");
  }
  *out=a;
  return true;
}


bool ledger_nz_cancel_issued_supply(int document_id,const char *date,const char *reason,
                                   db_issued_original_t *out,char *error,size_t cap) {
  return issue_full_supply_correction(&nz_correction,document_id,date,reason,out,error,cap,false);
}
bool ledger_gb_issue_full_offset_credit(int document_id,const char *date,const char *reason,
                                        db_issued_original_t *out,char *error,size_t cap) {
  return issue_full_supply_correction(&gb_credit,document_id,date,reason,out,error,cap,false);
}


bool ledger_ie_issue_full_service_credit(int document_id,const char *date,const char *reason,
                                         db_issued_original_t *out,char *error,size_t cap) {
  return issue_full_supply_correction(&ie_credit,document_id,date,reason,out,error,cap,false);
}

bool ledger_mt_issue_full_service_credit(int document_id,const char *date,const char *reason,
                                         db_issued_original_t *out,char *error,size_t cap) {
  return issue_full_supply_correction(&mt_credit,document_id,date,reason,out,error,cap,false);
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

bool ledger_de_credit_available(void) {
  return correction_available(&(correction_policy_t){.profile="de-2026"});
}

bool ledger_de_issue_full_service_credit(int source_id,const char *date,const char *reason,
                                         db_issued_original_t *out,char *error,size_t cap) {
  if(!out||!error||!cap)return false;
  error[0]=0;
  memset(out,0,sizeof(*out));
  if(!ledger_de_credit_available()||!ledger_valid_date(date)||!reason||!*reason||strlen(reason)>=256)
    return fail(error,cap,"A verified German local owner book, date and reason are required.");
  database_t *ib=g_ledger->ib,*cfg=g_ledger->cfg;
  const db_document_t *source=(const void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)source_id);
  if(!source)return fail(error,cap,"The source invoice could not be found.");
  db_issued_original_t invoice;
  if(ledger_original_find(ib,source_id,&invoice)<=0||strcmp(invoice.configuration,"de-2026")||invoice.form_id!=9||
     native_archive_revision(ib,source)!=invoice.posting_revision_id||!verified_archive(ib,&invoice))
    return fail(error,cap,"The exact native structured invoice must already be issued and retained.");
  result_node_t *windows=(void*)send_db_message(cfg,dbFetch,TABLE_WORKFLOW_REVIEWS,NULL);
  int reviewed=0;
  for(result_node_t *n=windows;n;n=n->next){
    const db_workflow_review_t *w=*(db_workflow_review_t**)n->data;
    if(!strcmp(w->code,"de_full_unpaid_service_credit")&&!strcmp(w->family,"supply_correction")&&
       w->form_source_id>0&&w->period_source_id>0&&strcmp(source->date,w->valid_from)>=0&&
       strcmp(date,source->date)>=0&&strcmp(date,w->reviewed_through)<=0)reviewed++;
  }
  free_result_list(windows);
  const db_print_form_t *form=(const void*)send_db_message(cfg,dbFind,TABLE_PRINT_FORMS,(void*)(intptr_t)10);
  if(reviewed!=1||!form||strcmp(form->template,"invoice-ubl.xml")||
     strcmp(form->validate_script,"refuse_direct_supply_correction")||strcmp(date,form->valid_from)<0||strcmp(date,form->valid_to)>0)
    return fail(error,cap,"No reviewed German structured credit workflow covers this event.");
  db_print_form_t selected=*form;
  result_node_t *links=owned_rows(ib,TABLE_REVERSAL_LINKS,"original_id",source_id);
  if(links||ib->error[0]){
    const db_reversal_link_t *link=links&&!links->next?*(db_reversal_link_t**)links->data:NULL;
    const db_document_t *prior=link?(const void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)link->reversal_id):NULL;
    bool same=prior&&prior->correction_of==source_id&&link->revision_id==invoice.posting_revision_id&&
      !strcmp(prior->date,date)&&!strcmp(prior->comment,reason)&&!strncmp(prior->number,"DE-CN-",6)&&
      ledger_original_find(ib,prior->id,out)>0&&out->form_id==selected.id&&!strcmp(out->configuration,"de-2026")&&
      out->posting_revision_id==native_archive_revision(ib,prior)&&verified_archive(ib,out);
    free_result_list(links);
    return same||fail(error,cap,"A prior reversal exists or could not be verified. No second credit note was issued.");
  }
  if(!send_db_message(ib,dbBeginChanges,0,NULL))return fail(error,cap,"Could not begin the German credit note.");
  char number[32],*bytes=NULL;
  size_t len=0;
  if(!next_legal_credit_number(ib,selected.id,"de-2026","DE-CN-",date,number,sizeof(number))){
    send_db_message(ib,dbRevertChanges,0,NULL);
    return fail(error,cap,"The German credit-note sequence is inconsistent or the date is before its latest issue.");
  }
  if(!ledger_de_credit_candidate(source_id,number,date,reason,&bytes,&len,error,cap)){
    send_db_message(ib,dbRevertChanges,0,NULL);
    return false;
  }

  // This journal is solely the accounting inverse; the distinct fiscal
  // document is the archived exact UBL type 381 that commits alongside it.
  int id=ledger_reverse_posting_numbered(ib,cfg,source_id,date,reason,number);
  const db_document_t *reverse=id?(const void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)id):NULL;
  int revision=reverse?native_archive_revision(ib,reverse):0;
  db_issued_original_t a;
  bool ok=revision&&reverse->doc_type_id==selected.doc_type_id&&!strcmp(reverse->number,number)&&
    archive_metadata(&a,reverse,&selected,revision);
  if(ok){
    // Generation is the original UBL template plus the versioned native
    // transform, not a second editable print template.
    char transform[128];
    int n=snprintf(transform,sizeof(transform),"DE-CREDIT-381-HUR-CEN-1.3.17-v1:%s",invoice.template_sha256);
    int f=snprintf(a.filename,sizeof(a.filename),"%s-credit-note-ubl.xml",number);
    ok=n>0&&(size_t)n<sizeof(transform)&&f>0&&(size_t)f<sizeof(a.filename);
    if(ok){
      ledger_sha256((const unsigned char*)transform,(size_t)n,a.template_sha256);
      ok=archive_stage(ib,&a,bytes,len);
    }
  }
  free(bytes);
  const bool save_attempted=ok;
  if(ok)ok=send_db_message(ib,dbSave,0,NULL)!=0;
  if(ok)ok=send_db_message(ib,dbCommitChanges,0,NULL)!=0;
  if(!ok){
    send_db_message(ib,dbRevertChanges,0,NULL);
    if(save_attempted)ib->read_only=true;
    return fail(error,cap,"The German credit note could not be confirmed. Reopen the book before retrying.");
  }
  *out=a;
  return true;
}
