#include "account_data_ui.h"
#include "cloud_native.h"
#include "storage_progress.h"
#include <orion/commdlg/commdlg.h>

static result_t account_data_proc(window_t *w,uint32_t msg,uint32_t wp,void *arg){
  if(msg==evCreate){
    window_t *action=get_window_item(w,ID_ACCOUNT_DATA_DELETE);
    window_t *lifecycle=get_window_item(w,ID_ACCOUNT_DATA_LIFECYCLE);
    if(!action){
      action=get_window_item(w,ID_ACCOUNT_EXPORT_PREVIEW_DELETE);
      lifecycle=get_window_item(w,ID_ACCOUNT_EXPORT_PREVIEW_LIFECYCLE);
    }
    const bool *enabled=w->userdata=arg;
    window_set_state(action,WINDOW_STATE_VISIBLE,*enabled);
    window_set_state(lifecycle,WINDOW_STATE_VISIBLE,!*enabled);
    return true;
  }
  if(msg==evClose){end_dialog(w,LEDGER_ACCOUNT_CANCEL);return true;}
  if(msg!=evCommand||HIWORD(wp)!=btnClicked)return false;
  switch(LOWORD(wp)){
    case ID_ACCOUNT_DATA_EXPORT:
    case ID_ACCOUNT_EXPORT_PREVIEW_CURRENT:end_dialog(w,LEDGER_ACCOUNT_CURRENT_EXPORT);return true;
    case ID_ACCOUNT_EXPORT_PREVIEW_COMMITTED:end_dialog(w,LEDGER_ACCOUNT_COMMITTED_EXPORT);return true;
    case ID_ACCOUNT_DATA_DELETE:
    case ID_ACCOUNT_EXPORT_PREVIEW_DELETE:
      if(*(const bool *)w->userdata)end_dialog(w,LEDGER_ACCOUNT_REQUEST_DELETION);
      return true;
    case ID_ACCOUNT_DATA_CLOSE:
    case ID_ACCOUNT_EXPORT_PREVIEW_CLOSE:end_dialog(w,LEDGER_ACCOUNT_CANCEL);return true;
  }
  return false;
}

ledger_account_action_t ledger_account_data_action(window_t *parent,bool preview_available,bool deletion_available){
  uint32_t result=show_dialog_from_form(preview_available?&ledger_account_export_preview_form:&ledger_account_data_form,
                                        NULL,parent,account_data_proc,&deletion_available);
  return result<=LEDGER_ACCOUNT_REQUEST_DELETION?(ledger_account_action_t)result:LEDGER_ACCOUNT_CANCEL;
}

#ifdef LEDGER_NATIVE_APPWRITE
typedef struct {
  ledger_deletion_state_t state;
  const char *password;
  bool status_only;
  char detail[65];
} deletion_job_t;

static bool run_deletion(void *ctx){
  deletion_job_t *job=ctx;
  job->state=job->password?
    ledger_cloud_native_request_deletion(job->password,job->detail,sizeof(job->detail)):
    ledger_cloud_native_deletion_preview(job->status_only,job->detail,sizeof(job->detail));
  return job->state==LEDGER_DELETION_READY||job->state==LEDGER_DELETION_PENDING;
}

static result_t account_deletion_proc(window_t *w,uint32_t msg,uint32_t wp,void *arg){
  if(msg==evCreate){
    deletion_job_t *job=w->userdata=arg;
    set_window_item_text(w,ID_ACCOUNT_DELETION_POLICY,ui_tr("Policy version %s"),job->detail);
    return true;
  }
  if(msg==evShowWindow && wp){set_focus(get_window_item(w,ID_ACCOUNT_DELETION_PASSWORD));return true;}
  if(msg==evClose){end_dialog(w,0);return true;}
  if(msg==evCommand && HIWORD(wp)==ednChange && LOWORD(wp)==ID_ACCOUNT_DELETION_PASSWORD){
    set_window_item_text(w,ID_ACCOUNT_DELETION_HINT,"%s","");
    return true;
  }
  if(msg!=evCommand||HIWORD(wp)!=btnClicked)return false;
  if(LOWORD(wp)==ID_ACCOUNT_DELETION_CANCEL){end_dialog(w,0);return true;}
  if(LOWORD(wp)!=ID_ACCOUNT_DELETION_SUBMIT)return false;
  char password[512]={0};
  window_t *input=get_window_item(w,ID_ACCOUNT_DELETION_PASSWORD);
  deletion_job_t *job=w->userdata;
  if(!textedit_take_password(input,password,sizeof(password))){
    set_window_item_text(w,ID_ACCOUNT_DELETION_HINT,"%s",ui_tr("Enter your password."));
    set_focus(input);
    return true;
  }
  job->password=password;
  job->state=LEDGER_DELETION_UNCONFIRMED;
  ledger_storage_wait(w,"Submitting account deletion request…",run_deletion,job);
  for(volatile char *p=password;p<password+sizeof(password);++p)*p=0;
  job->password=NULL;
  if(job->state==LEDGER_DELETION_REAUTH_FAILED){
    set_window_item_text(w,ID_ACCOUNT_DELETION_HINT,"%s",ui_tr("Sign-in failed. Check your password."));
    set_focus(input);
    return true;
  }
  end_dialog(w,1);
  return true;
}

static void show_deletion_receipt(window_t *parent,const char *receipt){
  ledger_cloud_native_close();
  char message[320];
  snprintf(message,sizeof(message),ui_tr("Request %s is pending review. Access to your cloud books is blocked."),receipt);
  message_box(parent,message,ui_tr("Request pending review"),MB_OK);
}
#endif

bool ledger_account_deletion_blocks_login(window_t *parent){
#ifdef LEDGER_NATIVE_APPWRITE
  if(!ledger_cloud_native_account_deletion_available())return false;
  deletion_job_t job={.state=LEDGER_DELETION_UNCONFIRMED,.status_only=true};
  ledger_storage_wait(parent,"Checking account deletion status…",run_deletion,&job);
  if(job.state==LEDGER_DELETION_PENDING){
    show_deletion_receipt(parent,job.detail);
    return true;
  }
#else
  (void)parent;
#endif
  return false;
}

bool ledger_account_request_deletion(window_t *parent){
#ifdef LEDGER_NATIVE_APPWRITE
  deletion_job_t job={.state=LEDGER_DELETION_UNCONFIRMED};
  ledger_storage_wait(parent,"Checking account deletion status…",run_deletion,&job);
  if(job.state==LEDGER_DELETION_READY &&
      show_dialog_from_form(&ledger_account_deletion_form,NULL,parent,account_deletion_proc,&job)!=1)return false;
  if(job.state==LEDGER_DELETION_PENDING){
    show_deletion_receipt(parent,job.detail);
    return true;
  }
  const char *message=job.state==LEDGER_DELETION_REFUSED?
    "The service refused the request. Reopen Account and Data to check the current status.":
    "The request status could not be confirmed. Reopen Account and Data to check the status before trying again.";
  message_box(parent,ui_tr(message),ui_tr("Request account deletion"),MB_OK);
#else
  (void)parent;
#endif
  return false;
}
