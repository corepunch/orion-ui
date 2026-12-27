// Native account dialog and cloud storage adapter. No server key or local infobase.
#include "cloud_store.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "cloud_native.h"
#include "storage_progress.h"
#ifdef LEDGER_NATIVE_APPWRITE
bool ledger_cloud_active(void){return ledger_cloud_native_active();}
bool ledger_cloud_demo_guest_auth(const char *share,const char *profile,char *error,size_t cap){return ledger_cloud_native_guest_auth(share,profile,error,cap);}
bool ledger_cloud_demo_configured(const char *share,const char *configuration){return ledger_cloud_native_demo_configured(share,configuration);}
bool ledger_cloud_demo_name(const char *share,const char *configuration,char *out,size_t cap){return ledger_cloud_native_demo_name(share,configuration,out,cap);}
bool ledger_cloud_demo_available(const char *configuration){return ledger_cloud_native_example_available(configuration);}
bool ledger_cloud_demo_active(void){return ledger_cloud_native_demo_active();}
void ledger_cloud_close(void){ledger_cloud_native_close();}
bool ledger_cloud_account_export_available(void){return ledger_cloud_native_account_export_available();}
typedef struct {const char *selected;char *error;size_t cap;port_result_t result;} account_export_job_t;
static bool cloud_account_export_job(void *arg){
  account_export_job_t *j=arg;j->result=ledger_cloud_native_export_account(j->selected,j->error,j->cap);
  return j->result!=PORT_REFUSED;
}
port_result_t ledger_cloud_export_account(window_t *parent,const char *selected,char *error,size_t cap){
  account_export_job_t j={selected,error,cap,PORT_REFUSED};
  if(!ledger_cloud_account_export_available()){snprintf(error,cap,"Committed account archive is unavailable in this build or session.");return PORT_REFUSED;}
  snprintf(error,cap,"Could not start the account archive request.");
  ledger_storage_wait(parent,"Exporting committed account books…",cloud_account_export_job,&j);return j.result;
}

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
static database_t *open_authenticated_book(window_t *win,ledger_cloud_action_t mode,const char *name,const char *email,
                                          char *pass,size_t pass_capacity){
  void *xml=NULL;size_t len=0;char error[256]="";
  bool was_signed_in=ledger_cloud_native_active();
  open_job j={g_ledger->share_dir,g_ledger->configuration,name,email,pass,mode,&xml,&len,error,sizeof(error)};
  snprintf(error,sizeof(error),"%s","Could not start the cloud request.");
  bool ok=ledger_storage_wait(win,"Opening your private book…",cloud_open_job,&j);
  for(volatile char *p=pass;p<pass+pass_capacity;++p)*p=0;
  if(!ok){if(win || mode==LEDGER_BOOK_DEMO)message_box(win,error,ui_tr("Cannot open cloud book"),MB_OK);else fprintf(stderr,"[ledger] %s\n",error);}
  database_t *ib=NULL;
  if(ok){
    ib=create_database_with_schema("ib","ledger_ib",ledger_cloud_book_schema(),"");
    ok=ib && db_schema_xml_open_provider(ib,xml,len,persist,NULL) && ledger_originals_validate(ib) &&
       ledger_cloud_native_owner(g_ledger->archive_actor,sizeof(g_ledger->archive_actor));
  }
  free(xml);
  if(ok){
    register_database("ib",ib);g_ledger->ib=ib;
    ok=ledger_apply_extensions(ib,g_ledger->cfg)&&ledger_report_session_start(ib,g_ledger->cfg);
    if(ok){
      bool dirty=ib->dirty;ledger_build_reports(ib,g_ledger->cfg);ib->dirty=dirty;
      // The server publishes the independently reviewed example before open.
      // Repost would fabricate timestamps and overwrite immutable evidence.
      if(mode==LEDGER_BOOK_CREATE || mode==LEDGER_BOOK_SIGNUP_CREATE){
        ib->dirty=true;ok=send_db_message(ib,dbSave,0,NULL)!=0;
      }
    }
  }
  if(!ok){if(ib){if(g_ledger->report_session_book==ib)g_ledger->report_session_book=NULL;if(g_ledger->ib==ib)unregister_database("ib");database_discard_on_destroy(ib);destroy_database(ib);g_ledger->ib=NULL;}if(!was_signed_in)ledger_cloud_close();return NULL;}
  return ib;
}
static database_t *opened;
static result_t account_proc(window_t *win,uint32_t msg,uint32_t wparam,void *arg){
  (void)arg;
  if(msg==evClose){end_dialog(win,0);return true;}
  if(msg==evCreate){
    set_window_item_text(win,ID_CLOUD_BOOK_BOOK,"%s","My ledger");
    return true;
  }
  if(msg!=evCommand || HIWORD(wparam)!=btnClicked)return false;
  int action=LOWORD(wparam);
  if(action==ID_CLOUD_BOOK_CANCEL){end_dialog(win,0);return true;}
  if(action!=ID_CLOUD_BOOK_OPEN && action!=ID_CLOUD_BOOK_CREATE)return false;
  char name[256]={0},pass[1]={0};
  send_message(get_window_item(win,ID_CLOUD_BOOK_BOOK),edGetText,sizeof(name),name);
  if(!name[0]){message_box(win,ui_tr("Enter a book name."),ui_tr("Cloud book"),MB_OK);return true;}
  opening_window=win;database_t *ib=open_authenticated_book(win,action==ID_CLOUD_BOOK_CREATE?LEDGER_BOOK_CREATE:LEDGER_BOOK_OPEN,name,"",pass,sizeof(pass));opening_window=NULL;
  if(!ib)return true;
  opened=ib;end_dialog(win,1);return true;
}
database_t *ledger_open_appwrite(void){
  if(!ledger_cloud_native_active())return NULL;
  opened=NULL;
  show_dialog_from_form(&ledger_cloud_book_form,NULL,NULL,account_proc,NULL);
  return opened;
}
database_t *ledger_open_appwrite_demo(void){
  if(!ledger_cloud_demo_available(g_ledger->configuration))return NULL;
  char pass[1]={0};
  return open_authenticated_book(NULL,LEDGER_BOOK_DEMO,"","",pass,sizeof(pass));
}
#else
bool ledger_cloud_active(void){return false;}
bool ledger_cloud_account_export_available(void){return false;}
port_result_t ledger_cloud_export_account(window_t *parent,const char *selected,char *error,size_t cap){
  (void)parent;(void)selected;snprintf(error,cap,"Committed account archive is unavailable on this platform.");return PORT_REFUSED;
}

bool ledger_cloud_demo_guest_auth(const char *share,const char *profile,char *error,size_t cap){(void)share;(void)profile;(void)error;(void)cap;return false;}
bool ledger_cloud_demo_configured(const char *share,const char *configuration){(void)share;(void)configuration;return false;}
bool ledger_cloud_demo_name(const char *share,const char *configuration,char *out,size_t cap){(void)share;(void)configuration;if(out&&cap)out[0]=0;return false;}
bool ledger_cloud_demo_available(const char *configuration){(void)configuration;return false;}
bool ledger_cloud_demo_active(void){return false;}
database_t *ledger_open_appwrite_demo(void){return NULL;}
void ledger_cloud_close(void){}
database_t *ledger_open_appwrite(void){
  message_box(NULL,ui_tr("Appwrite storage currently requires macOS or Linux."),ui_tr("Cloud book"),MB_OK);
  return NULL;
}
#endif
