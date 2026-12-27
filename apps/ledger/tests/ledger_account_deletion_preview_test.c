/* Native test-only intent fixture. Not a shipping Ledger form/menu or RPC.
 * The CLI emits one exact intent only after actual checkbox and button events;
 * Python's isolated endpoint supplies independently verified synthetic auth. */
#include "test_framework.h"
#include "test_env.h"
#include <orion/commctl/form_loader.h>
#include <orion/commdlg/commdlg.h>

static const char lifecycle_preview_form[] =
  "<orion><forms><form name=\"delete_preview\" title=\"Account deletion qualification (synthetic only)\" width=\"540\" spacing=\"8\" padding=\"14\">"
  "<Label name=\"scope\" text=\"This is a request to review deletion, not confirmation of erasure. It blocks access to all cloud books in this account.\"/>"
  "<Label name=\"export_scope\" text=\"Export the currently open book before requesting deletion. This unencrypted copy excludes other books and account data. It is not an editable offline book.\"/>"
  "<Label name=\"retention\" text=\"Business evidence and personal data may require different retention. This synthetic qualification has no approved legal retention policy or real erasure.\"/>"
  "<Label name=\"auth\" text=\"Sign in again before sending a request. The server independently checks recent authentication.\"/>"
  "<CheckBox name=\"acknowledge\" text=\"I understand the pending review and access restriction.\"/>"
  "<StackView orientation=\"horizontal\" spacing=\"8\">"
  "<Button name=\"export\" text=\"Export this book...\"/>"
  "<Button name=\"request\" text=\"Send deletion request\"/>"
  "<Button name=\"close\" text=\"Close\" flags=\"BUTTON_DEFAULT\"/>"
  "</StackView></form></forms></orion>";
static bool lifecycle_preview_binding(const char *text){
  if(strlen(text)!=64)return false;
  for(const char *p=text;*p;p++)if(!((*p>='0'&&*p<='9')||(*p>='a'&&*p<='f')))return false;
  return true;
}

typedef enum { PREVIEW_ESCAPE, PREVIEW_UNCHECKED, PREVIEW_CONFIRM, PREVIEW_EXPORT, PREVIEW_CLOSE } preview_choice_t;
typedef struct {
  uint32_t ack,request,export_book,close,scope,export_scope,retention,auth;
  preview_choice_t choice;
  bool shown,disclosed,attempted,unchecked_rejected;
} preview_probe_t;

static result_t lifecycle_preview_proc(window_t *w,uint32_t msg,uint32_t wp,void *arg) {
  if(msg==evCreate){w->userdata=arg;return true;}
  preview_probe_t *p=w->userdata;
  if(msg==evClose){end_dialog(w,0);return true;}
  if(msg!=evCommand||HIWORD(wp)!=btnClicked||!p)return false;
  uint16_t cmd=LOWORD(wp);
  if(cmd==p->request){
    p->attempted=true;
    if(send_message(get_window_item(w,p->ack),btnGetCheck,0,NULL)!=btnStateChecked){p->unchecked_rejected=true;return true;}
    end_dialog(w,1);return true;
  }
  if(cmd==p->export_book){end_dialog(w,2);return true;}
  if(cmd==p->close){end_dialog(w,0);return true;}
  return false;
}

static void lifecycle_preview_key(window_t *w,uint32_t key){
  // Queue actual native control input; the ordinary Checkbox/Button handlers
  // deliver their commands inside the actual modal dialog.
  post_message(w,evKeyDown,key,NULL);post_message(w,evKeyUp,key,NULL);
}
static void lifecycle_preview_show(window_t *w,uint32_t msg,uint32_t wp,void *arg,void *userdata){
  (void)msg;(void)arg;
  preview_probe_t *p=userdata;
  if(p->shown||!wp||!(w->flags&WINDOW_DIALOG))return;
  window_t *ack=get_window_item(w,p->ack),*request=get_window_item(w,p->request);
  window_t *close=get_window_item(w,p->close),*export_book=get_window_item(w,p->export_book);
  window_t *scope=get_window_item(w,p->scope),*export_scope=get_window_item(w,p->export_scope);
  window_t *retention=get_window_item(w,p->retention),*auth=get_window_item(w,p->auth);
  if(!ack||!request||!close||!export_book||!scope||!export_scope||!retention||!auth)return;
  p->shown=true;
  p->disclosed=strstr(scope->title,"not confirmation of erasure")&&strstr(scope->title,"all cloud books")&&
    strstr(export_scope->title,"unencrypted")&&strstr(export_scope->title,"excludes other books and account data")&&
    strstr(export_scope->title,"not an editable offline book")&&strstr(retention->title,"no approved legal retention policy")&&
    strstr(auth->title,"independently checks recent authentication");
  if(p->choice==PREVIEW_ESCAPE){axPostMessageW(NULL,kEventKeyDown,AX_KEY_ESCAPE,NULL);return;}
  if(p->choice==PREVIEW_CONFIRM){lifecycle_preview_key(ack,AX_KEY_SPACE);lifecycle_preview_key(request,AX_KEY_ENTER);return;}
  if(p->choice==PREVIEW_UNCHECKED){lifecycle_preview_key(request,AX_KEY_ENTER);lifecycle_preview_key(close,AX_KEY_ENTER);return;}
  lifecycle_preview_key(p->choice==PREVIEW_EXPORT?export_book:close,AX_KEY_ENTER);
}

static uint32_t run_lifecycle_preview(preview_probe_t *p){
  form_library_t *lib=form_library_parse(lifecycle_preview_form,sizeof(lifecycle_preview_form)-1,"synthetic-account-deletion.orion");
  if(!lib)return UINT32_MAX;
  const form_def_t *form=form_library_form(lib,"delete_preview");
  if(!form){form_library_free(lib);return UINT32_MAX;}
#define CONTROL(field,name) p->field=form_library_control_id(lib,form,name)
  CONTROL(ack,"acknowledge");CONTROL(request,"request");CONTROL(export_book,"export");CONTROL(close,"close");
  CONTROL(scope,"scope");CONTROL(export_scope,"export_scope");CONTROL(retention,"retention");CONTROL(auth,"auth");
#undef CONTROL
  register_window_hook(evShowWindow,lifecycle_preview_show,p);
  g_ui_runtime.running=true;
  uint32_t result=show_dialog_from_form(form,NULL,NULL,lifecycle_preview_proc,p);
  g_ui_runtime.running=false;
  deregister_window_hook(evShowWindow,lifecycle_preview_show,p);
  form_library_free(lib);
  return result;
}

static bool lifecycle_preview_confirmed(uint32_t result){return result==1;}
static void test_lifecycle_preview_choice(preview_choice_t choice){
  TEST("native test-only deletion prompt requires explicit checked request, never escape/close/export");
  test_env_init();
  preview_probe_t p={.choice=choice};uint32_t result=run_lifecycle_preview(&p);
  test_env_shutdown();
  ASSERT(p.shown&&p.disclosed,"actual native qualification form and all required disclosures shown");
  ASSERT(lifecycle_preview_confirmed(result)==(choice==PREVIEW_CONFIRM),"only checked request produces deletion intent");
  ASSERT(p.attempted==(choice==PREVIEW_CONFIRM||choice==PREVIEW_UNCHECKED),"actual request button control invoked only when selected");
  ASSERT(p.unchecked_rejected==(choice==PREVIEW_UNCHECKED),"unchecked request refused");
  PASS();
}

static int preview_main(int argc,char **argv){
  if(argc==4&&!strcmp(argv[1],"--emit-intent")){
    const char *names[]={"escape","unchecked","confirm","export","close"};
    int choice=0;while(choice<5&&strcmp(argv[2],names[choice]))choice++;
    if(choice==5||!lifecycle_preview_binding(argv[3]))return 2;
    test_env_init();preview_probe_t p={.choice=(preview_choice_t)choice};uint32_t result=run_lifecycle_preview(&p);test_env_shutdown();
    if(!p.shown||!p.disclosed||lifecycle_preview_confirmed(result)!=(choice==PREVIEW_CONFIRM))return 3;
    if(lifecycle_preview_confirmed(result))printf("{\"o\":\"request_account_deletion\",\"policy_version\":\"qa-retention-draft-v1\",\"account_binding\":\"%s\",\"confirmed\":true}\n",argv[3]);
    else puts("null");
    return 0;
  }
  if(argc!=1)return 2;
  TEST_START("Ledger native test-only account deletion intent");
  for(int choice=0;choice<5;choice++)test_lifecycle_preview_choice((preview_choice_t)choice);
  TEST_END();
}

int main(int argc,char **argv){
  // The actual modal event loop paints even when driven by synthetic input.
  if(!ui_init_graphics(UI_INIT_HIDDEN,"Ledger deletion intent",640,480))return 1;
  int result=preview_main(argc,argv);
  ui_shutdown_graphics();
  return result;
}
