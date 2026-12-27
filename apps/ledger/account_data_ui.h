#ifndef LEDGER_ACCOUNT_DATA_UI_H
#define LEDGER_ACCOUNT_DATA_UI_H
#include "ledger.h"
// Only the regular authenticated cloud command may call this dialog.
bool ledger_account_data_open(window_t *parent);
typedef enum { LEDGER_ACCOUNT_CANCEL=0,LEDGER_ACCOUNT_CURRENT_EXPORT=1,LEDGER_ACCOUNT_COMMITTED_EXPORT=2 } ledger_account_action_t;
ledger_account_action_t ledger_account_data_action(window_t *parent,bool preview_available);
#endif
