// Ledger — entry point. Opens the active configuration (cfg), its infobase
// (ib) and the catalog of installed configurations, then shows the main
// window declared in ledger.orion.
//
// Options:
//   --config CODE   open configuration CODE (default: last selected, de-2026)
//   --data DIR      explicit fixture directory (LEDGER_LOCAL_QA builds only)
//   --lang CODE     UI language (default: last selected, the configuration's,
//                   then the system's)
//   --storage appwrite|choose   online book or welcome (local only in QA build)
//   --offscreen     render to a private surface for desktop automation (no user display)
//   --import-1c     choose a 1C input after opening the selected primary store
//   --appwrite      account-owned online book (macOS/Linux); never opens a local infobase
//   --restore-backup  QA fixture recovery only; requires --data

#include "ledger.h"
#include "cloud_store.h"
#include "book_recovery.h"
#include "storage_provider.h"
#include "country_picker.h"
static ledger_storage_kind_t ledger_opened_store;
#include <orion/gem.h>
#include <orion/script/application.h>
#include <orion/script/remote.h>
#include <platform/platform.h>
#include <orion/user/svg_icon_loader.h>

static ledger_t g_ledger_state;
static script_application_t *g_remote_application;

static bool find_share_dir(char *out, size_t sz) {
  const char *candidates[] = { "%s/../share/ledger", "%s/../../apps/ledger/share" };
  for (size_t i = 0; i < ARRAY_LEN(candidates); i++) {
    snprintf(out, sz, candidates[i], ui_get_exe_dir());
    if (axPathExists(out)) return true;
  }
  snprintf(out, sz, "apps/ledger/share");
  return axPathExists(out);
}

static bool ledger_catalog_has_configuration(database_t *catalog, const char *code) {
  if (!catalog || !code || !*code) return false;
  result_node_t *rows = (result_node_t *)send_db_message(catalog, dbFetch, MAKEDWORD(TABLE_CONFIGURATIONS, 0), NULL);
  bool found = false;
  for (result_node_t *n = rows; n && !found; n = n->next) {
    const db_configuration_t *item = *(db_configuration_t **)n->data;
    found = !strcmp(item->code, code);
  }
  free_result_list(rows);
  return found;
}

static void ledger_prepare_interactive_configuration(database_t *catalog) {
  if (ledger_catalog_has_configuration(catalog, g_ledger->configuration) ||
      !ledger_catalog_has_configuration(catalog, LEDGER_DEFAULT_CONFIGURATION)) return;
  snprintf(g_ledger->configuration, sizeof(g_ledger->configuration), "%s", LEDGER_DEFAULT_CONFIGURATION);
}

// String catalogs stack: framework, Ledger's own, then the configuration's,
// which renames national terms ("Tax ID" -> "ИНН") and may do so in any language.
static void choose_ui_language(const char *requested, const char *share) {
  char lang[32] = {0}, path[LEDGER_PATH_MAX * 2];
  size_t loaded = 0;
  db_setting_t *settings = g_ledger->cfg ? (db_setting_t *)send_db_message(g_ledger->cfg, dbFind, MAKEDWORD(TABLE_SETTINGS, 0), (void *)(intptr_t)1) : NULL;
  if (requested) snprintf(lang, sizeof(lang), "%s", requested);
  else if (axSettingsLoad("ledger_language", lang, sizeof(lang) - 1, &loaded) && loaded) lang[loaded] = '\0';
  else if (settings && settings->language[0]) snprintf(lang, sizeof(lang), "%s", settings->language);
  else ui_system_language(lang, sizeof(lang));
  ui_set_language(lang);
  snprintf(path, sizeof(path), "%s/locale", share);
  ui_add_string_catalog_dir(path);
  if(g_ledger->config_dir[0]){snprintf(path,sizeof(path),"%s/locale",g_ledger->config_dir);ui_add_string_catalog_dir(path);}
}

// Generated menus are immutable. Filter unavailable commands in session copies;
// their owning handlers still validate context when invoked directly.
static menu_def_t ledger_active_menus[ARRAY_LEN(kLedgerMenus)];
static menu_item_t ledger_active_file[ARRAY_LEN(MENU_FILE_ITEMS)];
static menu_item_t ledger_active_docs[ARRAY_LEN(MENU_DOC_ITEMS)];
static ribbon_def_t ledger_active_ribbon;
static int ledger_filter_menu(const menu_item_t *source, size_t count, menu_item_t *target, uint32_t exclude) {
  int n=0;
  for(size_t i=0;i<count;i++){
    const menu_item_t *item=&source[i];
    if(item->id && ((exclude && item->id==exclude) || !ledger_command_allowed(item->id)))continue;
    if(!item->id && (!n || !target[n-1].id))continue;
    target[n++]=*item;
  }
  if(n && !target[n-1].id)n--;
  for(size_t i=0;i<ARRAY_LEN(ledger_active_menus);i++)if(ledger_active_menus[i].items==source){
    ledger_active_menus[i].items=target;ledger_active_menus[i].item_count=n;
  }
  return n;
}
static void ledger_prepare_menus(void){
  memcpy(ledger_active_menus,kLedgerMenus,sizeof(ledger_active_menus));ledger_active_ribbon=ledger_ribbon;
  ledger_active_ribbon.menu_count=ledger_filter_menu(MENU_FILE_ITEMS,ARRAY_LEN(MENU_FILE_ITEMS),ledger_active_file,0);
  ledger_active_ribbon.menu_items=ledger_active_file;
  if(ledger_cloud_active() || !ledger_nz_correction_available())
    ledger_filter_menu(MENU_DOC_ITEMS,ARRAY_LEN(MENU_DOC_ITEMS),ledger_active_docs,ID_DOC_NZ_FULL_CANCELLATION);
}

bool gem_init(int argc, char *argv[], hinstance_t hinstance) {
  bool remote_mode = false;
  for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--remote")) remote_mode = true;
  if (remote_mode) {
    const char *language = NULL;
    for (int i = 1; i < argc; i++) {
      if (!strcmp(argv[i], "--remote")) continue;
      if (!strcmp(argv[i], "--lang") && i + 1 < argc) { language = argv[++i]; continue; }
      fprintf(stderr, "[ledger] remote mode accepts only --lang and --remote\n"); fflush(stderr); return false;
    }
    char share[LEDGER_PATH_MAX], manifest[LEDGER_PATH_MAX * 3], error[1024] = {0};
    if (language) ui_set_language(language);
    if (!find_share_dir(share, sizeof(share)) ||
        !script_remote_configure_from_environment(error, sizeof(error)) ||
        !script_remote_manifest(share, manifest, sizeof(manifest))) {
      fprintf(stderr, "[ledger] cannot start remote mode: %s\n", error[0] ? error : "remote resources unavailable"); fflush(stderr); return false;
    }
    g_remote_application = script_application_open(manifest, NULL, error, sizeof(error));
#ifndef BUILD_AS_GEM
    if (g_remote_application) script_application_quit_on_close(g_remote_application, true);
#endif
    if (!g_remote_application) { fprintf(stderr, "[ledger] cannot open remote application: %s\n", error); fflush(stderr); }
    return g_remote_application != NULL;
  }
  memset(&g_ledger_state, 0, sizeof(g_ledger_state));
  g_ledger = &g_ledger_state;
  g_ledger->hinstance = hinstance;

  const char *data_dir = NULL, *language = NULL;
  ledger_storage_choice_t storage={LEDGER_STORAGE_LOCAL,false};
  bool choose=false,select_target=false,explicit_store=false;
  bool show_assistant = true, open_assistant = false, restore_backup = false;
  size_t loaded = 0;
  if (!axSettingsLoad("ledger_assistant", &g_ledger->assistant_index, sizeof(g_ledger->assistant_index), &loaded) ||
      loaded != sizeof(g_ledger->assistant_index)) g_ledger->assistant_index = 1;
  bool saved_configuration = axSettingsLoad("ledger_configuration", g_ledger->configuration,
                                             sizeof(g_ledger->configuration) - 1, &loaded) && loaded;
  if (!saved_configuration)
    snprintf(g_ledger->configuration, sizeof(g_ledger->configuration), "%s", LEDGER_DEFAULT_CONFIGURATION);
  else g_ledger->configuration[sizeof(g_ledger->configuration) - 1] = '\0';
  bool explicit_configuration = false;
  for (int i = 1; i < argc; i++) {
    if(!strcmp(argv[i],"--appwrite")){
      if(explicit_store)return false;
      storage.primary=LEDGER_STORAGE_APPWRITE;explicit_store=true;
    }else if(!strcmp(argv[i],"--storage")){
      if(i+1>=argc || explicit_store)return false;
      const char *name=argv[++i];explicit_store=true;
      if(!strcmp(name,"local"))storage.primary=LEDGER_STORAGE_LOCAL;
      else if(!strcmp(name,"appwrite"))storage.primary=LEDGER_STORAGE_APPWRITE;
      else if(!strcmp(name,"1c")){storage.import_1c=true;select_target=true;}
      else if(!strcmp(name,"choose"))choose=true;
      else return false;
    }else if(!strcmp(argv[i],"--import-1c"))storage.import_1c=true;
    else if (!strcmp(argv[i], "--assistant")) open_assistant = true;
    else if (!strcmp(argv[i], "--restore-backup")) restore_backup = true;
    else if (!strcmp(argv[i], "--no-assistant")) show_assistant = false;
    else if (i + 1 < argc && !strcmp(argv[i], "--config")) {
      snprintf(g_ledger->configuration, sizeof(g_ledger->configuration), "%s", argv[++i]);
      explicit_configuration = true;
    }
    else if (i + 1 < argc && !strcmp(argv[i], "--data")) data_dir = argv[++i];
    else if (i + 1 < argc && !strcmp(argv[i], "--lang")) language = argv[++i];
  }
  char share[LEDGER_PATH_MAX], path[LEDGER_PATH_MAX * 3];
  if (!find_share_dir(share, sizeof(share))) {
    fprintf(stderr, "[ledger] share directory not found (run `make share`)\n");
    return false;
  }
  snprintf(g_ledger->share_dir, sizeof(g_ledger->share_dir), "%s", share);
  #ifndef LEDGER_LOCAL_QA
  if(data_dir || restore_backup ||
     (explicit_store && storage.primary==LEDGER_STORAGE_LOCAL && !choose && !select_target) ||
     (argc>1 && (!strcmp(argv[1],"--recover-local") || !strcmp(argv[1],"--recover-cloud")))){
    fprintf(stderr,"[ledger] This build is online-only; local editable books and legacy recovery flags are not available.\n");
    return false;
  }
  #else
  // Explicit read-only recovery only: never load current rules for an old private identity.
  if(argc>1 && (!strcmp(argv[1],"--recover-cloud") || !strcmp(argv[1],"--recover-local"))){
    if(argc!=5 || !ledger_retired_profile(argv[2])){fprintf(stderr,"Usage: Ledger --recover-local|--recover-cloud RETIRED_PROFILE EXISTING_FILE_OR_NAME NEW_EXPORT_DIRECTORY\n");return false;}
    DB_CLASS(db_schema_xml);DB_CLASS(ledger_ib);register_commctl_classes();choose_ui_language(NULL,share);
    char reason[256]="Recovery cancelled.";
    bool ok=!strcmp(argv[1],"--recover-local") ? ledger_archive_local(share,argv[2],argv[3],argv[4],reason,sizeof(reason)) :
        ledger_archive_prompt(share,argv[2],argv[3],argv[4],reason,sizeof(reason));
    g_ledger=NULL;
    if(!ok){fprintf(stderr,"[ledger] %s\n",reason);return false;}
    fprintf(stderr,"[ledger] Recovered original book and chart without posting, modifying or replacing any data.\n");
    ui_request_quit();return true;
  }
  #endif
  if (data_dir && !explicit_configuration) {
    char existing[LEDGER_PATH_MAX * 2];
    snprintf(existing, sizeof(existing), "%s/infobase.xml", data_dir);
    bool has_existing_book = axPathExists(existing);
    if (restore_backup) {
      snprintf(existing, sizeof(existing), "%s/infobase.xml.bak", data_dir);
      has_existing_book = has_existing_book || axPathExists(existing);
    }
    if (has_existing_book) {
      fprintf(stderr, "[ledger] specify the original --config when opening existing data; no book was opened or changed\n");
      return false;
    }
  }
  // Every ordinary launch goes through online onboarding, even with language
  // or appearance options. The local provider remains for explicit QA tooling
  // with an explicit data directory, never as a user-facing fallback.
  if(!explicit_store && !data_dir)choose=true;
  if(data_dir && (choose || select_target)){fprintf(stderr,"[ledger] interactive online storage cannot use a local data directory\n");return false;}
  if(!choose && !select_target && storage.primary==LEDGER_STORAGE_LOCAL && !data_dir){
    fprintf(stderr,"[ledger] explicit local QA tooling requires --data\n");return false;
  }
  DB_CLASS(db_schema_xml);DB_CLASS(ledger_ib);
  snprintf(path, sizeof(path), "%s/configurations/index.xml", share);
  g_ledger->catalog = create_database_with_schema_readonly("catalog", "db_schema_xml", &ledger_catalog_schema, path);
  if(!g_ledger->catalog)return false;
  register_database("catalog",g_ledger->catalog);
  if(choose || select_target){
    register_commctl_classes();
    choose_ui_language(language,share);
    ledger_prepare_interactive_configuration(g_ledger->catalog);
    if(!ledger_choose_storage(&storage,select_target || storage.import_1c))return false;
  }
  bool cloud_mode=storage.primary==LEDGER_STORAGE_APPWRITE;
  ledger_opened_store=storage.primary;
  if (cloud_mode && (data_dir || restore_backup)) { fprintf(stderr, "[ledger] --appwrite cannot be combined with local storage options\n"); ledger_storage_closed(ledger_opened_store);return false; }
  if (restore_backup && !data_dir) {
    fprintf(stderr, "[ledger] --restore-backup requires an explicit --data directory\n"); fflush(stderr); return false;
  }
  if(cloud_mode && !ledger_cloud_active()){
    register_commctl_classes();
    choose_ui_language(language,share);
    if(!ledger_choose_account(false)){ledger_storage_closed(ledger_opened_store);return false;}
  }
  if (choose && !explicit_configuration && !storage.demo) {
    const db_configuration_t *selected=ledger_pick_configuration(NULL);
    if (!selected) { ledger_storage_closed(ledger_opened_store); return false; }
    snprintf(g_ledger->configuration, sizeof(g_ledger->configuration), "%s", selected->code);
  }
  if (!ledger_retired_profile(g_ledger->configuration) &&
      !ledger_catalog_has_configuration(g_ledger->catalog, g_ledger->configuration)) {
    fprintf(stderr, "[ledger] configuration '%s' is unavailable in this build; no book was opened or created\n",
            g_ledger->configuration);
    return false;
  }
  snprintf(g_ledger->config_dir, sizeof(g_ledger->config_dir), "%.900s/configurations/%s", share, g_ledger->configuration);
  snprintf(path, sizeof(path), "%s/icons", share);
  svg_add_icons_dir(hinstance, path);
  register_commctl_classes();

  snprintf(path, sizeof(path), "%s/configuration.lua", g_ledger->config_dir);
  if(ledger_retired_profile(g_ledger->configuration)){
    fprintf(stderr,"[ledger] Profile %s is retired. Use --recover-local or --recover-cloud with the original profile, book and a new export directory. No current profile was substituted.\n",g_ledger->configuration);
    return false;
  }
  if (!axPathExists(path)) {
    fprintf(stderr, "[ledger] configuration '%s' not found at %s\n", g_ledger->configuration, path);
    return false;
  }
  g_ledger->cfg = ledger_open_configuration("cfg",path);
  if (!g_ledger->catalog || !g_ledger->cfg) return false;
  register_database("cfg", g_ledger->cfg);
  if(storage.import_1c && (cloud_mode || !ledger_import_formats(g_ledger->cfg))){
    fprintf(stderr,"[ledger] %s\n",LEDGER_IMPORT_DISABLED);ledger_storage_closed(ledger_opened_store);return false;
  }
  choose_ui_language(language, share);
  if (!cloud_mode) {
    if(!data_dir)return false;
    snprintf(g_ledger->data_dir, sizeof(g_ledger->data_dir), "%s", data_dir);
    axMkDir(g_ledger->data_dir);
  }


  ledger_script_open(g_ledger->config_dir, g_ledger->data_dir);  // rules.lua and plugins
  ledger_addons_init();
  if (!(g_ledger->ib = ledger_open_storage(&storage,restore_backup))) {ledger_storage_closed(ledger_opened_store);return false;}
  g_ledger->demo_mode=storage.demo;
  if (!ledger_ui_open(share)) return false;
  ledger_prepare_menus();

#ifdef BUILD_AS_GEM
  g_ledger->menubar_win = set_app_menu(ledger_ribbon_proc, ledger_active_menus, kLedgerMenuCount,
                                       ledger_command, hinstance);
#else
  g_ledger->chrome_win = create_ribbon_chrome("Ledger Chrome", ledger_ribbon_proc, &ledger_active_ribbon,
                                            ledger_quick_access_proc, hinstance);
  if (!g_ledger->chrome_win) return false;
  g_ledger->menubar_win = app_chrome_menubar(g_ledger->chrome_win);
#endif
  g_ledger->accel = load_accelerators(ledger_default_accels, ledger_default_accel_count);
  if (g_ledger->menubar_win)
    send_message(g_ledger->menubar_win, kMenuBarMessageSetAccelerators, 0, g_ledger->accel);
#ifndef BUILD_AS_GEM
  // Every menu goes to the operating system's menu bar where it has one; the ribbon keeps the rest.
  send_message(g_ledger->menubar_win, kMenuBarMessageSetMenus, kLedgerMenuCount, (void *)ledger_active_menus);
#endif

  irect16_t workspace = R(0, MENUBAR_HEIGHT, 0, 0);   // a gem's shell keeps the menu row
  get_application_workspace(hinstance, &workspace);
  window_t *win = create_window_from_form(&ledger_main_window_form, workspace.x + 16, workspace.y + 16,
                                          NULL, ledger_main_proc, hinstance, NULL);
  if (!win) return false;
  if (workspace.h > 0 && win->frame.h > workspace.h - 32) resize_window(win, win->frame.w, workspace.h - 32);
  if (g_ledger->ib->dirty && !send_db_message(g_ledger->ib, dbSave, 0, NULL)) return false;
  show_window(win, true);
  if (show_assistant || open_assistant) ledger_show_assistant();
  if (open_assistant) ledger_open_assistant();
  // Open the source picker on the first event turn, after the book window has
  // completed startup; do not hold gem_init in a nested import modal.
  if(storage.import_1c || g_ledger->import_on_open)post_message(win,evCommand,ID_FILE_IMPORT_1C,NULL);
  return true;
}

void gem_shutdown(void) {
  if (g_remote_application) { script_application_close(g_remote_application); g_remote_application = NULL; return; }
  if (!g_ledger) return;
  // Editors borrow the infobase; release their working contexts first.
  if (is_window(g_ledger->main_win)) destroy_window(g_ledger->main_win);
  if (is_window(g_ledger->chrome_win)) destroy_window(g_ledger->chrome_win);
  g_ledger->chrome_win = g_ledger->menubar_win = NULL;
  ledger_close_assistant();
  ledger_ui_close();
  destroy_database(g_ledger->ib);  // saves when modified
  ledger_storage_closed(ledger_opened_store);
  ledger_script_close();
  destroy_database(g_ledger->cfg);
  destroy_database(g_ledger->catalog);
  g_ledger = NULL;
}

GEM_DEFINE("Ledger", "1.0", gem_init, gem_shutdown, NULL)

// The ordinary signed executable can render its own window entirely offscreen.
static inline int ledger_graphics_flags(int argc,char **argv){
  for(int i=1;i<argc;i++)if(!strcmp(argv[i],"--offscreen"))return UI_INIT_DESKTOP|UI_INIT_HIDDEN;
  return UI_INIT_DESKTOP;
}
GEM_STANDALONE_MAIN("Orion Ledger", ledger_graphics_flags(argc,argv), LEDGER_SCREEN_W, LEDGER_SCREEN_H,
                    g_ledger ? g_ledger->menubar_win : NULL, g_ledger ? g_ledger->accel : NULL)
