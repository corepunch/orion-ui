#include "test_framework.h"
#include "test_env.h"
#include "apps/ledger/account_data_ui.h"

typedef struct { bool seen, accurate; } account_data_probe_t;
static void inspect_account_data(window_t *w, uint32_t msg, uint32_t wp, void *arg, void *userdata) {
  (void)msg; (void)wp; (void)arg;
  account_data_probe_t *probe = userdata;
  if (probe->seen || !(w->flags & WINDOW_DIALOG)) return;
  window_t *provider = get_window_item(w, ID_ACCOUNT_DATA_PROVIDER);
  window_t *scope = get_window_item(w, ID_ACCOUNT_DATA_SCOPE);
  window_t *privacy = get_window_item(w, ID_ACCOUNT_DATA_PRIVACY);
  window_t *status = get_window_item(w, ID_ACCOUNT_DATA_LIFECYCLE);
  if (!provider || !scope || !privacy || !status || !status->title[0]) return;
  probe->seen = true;
  probe->accurate = strstr(provider->title, "private cloud book") &&
    strstr(scope->title, "not other books or account details") &&
    strstr(privacy->title, "unencrypted") && strstr(privacy->title, "not an editable offline book") &&
    strstr(status->title, "No request is sent") && get_window_item(w, ID_ACCOUNT_DATA_EXPORT);
}

static void test_account_data(void) {
  TEST("native account/data form scopes cloud export and does not request deletion or export on cancel");
  account_data_probe_t probe = {0};
  register_window_hook(evMeasure, inspect_account_data, &probe);
  bool requested = ledger_account_data_open(NULL);
  deregister_window_hook(evMeasure, inspect_account_data, &probe);
  ASSERT(probe.seen && probe.accurate && !requested, "correct disclosure and no export without consent");
  PASS();
}

int main(void) {
  TEST_START("Native Ledger account and data privacy");
  test_env_init();
  test_account_data();
  test_env_shutdown();
  TEST_END();
}
