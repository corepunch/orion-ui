// Compile the actual production entry point without the QA fixture provider.
#include "test_framework.h"
#include <platform/platform.h>
#include "apps/ledger/ledger.h"
#ifndef BUILD_AS_GEM
#define BUILD_AS_GEM
#endif
#include "apps/ledger/main.c"
#undef main
#undef BUILD_AS_GEM
#undef ui_is_running
#undef ui_request_quit

static bool online_welcome_seen,online_welcome_only;
static void review_welcome_tree(const window_t *w,bool *valid){
  for(const window_t *c=w->children;c;c=c->next){
    if(!strcmp(c->title,"Work offline")||!strcmp(c->title,"Open local book")||!strcmp(c->title,"Create local book"))*valid=false;
    review_welcome_tree(c,valid);
  }
}
static void online_welcome_hook(window_t *w,uint32_t msg,uint32_t wp,void *arg,void *unused){
  (void)msg;(void)wp;(void)arg;(void)unused;
  if(!(w->flags&WINDOW_DIALOG)||!get_window_item(w,ID_STORAGE_PICK_LOGIN))return;
  online_welcome_seen=true;
  online_welcome_only=get_window_item(w,ID_STORAGE_PICK_SIGNUP)&&get_window_item(w,ID_STORAGE_PICK_DEMO);
#ifdef ID_STORAGE_PICK_LOCAL
  if(get_window_item(w,ID_STORAGE_PICK_LOCAL))online_welcome_only=false;
#endif
#ifdef ID_LOCAL_BOOK_CREATE
  if(get_window_item(w,ID_LOCAL_BOOK_CREATE))online_welcome_only=false;
#endif
  review_welcome_tree(w,&online_welcome_only);
}
static void online_first_launch(void){
  TEST("Actual production welcome has only sign-in, signup and cloud demo; cancel is side-effect-free");
  bool was_running=g_ui_runtime.running;g_ui_runtime.running=false;
  register_window_hook(evCreate,online_welcome_hook,NULL);
  const char *args[]={"ledger"};bool opened=gem_init(1,(char **)args,0);
  deregister_window_hook(evCreate,online_welcome_hook,NULL);g_ui_runtime.running=was_running;
  ASSERT(online_welcome_seen&&online_welcome_only,"actual welcome has sign-in/signup/demo and no local/offline action");
  ASSERT(!opened&&g_ledger&&!g_ledger->ib&&!g_ledger->data_dir[0]&&!ledger_cloud_active(),"cancel leaves no active cloud or local book");
  gem_shutdown();PASS();
}
static void production_storage_gate(void){
  TEST("online-only production startup and demo command policy");
  char root[160];
  int i=0;
  do{snprintf(root,sizeof(root),"build/ledger-online-gate-%lld-%d",(long long)time(NULL),i++);}while(axPathExists(root));
  const char *args[]={"ledger","--config","ru-2026","--data",root};
  ASSERT(!gem_init(5,(char **)args,0) && g_ledger && !g_ledger->ib &&
         !g_ledger->data_dir[0] && !axPathExists(root),"production --data cannot create or open a local book");
  gem_shutdown();
  const char *local[]={"ledger","--storage","local"};
  ASSERT(!gem_init(3,(char **)local,0) && !g_ledger->ib && !g_ledger->data_dir[0],"production explicit local storage is refused");
  gem_shutdown();
  const char *restore[]={"ledger","--restore-backup"};
  ASSERT(!gem_init(2,(char **)restore,0)&&!g_ledger->ib&&!g_ledger->data_dir[0],"old backup reopen route refused");gem_shutdown();
  const char *recover[]={"ledger","--recover-local","ru-2003","absent.xml",root};
  ASSERT(!gem_init(5,(char **)recover,0) && !g_ledger->ib && !axPathExists(root),"production legacy recovery flags refused");
  ledger_storage_choice_t choice={.primary=LEDGER_STORAGE_LOCAL};
  ASSERT(!ledger_open_storage(&choice,false),"local provider is not compiled into production");
  ASSERT(!ledger_command_allowed(ID_FILE_ACCOUNT_DATA),"unauthenticated QA or no-book session has no account actions");
  g_ledger->demo_mode=true;
  ASSERT(!ledger_command_allowed(ID_FILE_EXPORT_BOOK) && !ledger_command_allowed(ID_FILE_ACCOUNT_DATA) && !ledger_command_allowed(ID_FILE_CONFIGURATION) &&
         !ledger_command_allowed(ID_FILE_IMPORT_1C) && !ledger_command_allowed(ID_FILE_MARKETPLACE) &&
         !ledger_command_allowed(ID_FILE_RECIPES) && !ledger_command_allowed(ID_FILE_ADDON),
         "demo session does not allow ordinary book export/switch or external actions");
  ASSERT(ledger_command_allowed(ID_FILE_SAVE) && ledger_command_allowed(ID_DOC_NEW),"demo remains editable");
  gem_shutdown();
  PASS();
}

int main(void){
  TEST_START("Ledger online-only production gate");production_storage_gate();online_first_launch();TEST_END();
}
