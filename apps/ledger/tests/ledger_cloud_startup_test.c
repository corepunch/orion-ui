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
static bool aw_login_seen,aw_login_masked;
static void aw_on_create(window_t *w,uint32_t msg,uint32_t wp,void *arg,void *unused){
  (void)msg;(void)wp;(void)arg;(void)unused;
  if(!(w->flags&WINDOW_DIALOG) || !get_window_item(w,ID_CLOUD_LOGIN_CANCEL))return;
  window_t *password=get_window_item(w,ID_CLOUD_LOGIN_PASSWORD);
  aw_login_seen=true;aw_login_masked=password && (password->flags&TEXTEDIT_PASSWORD);
  post_message(w,evCommand,MAKEDWORD(ID_CLOUD_LOGIN_CANCEL,btnClicked),NULL);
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
  gem_shutdown();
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
int main(void){TEST_START("Native Ledger startup");startup_paths();TEST_END();
}
