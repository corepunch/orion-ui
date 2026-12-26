#ifndef LEDGER_ACCOUNT_DATA_UI_H
#define LEDGER_ACCOUNT_DATA_UI_H
#include "ledger.h"
// Only the regular authenticated cloud command may call this dialog.
bool ledger_account_data_open(window_t *parent);
#endif
