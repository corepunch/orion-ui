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
