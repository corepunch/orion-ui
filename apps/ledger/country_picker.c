// Startup and settings use the same read-only disclosure before choosing a profile.
#include "country_picker.h"
#include "storage_provider.h"
#include "cloud_store.h"
#include <orion/commdlg/commdlg.h>

typedef struct {
  int configuration_id;
  database_t *profile;
  result_node_t *reviews;
} ledger_picker_t;

static const db_configuration_t *picker_configuration(int id) {
  return id > 0 ? (const db_configuration_t *)send_db_message(g_ledger->catalog, dbFind,
    MAKEDWORD(TABLE_CONFIGURATIONS, 0), (void *)(intptr_t)id) : NULL;
}

static int picker_current_id(void) {
  result_node_t *rows = (result_node_t *)send_db_message(g_ledger->catalog, dbFetch,
    MAKEDWORD(TABLE_CONFIGURATIONS, 0), NULL);
  int id = 0;
  for (result_node_t *n = rows; n && !id; n = n->next) {
    const db_configuration_t *row = *(db_configuration_t **)n->data;
    if (!strcmp(row->code, g_ledger->configuration)) id = row->id;
  }
  free_result_list(rows);
  return id;
}

static bool picker_dated_review(const db_workflow_review_t *row) {
  return row->scope[0] && ledger_valid_date(row->valid_from) && ledger_valid_date(row->reviewed_through) &&
    ledger_valid_date(row->reviewed_on) && strcmp(row->valid_from, row->reviewed_through) <= 0;
}

static void picker_release_scope(ledger_picker_t *picker) {
  free_result_list(picker->reviews);
  picker->reviews = NULL;
  if (picker->profile) destroy_database(picker->profile);
  picker->profile = NULL;
  picker->configuration_id = 0;
}

static void picker_show_review(window_t *w, const ledger_picker_t *picker) {
  window_t *selector = get_window_item(w, ID_CHOOSE_COUNTRY_WORKFLOW);
  int selection = (int)send_message(selector, cbGetCurrentSelection, 0, NULL);
  const db_workflow_review_t *review = NULL;
  for (result_node_t *n = picker->reviews; n && selection >= 0; n = n->next) {
    const db_workflow_review_t *row = *(db_workflow_review_t **)n->data;
    if (picker_dated_review(row) && selection-- == 0) { review = row; break; }
  }
  set_window_item_text(w, ID_CHOOSE_COUNTRY_DATES, "%s", "");
  set_window_item_text(w, ID_CHOOSE_COUNTRY_SCOPE, "%s", "");
  if (review) {
    set_window_item_text(w, ID_CHOOSE_COUNTRY_DATES,
      ui_tr("Effective %s · Reviewed through %s · Checked %s"),
      review->valid_from, review->reviewed_through, review->reviewed_on);
    set_window_item_text(w, ID_CHOOSE_COUNTRY_SCOPE, "%s", review->scope);
  } else {
    set_window_item_text(w, ID_CHOOSE_COUNTRY_SCOPE, "%s", ui_tr(picker->profile ?
      "No dated workflow review is published for this profile." :
      "The selected profile could not be read."));
  }
  window_layout_sync(w);
}

static int picker_selected_id(window_t *w) {
  return (int)send_message(get_window_item(w, ID_CHOOSE_COUNTRY_CONFIGURATION), cbGetCurrentValue, 0, NULL);
}

static void picker_change_profile(window_t *w, ledger_picker_t *picker) {
  picker_release_scope(picker);
  const db_configuration_t *selected = picker_configuration(picker_selected_id(w));
  if (selected) {
    char path[LEDGER_PATH_MAX * 2];
    snprintf(path, sizeof(path), "%s/configurations/%s/configuration.lua", g_ledger->share_dir, selected->code);
    picker->profile = ledger_open_configuration("profile-scope-preview", path);
    if (picker->profile) {
      picker->configuration_id = selected->id;
      picker->reviews = (result_node_t *)send_db_message(picker->profile, dbFetch,
        MAKEDWORD(TABLE_WORKFLOW_REVIEWS, 0), NULL);
    }
  }
  window_t *selector = get_window_item(w, ID_CHOOSE_COUNTRY_WORKFLOW);
  send_message(selector, cbClear, 0, NULL);
  int count = 0;
  for (result_node_t *n = picker->reviews; n && count < MAX_COMBOBOX_STRINGS; n = n->next) {
    const db_workflow_review_t *row = *(db_workflow_review_t **)n->data;
    if (!picker_dated_review(row)) continue;
    char title[128];
    snprintf(title, sizeof(title), ui_tr("Review %d: %s to %s"), ++count, row->valid_from, row->reviewed_through);
    send_message(selector, cbAddString, 0, title);
  }
  enable_window(selector, count > 1);
  // cbAddString selects the last added row. Start at the first authored review.
  if (count) send_message(selector, cbSetCurrentSelection, 0, NULL);
  bool restricted = selected && ledger_cloud_active() && !strcmp(selected->code, "nz-2026");
  window_t *notice = get_window_item(w, ID_CHOOSE_COUNTRY_STORAGE_STATUS);
  if (restricted)
    set_window_item_text(w, ID_CHOOSE_COUNTRY_STORAGE_STATUS, "%s",
      ui_tr("Cloud storage is unavailable for New Zealand until storage approval is verified."));
  show_window(notice, restricted);
  enable_window(get_window_item(w, ID_CHOOSE_COUNTRY_OK), picker->profile != NULL && !restricted);
  picker_show_review(w, picker);
}

static result_t country_picker_proc(window_t *w, uint32_t msg, uint32_t wp, void *arg) {
  ledger_picker_t *picker = w->userdata;
  if (msg == evCreate) {
    picker = w->userdata = arg;
    send_message(get_window_item(w, ID_CHOOSE_COUNTRY_CONFIGURATION), cbSetCurrentValue,
      (uint32_t)picker_current_id(), NULL);
    picker_change_profile(w, picker);
    return true;
  }
  if (msg == evClose) { end_dialog(w, 0); return true; }
  if (msg != evCommand) return false;
  const uint16_t cmd = LOWORD(wp), notification = HIWORD(wp);
  if (notification == cbSelectionChange && cmd == ID_CHOOSE_COUNTRY_CONFIGURATION) {
    picker_change_profile(w, picker);
    return true;
  }
  if (notification == cbSelectionChange && cmd == ID_CHOOSE_COUNTRY_WORKFLOW) {
    picker_show_review(w, picker);
    return true;
  }
  if (notification == btnClicked && cmd == ID_CHOOSE_COUNTRY_OK) {
    const int id = picker_selected_id(w);
    if (picker->profile && id == picker->configuration_id && !window_is_disabled(get_window_item(w, cmd)))
      end_dialog(w, (uint32_t)id);
    return true;
  }
  if (notification == btnClicked && cmd == ID_CHOOSE_COUNTRY_CANCEL) {
    end_dialog(w, 0);
    return true;
  }
  return false;
}

const db_configuration_t *ledger_pick_configuration(window_t *parent) {
  ledger_picker_t picker = {0};
  uint32_t id = show_dialog_from_form(&ledger_choose_country_form, NULL, parent, country_picker_proc, &picker);
  picker_release_scope(&picker);
  return picker_configuration((int)id);
}

ledger_demo_choice_t ledger_demo_choice(database_t *catalog,const char *reviewed,const char *name) {
  ledger_demo_choice_t demo={0};
  if(!catalog || !reviewed || !*reviewed || !name || !*name || strlen(name)>=sizeof(demo.organization))return demo;
  result_node_t *rows=(result_node_t *)send_db_message(catalog,dbFetch,MAKEDWORD(TABLE_CONFIGURATIONS,0),NULL);
  for(result_node_t *n=rows;n;n=n->next){
    const db_configuration_t *profile=*(db_configuration_t **)n->data;
    if(strcmp(profile->code,reviewed))continue;
    snprintf(demo.organization,sizeof(demo.organization),"%s",name);
    demo.profile=(const db_configuration_t *)send_db_message(catalog,dbFind,MAKEDWORD(TABLE_CONFIGURATIONS,0),(void *)(intptr_t)profile->id);
    break;
  }
  free_result_list(rows);
  return demo;
}

static result_t demo_picker_proc(window_t *w,uint32_t msg,uint32_t wp,void *arg) {
  ledger_onboarding_logo(w,msg,ID_DEMO_PICK_LOGO);
  if(msg==evCreate){
    const ledger_demo_choice_t *demo=arg;
    set_window_item_text(w,ID_DEMO_PICK_DATABASE,"%s",demo->organization);
    set_window_item_text(w,ID_DEMO_PICK_COUNTRY,"%s",demo->profile->country);
    return true;
  }
  if(msg==evClose){end_dialog(w,0);return true;}
  if(msg!=evCommand || HIWORD(wp)!=btnClicked)return false;
  if(LOWORD(wp)==ID_DEMO_PICK_CANCEL){end_dialog(w,0);return true;}
  if(LOWORD(wp)==ID_DEMO_PICK_OPEN){end_dialog(w,1);return true;}
  return false;
}

bool ledger_confirm_demo(window_t *parent,const ledger_demo_choice_t *demo) {
  return demo->profile && show_dialog_from_form(&ledger_demo_pick_form,NULL,parent,demo_picker_proc,(void *)demo)==1;
}
