#include "account_data_ui.h"
#include <orion/commdlg/commdlg.h>

static result_t account_data_proc(window_t *w, uint32_t msg, uint32_t wp, void *arg) {
  (void)arg;
  if (msg == evClose) { end_dialog(w, 0); return true; }
  if (msg != evCommand || HIWORD(wp) != btnClicked) return false;
  const uint16_t cmd = LOWORD(wp);
  if (cmd == ID_ACCOUNT_DATA_EXPORT) { end_dialog(w, 1); return true; }
  if (cmd == ID_ACCOUNT_DATA_CLOSE) { end_dialog(w, 0); return true; }
  return false;
}

bool ledger_account_data_open(window_t *parent) {
  return show_dialog_from_form(&ledger_account_data_form, NULL, parent, account_data_proc, NULL) == 1;
}

static result_t account_export_preview_proc(window_t *w,uint32_t msg,uint32_t wp,void *arg){
  (void)arg;if(msg==evClose){end_dialog(w,0);return true;}
  if(msg!=evCommand||HIWORD(wp)!=btnClicked)return false;
  switch(LOWORD(wp)){
    case ID_ACCOUNT_EXPORT_PREVIEW_CURRENT:end_dialog(w,LEDGER_ACCOUNT_CURRENT_EXPORT);return true;
    case ID_ACCOUNT_EXPORT_PREVIEW_COMMITTED:end_dialog(w,LEDGER_ACCOUNT_COMMITTED_EXPORT);return true;
    case ID_ACCOUNT_EXPORT_PREVIEW_CLOSE:end_dialog(w,LEDGER_ACCOUNT_CANCEL);return true;
  }
  return false;
}
ledger_account_action_t ledger_account_data_action(window_t *parent,bool preview_available){
  if(!preview_available)return ledger_account_data_open(parent)?LEDGER_ACCOUNT_CURRENT_EXPORT:LEDGER_ACCOUNT_CANCEL;
  uint32_t result=show_dialog_from_form(&ledger_account_export_preview_form,NULL,parent,account_export_preview_proc,NULL);
  return result==LEDGER_ACCOUNT_CURRENT_EXPORT?LEDGER_ACCOUNT_CURRENT_EXPORT:
    result==LEDGER_ACCOUNT_COMMITTED_EXPORT?LEDGER_ACCOUNT_COMMITTED_EXPORT:LEDGER_ACCOUNT_CANCEL;
}
