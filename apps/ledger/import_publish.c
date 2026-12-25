// 1C is an input format, not a second primary ledger. The original importers
// interpret records; this wrapper only owns atomic persistence to the chosen store.
#include "ledger.h"
static bool publish_one_c(database_t *ib,database_t *cfg,const char *path,const void *bytes,size_t n,
                           ledger_import_t *exchange,ledger_stage_import_t *stage,ledger_import_format_t kind) {
  if(!ib || !cfg || (!path && !bytes) || (!stage)==(!exchange)) return false;
  char *error=stage ? stage->error : exchange->error;
  size_t cap=stage ? sizeof(stage->error) : sizeof(exchange->error);
  if(!ledger_import_allowed(cfg,kind)){snprintf(error,cap,"%s",ui_tr(LEDGER_IMPORT_DISABLED));return false;}
  if(!send_db_message(ib,dbBeginChanges,0,NULL)){
    snprintf(error,cap,"%s",ui_tr("Cannot start the import transaction."));return false;
  }
  bool ok=bytes ? ledger_import_stage_memory(ib,cfg,bytes,n,stage) : kind==LEDGER_IMPORT_ONECD ? ledger_import_converted_1cd(ib,cfg,path,stage) : stage ? ledger_import_stage(ib,cfg,path,stage) : ledger_import_enterprisedata(ib,cfg,path,exchange);
  if(ok && !send_db_message(ib,dbSave,0,NULL)){
    snprintf(error,cap,"%s",ui_tr("Import not confirmed. Changes were rolled back in this session. Reopen the book before retrying."));ok=false;
  }
  if(!ok){send_db_message(ib,dbRevertChanges,0,NULL);return false;}
  return send_db_message(ib,dbCommitChanges,0,NULL)!=0;
}

bool ledger_import_publish(database_t *ib,database_t *cfg,const char *path,ledger_import_t *exchange,ledger_stage_import_t *stage){
  return publish_one_c(ib,cfg,path,NULL,0,exchange,stage,stage?LEDGER_IMPORT_STAGE:LEDGER_IMPORT_EXCHANGE);
}
bool ledger_publish_catalog_stage(database_t *ib,database_t *cfg,const void *bytes,size_t n,ledger_stage_import_t *stage){
  return publish_one_c(ib,cfg,NULL,bytes,n,NULL,stage,LEDGER_IMPORT_ODATA);
}

bool ledger_publish_converted_1cd(database_t *ib,database_t *cfg,const char *path,ledger_stage_import_t *out){
  return publish_one_c(ib,cfg,path,NULL,0,NULL,out,LEDGER_IMPORT_ONECD);
}
