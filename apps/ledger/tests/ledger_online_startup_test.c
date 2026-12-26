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
  const char *recover[]={"ledger","--recover-local","ru-2003","absent.xml",root};
  ASSERT(!gem_init(5,(char **)recover,0) && !g_ledger->ib && !axPathExists(root),"production legacy recovery flags refused");
  ledger_storage_choice_t choice={.primary=LEDGER_STORAGE_LOCAL};
  ASSERT(!ledger_open_storage(&choice,false),"local provider is not compiled into production");
  g_ledger->demo_mode=true;
  ASSERT(!ledger_command_allowed(ID_FILE_EXPORT_BOOK) && !ledger_command_allowed(ID_FILE_CONFIGURATION) &&
         !ledger_command_allowed(ID_FILE_IMPORT_1C) && !ledger_command_allowed(ID_FILE_MARKETPLACE) &&
         !ledger_command_allowed(ID_FILE_RECIPES) && !ledger_command_allowed(ID_FILE_ADDON),
         "demo session does not allow ordinary book export/switch or external actions");
  ASSERT(ledger_command_allowed(ID_FILE_SAVE) && ledger_command_allowed(ID_DOC_NEW),"demo remains editable");
  gem_shutdown();
  PASS();
}

int main(void){
  TEST_START("Ledger online-only production gate");production_storage_gate();TEST_END();
}
