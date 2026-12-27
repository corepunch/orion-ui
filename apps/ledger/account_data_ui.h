#ifndef LEDGER_ACCOUNT_DATA_UI_H
#define LEDGER_ACCOUNT_DATA_UI_H
#include "ledger.h"

typedef enum {
  LEDGER_ACCOUNT_CANCEL,
  LEDGER_ACCOUNT_CURRENT_EXPORT,
  LEDGER_ACCOUNT_COMMITTED_EXPORT,
  LEDGER_ACCOUNT_REQUEST_DELETION
} ledger_account_action_t;
ledger_account_action_t ledger_account_data_action(window_t *parent,bool preview_available,bool deletion_available);
bool ledger_account_request_deletion(window_t *parent);
bool ledger_account_deletion_blocks_login(window_t *parent);
#endif
