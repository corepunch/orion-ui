// Both primary stores return the same typed Ledger database. Reports, document
// edits and posting code only see database_t. 1C exchange is a source feeding
// that database; the existing read-only 1C OData connector is not a write store.
#include "storage_provider.h"
#include "account_data_ui.h"
#include "country_picker.h"
#include "cloud_store.h"
#include "cloud_native.h"
#include "storage_progress.h"
#include <platform/platform.h>
#include <orion/commdlg/commdlg.h>
#ifndef _WIN32
#include <sys/stat.h>
#endif
// Explicit developer/QA fixture path only; not compiled into distribution builds.
#ifdef LEDGER_LOCAL_QA
static database_t *open_infobase(bool restore_backup) {
  char path[LEDGER_PATH_MAX * 2], demo[LEDGER_PATH_MAX * 2];
  if(!g_ledger->data_dir[0])return NULL;
  snprintf(path, sizeof(path), "%s/infobase.xml", g_ledger->data_dir);
  bool fresh = !axPathExists(path);
  snprintf(demo, sizeof(demo), "%s/demo.xml", g_ledger->config_dir);
  const db_schema_def_t *schema = ledger_local_book_schema();
  database_t *ib = restore_backup ? db_schema_xml_open_backup("ib", "ledger_ib", schema, path) :
                   fresh ? create_database_with_schema_readonly("ib", "ledger_ib", schema, demo) :
                           create_database_with_schema("ib", "ledger_ib", schema, path);
  if (!ib) return NULL;
  if (!ledger_supplier_profile_ok(ib,g_ledger->configuration) || !ledger_originals_validate(ib)) { database_discard_on_destroy(ib); destroy_database(ib); return NULL; }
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

#endif
database_t *ledger_open_storage(const ledger_storage_choice_t *choice,bool restore_backup) {
  switch(choice->primary){
    case LEDGER_STORAGE_LOCAL:
#ifdef LEDGER_LOCAL_QA
      return open_infobase(restore_backup);
#else
      return NULL;
#endif
    case LEDGER_STORAGE_APPWRITE:return restore_backup ? NULL : choice->demo ? ledger_open_appwrite_demo() : ledger_open_appwrite();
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
typedef struct {const char *share,*profile;char *err;size_t cap;} demo_guest_job;
static bool demo_guest_auth(void *ctx){
  demo_guest_job *job=ctx;
  return ledger_cloud_demo_guest_auth(job->share,job->profile,job->err,job->cap);
}
typedef struct { bool accounts, signup, synthetic; ledger_demo_choice_t demo; } welcome_options_t;

void ledger_onboarding_logo(window_t *dialog,uint32_t msg,int id) {
  if(msg!=evCreate && msg!=evDestroy)return;
  window_t *logo=get_window_item(dialog,id);
  if(!logo)return;
  if(msg==evDestroy){
    if(logo->userdata)R_DeleteTexture((uint32_t)(uintptr_t)logo->userdata);
    logo->userdata=NULL;
    return;
  }
  char path[LEDGER_PATH_MAX*2];
  snprintf(path,sizeof(path),"%s/icon.png",g_ledger->share_dir);
  int width,height;
  uint8_t *pixels=g_ui_runtime.running?load_image(path,&width,&height):NULL;
  uint32_t texture=0;
  if(pixels){
    // Filter the full app icon down to a double-resolution mark for the dialog.
    int w=2*logo->frame.w,h=2*logo->frame.h;
    uint8_t *thumb=image_resample_srgba8(pixels,width,height,(int[]){0,0,width,height},w,h);
    image_free(pixels);
    if(thumb){
      texture=R_CreateTextureSRGBA8(w,h,thumb,R_FILTER_LINEAR,R_WRAP_CLAMP);
      free(thumb);
    }
  }
  logo->userdata=(void *)(uintptr_t)texture;
  if(!texture)show_window(logo,false);
}

static result_t provider_dialog(window_t *w,uint32_t msg,uint32_t wp,void *arg){
  ledger_onboarding_logo(w,msg,ID_STORAGE_PICK_LOGO);
  if(msg==evCreate){
    const welcome_options_t *options=arg;
    window_t *login=get_window_item(w,ID_STORAGE_PICK_LOGIN);
    window_t *demo=get_window_item(w,ID_STORAGE_PICK_DEMO);
    bool sample=options->demo.profile!=NULL;
    window_t *signup=get_window_item(w,ID_STORAGE_PICK_SIGNUP);
    bool accounts=options->accounts || options->signup;
    bool unavailable=!accounts && !sample;
    show_window(get_window_item(w,ID_STORAGE_PICK_CANCEL),unavailable);
    enable_window(login,options->accounts);
    show_window(login,options->accounts);
    enable_window(signup,options->signup);
    show_window(signup,options->signup);
    if(options->synthetic)
      set_window_item_text(w,ID_STORAGE_PICK_ACCOUNT_STATUS,"%s",ui_tr("Preview version. Use test data only."));
    if(!accounts){
      show_window(get_window_item(w,ID_STORAGE_PICK_ACCOUNTS),false);
      set_window_item_text(w,ID_STORAGE_PICK_ACCOUNT_STATUS,"%s",sample?
        options->demo.organization:ui_tr("Cloud access is disabled in this build."));
    }
    if(!sample){
      enable_window(demo,false);
      show_window(get_window_item(w,ID_STORAGE_PICK_SAMPLE),false);
      demo->flags&=~BUTTON_DEFAULT;
      window_t *primary=options->accounts?login:options->signup?signup:get_window_item(w,ID_STORAGE_PICK_CANCEL);
      primary->flags|=BUTTON_DEFAULT;
    }
    return true;
  }
  if(msg==evClose){end_dialog(w,0);return true;}
  if(msg!=evCommand || HIWORD(wp)!=btnClicked)return false;
  uint16_t cmd=LOWORD(wp);
  window_t *button=get_window_item(w,cmd);
  if(!button || window_is_disabled(button))return false;
  end_dialog(w,cmd==ID_STORAGE_PICK_CANCEL?0:cmd);return true;
}
static void account_hint(window_t *w,const char *text,bool error) {
  label_create_params_t style={.color_set=true,.color_index=error?brTextError:brTextSecondary};
  send_message(get_window_item(w,ID_STORAGE_AUTH_HINT),lbSetStyle,0,&style);
  set_window_item_text(w,ID_STORAGE_AUTH_HINT,"%s",ui_tr(text));
}
static result_t welcome_account_dialog(window_t *w,uint32_t msg,uint32_t wp,void *arg) {
  ledger_onboarding_logo(w,msg,ID_STORAGE_AUTH_LOGO);
  if(msg==evCreate){
    const bool *signup=w->userdata=arg;
    const char *title=ui_tr(*signup ? "Create account" : "Sign in");
    set_window_item_text(w,ID_STORAGE_AUTH_HEADING,"%s",title);
    account_hint(w,*signup?"Use your email and a new password.":"Open your company books in Ledger.",false);
    set_window_item_text(w,ID_STORAGE_AUTH_SUBMIT,"%s",title);
    send_message(get_window_item(w,ID_STORAGE_AUTH_SUBMIT),btnSetIconName,0,*signup?"user-plus":"log-in");
    return true;
  }
  if(msg==evShowWindow && wp){set_focus(get_window_item(w,ID_STORAGE_AUTH_EMAIL));return true;}
  if(msg==evClose){end_dialog(w,0);return true;}
  if(msg!=evCommand || HIWORD(wp)!=btnClicked)return false;
  const uint16_t cmd=LOWORD(wp);
  if(cmd==ID_STORAGE_AUTH_CANCEL){end_dialog(w,0);return true;}
  if(cmd!=ID_STORAGE_AUTH_SUBMIT)return false;
#ifdef LEDGER_NATIVE_APPWRITE
  const bool *signup=w->userdata;
  char email[320]={0},pass[512]={0},error[256]="Could not start the account request.";
  send_message(get_window_item(w,ID_STORAGE_AUTH_EMAIL),edGetText,sizeof(email),email);
  if(!email[0] || !textedit_take_password(get_window_item(w,ID_STORAGE_AUTH_PASSWORD),pass,sizeof(pass))){
    account_hint(w,email[0]?"Enter your password.":"Enter your email address.",true);
    set_focus(get_window_item(w,email[0]?ID_STORAGE_AUTH_PASSWORD:ID_STORAGE_AUTH_EMAIL));
    return true;
  }
  welcome_auth_job job={g_ledger->share_dir,email,pass,*signup,error,sizeof(error)};
  bool ok=ledger_storage_wait(w,"Connecting to your account…",welcome_auth,&job);
  for(volatile char *p=pass;p<pass+sizeof(pass);++p)*p=0;
  if(!ok){ledger_cloud_close();message_box(w,error,ui_tr("Cannot sign in"),MB_OK);return true;}
  if(!*signup && ledger_account_deletion_blocks_login(w)){set_focus(get_window_item(w,ID_STORAGE_AUTH_EMAIL));return true;}
  end_dialog(w,1);
#else
  message_box(w,ui_tr("Cloud accounts currently require macOS or Linux."),ui_tr("Welcome to Ledger"),MB_OK);
#endif
  return true;
}
bool ledger_choose_account(bool signup) {
  // Orion's generic Escape result is UINT32_MAX; only the authenticated
  // dialog's explicit success code admits the cloud path.
  return show_dialog_from_form(&ledger_storage_auth_form,NULL,NULL,welcome_account_dialog,&signup)==1;
}
bool ledger_choose_storage(ledger_storage_choice_t *choice,bool importing){
  if(importing){
    message_box(NULL,ui_tr("Cloud import is not available yet."),ui_tr("Import from 1C"),MB_OK);
    return false;
  }
  welcome_options_t options={0};
#ifdef LEDGER_NATIVE_APPWRITE
  ledger_cloud_options_t cloud=ledger_cloud_native_options(g_ledger->share_dir);
  options.accounts=cloud.accounts;
  options.signup=cloud.signup;
  options.synthetic=cloud.synthetic;
  options.demo=ledger_demo_choice(g_ledger->catalog,cloud.demo_profile,cloud.demo_name);
#endif
  for(;;){
    uint32_t result=show_dialog_from_form(&ledger_storage_pick_form,NULL,NULL,provider_dialog,&options);
    if(result==ID_STORAGE_PICK_DEMO){
      if(!ledger_confirm_demo(NULL,&options.demo))continue;
      const db_configuration_t *selected=options.demo.profile;
      // The service creates a dedicated anonymous session in the background;
      // this path never displays or accepts ordinary account credentials.
      char error[256]="Could not open this cloud demo.";
      demo_guest_job job={g_ledger->share_dir,selected->code,error,sizeof(error)};
      bool ok=ledger_storage_wait(NULL,"Preparing your private cloud demo…",demo_guest_auth,&job);
      if(!ok || !ledger_cloud_demo_available(selected->code)){
        ledger_cloud_close();
        message_box(NULL,ok?ui_tr("Could not open this cloud demo."):error,ui_tr("Open demo company"),MB_OK);
        continue;
      }
      snprintf(g_ledger->configuration,sizeof(g_ledger->configuration),"%s",selected->code);
      *choice=(ledger_storage_choice_t){.primary=LEDGER_STORAGE_APPWRITE,.demo=true};return true;
    }
    if(result==ID_STORAGE_PICK_LOGIN || result==ID_STORAGE_PICK_SIGNUP){
      if(ledger_choose_account(result==ID_STORAGE_PICK_SIGNUP)){
        *choice=(ledger_storage_choice_t){.primary=LEDGER_STORAGE_APPWRITE};return true;
      }
      continue;
    }
    return false;
  }
}

#ifndef _WIN32
// Book writes include a lock, an atomic replacement and a sibling backup. A
// file grant alone cannot authorize them; the folder grant must match exactly.
static bool ledger_book_parent(const char *file, char *out, size_t cap) {
  if (!file || file[0] != '/') return false;
  const char *separator = strrchr(file, '/');
  if (!separator[1]) return false;
  const size_t size = separator == file ? 1 : (size_t)(separator - file);
  if (size >= cap) return false;
  memcpy(out, file, size);
  out[size] = 0;
  return true;
}

bool ledger_local_book_folder_matches(const char *file, const char *selected) {
  char parent[LEDGER_PATH_MAX];
  struct stat expected, allowed;
  return selected && selected[0] == '/' && ledger_book_parent(file, parent, sizeof(parent)) &&
    stat(parent, &expected) == 0 && stat(selected, &allowed) == 0 &&
    S_ISDIR(expected.st_mode) && S_ISDIR(allowed.st_mode) &&
    expected.st_dev == allowed.st_dev && expected.st_ino == allowed.st_ino;
}
#endif

bool ledger_authorize_atomic_path(window_t *parent, const char *file, bool book) {
#if defined(__APPLE__) && TARGET_OS_OSX
  if (axFileDialogsRequireNative()) {
    char folder[LEDGER_PATH_MAX];
    if (!ledger_book_parent(file, folder, sizeof(folder))) return false;
    // The completed temporary file must live beside the destination for
    // atomic publish, including when a protected output must not overwrite.
    AXopenfilename request = { .lpstrFile = folder, .nMaxFile = sizeof(folder), .Flags = AX_OFN_PATHMUSTEXIST,
      .lpstrTitle = ui_tr(book ? "Allow saves and backups in the book's folder" : "Allow the export in this folder") };
    if (!axGetFolderName(&request)) return false;
    if (!ledger_local_book_folder_matches(file, folder)) {
      message_box(parent, ui_tr(book ?
        "Select the folder that contains the chosen book, not another folder. No book was opened or created." :
        "Select the folder for the chosen output file, not another folder. No export was saved."),
        ui_tr(book ? "Offline Ledger book" : "Export file"), MB_OK);
      return false;
    }
  }
#else
  (void)parent; (void)file; (void)book;
#endif
  return true;
}
