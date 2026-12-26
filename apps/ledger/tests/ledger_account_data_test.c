#include "test_framework.h"
#include "test_env.h"
#include "apps/ledger/account_data_ui.h"

typedef struct { bool cloud, seen, accurate; } account_data_probe_t;

static void inspect_account_data(window_t *w, uint32_t msg, uint32_t wp, void *arg, void *userdata) {
  (void)msg; (void)wp; (void)arg;
  account_data_probe_t *probe = userdata;
  if (probe->seen || !(w->flags & WINDOW_DIALOG)) return;
  window_t *provider = get_window_item(w, ID_ACCOUNT_DATA_PROVIDER);
  window_t *status = get_window_item(w, ID_ACCOUNT_DATA_LIFECYCLE);
  if (!provider || !status || !status->title[0]) return;
  probe->seen = true;
  probe->accurate = strstr(provider->title, probe->cloud ? "Appwrite" : "local file") &&
    strstr(status->title, probe->cloud ? "does not send a deletion request" : "leaves the original file in place") &&
    get_window_item(w, ID_ACCOUNT_DATA_EXPORT);
}

static void test_account_data(void) {
  TEST("native account/data form distinguishes local and cloud books and does not export on cancel");
  for (int cloud = 0; cloud <= 1; cloud++) {
    account_data_probe_t probe = {.cloud = cloud != 0};
    register_window_hook(evMeasure, inspect_account_data, &probe);
    const bool requested = ledger_account_data_open(NULL, probe.cloud);
    deregister_window_hook(evMeasure, inspect_account_data, &probe);
    ASSERT(probe.seen && probe.accurate && !requested, "correct disclosure and no export without consent");
  }
  PASS();
}

int main(void) {
  TEST_START("Native Ledger account and data privacy");
  test_env_init();
  test_account_data();
  test_env_shutdown();
  TEST_END();
}
