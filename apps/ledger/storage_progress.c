#include "storage_progress.h"
#include <platform/platform.h>
#include <stdatomic.h>
#include <time.h>
typedef struct {
  bool (*run)(void *);void *ctx;const char *label;
  atomic_bool done;bool result;axthread_t worker;uint32_t timer;time_t start;
} storage_job;
static void run_job(void *arg){
  storage_job *job=arg;job->result=job->run(job->ctx);atomic_store(&job->done,true);
}
static result_t job_dialog(window_t *w,uint32_t msg,uint32_t wp,void *arg){
  storage_job *job=w->userdata;
  if(msg==evCreate){
    job=w->userdata=arg;job->start=time(NULL);
    set_window_item_text(w,ID_STORAGE_WAIT_STATUS,"%s",ui_tr(job->label));
    set_window_item_text(w,ID_STORAGE_WAIT_TIME,ui_tr("Elapsed: %d s"),0);
    job->timer=axSetTimer(w,125,NULL,true);
    if(job->timer)job->worker=axThreadCreate(run_job,job);
    if(!job->worker){if(job->timer){axCancelTimer(job->timer);job->timer=0;}end_dialog(w,0);}
    return true;
  }
  if(msg==evClose)return true; // never imply an in-flight publish can be cancelled
  if(msg==evTimer && job && wp==job->timer){
    if(atomic_load(&job->done)){axCancelTimer(job->timer);job->timer=0;end_dialog(w,1);}
    else set_window_item_text(w,ID_STORAGE_WAIT_TIME,ui_tr("Elapsed: %d s"),(int)difftime(time(NULL),job->start));
    return true;
  }
  return false;
}
bool ledger_storage_wait(window_t *parent,const char *label,bool (*run)(void *),void *ctx){
  // Startup can have a graphics context before the main book window exists.
  if(!parent && !g_ui_runtime.running)return run(ctx);
  storage_job job={.run=run,.ctx=ctx,.label=label};atomic_init(&job.done,false);
  show_dialog_from_form(&ledger_storage_wait_form,NULL,parent,job_dialog,&job);
  if(job.timer)axCancelTimer(job.timer);
  // Even during app shutdown, no worker outlives its passwords/buffers/session.
  if(job.worker)axThreadJoin(job.worker);
  return atomic_load(&job.done) && job.result;
}
