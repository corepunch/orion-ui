// 1C is an input format, not a second primary ledger. The original importers
// interpret records; this wrapper only owns atomic persistence to the chosen store.
#include "ledger.h"
bool ledger_import_publish(database_t *ib,database_t *cfg,const char *path,
                           ledger_import_t *exchange,ledger_stage_import_t *stage) {
  if(!ib || !cfg || !path || (!stage)==(!exchange)) return false;
  char *error=stage ? stage->error : exchange->error;
  size_t cap=stage ? sizeof(stage->error) : sizeof(exchange->error);
  if(!send_db_message(ib,dbBeginChanges,0,NULL)){
    snprintf(error,cap,"%s",ui_tr("Cannot start the import transaction."));return false;
  }
  bool ok=stage ? ledger_import_stage(ib,cfg,path,stage) : ledger_import_enterprisedata(ib,cfg,path,exchange);
  if(ok && !send_db_message(ib,dbSave,0,NULL)){
    snprintf(error,cap,"%s",ui_tr("Import not confirmed. Changes were rolled back in this session. Reopen the book before retrying."));ok=false;
  }
  if(!ok){send_db_message(ib,dbRevertChanges,0,NULL);return false;}
  return send_db_message(ib,dbCommitChanges,0,NULL)!=0;
}
