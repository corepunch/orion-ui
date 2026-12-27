#ifndef LEDGER_CLOUD_NATIVE_H
#define LEDGER_CLOUD_NATIVE_H
#include "ledger.h"
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#if defined(HAVE_LUA) && (defined(_WIN32) || (defined(__APPLE__) && TARGET_OS_OSX) || (defined(__linux__) && !defined(__ANDROID__)))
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
typedef struct {
  bool accounts, signup, synthetic;
  char demo_profile[32];
  char demo_name[160];
} ledger_cloud_options_t;
ledger_cloud_options_t ledger_cloud_native_options(const char *share);
bool ledger_cloud_native_demo_active(void);
bool ledger_cloud_native_example_available(const char *configuration);
bool ledger_cloud_native_owner(char *actor, size_t capacity);
void ledger_cloud_native_close(void);
#ifdef LEDGER_NATIVE_APPWRITE
typedef enum {
  LEDGER_DELETION_REFUSED,
  LEDGER_DELETION_READY,
  LEDGER_DELETION_PENDING,
  LEDGER_DELETION_REAUTH_FAILED,
  LEDGER_DELETION_UNCONFIRMED
} ledger_deletion_state_t;
bool ledger_cloud_native_account_deletion_available(void);
ledger_deletion_state_t ledger_cloud_native_deletion_preview(bool status_only,char *detail,size_t capacity);
ledger_deletion_state_t ledger_cloud_native_request_deletion(const char *password,char *detail,size_t capacity);
#endif
#endif
