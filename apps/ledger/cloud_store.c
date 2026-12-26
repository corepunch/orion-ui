// Native account dialog and cloud storage adapter. No server key or local infobase.
#include "cloud_store.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "cloud_native.h"
#include "storage_progress.h"
#ifdef LEDGER_NATIVE_APPWRITE
bool ledger_cloud_active(void){return ledger_cloud_native_active();}
void ledger_cloud_close(void){ledger_cloud_native_close();}
typedef struct {const void *bytes;size_t n;char *error;size_t cap;} save_job;
static bool cloud_save_job(void *arg){save_job *j=arg;return ledger_cloud_native_save(j->bytes,j->n,j->error,j->cap);}
static window_t *opening_window;
static bool persist(void *context,const void *bytes,size_t n){
  char error[256]="Could not start the cloud save.";save_job j={bytes,n,error,sizeof(error)};
  bool ok=ledger_storage_wait(opening_window?opening_window:g_ledger->main_win,"Saving your private book…",cloud_save_job,&j);
  if(!ok){ if(g_ledger->main_win)message_box(g_ledger->main_win,error,ui_tr("Cloud book not saved"),MB_OK);
    else fprintf(stderr,"[ledger] %s\n",error); }
  return ok;
}
typedef struct { const char *share,*cfg,*name,*email,*pass;ledger_cloud_action_t mode;void **xml;size_t *len;char *err;size_t cap;} open_job;
static bool cloud_open_job(void *arg){
  open_job *j=arg;return ledger_cloud_native_login(j->share,j->cfg,j->name,j->email,j->pass,j->mode,j->xml,j->len,j->err,j->cap);
}
static database_t *open_authenticated_book(window_t *win,int action,const char *name,const char *email,
                                          char *pass,size_t pass_capacity){
  void *xml=NULL;size_t len=0;char error[256]="";
  ledger_cloud_action_t mode=action==ID_CLOUD_LOGIN_SIGNUP ? LEDGER_BOOK_SIGNUP_CREATE :
    action==ID_CLOUD_LOGIN_EXAMPLE ? LEDGER_BOOK_EXAMPLE :
    action==ID_CLOUD_LOGIN_NEW_BOOK ? LEDGER_BOOK_CREATE : LEDGER_BOOK_OPEN;
  bool was_signed_in=ledger_cloud_native_active();
  open_job j={g_ledger->share_dir,g_ledger->configuration,name,email,pass,mode,&xml,&len,error,sizeof(error)};
  snprintf(error,sizeof(error),"%s","Could not start the cloud request.");
  bool ok=ledger_storage_wait(win,"Opening your private book…",cloud_open_job,&j);
  for(volatile char *p=pass;p<pass+pass_capacity;++p)*p=0;
  if(!ok){if(win)message_box(win,error,ui_tr("Cannot open cloud book"),MB_OK);else fprintf(stderr,"[ledger] %s\n",error);}
  database_t *ib=NULL;
  if(ok){
    ib=create_database_with_schema("ib","ledger_ib",ledger_appwrite_book_schema(),"");
    ok=ib && db_schema_xml_open_provider(ib,xml,len,persist,NULL) && ledger_originals_validate(ib) &&
       ledger_cloud_native_owner(g_ledger->archive_actor,sizeof(g_ledger->archive_actor));
  }
  free(xml);
  if(ok){
    register_database("ib",ib);g_ledger->ib=ib;
    ok=ledger_apply_extensions(ib,g_ledger->cfg);
    if(ok && action==ID_CLOUD_LOGIN_EXAMPLE){ib->dirty=true;ok=ledger_repost_all(ib,g_ledger->cfg) && send_db_message(ib,dbSave,0,NULL);}
    else if(ok){
      bool dirty=ib->dirty;ledger_build_reports(ib,g_ledger->cfg);ib->dirty=dirty;
      if(mode!=LEDGER_BOOK_OPEN){ib->dirty=true;ok=send_db_message(ib,dbSave,0,NULL)!=0;}
    }
  }
  if(!ok){if(ib){if(g_ledger->ib==ib)unregister_database("ib");database_discard_on_destroy(ib);destroy_database(ib);g_ledger->ib=NULL;}if(!was_signed_in)ledger_cloud_close();return NULL;}
  return ib;
}
static database_t *opened;
static result_t account_proc(window_t *win,uint32_t msg,uint32_t wparam,void *arg){
  (void)arg;
  if(msg==evClose){end_dialog(win,0);return true;}
  if(msg==evCreate){
    bool ready=ledger_cloud_native_active();
    set_window_item_text(win,ready?ID_CLOUD_BOOK_BOOK:ID_CLOUD_LOGIN_BOOK,"%s","My ledger");
    if(ready)show_window(get_window_item(win,ID_CLOUD_BOOK_IMPORT_1C),ledger_import_formats(g_ledger->cfg)!=0);
    bool example=false;
    result_node_t *profiles=(void*)send_db_message(g_ledger->catalog,dbFetch,MAKEDWORD(TABLE_CONFIGURATIONS,0),NULL);
    for(result_node_t *n=profiles;n;n=n->next){const db_configuration_t *c=*(db_configuration_t**)n->data;
      if(!strcmp(c->code,g_ledger->configuration)){example=c->cloud_example;break;}}
    free_result_list(profiles);
    if(!example)
      show_window(get_window_item(win,ready?ID_CLOUD_BOOK_EXAMPLE:ID_CLOUD_LOGIN_EXAMPLE),false);
    return true;
  }
  if(msg!=evCommand || HIWORD(wparam)!=btnClicked)return false;
  int action=LOWORD(wparam);
  if(action==ID_CLOUD_BOOK_IMPORT_1C)return true;
  if(action==ID_CLOUD_BOOK_OPEN)action=ID_CLOUD_LOGIN_LOGIN;
  if(action==ID_CLOUD_BOOK_CREATE)action=ID_CLOUD_LOGIN_NEW_BOOK;
  if(action==ID_CLOUD_BOOK_EXAMPLE)action=ID_CLOUD_LOGIN_EXAMPLE;
  if(action==ID_CLOUD_LOGIN_CANCEL || action==ID_CLOUD_BOOK_CANCEL){end_dialog(win,0);return true;}
  if(action!=ID_CLOUD_LOGIN_LOGIN && action!=ID_CLOUD_LOGIN_SIGNUP && action!=ID_CLOUD_LOGIN_NEW_BOOK && action!=ID_CLOUD_LOGIN_EXAMPLE)return false;
  char email[320]={0},pass[512]={0},name[256]={0};
  bool prior_session=ledger_cloud_native_active();
  if(!prior_session)send_message(get_window_item(win,ID_CLOUD_LOGIN_EMAIL),edGetText,sizeof(email),email);
  send_message(get_window_item(win,prior_session?ID_CLOUD_BOOK_BOOK:ID_CLOUD_LOGIN_BOOK),edGetText,sizeof(name),name);
  if(!name[0] || (!prior_session && (!email[0] || !textedit_take_password(get_window_item(win,ID_CLOUD_LOGIN_PASSWORD),pass,sizeof(pass))))){
    message_box(win,ui_tr("Enter an email, password and book name."),ui_tr("Cloud book"),MB_OK);return true;
  }
  opening_window=win;database_t *ib=open_authenticated_book(win,action,name,email,pass,sizeof(pass));opening_window=NULL;
  if(!ib)return true;
  if(prior_session)g_ledger->import_on_open=ledger_import_formats(g_ledger->cfg)!=0 &&
    send_message(get_window_item(win,ID_CLOUD_BOOK_IMPORT_1C),btnGetCheck,0,NULL)!=0;
  opened=ib;end_dialog(win,1);return true;
}
database_t *ledger_open_appwrite(void){
  opened=NULL;
  show_dialog_from_form(ledger_cloud_native_active()?&ledger_cloud_book_form:&ledger_cloud_login_form,NULL,NULL,account_proc,NULL);
  return opened;
}
#else
bool ledger_cloud_active(void){return false;}
void ledger_cloud_close(void){}
database_t *ledger_open_appwrite(void){
  message_box(NULL,ui_tr("Appwrite storage currently requires macOS or Linux."),ui_tr("Cloud book"),MB_OK);
  return NULL;
}
#endif
