#ifndef LEDGER_CLOUD_STORE_H
#define LEDGER_CLOUD_STORE_H
#include "ledger.h"
database_t *ledger_open_appwrite(void);
void ledger_cloud_close(void);
bool ledger_cloud_active(void);
#endif
