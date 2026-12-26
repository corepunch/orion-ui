// Final document bytes belong to the book, not its current projection/template
// or a printer's output directory. Only an explicit native issue action writes.
#include "ledger.h"
#include <orion/user/file.h>
#include <time.h>
#include <ctype.h>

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
  free_result_list(chunks);return ok && ledger_supplier_originals_validate(ib);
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
