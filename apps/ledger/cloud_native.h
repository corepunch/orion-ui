#ifndef LEDGER_CLOUD_NATIVE_H
#define LEDGER_CLOUD_NATIVE_H
#include "ledger.h"
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#if defined(HAVE_LUA) && ((defined(__APPLE__) && TARGET_OS_OSX) || (defined(__linux__) && !defined(__ANDROID__)))
#define LEDGER_NATIVE_APPWRITE 1
#endif
typedef enum { PORT_REFUSED=0,PORT_COMPLETE=1,PORT_PUBLISH_UNCONFIRMED=2 } port_result_t;
typedef enum { LEDGER_BOOK_OPEN, LEDGER_BOOK_CREATE, LEDGER_BOOK_SIGNUP_CREATE, LEDGER_BOOK_EXAMPLE, LEDGER_BOOK_DEMO } ledger_cloud_action_t;
bool ledger_cloud_native_guest_auth(const char *share,const char *profile,char *error,size_t cap);
bool ledger_cloud_native_auth(const char *share,const char *email,const char *password,bool signup,char *error,size_t cap);
bool ledger_cloud_native_login(const char *share,const char *config,const char *name,const char *mail,
                              const char *password,ledger_cloud_action_t action,void **snapshot,size_t *bytes,char *error,size_t cap);
bool ledger_cloud_native_save(const void *snapshot,size_t bytes,char *error,size_t cap);
bool ledger_cloud_native_active(void);
bool ledger_cloud_native_account_export_available(void);
port_result_t ledger_cloud_native_export_account(const char *selected,char *error,size_t cap);
bool ledger_cloud_native_demo_configured(const char *share,const char *configuration);
bool ledger_cloud_native_demo_name(const char *share,const char *configuration,char *out,size_t cap);
bool ledger_cloud_native_demo_active(void);
bool ledger_cloud_native_example_available(const char *configuration);
bool ledger_cloud_native_owner(char *actor, size_t capacity);
void ledger_cloud_native_close(void);
#endif
