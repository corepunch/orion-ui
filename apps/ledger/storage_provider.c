// Both primary stores return the same typed Ledger database. Reports, document
// edits and posting code only see database_t. 1C exchange is a source feeding
// that database; the existing read-only 1C OData connector is not a write store.
#include "storage_provider.h"
#include "cloud_store.h"
#include "cloud_native.h"
#include "storage_progress.h"
#include <platform/platform.h>
#include <orion/commdlg/commdlg.h>
// A new infobase starts from the configuration's demo data, posted.
static database_t *open_infobase(const ledger_storage_choice_t *choice,bool restore_backup) {
  char path[LEDGER_PATH_MAX * 2], demo[LEDGER_PATH_MAX * 2];
  if(choice->path[0])snprintf(path,sizeof(path),"%s",choice->path);
  else snprintf(path, sizeof(path), "%s/infobase.xml", g_ledger->data_dir);
  bool fresh = !axPathExists(path);
  snprintf(demo, sizeof(demo), "%s/demo.xml", g_ledger->config_dir);
  if((choice->local==LEDGER_LOCAL_OPEN && fresh) ||
     ((choice->local==LEDGER_LOCAL_EMPTY || choice->local==LEDGER_LOCAL_EXAMPLE) && !fresh))return NULL;
  const db_schema_def_t *schema = ledger_local_book_schema();
  database_t *ib = restore_backup ? db_schema_xml_open_backup("ib", "ledger_ib", schema, path) :
                   choice->local==LEDGER_LOCAL_EMPTY ? create_database_with_schema("ib","ledger_ib",schema,"") :
                   fresh ? create_database_with_schema_readonly("ib", "ledger_ib", schema, demo) :
                           create_database_with_schema("ib", "ledger_ib", schema, path);
  if (!ib) return NULL;
  result_node_t *supplier_sources=(void*)send_db_message(ib,dbFetch,TABLE_SUPPLIER_ORIGINALS,NULL);
  bool source_profile_ok=(supplier_sources ? !strcmp(g_ledger->configuration,"de-2026") : !ib->error[0]);
  free_result_list(supplier_sources);
  if (!source_profile_ok || !ledger_originals_validate(ib)) { database_discard_on_destroy(ib); destroy_database(ib); return NULL; }
  register_database("ib", ib);
  if (!ledger_apply_extensions(ib, g_ledger->cfg)) { destroy_database(ib); return NULL; }
  if (fresh && !restore_backup) {
    if (!db_schema_xml_seed_to(ib, path)) { destroy_database(ib); return NULL; }
    if (!send_db_message(ib, dbFind, MAKEDWORD(TABLE_ORGANIZATIONS, 0), (void *)(intptr_t)1)) {
      db_organization_t org = { .id = 1 };
      snprintf(org.name, sizeof(org.name), "My Organization");
      send_db_message(ib, dbInsert, TABLE_ORGANIZATIONS, &org);
    }
    if (!ledger_repost_all(ib, g_ledger->cfg) || !send_db_message(ib, dbSave, 0, NULL)) {
      database_discard_on_destroy(ib); destroy_database(ib); return NULL;
    }
  } else {
    bool migrated = ib->dirty;
    ledger_build_reports(ib, g_ledger->cfg);
    ib->dirty = migrated;  // reports are derived; preserve a pending migration
  }
  return ib;
}

database_t *ledger_open_storage(const ledger_storage_choice_t *choice,bool restore_backup) {
  switch(choice->primary){
    case LEDGER_STORAGE_LOCAL:return open_infobase(choice,restore_backup);
    case LEDGER_STORAGE_APPWRITE:return restore_backup ? NULL : ledger_open_appwrite();
  }
  return NULL;
}
void ledger_storage_closed(ledger_storage_kind_t primary) {
  if(primary==LEDGER_STORAGE_APPWRITE)ledger_cloud_close();
}
#ifdef LEDGER_NATIVE_APPWRITE
typedef struct {const char *share,*email,*pass;bool signup;char *err;size_t cap;} welcome_auth_job;
static bool welcome_auth(void *ctx){
  welcome_auth_job *a=ctx;return ledger_cloud_native_auth(a->share,a->email,a->pass,a->signup,a->err,a->cap);
}
#endif
static result_t provider_dialog(window_t *w,uint32_t msg,uint32_t wp,void *arg){
  (void)arg;
  if(msg==evCreate){
    window_t *box=get_window_item(w,ID_LOCAL_BOOK_IMPORT_1C);
    if(box)show_window(box,ledger_import_formats(g_ledger->cfg)!=0);
    return false;
  }
  if(msg==evClose){end_dialog(w,0);return true;}
  if(msg!=evCommand || HIWORD(wp)!=btnClicked)return false;
  uint16_t cmd=LOWORD(wp);
  if(cmd==ID_LOCAL_BOOK_IMPORT_1C)return true;
  if(cmd==ID_LOCAL_BOOK_OPEN || cmd==ID_LOCAL_BOOK_CREATE || cmd==ID_LOCAL_BOOK_EXAMPLE)
    g_ledger->import_on_open=ledger_import_formats(g_ledger->cfg)!=0 &&
      send_message(get_window_item(w,ID_LOCAL_BOOK_IMPORT_1C),btnGetCheck,0,NULL)!=0;
  if(cmd==ID_STORAGE_PICK_LOGIN || cmd==ID_STORAGE_PICK_SIGNUP){
#ifdef LEDGER_NATIVE_APPWRITE
    char email[320]={0},pass[512]={0},error[256]="Could not start the account request.";
    send_message(get_window_item(w,ID_STORAGE_PICK_EMAIL),edGetText,sizeof(email),email);
    if(!email[0] || !textedit_take_password(get_window_item(w,ID_STORAGE_PICK_PASSWORD),pass,sizeof(pass))){
      message_box(w,ui_tr("Enter your email and password."),ui_tr("Welcome to Ledger"),MB_OK);return true;
    }
    welcome_auth_job job={g_ledger->share_dir,email,pass,cmd==ID_STORAGE_PICK_SIGNUP,error,sizeof(error)};
    bool ok=ledger_storage_wait(w,"Connecting to your account…",welcome_auth,&job);
    for(volatile char *p=pass;p<pass+sizeof(pass);++p)*p=0;
    if(!ok){ledger_cloud_close();message_box(w,error,ui_tr("Cannot sign in"),MB_OK);return true;}
#else
    message_box(w,ui_tr("Cloud accounts currently require macOS or Linux."),ui_tr("Welcome to Ledger"),MB_OK);return true;
#endif
  }
  if(cmd==ID_STORAGE_PICK_CANCEL || cmd==ID_STORAGE_IMPORT_PICK_CANCEL || cmd==ID_LOCAL_BOOK_CANCEL){end_dialog(w,0);return true;}
  end_dialog(w,cmd);return true;
}
bool ledger_choose_storage(ledger_storage_choice_t *choice,bool importing){
  int result=0;
  if(!importing){
    result=show_dialog_from_form(&ledger_storage_pick_form,NULL,NULL,provider_dialog,NULL);
    if(!result)return false;
    if(result==ID_STORAGE_PICK_LOCAL){*choice=(ledger_storage_choice_t){LEDGER_STORAGE_LOCAL,false};return true;}
    if(result==ID_STORAGE_PICK_LOGIN || result==ID_STORAGE_PICK_SIGNUP){*choice=(ledger_storage_choice_t){LEDGER_STORAGE_APPWRITE,false};return true;}
    return false;
  }
  result=show_dialog_from_form(&ledger_storage_import_pick_form,NULL,NULL,provider_dialog,NULL);
  if(result==ID_STORAGE_IMPORT_PICK_LOCAL){*choice=(ledger_storage_choice_t){LEDGER_STORAGE_LOCAL,true};return true;}
  if(result==ID_STORAGE_IMPORT_PICK_APPWRITE){*choice=(ledger_storage_choice_t){LEDGER_STORAGE_APPWRITE,true};return true;}
  return false;
}


bool ledger_choose_local(ledger_storage_choice_t *c){
  int action=show_dialog_from_form(&ledger_local_book_form,NULL,NULL,provider_dialog,NULL);
  if(action==ID_LOCAL_BOOK_OPEN)c->local=LEDGER_LOCAL_OPEN;
  else if(action==ID_LOCAL_BOOK_CREATE)c->local=LEDGER_LOCAL_EMPTY;
  else if(action==ID_LOCAL_BOOK_EXAMPLE)c->local=LEDGER_LOCAL_EXAMPLE;
  else return false;
  snprintf(c->path,sizeof(c->path),"%s","infobase.xml");const char filter[]="Ledger XML (*.xml)\0*.xml\0";
  openfilename_t file={.lStructSize=sizeof(file),.lpstrFile=c->path,.nMaxFile=sizeof(c->path),.lpstrFilter=filter,
    .Flags=c->local==LEDGER_LOCAL_OPEN ? OFN_FILEMUSTEXIST:OFN_PATHMUSTEXIST};
  return c->local==LEDGER_LOCAL_OPEN ? get_open_filename(&file) : get_save_filename(&file);
}
bool ledger_choose_configuration(void){
  db_choice_t choice={0};result_node_t *all=(void*)send_db_message(g_ledger->catalog,dbFetch,MAKEDWORD(TABLE_CONFIGURATIONS,0),NULL);
  for(result_node_t *n=all;n;n=n->next){db_configuration_t *c=*(db_configuration_t**)n->data;if(!strcmp(c->code,g_ledger->configuration))choice.configuration_id=c->id;}
  free_result_list(all);
  if(!show_ddx_dialog(&ledger_choose_country_form,NULL,NULL,&choice))return false;
  db_configuration_t *c=(void*)send_db_message(g_ledger->catalog,dbFind,MAKEDWORD(TABLE_CONFIGURATIONS,0),(void*)(intptr_t)choice.configuration_id);
  if(!c)return false;
  snprintf(g_ledger->configuration,sizeof(g_ledger->configuration),"%s",c->code);return true;
}
