// Native account dialog and cloud storage adapter. No server key or local infobase.
#include "cloud_store.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "cloud_native.h"
#ifdef LEDGER_NATIVE_APPWRITE
bool ledger_cloud_active(void){return ledger_cloud_native_active();}
void ledger_cloud_close(void){ledger_cloud_native_close();}
static bool persist(void *context,const void *bytes,size_t n){
  char error[256]="";bool ok=ledger_cloud_native_save(bytes,n,error,sizeof(error));
  if(!ok){ if(g_ledger->main_win)message_box(g_ledger->main_win,error,ui_tr("Cloud book not saved"),MB_OK);
    else fprintf(stderr,"[ledger] %s\n",error); }
  return ok;
}
static database_t *open_authenticated_book(window_t *win,int action,const char *name,const char *email,
                                          char *pass,size_t pass_capacity){
  void *xml=NULL;size_t len=0;char error[256]="";
  ledger_cloud_action_t mode=action==ID_CLOUD_LOGIN_SIGNUP ? LEDGER_BOOK_SIGNUP_CREATE :
    action==ID_CLOUD_LOGIN_EXAMPLE ? LEDGER_BOOK_EXAMPLE :
    action==ID_CLOUD_LOGIN_NEW_BOOK ? LEDGER_BOOK_CREATE : LEDGER_BOOK_OPEN;
  bool was_signed_in=ledger_cloud_native_active();
  bool ok=ledger_cloud_native_login(g_ledger->share_dir,g_ledger->configuration,name,email,pass,
    mode,&xml,&len,error,sizeof(error));
  for(volatile char *p=pass;p<pass+pass_capacity;++p)*p=0;
  if(!ok){if(win)message_box(win,error,ui_tr("Cannot open cloud book"),MB_OK);else fprintf(stderr,"[ledger] %s\n",error);}
  database_t *ib=NULL;
  if(ok){
    ib=create_database_with_schema("ib","ledger_ib",&ledger_ib_schema,"");
    ok=ib && db_schema_xml_open_provider(ib,xml,len,persist,NULL);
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
    set_window_item_text(win,ID_CLOUD_LOGIN_BOOK,"%s","My ledger");
    if(ledger_cloud_native_active()){
      int hide[]={ID_CLOUD_LOGIN_MAIL_LABEL,ID_CLOUD_LOGIN_PASS_LABEL,ID_CLOUD_LOGIN_EMAIL,ID_CLOUD_LOGIN_PASSWORD,ID_CLOUD_LOGIN_SIGNUP};
      for(size_t n=0;n<sizeof(hide)/sizeof(*hide);n++)show_window(get_window_item(win,hide[n]),false);
    }
    if(strcmp(g_ledger->configuration,"ru-2003") && strcmp(g_ledger->configuration,"de-2003"))show_window(get_window_item(win,ID_CLOUD_LOGIN_EXAMPLE),false);
    return true;
  }
  if(msg!=evCommand || HIWORD(wparam)!=btnClicked)return false;
  int action=LOWORD(wparam);
  if(action==ID_CLOUD_LOGIN_CANCEL){end_dialog(win,0);return true;}
  if(action!=ID_CLOUD_LOGIN_LOGIN && action!=ID_CLOUD_LOGIN_SIGNUP && action!=ID_CLOUD_LOGIN_NEW_BOOK && action!=ID_CLOUD_LOGIN_EXAMPLE)return false;
  char email[320]={0},pass[512]={0},name[256]={0};
  send_message(get_window_item(win,ID_CLOUD_LOGIN_EMAIL),edGetText,sizeof(email),email);
  send_message(get_window_item(win,ID_CLOUD_LOGIN_BOOK),edGetText,sizeof(name),name);
  bool prior_session=ledger_cloud_native_active();
  if(!name[0] || (!prior_session && (!email[0] || !textedit_take_password(get_window_item(win,ID_CLOUD_LOGIN_PASSWORD),pass,sizeof(pass))))){
    message_box(win,ui_tr("Enter an email, password and book name."),ui_tr("Cloud book"),MB_OK);return true;
  }
  database_t *ib=open_authenticated_book(win,action,name,email,pass,sizeof(pass));
  if(!ib)return true;
  opened=ib;end_dialog(win,1);return true;
}
database_t *ledger_open_appwrite(void){
  opened=NULL;
  show_dialog_from_form(&ledger_cloud_login_form,NULL,NULL,account_proc,NULL);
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
