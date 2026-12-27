// Exercise the normal app startup, the real (masked) account dialog and its cancel path.
// No presentation window or external service is required; the local book is disposable.
#define LEDGER_LOCAL_QA 1
#include "test_framework.h"
#ifdef _WIN32
#include <direct.h>
#else
#include <unistd.h>
#endif
#include <platform/platform.h>
#include "apps/ledger/ledger.h"
#include "apps/ledger/cloud_native.h"
#include <libxml/parser.h>
#ifndef BUILD_AS_GEM
#define BUILD_AS_GEM
#endif
#include "apps/ledger/main.c"
#undef main
#undef BUILD_AS_GEM
// The dedicated visual harness is the outer shell and must run its own render loop.
#undef ui_is_running
#undef ui_request_quit
static bool aw_welcome_seen,aw_auth_masked;
// Creation hooks run before the dialog initializes its controls. Inspect the final state.
static void aw_on_destroy(window_t *w,uint32_t msg,uint32_t wp,void *arg,void *unused){
  (void)msg;(void)wp;(void)arg;(void)unused;
  if(!(w->flags&WINDOW_DIALOG))return;
  if(get_window_item(w,ID_STORAGE_PICK_LOGIN)){
    aw_welcome_seen=window_is_disabled(get_window_item(w,ID_STORAGE_PICK_LOGIN)) &&
      window_is_disabled(get_window_item(w,ID_STORAGE_PICK_SIGNUP)) &&
      window_is_disabled(get_window_item(w,ID_STORAGE_PICK_DEMO)) &&
      (get_window_item(w,ID_STORAGE_PICK_CANCEL)->flags&BUTTON_DEFAULT) && !get_window_item(w,ID_STORAGE_AUTH_PASSWORD);
    return;
  }
  if(get_window_item(w,ID_STORAGE_AUTH_SUBMIT)){
    window_t *password=get_window_item(w,ID_STORAGE_AUTH_PASSWORD);
    aw_auth_masked=password && (password->flags&TEXTEDIT_PASSWORD);
    return;
  }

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
  const char *local[]={"ledger","--config","ru-2026","--data",path,"--no-assistant"};
  ASSERT(gem_init(6,(char **)local,0),"normal explicit local startup");
  ASSERT(g_ledger->ib && g_ledger->ib->source_path[0] && !ledger_cloud_active(),"local file provider");
  // The actual generated Lua exports must match Controller:status. A missing
  // binding makes the real app title remain Ledger instead of Home.
  char status_error[2048]="";
  ASSERT(script_runtime_invoke(g_ledger->runtime,g_ledger->controller,"status",NULL,status_error,sizeof(status_error)),status_error);

  char file[180];snprintf(file,sizeof(file),"%s/infobase.xml",path);ASSERT(axPathExists(file),"native local seed saved");
  ASSERT(menu_has_import(),"Russian menu exposes 1C import");
  ASSERT_STR_EQUAL(LEDGER_DEFAULT_CONFIGURATION,"de-2026");
  database_t *release_catalog=create_database_with_schema("release_catalog_test","db_schema_xml",&ledger_catalog_schema,"");
  ASSERT_NOT_NULL(release_catalog);
  const char *release_profiles[]={"de-2026","gb-2026","ie-2026","nz-2026","mt-2026"};
  for(size_t i=0;i<ARRAY_LEN(release_profiles);i++){
    db_configuration_t profile={.id=(int)i+4};
    snprintf(profile.code,sizeof(profile.code),"%s",release_profiles[i]);
    snprintf(profile.name,sizeof(profile.name),"%s",release_profiles[i]);
    ASSERT(send_db_message(release_catalog,dbInsert,TABLE_CONFIGURATIONS,&profile),"insert release profile into filtered catalog");
  }
  result_node_t *release_rows=(result_node_t *)send_db_message(release_catalog,dbFetch,MAKEDWORD(TABLE_CONFIGURATIONS,0),NULL);
  ASSERT(count_result_list(release_rows)==5 &&
         !ledger_catalog_has_configuration(release_catalog,"ru-2026"),"filtered release catalog offers five profiles and no Russian profile");
  free_result_list(release_rows);
  const char *ru_name="ООО \"Ромашка\"",*de_name="Musterfirma GmbH (DEMO)";
  ledger_demo_choice_t demo=ledger_demo_choice(release_catalog,"ru-2026",ru_name);
  ASSERT(!demo.profile,"a reviewed demo cannot bypass release catalog filtering");
  demo=ledger_demo_choice(g_ledger->catalog,"","");
  ASSERT(!demo.profile,"installed sample data alone does not enable cloud demos");
  demo=ledger_demo_choice(release_catalog,"de-2026","");
  ASSERT(!demo.profile,"the deployment must supply the reviewed company name");
  demo=ledger_demo_choice(release_catalog,"de-2026",de_name);
  ASSERT_NOT_NULL(demo.profile);
  ASSERT_STR_EQUAL(demo.profile->code,"de-2026");
  ASSERT_STR_EQUAL(demo.organization,de_name);
  demo=ledger_demo_choice(g_ledger->catalog,"de-2026",de_name);
  ASSERT_NOT_NULL(demo.profile);
  ASSERT_STR_EQUAL(demo.organization,de_name);
  demo=ledger_demo_choice(g_ledger->catalog,"ru-2026",ru_name);
  ASSERT(demo.profile && demo.profile->id==3,"only the reviewed profile is offered");
  ASSERT_STR_EQUAL(demo.organization,ru_name);
  snprintf(g_ledger->configuration,sizeof(g_ledger->configuration),"ru-2026");
  ledger_prepare_interactive_configuration(release_catalog);
  ASSERT_STR_EQUAL(g_ledger->configuration,"de-2026");
  snprintf(g_ledger->configuration,sizeof(g_ledger->configuration),"ru-2026");
  destroy_database(release_catalog);
  // The keyboard/menu and the storage-level import API must use the same authored policy.
  const char *profiles[]={"ru-2026","de-2026","gb-2026","ie-2026","mt-2026","nz-2026"};
  database_t *original=g_ledger->cfg;
  for(size_t i=0;i<ARRAY_LEN(profiles);i++){
    char cfg_path[256];snprintf(cfg_path,sizeof(cfg_path),"apps/ledger/share/configurations/%s/configuration.lua",profiles[i]);
    database_t *cfg=ledger_open_configuration("policy",cfg_path);
    ASSERT(cfg,"load actual country profile");g_ledger->cfg=cfg;ledger_prepare_menus();
    ASSERT(ledger_import_formats(cfg)==(i<1?15u:0u) && menu_has_import()==(i<1),"all six active profiles choose formats independently of the current UI language");
    if(i>=1){ledger_import_t ex;
      ASSERT(!ledger_import_publish(g_ledger->ib,cfg,"apps/ledger/tests/enterprisedata_sample.xml",&ex,NULL) && ex.error[0],"backend rejects unsupported EnterpriseData before touching book");
    }
    g_ledger->cfg=original;destroy_database(cfg);
  }
  database_t *custom=create_database_with_schema("policy","db_schema_xml",&ledger_cfg_schema,"");
  ASSERT(custom && ledger_import_formats(custom)==0,"missing import policy fails closed");
  db_import_option_t only_odata={.id=1,.unf_odata_catalogs=true};
  ASSERT(send_db_message(custom,dbInsert,TABLE_IMPORT_OPTIONS,&only_odata),"insert single-source config");
  g_ledger->cfg=custom;ledger_prepare_menus();
  ASSERT(menu_has_import() && ledger_import_formats(custom)==LEDGER_IMPORT_ODATA && !ledger_import_allowed(custom,LEDGER_IMPORT_FILES),"custom configuration enables OData alone without a country-code check");
  ledger_stage_import_t *st=calloc(1,sizeof(*st));ASSERT(st,"stage report allocation");
  ASSERT(!ledger_import_publish(g_ledger->ib,custom,"apps/ledger/tests/fixtures/onecd/stage_documents.xml",NULL,st) &&
         !ledger_publish_converted_1cd(g_ledger->ib,custom,"unused",st),"both ordinary staging and converted raw 1CD are refused independently of OData");
  only_odata.onecd_stage_xml=true;only_odata.unf_odata_catalogs=false;
  ASSERT(send_db_message(custom,dbUpdate,TABLE_IMPORT_OPTIONS,&only_odata),"update test-only source policy");
  ASSERT(ledger_import_formats(custom)==LEDGER_IMPORT_STAGE && !ledger_publish_catalog_stage(g_ledger->ib,custom,"<stage/>",8,st),"changing only the configuration changes the source gate");
  free(st);g_ledger->cfg=original;destroy_database(custom);
  gem_shutdown();
  const char *existing_without_profile[]={"ledger","--data",path,"--no-assistant"};
  ASSERT(!gem_init(4,(char **)existing_without_profile,0) && g_ledger && !g_ledger->ib,
         "existing RU --data is rejected without explicit original --config");
  gem_shutdown();
  // Explicit historic identifiers must neither seed a current file nor enable posting.
  for(size_t i=0;i<2;i++){
    char absent[180];snprintf(absent,sizeof(absent),"%s/retired%zu",path,i);
    const char *old[]={"ledger","--config",i ? "de-2003":"ru-2003","--data",absent,"--no-assistant"};
    ASSERT(!gem_init(6,(char **)old,0) && g_ledger && !g_ledger->ib && !g_ledger->cfg && !axPathExists(absent),"retired normal startup is fail-closed, without substituting a current profile or creating a book");
    gem_shutdown();
  }
  const char *unsupported[]={"ledger","--config","de-2026","--storage","local","--import-1c","--data",path};
  ASSERT(!gem_init(8,(char **)unsupported,0) && !g_ledger->ib,"explicit CLI import rejects a disabled accounting profile without opening/writing a book");
  gem_shutdown();
  bool prior_running=g_ui_runtime.running;g_ui_runtime.running=false;
  register_window_hook(evDestroy,aw_on_destroy,NULL);
  const char *welcome[]={"ledger"};ASSERT(!gem_init(1,(char **)welcome,0) && aw_welcome_seen && g_ledger && !g_ledger->ib && !g_ledger->data_dir[0],"normal welcome: distinct sign in, create account and cloud demo actions; cancel creates no book");
  ASSERT(!ledger_choose_account(false) && aw_auth_masked,"separate welcome account form masks password and cancel is safe");
  gem_shutdown();
  aw_welcome_seen=false;
  const char *language_only[]={"ledger","--lang","en"};
  ASSERT(!gem_init(3,(char **)language_only,0) && aw_welcome_seen && g_ledger && !g_ledger->ib && !g_ledger->data_dir[0],"language option cannot bypass online onboarding");
  gem_shutdown();
  const char *no_local_dir[]={"ledger","--storage","local"};
  ASSERT(!gem_init(3,(char **)no_local_dir,0) && !g_ledger->ib && !g_ledger->data_dir[0],"implicit offline book is forbidden even in developer mode");
  deregister_window_hook(evDestroy,aw_on_destroy,NULL);g_ui_runtime.running=prior_running;gem_shutdown();
#ifdef LEDGER_NATIVE_APPWRITE
  aw_auth_masked=false;
  register_window_hook(evDestroy,aw_on_destroy,NULL);
  const char *cloud[]={"ledger","--appwrite","--config","de-2026","--no-assistant"};
  bool was_running=g_ui_runtime.running;g_ui_runtime.running=false; // no graphics context in the headless harness
  bool opened=gem_init(5,(char **)cloud,0);g_ui_runtime.running=was_running;
  deregister_window_hook(evDestroy,aw_on_destroy,NULL);
  ASSERT(aw_auth_masked,"explicit cloud startup uses same secure aligned account form");
  ASSERT(!opened && g_ledger && !g_ledger->ib && !g_ledger->data_dir[0] && !ledger_cloud_active(),"cancel must not open a local book");
  char failed[256]={0};
  ASSERT(!ledger_cloud_native_auth(g_ledger->share_dir,"synthetic@example.invalid","test-only",false,failed,sizeof(failed)) &&
         strstr(failed,"not enabled") && !ledger_cloud_native_active(),"disabled packaged cloud provider must fail before network and clean session");
  ASSERT(!ledger_cloud_native_auth(g_ledger->share_dir,"synthetic@example.invalid","test-only",false,failed,sizeof(failed)) &&
         !ledger_cloud_native_active(),"repeat disabled login leaves no stale session");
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
#ifdef LEDGER_NATIVE_APPWRITE
// Opt-in only. A new anonymous session is created by the real welcome flow.
static bool guest_matches(const char *name) {
  void *xml=NULL;
  size_t len=0;
  char error[256]={0};
  if(!ledger_cloud_native_login(g_ledger->share_dir,g_ledger->configuration,"","","",
                                LEDGER_BOOK_DEMO,&xml,&len,error,sizeof(error)))return false;
  xmlDocPtr doc=xmlReadMemory(xml,(int)len,NULL,NULL,XML_PARSE_NONET);
  free(xml);
  if(!doc)return false;
  xmlNodePtr root=xmlDocGetRootElement(doc);
  int documents=0,entries=0,rows=0;
  bool matched=false;
  for(xmlNodePtr table=xmlFirstElementChild(root);table;table=xmlNextElementSibling(table)){
    for(xmlNodePtr row=xmlFirstElementChild(table);row;row=xmlNextElementSibling(row)){
      rows++;
      if(xmlStrEqual(table->name,BAD_CAST "documents"))documents++;
      if(xmlStrEqual(table->name,BAD_CAST "entries"))entries++;
      if(!xmlStrEqual(table->name,BAD_CAST "counterparties"))continue;
      xmlChar *id=xmlGetProp(row,BAD_CAST "id"),*value=xmlGetProp(row,BAD_CAST "name");
      if(xmlStrEqual(id,BAD_CAST "1"))matched=xmlStrEqual(value,BAD_CAST name);
      xmlFree(id);xmlFree(value);
    }
  }
  xmlFreeDoc(doc);
  fprintf(stderr,"Guest reopen: %d rows, %d documents, %d entries, field match=%d\n",rows,documents,entries,matched);
  return matched && rows==192 && documents==16 && entries==58;
}

static bool guest_save_check(void) {
  database_t *ib=g_ledger->ib;
  if(!g_ledger->demo_mode || !ledger_cloud_native_demo_active() || strcmp(g_ledger->configuration,"ru-2026") ||
     ib->source_path[0] || g_ledger->data_dir[0] || ib->dirty)return false;
  const db_counterparty_t *row=(const void *)send_db_message(ib,dbFind,TABLE_COUNTERPARTIES,(void *)(intptr_t)1);
  if(!row)return false;
  db_counterparty_t original=*row,edit=original;
  snprintf(edit.name,sizeof(edit.name),"Guest QA round trip");
  if(!strcmp(original.name,edit.name) || !send_db_message(ib,dbUpdate,TABLE_COUNTERPARTIES,&edit))return false;
  sleep(2); // The guest service permits at most one committed edit per second.
  if(!send_db_message(ib,dbSave,0,NULL))return false;
  bool matched=guest_matches(edit.name);
  sleep(2);
  if(!send_db_message(ib,dbUpdate,TABLE_COUNTERPARTIES,&original) || !send_db_message(ib,dbSave,0,NULL))return false;
  return guest_matches(original.name) && matched;
}
#endif
int main(int argc,char **argv){
#ifdef LEDGER_NATIVE_APPWRITE
  // Render the actual current synthetic book in an isolated scratch folder. No user book or desktop capture.
  if(argc==6 && !strcmp(argv[1],"--visual-demo")){
    const char *code=argv[3];int port=atoi(argv[2]);
    if(port<1024 || port>65535 || (strcmp(code,"ru-2026") && strcmp(code,"de-2026")) || axPathExists(argv[4]))return 2;
    if(!ui_init_graphics(UI_INIT_HIDDEN,"Ledger current example QA",LEDGER_SCREEN_W,LEDGER_SCREEN_H))return 2;
    set_appearance(APPEARANCE_LIGHT);if(!axRCStart((uint16_t)port))return 2;
    char *args[]={"ledger","--config",argv[3],"--data",argv[4],"--no-assistant"};
    bool opened=gem_init(6,args,0);
    if(opened){
      int page=!strcmp(argv[5],"home") ? ID_VIEW_HOME : !strcmp(argv[5],"reports") ? ID_VIEW_REPORTS :
               !strcmp(argv[5],"journal") ? ID_VIEW_JOURNAL : !strcmp(argv[5],"entries") ? ID_VIEW_ENTRIES :
               !strcmp(argv[5],"config") ? ID_VIEW_CONFIG : 0;
      if(!page)return 2;
      ledger_command(page);ui_event_t e;while(ui_is_running()){while(get_message(&e))dispatch_message(&e);repost_messages();}
    }
    gem_shutdown();axRCStop();ui_shutdown_graphics();return opened?0:1;
  }
  // Optional offscreen walkthrough. Only loopback Orion QA control; never capture a desktop.
  bool check_guest=argc>=3 && !strcmp(argv[1],"--visual-guest-save");
  if(argc>=3 && (!strcmp(argv[1],"--visual-qa") || check_guest)){
    int port=atoi(argv[2]);if(port<1024 || port>65535)return 2;
    bool dark=false;
    char *lang="en",*configuration=NULL;
    for(int i=3;i<argc;i++){
      if(!strcmp(argv[i],"--dark"))dark=true;
      else if(!strcmp(argv[i],"--lang") && i+1<argc)lang=argv[++i];
      else if(!configuration && argv[i][0]!='-')configuration=argv[i];
      else return 2;
    }
    if(!ui_init_graphics(UI_INIT_HIDDEN,"Ledger synthetic visual QA",LEDGER_SCREEN_W,LEDGER_SCREEN_H))return 2;
    set_appearance(dark?APPEARANCE_DARK:APPEARANCE_LIGHT);if(!axRCStart((uint16_t)port))return 2;
    char *args[]={"ledger","--lang",lang,"--no-assistant","--storage","choose","--config",configuration,NULL};
    bool opened=gem_init(configuration?8:4,args,0);
    if(check_guest && opened){
      bool verified=guest_save_check();
      fprintf(stderr,"Guest save and restore: %s\n",verified?"PASS":"FAIL");
      fflush(stderr);
      if(!verified)opened=false;
    }
    fprintf(stderr,"Ledger visual QA: opened=%d mainWindow=%d running=%d\n",opened,g_ledger && g_ledger->main_win!=NULL,ui_is_running());
    if(opened){ui_event_t e;while(ui_is_running()){while(get_message(&e))dispatch_message(&e);repost_messages();}}
    gem_shutdown();axRCStop();ui_shutdown_graphics();return check_guest && !opened?1:0;
  }
#endif
  TEST_START("Native Ledger startup");startup_paths();TEST_END();
}
