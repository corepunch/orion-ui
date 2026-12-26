#include "account_data_ui.h"
#include <orion/commdlg/commdlg.h>

static result_t account_data_proc(window_t *w, uint32_t msg, uint32_t wp, void *arg) {
  if (msg == evCreate) {
    const bool cloud = *(const bool *)arg;
    set_window_item_text(w, ID_ACCOUNT_DATA_PROVIDER, "%s", ui_tr(cloud ?
      "This book is open from Appwrite." : "This book is open from a local file."));
    set_window_item_text(w, ID_ACCOUNT_DATA_LIFECYCLE, "%s", ui_tr(cloud ?
      "Account deletion is not available in this build. This screen does not send a deletion request." :
      "This local book does not use a cloud account. Exporting it leaves the original file in place."));
    return true;
  }
  if (msg == evClose) { end_dialog(w, 0); return true; }
  if (msg != evCommand || HIWORD(wp) != btnClicked) return false;
  const uint16_t cmd = LOWORD(wp);
  if (cmd == ID_ACCOUNT_DATA_EXPORT) { end_dialog(w, 1); return true; }
  if (cmd == ID_ACCOUNT_DATA_CLOSE) { end_dialog(w, 0); return true; }
  return false;
}

bool ledger_account_data_open(window_t *parent, bool appwrite_book) {
  return show_dialog_from_form(&ledger_account_data_form, NULL, parent, account_data_proc, &appwrite_book) != 0;
}
