#include "test_framework.h"
#include "test_env.h"
#include "apps/ledger/account_data_ui.h"

typedef struct { bool seen, accurate, escape, key_delivered; } account_data_probe_t;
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
    strstr(status->title, "No request is sent") && get_window_item(w, ID_ACCOUNT_DATA_EXPORT) &&
    !window_is_visible(get_window_item(w, ID_ACCOUNT_DATA_DELETE));
  // Queue a genuine platform keyboard event before the modal loop. The
  // event dispatcher closes the shown dialog with UINT32_MAX for Escape.
  if (probe->escape) axPostMessageW(NULL, kEventKeyDown, AX_KEY_ESCAPE, NULL);
}

static void test_account_data(void) {
  TEST("native account/data form scopes cloud export and does not request deletion or export on cancel");
  account_data_probe_t probe = {0};
  register_window_hook(evMeasure, inspect_account_data, &probe);
  bool requested = ledger_account_data_action(NULL,false,false)!=LEDGER_ACCOUNT_CANCEL;
  deregister_window_hook(evMeasure, inspect_account_data, &probe);
  ASSERT(probe.seen && probe.accurate && !requested, "correct disclosure and no export without consent");
  PASS();
}

static void observe_escape(window_t *w, uint32_t msg, uint32_t wp, void *arg, void *userdata) {
  (void)msg; (void)arg;
  account_data_probe_t *probe = userdata;
  window_t *root = get_root_window(w);
  if (wp == AX_KEY_ESCAPE && root && (root->flags & WINDOW_DIALOG) &&
      get_window_item(root, ID_ACCOUNT_DATA_EXPORT)) probe->key_delivered = true;
}

static void test_account_data_escape(void) {
  TEST("native Escape dispatch cannot consent to a book export");
  account_data_probe_t probe = {.escape = true};
  register_window_hook(evMeasure, inspect_account_data, &probe);
  register_window_hook(evKeyDown, observe_escape, &probe);
  g_ui_runtime.running = true;
  bool requested = ledger_account_data_action(NULL,false,false)!=LEDGER_ACCOUNT_CANCEL;
  g_ui_runtime.running = false;
  deregister_window_hook(evKeyDown, observe_escape, &probe);
  deregister_window_hook(evMeasure, inspect_account_data, &probe);
  ASSERT(probe.seen && probe.key_delivered, "Escape delivered through the actual native modal dialog");
  ASSERT(!requested, "Escape must not invoke the caller's export action");
  PASS();
}

typedef struct {int action;bool seen,accurate,enabled;} account_export_probe_t;
static void inspect_export_preview(window_t *w,uint32_t msg,uint32_t wp,void *arg,void *userdata){
  (void)msg;(void)wp;(void)arg;account_export_probe_t *probe=userdata;
  if(probe->seen||!(w->flags&WINDOW_DIALOG))return;
  window_t *scope=get_window_item(w,ID_ACCOUNT_EXPORT_PREVIEW_SCOPE),*current=get_window_item(w,ID_ACCOUNT_EXPORT_PREVIEW_CURRENT),*archive=get_window_item(w,ID_ACCOUNT_EXPORT_PREVIEW_COMMITTED);
  window_t *deletion=get_window_item(w,ID_ACCOUNT_EXPORT_PREVIEW_DELETE);
  window_t *status=get_window_item(w,ID_ACCOUNT_EXPORT_PREVIEW_LIFECYCLE);
  if(!scope||!current||!archive||!scope->title[0]||!deletion||!status)return;
  probe->seen=true;probe->accurate=strstr(scope->title,"unsynchronized changes")&&strstr(scope->title,"all saved cloud books, not account details");
  probe->accurate=probe->accurate&&window_is_visible(deletion)==probe->enabled&&window_is_visible(status)!=probe->enabled;
  if(probe->action==LEDGER_ACCOUNT_CANCEL)axPostMessageW(NULL,kEventKeyDown,AX_KEY_ESCAPE,NULL);
  else {window_t *button=probe->action==LEDGER_ACCOUNT_CURRENT_EXPORT?current:
    probe->action==LEDGER_ACCOUNT_COMMITTED_EXPORT?archive:deletion;post_message(w,evCommand,MAKEDWORD(button->id,btnClicked),button);}
}
static void test_account_export_preview(void){
  TEST("native preview modal distinguishes committed books from current unsynced copy and refuses Escape");
  for(int action=LEDGER_ACCOUNT_CANCEL;action<=LEDGER_ACCOUNT_REQUEST_DELETION;action++){
    account_export_probe_t probe={.action=action,.enabled=action==LEDGER_ACCOUNT_REQUEST_DELETION};register_window_hook(evMeasure,inspect_export_preview,&probe);
    g_ui_runtime.running=true;ledger_account_action_t result=ledger_account_data_action(NULL,true,probe.enabled);g_ui_runtime.running=false;
    deregister_window_hook(evMeasure,inspect_export_preview,&probe);
    ASSERT(probe.seen&&probe.accurate,"clear native committed/current copy disclosure");ASSERT_EQUAL(result,(ledger_account_action_t)action);
  }
  PASS();
}
int main(void) {
  TEST_START("Native Ledger account and data privacy");
  test_env_init();
  if(!ui_init_graphics(UI_INIT_HIDDEN,"Ledger account data test",640,480)){
    test_env_shutdown();
    return 1;
  }
  g_ui_runtime.running=false;
  test_account_data();
  test_account_data_escape();
  test_account_export_preview();
  test_env_shutdown();
  ui_shutdown_graphics();
  TEST_END();
}
