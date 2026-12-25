// Exercise the normal app startup, the real (masked) account dialog and its cancel path.
// No presentation window or external service is required; the local book is disposable.
#include "test_framework.h"
#ifdef _WIN32
#include <direct.h>
#else
#include <unistd.h>
#endif
#include <platform/platform.h>
#include "apps/ledger/ledger.h"
#include "apps/ledger/cloud_native.h"
#ifndef BUILD_AS_GEM
#define BUILD_AS_GEM
#endif
#include "apps/ledger/main.c"
#undef main
#undef BUILD_AS_GEM
static bool aw_login_seen,aw_login_masked,aw_welcome_seen;
static void aw_on_create(window_t *w,uint32_t msg,uint32_t wp,void *arg,void *unused){
  (void)msg;(void)wp;(void)arg;(void)unused;
  if(!(w->flags&WINDOW_DIALOG))return;
  if(get_window_item(w,ID_STORAGE_PICK_LOGIN)){
    window_t *password=get_window_item(w,ID_STORAGE_PICK_PASSWORD);
    aw_welcome_seen=get_window_item(w,ID_STORAGE_PICK_SIGNUP) && get_window_item(w,ID_STORAGE_PICK_LOCAL) && password && (password->flags&TEXTEDIT_PASSWORD);
    return;
  }
  if(!get_window_item(w,ID_CLOUD_LOGIN_CANCEL))return;
  window_t *password=get_window_item(w,ID_CLOUD_LOGIN_PASSWORD);
  aw_login_seen=true;aw_login_masked=password && (password->flags&TEXTEDIT_PASSWORD);
  // The headless modal exits without a selection; no external endpoint is contacted.
}
static bool menu_has_import(void){
  for(int i=0;i<ledger_active_ribbon.menu_count;i++)if(ledger_active_ribbon.menu_items[i].id==ID_FILE_IMPORT_1C)return true;
  return false;
}
static void startup_paths(void){
  TEST("local and cloud startup");
  char path[128];int sequence=0;
  do {snprintf(path,sizeof(path),"build/test-cloud-startup-%lld-%d",(long long)time(NULL),sequence++);}
  while(axPathExists(path));
  ASSERT(axMkDir(path),"create disposable local book directory");
  const char *local[]={"ledger","--config","ru-2003","--data",path,"--no-assistant"};
  ASSERT(gem_init(6,(char **)local,0),"normal explicit local startup");
  ASSERT(g_ledger->ib && g_ledger->ib->source_path[0] && !ledger_cloud_active(),"local file provider");
  char file[180];snprintf(file,sizeof(file),"%s/infobase.xml",path);ASSERT(axPathExists(file),"native local seed saved");
  ASSERT(menu_has_import(),"Russian menu exposes 1C import");
  snprintf(g_ledger->configuration,sizeof(g_ledger->configuration),"de-2003");ledger_prepare_menus();ASSERT(!menu_has_import(),"German menu omits 1C import");
  gem_shutdown();
  bool prior_running=g_ui_runtime.running;g_ui_runtime.running=false;
  register_window_hook(evCreate,aw_on_create,NULL);
  const char *welcome[]={"ledger"};ASSERT(!gem_init(1,(char **)welcome,0) && aw_welcome_seen && g_ledger && !g_ledger->ib && !g_ledger->data_dir[0],"normal welcome: sign in, create account or work offline, cancel creates no book");
  deregister_window_hook(evCreate,aw_on_create,NULL);g_ui_runtime.running=prior_running;gem_shutdown();
#ifdef LEDGER_NATIVE_APPWRITE
  register_window_hook(evCreate,aw_on_create,NULL);
  const char *cloud[]={"ledger","--appwrite","--config","de-2003","--no-assistant"};
  bool was_running=g_ui_runtime.running;g_ui_runtime.running=false; // no graphics context in the headless harness
  bool opened=gem_init(5,(char **)cloud,0);g_ui_runtime.running=was_running;
  deregister_window_hook(evCreate,aw_on_create,NULL);
  ASSERT(aw_login_seen && aw_login_masked,"real cloud account dialog with secure password control");
  ASSERT(!opened && g_ledger && !g_ledger->ib && !g_ledger->data_dir[0] && !ledger_cloud_active(),"cancel must not open a local book");
  gem_shutdown();
#endif
  remove(file);snprintf(file,sizeof(file),"%s/infobase.xml.bak",path);remove(file);
  snprintf(file,sizeof(file),"%s/infobase.xml.lock",path);remove(file);
#ifdef _WIN32
  _rmdir(path);
#else
  rmdir(path);
#endif
  PASS();
}
int main(int argc,char **argv){
#ifdef LEDGER_NATIVE_APPWRITE
  // Optional offscreen walkthrough. Only loopback Orion QA control; never capture a desktop.
  if((argc==3 || argc==4) && !strcmp(argv[1],"--visual-qa")){
    int port=atoi(argv[2]);if(port<1024 || port>65535)return 2;
    if(!ui_init_graphics(UI_INIT_HIDDEN,"Ledger synthetic visual QA",900,620))return 2;
    set_appearance(APPEARANCE_LIGHT);if(!axRCStart((uint16_t)port))return 2;
    char *args[]={"ledger","--storage","choose","--config",argc==4?argv[3]:NULL,"--no-assistant",NULL};
    if(gem_init(argc==4?6:1,args,0)){ui_event_t e;while(ui_is_running()){while(get_message(&e))dispatch_message(&e);repost_messages();}}
    gem_shutdown();axRCStop();ui_shutdown_graphics();return 0;
  }
#endif
  TEST_START("Native Ledger startup");startup_paths();TEST_END();
}
