/* Narrow exact matching of selected supplier source bytes; not UBL certification or proof of authenticity. */
#include "ledger.h"
#include <orion/user/file.h>
#include <ctype.h>
#include <time.h>
#include <libxml/tree.h>
#include <libxml/parser.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "orion/user/money.h"
#define UBL_INVOICE "urn:oasis:names:specification:ubl:schema:xsd:Invoice-2"
#define UBL_AGG "urn:oasis:names:specification:ubl:schema:xsd:CommonAggregateComponents-2"
#define UBL_BASIC "urn:oasis:names:specification:ubl:schema:xsd:CommonBasicComponents-2"
typedef struct {
  const char *supplier_vat, *buyer_vat, *date, *due_date, *name, *supplier_name, *buyer_name;
  int64_t quantity, price, net, tax, gross;
} expected_t;
static bool supplier_named(xmlNodePtr p,const char *ns,const char *name) {
  return p && p->type==XML_ELEMENT_NODE && p->ns && p->ns->href &&
    !xmlStrcmp(p->ns->href,BAD_CAST ns) && !xmlStrcmp(p->name,BAD_CAST name);
}
static xmlNodePtr supplier_one(xmlNodePtr p,const char *ns,const char *name) {
  xmlNodePtr result=NULL;
  for(xmlNodePtr n=p?p->children:NULL;n;n=n->next)
    if(supplier_named(n,ns,name)){if(result)return NULL;result=n;}
  return result;
}
static bool supplier_only(xmlNodePtr p,const char *allowed) {
  if(!p)return false;
  for(xmlNodePtr n=p->children;n;n=n->next)if(n->type==XML_ELEMENT_NODE) {
    const char *ns=n->ns&&n->ns->href?(char*)n->ns->href:"";
    char prefix=!strcmp(ns,UBL_AGG)?'A':!strcmp(ns,UBL_BASIC)?'B':0;
    char token[128];
    if(!prefix||snprintf(token,sizeof(token),"|%c:%s|",prefix,(char*)n->name)>=(int)sizeof(token)
      ||!strstr(allowed,token))return false;
  }
  return true;
}
static bool supplier_leaf(xmlNodePtr p,char *out,size_t cap) {
  if(!p || !cap)return false;
  for(xmlNodePtr n=p->children;n;n=n->next)if(n->type!=XML_TEXT_NODE)return false;
  xmlChar *text=xmlNodeGetContent(p);
  size_t len=text?xmlStrlen(text):0;
  bool ok=len>0&&len<cap;
  if(ok){memcpy(out,text,len+1);}
  xmlFree(text);return ok;
}
static bool supplier_eq(xmlNodePtr p,const char *value) {
  char text[1024];return supplier_leaf(p,text,sizeof(text))&&!strcmp(text,value);
}
static bool supplier_field(xmlNodePtr p,const char *name,const char *value){
  return supplier_eq(supplier_one(p,UBL_BASIC,name),value);
}
static bool supplier_attr(xmlNodePtr p,const char *name,const char *value) {
  if(!p)return false;
  xmlChar *v=xmlGetProp(p,BAD_CAST name);
  bool ok=v&&!xmlStrcmp(v,BAD_CAST value);xmlFree(v);return ok;
}
static bool supplier_number(xmlNodePtr p,unsigned scale,int64_t value){
  char buf[64];int64_t n;return supplier_leaf(p,buf,sizeof(buf))&&money_parse_decimal(buf,scale,&n)&&n==value;
}
static bool supplier_amount(xmlNodePtr p,const char *name,int64_t value) {
  xmlNodePtr node=supplier_one(p,UBL_BASIC,name);return supplier_attr(node,"currencyID","EUR")&&supplier_number(node,2,value);
}
static bool supplier_vat(xmlNodePtr category){
  xmlNodePtr scheme=supplier_one(category,UBL_AGG,"TaxScheme");
  return supplier_only(category,"|B:ID|B:Percent|A:TaxScheme|")&&supplier_field(category,"ID","S")&&
    supplier_number(supplier_one(category,UBL_BASIC,"Percent"),2,1900)&&supplier_only(scheme,"|B:ID|")&&supplier_field(scheme,"ID","VAT");
}
static bool supplier_party(xmlNodePtr root,const char *role,const char *expected,const char *name) {
  xmlNodePtr r=supplier_one(root,UBL_AGG,role),p=supplier_one(r,UBL_AGG,"Party"),t=supplier_one(p,UBL_AGG,"PartyTaxScheme");
  xmlNodePtr s=supplier_one(t,UBL_AGG,"TaxScheme");
  xmlNodePtr address=supplier_one(p,UBL_AGG,"PostalAddress");
  xmlNodePtr c=supplier_one(address,UBL_AGG,"Country"),legal=supplier_one(p,UBL_AGG,"PartyLegalEntity");
  return supplier_only(r,"|A:Party|")&&supplier_only(p,"|A:PostalAddress|A:PartyTaxScheme|A:PartyLegalEntity|")&&
    supplier_only(t,"|B:CompanyID|A:TaxScheme|")&&supplier_field(t,"CompanyID",expected)&&
    supplier_only(legal,"|B:RegistrationName|")&&supplier_field(legal,"RegistrationName",name)&&supplier_only(s,"|B:ID|")&&supplier_field(s,"ID","VAT")&&supplier_only(c,"|B:IdentificationCode|")&&supplier_field(c,"IdentificationCode","DE");
}
static bool match_source(const unsigned char *bytes,size_t size,const expected_t *e,char id[96]) {
  if(!bytes||!size||size>1024*1024||!e||!id)return false;
  id[0]=0;
  xmlDocPtr d=xmlReadMemory((const char*)bytes,(int)size,"supplier.xml",NULL,XML_PARSE_NONET|XML_PARSE_NOBLANKS|XML_PARSE_NOERROR|XML_PARSE_NOWARNING);
  if(!d)return false;
  xmlNodePtr r=xmlDocGetRootElement(d);
  bool ok=false;
  char source[96];
  if(d->intSubset||d->extSubset||!supplier_named(r,UBL_INVOICE,"Invoice")||
      !supplier_only(r,"|B:CustomizationID|B:ID|B:IssueDate|B:DueDate|B:InvoiceTypeCode|B:DocumentCurrencyCode|A:InvoicePeriod|A:AccountingSupplierParty|A:AccountingCustomerParty|A:TaxTotal|A:LegalMonetaryTotal|A:InvoiceLine|")||
      !supplier_leaf(supplier_one(r,UBL_BASIC,"ID"),source,sizeof(source))||!supplier_field(r,"CustomizationID","urn:cen.eu:en16931:2017")||
      !supplier_field(r,"IssueDate",e->date)||!supplier_field(r,"DueDate",e->due_date)||!supplier_field(r,"InvoiceTypeCode","380")||
      !supplier_field(r,"DocumentCurrencyCode","EUR")||!supplier_party(r,"AccountingSupplierParty",e->supplier_vat,e->supplier_name)||
      !supplier_party(r,"AccountingCustomerParty",e->buyer_vat,e->buyer_name)||!strcmp(e->supplier_vat,e->buyer_vat))goto done;
  xmlNodePtr period=supplier_one(r,UBL_AGG,"InvoicePeriod"),tax=supplier_one(r,UBL_AGG,"TaxTotal"),subtotal=supplier_one(tax,UBL_AGG,"TaxSubtotal");
  xmlNodePtr total=supplier_one(r,UBL_AGG,"LegalMonetaryTotal"),line=supplier_one(r,UBL_AGG,"InvoiceLine"),item=supplier_one(line,UBL_AGG,"Item"),price=supplier_one(line,UBL_AGG,"Price"),qty=supplier_one(line,UBL_BASIC,"InvoicedQuantity");
  if(!supplier_only(period,"|B:StartDate|B:EndDate|")||!supplier_field(period,"StartDate",e->date)||!supplier_field(period,"EndDate",e->date)||
      !supplier_only(tax,"|B:TaxAmount|A:TaxSubtotal|")||!supplier_amount(tax,"TaxAmount",e->tax)||
      !supplier_only(subtotal,"|B:TaxableAmount|B:TaxAmount|A:TaxCategory|")||
      !supplier_amount(subtotal,"TaxableAmount",e->net)||!supplier_amount(subtotal,"TaxAmount",e->tax)||!supplier_vat(supplier_one(subtotal,UBL_AGG,"TaxCategory"))||
      !supplier_only(total,"|B:LineExtensionAmount|B:TaxExclusiveAmount|B:TaxInclusiveAmount|B:PayableAmount|")||
      !supplier_amount(total,"LineExtensionAmount",e->net)||!supplier_amount(total,"TaxExclusiveAmount",e->net)||
      !supplier_amount(total,"TaxInclusiveAmount",e->gross)||!supplier_amount(total,"PayableAmount",e->gross)||
      !supplier_only(line,"|B:ID|B:InvoicedQuantity|B:LineExtensionAmount|A:Item|A:Price|")||
      !supplier_attr(qty,"unitCode","HUR")||!supplier_number(qty,3,e->quantity)||!supplier_amount(line,"LineExtensionAmount",e->net)||
      !supplier_only(item,"|B:Name|A:ClassifiedTaxCategory|")||!supplier_field(item,"Name",e->name)||!supplier_vat(supplier_one(item,UBL_AGG,"ClassifiedTaxCategory"))||
      !supplier_only(price,"|B:PriceAmount|")||!supplier_amount(price,"PriceAmount",e->price))goto done;
  int64_t net,tax_amount,gross;
  if(e->quantity<=0||e->price<=0||
     !money_mul_div(e->quantity,e->price,1000,&net)||!money_mul_div(net,19,100,&tax_amount)||
     !money_add(net,tax_amount,&gross)||net!=e->net||tax_amount!=e->tax||gross!=e->gross)goto done;
  for(const unsigned char *p=(const unsigned char*)source;*p;p++)if(*p<32||*p==127)goto done;
  if(isspace((unsigned char)source[0]) || isspace((unsigned char)source[strlen(source)-1]))goto done;
  strcpy(id,source);ok=true;
done:xmlFreeDoc(d);return ok;
}

// Account archive verification reuses the same exact native retained-source
// semantics, but does not open or mutate a book or reissue an original.
bool ledger_supplier_portability_source_verify(const db_supplier_original_t *a,const db_revision_line_t *l,const void *bytes,size_t size){
  if(!a||!l||!bytes||size==0||size>1024u*1024u)return false;
  expected_t exp={a->supplier_vat,a->buyer_vat,a->issue_date,a->due_date,a->item_name,a->supplier_name,a->buyer_name,
    l->quantity_milli,l->price_minor,l->amount_minor,l->vat_minor,l->total_minor};
  char source[96];return match_source(bytes,size,&exp,source)&&!strcmp(source,a->source_number);
}

#define MAX_SUPPLIER_BYTES (1024u*1024u)
static result_node_t *supplier_owned(database_t *ib,int table,const char *field,int id){
  return (void*)send_db_message(ib,dbFetch,MAKEDWORD(table,ledger_field(ib,table,field)),(void*)(intptr_t)id);
}
static const void *supplier_get(database_t *ib,int table,int id){
  return (const void*)send_db_message(ib,dbFind,table,(void*)(intptr_t)id);
}
int ledger_supplier_original_find(database_t *ib,int document_id,db_supplier_original_t *out){
  if(out)memset(out,0,sizeof(*out));
  if(!ib||document_id<=0||!db_schema_table_named(ib->schema,"supplier_originals"))return 0;
  result_node_t *rows=supplier_owned(ib,TABLE_SUPPLIER_ORIGINALS,"document_id",document_id);
  int id=0;
  if(!rows&&ib->error[0])id=-1;
  else if(rows){const db_supplier_original_t *a=*(db_supplier_original_t**)rows->data;
    if(rows->next||!a||a->id<=0)id=-1;else{id=a->id;if(out)*out=*a;}}
  free_result_list(rows);return id;
}
static bool supplier_duplicate_source(database_t *ib,const db_supplier_original_t *a){
  result_node_t *rows=(void*)send_db_message(ib,dbFetch,TABLE_SUPPLIER_ORIGINALS,NULL);
  bool found=!rows&&ib->error[0];
  for(result_node_t *n=rows;n&&!found;n=n->next){const db_supplier_original_t *b=*(db_supplier_original_t**)n->data;
    if(a->id!=b->id&&(!strcmp(a->sha256,b->sha256)||(!strcmp(a->supplier_vat,b->supplier_vat)&&!strcmp(a->source_number,b->source_number))))found=true;
  }
  free_result_list(rows);return found;
}
static bool supplier_pair_evidence(database_t *ib,int table,const char *field,int id,const db_document_t *d){
  result_node_t *rows=supplier_owned(ib,table,field,id);
  bool ok=rows&&rows->next&&!((result_node_t*)rows->next)->next,net=false,tax=false;
  for(result_node_t *n=rows;n&&ok;n=n->next){
    int debit=0,credit=0,party=0;int64_t amount=0;bool exact=false;const char *date=NULL;
    if(table==TABLE_ENTRIES){const db_entry_t *v=*(db_entry_t**)n->data;debit=v->debit_id;credit=v->credit_id;party=v->credit_subconto_id;amount=v->amount_minor;exact=v->exact_money&&!v->currency_id&&!v->source_inactive&&!v->source_currencies_set&&v->amount==(double)v->amount_minor/100.0;date=v->date;}
    else{const db_revision_entry_t *v=*(db_revision_entry_t**)n->data;debit=v->debit_id;credit=v->credit_id;party=v->credit_subconto_id;amount=v->amount_minor;exact=v->exact_money&&!v->currency_id&&v->amount==(double)v->amount_minor/100.0;date=v->date;}
    ok=exact&&credit==12&&party==d->counterparty_id&&!strcmp(date,d->date);
    if(debit==30&&amount==d->amount_minor&&!net)net=true;
    else if(debit==11&&amount==d->vat_minor&&!tax)tax=true;else ok=false;
  }
  free_result_list(rows);return ok&&net&&tax;
}
// The dedicated type and exact original revision are immutable. Capture the
// reviewed master display strings once; later master edits must not rewrite
// the receipt or make an honest historical original unreadable.
static bool supplier_expected_post(database_t *ib,db_supplier_original_t *a,expected_t *exp,bool retaining){
  const db_document_t *d=supplier_get(ib,TABLE_DOCUMENTS,a->document_id);
  if(!d||!d->posted||!d->exact_money||d->doc_type_id!=16||d->currency_id||d->import_source[0]||
     d->correction_of||strcmp(d->supply_kind,"de_consultancy")||strcmp(d->tax_scheme,"ordinary")||
     strcmp(d->date,d->supply_date)||strcmp(d->date,d->tax_date)||!ledger_valid_date(d->due_date)||
     d->amount_minor<=0||d->vat_minor<=0||d->total_minor<=0)return false;
  if(retaining&&ledger_reversal_linked(ib,d->id))return false;
  result_node_t *rows=supplier_owned(ib,TABLE_POSTING_REVISIONS,"document_id",d->id);
  const db_posting_revision_t *rev=rows&&!rows->next?*(db_posting_revision_t**)rows->data:NULL;
  bool ok=rev&&rev->exact_money&&rev->lines_captured&&!strcmp(rev->action,"post")&&
     rev->doc_type_id==d->doc_type_id&&!strcmp(rev->number,d->number)&&!strcmp(rev->date,d->date)&&
     rev->amount_minor==d->amount_minor&&rev->vat_minor==d->vat_minor&&rev->total_minor==d->total_minor;
  int revision=ok?rev->id:0;free_result_list(rows);
  if(!ok||!supplier_pair_evidence(ib,TABLE_ENTRIES,"document_id",d->id,d)||
      !supplier_pair_evidence(ib,TABLE_REVISION_ENTRIES,"revision_id",revision,d))return false;
  rows=supplier_owned(ib,TABLE_REVISION_LINES,"revision_id",revision);
  result_node_t *live=supplier_owned(ib,TABLE_DOC_LINES,"document_id",d->id);
  const db_revision_line_t *l=rows&&!rows->next?*(db_revision_line_t**)rows->data:NULL;
  const db_doc_line_t *b=live&&!live->next?*(db_doc_line_t**)live->data:NULL;
  ok=l&&b&&l->source_line_id==b->id&&l->item_id==b->item_id&&l->vat_rate_id==1&&b->vat_rate_id==1&&
     l->quantity_milli==b->quantity_milli&&l->price_minor==b->price_minor&&
     l->amount_minor==b->amount_minor&&l->vat_minor==b->vat_minor&&l->total_minor==b->total_minor&&
     l->amount_minor==d->amount_minor&&l->vat_minor==d->vat_minor&&l->total_minor==d->total_minor;
  if(ok&&retaining){
    const db_organization_t *org=supplier_get(ib,TABLE_ORGANIZATIONS,1);
    const db_counterparty_t *vendor=supplier_get(ib,TABLE_COUNTERPARTIES,d->counterparty_id);
    const db_item_t *item=supplier_get(ib,TABLE_ITEMS,l->item_id);
    ok=org&&vendor&&item&&!strcmp(org->country_code,"DE")&&!strcmp(vendor->country_code,"DE")&&
       !strcmp(org->registration_kind,"vat")&&!strcmp(vendor->registration_kind,"vat")&&
       !strcmp(item->kind,"service")&&item->unit_id==4;
    if(ok){
      a->posting_revision_id=revision;a->counterparty_id=d->counterparty_id;
      snprintf(a->supplier_vat,sizeof(a->supplier_vat),"%s",vendor->vat_id);
      snprintf(a->buyer_vat,sizeof(a->buyer_vat),"%s",org->vat_id);
      snprintf(a->supplier_name,sizeof(a->supplier_name),"%s",vendor->name);
      snprintf(a->buyer_name,sizeof(a->buyer_name),"%s",org->name);
      snprintf(a->item_name,sizeof(a->item_name),"%s",item->name);
      snprintf(a->issue_date,sizeof(a->issue_date),"%s",d->date);
      snprintf(a->due_date,sizeof(a->due_date),"%s",d->due_date);
    }
  }else if(ok)ok=a->posting_revision_id==revision&&a->counterparty_id==d->counterparty_id&&
    !strcmp(a->issue_date,d->date)&&!strcmp(a->due_date,d->due_date);
  if(ok)*exp=(expected_t){a->supplier_vat,a->buyer_vat,a->issue_date,a->due_date,a->item_name,a->supplier_name,a->buyer_name,
    l->quantity_milli,l->price_minor,l->amount_minor,l->vat_minor,l->total_minor};
  free_result_list(rows);free_result_list(live);return ok;
}
bool ledger_supplier_review(database_t *ib,database_t *cfg,int document_id,const unsigned char *bytes,size_t size,db_supplier_original_t *out){
  if(!ib||!cfg||!out||ib->read_only||ib->edit_parent||ib->access_enabled||!ib->source_path[0]||
     !db_schema_table_named(ib->schema,"supplier_originals")||size==0||size>MAX_SUPPLIER_BYTES||
     ledger_supplier_original_find(ib,document_id,NULL)!=0)return false;
  const db_setting_t *profile=supplier_get(cfg,TABLE_SETTINGS,1);
  const db_doc_type_t *type=supplier_get(cfg,TABLE_DOC_TYPES,16);
  if(!profile||strcmp(profile->code,"de-2026")||strcmp(profile->currency_code,"EUR")||
     !type||strcmp(type->code,"consultancy_purchase")||type->debit_id!=30||type->credit_id!=12||type->vat_debit_id!=11||type->vat_credit_id!=12)return false;
  db_supplier_original_t a={.document_id=document_id};expected_t expected;
  if(!supplier_expected_post(ib,&a,&expected,true)||!match_source(bytes,size,&expected,a.source_number))return false;
  a.size=(int64_t)size;ledger_sha256(bytes,size,a.sha256);
  if(supplier_duplicate_source(ib,&a))return false;
  *out=a;return true;
}
bool ledger_supplier_retain(database_t *ib,database_t *cfg,int document_id,const unsigned char *bytes,size_t size,const db_supplier_original_t *reviewed){
  db_supplier_original_t a;
  const db_table_schema_t *t=ib?db_schema_table(ib->schema,TABLE_SUPPLIER_ORIGINALS):NULL;
  if(!reviewed||!t||!ledger_supplier_review(ib,cfg,document_id,bytes,size,&a)||
     !db_record_equal(t->meta,t->meta_count,&a,reviewed))return false;
  time_t now=time(NULL);const struct tm *utc=gmtime(&now);
  if(!utc||!strftime(a.recorded_utc,sizeof(a.recorded_utc),"%Y-%m-%dT%H:%M:%SZ",utc))return false;
  if(!db_schema_xml(ib,dbBeginChanges,0,NULL))return false;
  const int *id=(const void*)db_schema_xml(ib,dbInsert,TABLE_SUPPLIER_ORIGINALS,&a);
  bool ok=id!=NULL;if(ok)a.id=*id;
  for(size_t i=0;ok&&i<size;i+=LEDGER_BLOB_BYTES){
    db_supplier_original_chunk_t part={.original_id=a.id,.ordinal=(int)(i/LEDGER_BLOB_BYTES)};
    size_t n=size-i;if(n>LEDGER_BLOB_BYTES)n=LEDGER_BLOB_BYTES;
    ledger_blob_encode(bytes+i,n,part.data);ok=db_schema_xml(ib,dbInsert,TABLE_SUPPLIER_ORIGINAL_CHUNKS,&part)!=0;
  }
  if(ok)ok=send_db_message(ib,dbSave,0,NULL)!=0;
  if(ok)ok=db_schema_xml(ib,dbCommitChanges,0,NULL)!=0;else db_schema_xml(ib,dbRevertChanges,0,NULL);
  return ok;
}
static bool supplier_original_bytes(database_t *ib,const db_supplier_original_t *a,unsigned char **out){
  *out=NULL;if(!a||a->size<=0||a->size>MAX_SUPPLIER_BYTES||strlen(a->sha256)!=64)return false;
  size_t size=(size_t)a->size,count=(size+LEDGER_BLOB_BYTES-1)/LEDGER_BLOB_BYTES;
  unsigned char *data=malloc(size);
  const db_supplier_original_chunk_t **ordered=calloc(count,sizeof(*ordered));
  if(!data||!ordered){free(data);free(ordered);return false;}
  result_node_t *rows=supplier_owned(ib,TABLE_SUPPLIER_ORIGINAL_CHUNKS,"original_id",a->id);
  bool ok=rows!=NULL;
  for(result_node_t *n=rows;n&&ok;n=n->next){
    const db_supplier_original_chunk_t *part=*(db_supplier_original_chunk_t**)n->data;
    if(!part||part->ordinal<0||(size_t)part->ordinal>=count||ordered[part->ordinal])ok=false;
    else ordered[part->ordinal]=part;
  }
  for(size_t i=0;i<count&&ok;i++){
    size_t off=i*LEDGER_BLOB_BYTES,remaining=size-off,decoded=0;
    if(remaining>LEDGER_BLOB_BYTES)remaining=LEDGER_BLOB_BYTES;
    const db_supplier_original_chunk_t *p=ordered[i];
    ok=p&&ledger_blob_decode(p->data,strlen(p->data),data+off,remaining,&decoded)&&decoded==remaining;
  }
  free_result_list(rows);free(ordered);
  if(ok){char digest[65];ledger_sha256(data,size,digest);ok=!strcmp(digest,a->sha256);}
  if(ok)*out=data;else free(data);return ok;
}
static bool supplier_check_original(database_t *ib,const db_supplier_original_t *a,unsigned char **out){
  db_supplier_original_t copy=*a;expected_t exp;char number[96];
  return a->id>0&&a->recorded_utc[0]&&ledger_supplier_original_find(ib,a->document_id,NULL)==a->id&&
     !supplier_duplicate_source(ib,a)&&supplier_expected_post(ib,&copy,&exp,false)&&supplier_original_bytes(ib,a,out)&&
     match_source(*out,(size_t)a->size,&exp,number)&&!strcmp(number,a->source_number);
}
bool ledger_supplier_export(database_t *ib,int id,const char *path){
  if(!ib||id<=0||!path||!*path||!db_schema_table_named(ib->schema,"supplier_originals"))return false;
  const db_supplier_original_t *a=supplier_get(ib,TABLE_SUPPLIER_ORIGINALS,id);
  unsigned char *bytes=NULL;
  bool ok=a&&supplier_check_original(ib,a,&bytes)&&file_write_new(path,bytes,(size_t)a->size);
  free(bytes);return ok;
}
bool ledger_supplier_originals_validate(database_t *ib){
  if(!ib)return false;
  if(!db_schema_table_named(ib->schema,"supplier_originals"))return true;
  result_node_t *rows=(void*)send_db_message(ib,dbFetch,TABLE_SUPPLIER_ORIGINALS,NULL);
  bool ok=rows||!ib->error[0];
  for(result_node_t *n=rows;n&&ok;n=n->next){
    unsigned char *data=NULL;ok=supplier_check_original(ib,*(db_supplier_original_t**)n->data,&data);free(data);
  }
  free_result_list(rows);if(!ok)return false;
  rows=(void*)send_db_message(ib,dbFetch,TABLE_SUPPLIER_ORIGINAL_CHUNKS,NULL);ok=rows||!ib->error[0];
  for(result_node_t *n=rows;n&&ok;n=n->next){const db_supplier_original_chunk_t *p=*(db_supplier_original_chunk_t**)n->data;ok=p&&supplier_get(ib,TABLE_SUPPLIER_ORIGINALS,p->original_id);}
  free_result_list(rows);return ok;
}

bool ledger_supplier_profile_ok(database_t *ib,const char *profile){
  if(!ib||!profile)return false;
  if(!db_schema_table_named(ib->schema,"supplier_originals"))return true;
  result_node_t *rows=(void*)send_db_message(ib,dbFetch,TABLE_SUPPLIER_ORIGINALS,NULL);
  bool ok=rows?!strcmp(profile,"de-2026"):!ib->error[0];
  free_result_list(rows);return ok;
}
