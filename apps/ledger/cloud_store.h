#ifndef LEDGER_CLOUD_STORE_H
#define LEDGER_CLOUD_STORE_H
#include "ledger.h"
#include "cloud_native.h"
database_t *ledger_open_appwrite(void);
database_t *ledger_open_appwrite_demo(void);
bool ledger_cloud_demo_guest_auth(const char *share,const char *profile,char *error,size_t cap);
bool ledger_cloud_demo_configured(const char *share,const char *configuration);
bool ledger_cloud_demo_name(const char *share,const char *configuration,char *out,size_t cap);
bool ledger_cloud_demo_available(const char *configuration);
bool ledger_cloud_demo_active(void);
void ledger_cloud_close(void);
bool ledger_cloud_active(void);
bool ledger_cloud_account_export_available(void);
port_result_t ledger_cloud_export_account(window_t *parent,const char *selected,char *error,size_t cap);
#endif
