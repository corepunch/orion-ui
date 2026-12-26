#include <ctype.h>
// Startup and settings use the same read-only disclosure before choosing a profile.
#include "country_picker.h"
#include <orion/commdlg/commdlg.h>
#include <libxml/parser.h>
#include <libxml/tree.h>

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
  enable_window(get_window_item(w, ID_CHOOSE_COUNTRY_OK), picker->profile != NULL);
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
    if (picker->profile && id == picker->configuration_id) end_dialog(w, (uint32_t)id);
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


static bool demo_organization(const char *share,const char *code,char *out,size_t cap) {
  if(!share || !code || !code[0] || !out || !cap)return false;
  for(const char *p=code;*p;p++)if(!((*p>='a'&&*p<='z')||(*p>='0'&&*p<='9')||*p=='-'))return false;
  char path[LEDGER_PATH_MAX * 2];
  int n=snprintf(path,sizeof(path),"%s/configurations/%s/demo.xml",share,code);
  if(n<0 || (size_t)n>=sizeof(path) || !axPathExists(path))return false;
  xmlDocPtr xml=xmlReadFile(path,NULL,XML_PARSE_NONET | XML_PARSE_NOBLANKS);
  xmlNodePtr root=xml ? xmlDocGetRootElement(xml):NULL;
  bool ok=false;
  if(root && xmlStrEqual(root->name,BAD_CAST "ib"))for(xmlNodePtr table=root->children;table&&!ok;table=table->next){
    if(table->type!=XML_ELEMENT_NODE || !xmlStrEqual(table->name,BAD_CAST "organizations"))continue;
    for(xmlNodePtr row=table->children;row&&!ok;row=row->next){
      if(row->type!=XML_ELEMENT_NODE || !xmlStrEqual(row->name,BAD_CAST "organization"))continue;
      xmlChar *name=xmlGetProp(row,BAD_CAST "name");
      if(name && name[0] && (size_t)xmlStrlen(name)<cap){snprintf(out,cap,"%s",(const char *)name);ok=true;}
      if(name)xmlFree(name);
    }
  }
  if(xml)xmlFreeDoc(xml);
  return ok;
}

size_t ledger_demo_choices(database_t *catalog,const char *share,ledger_demo_choice_t *out,size_t cap) {
  if(!catalog || !share || !out || !cap)return 0;
  size_t count=0;
  result_node_t *rows=(result_node_t *)send_db_message(catalog,dbFetch,MAKEDWORD(TABLE_CONFIGURATIONS,0),NULL);
  for(result_node_t *n=rows;n&&count<cap;n=n->next){
    const db_configuration_t *profile=*(db_configuration_t **)n->data;
    ledger_demo_choice_t choice={.configuration_id=profile->id};
    if(!demo_organization(share,profile->code,choice.organization,sizeof(choice.organization)))continue;
    snprintf(choice.country,sizeof(choice.country),"%s",profile->country);
    snprintf(choice.code,sizeof(choice.code),"%s",profile->code);
    out[count++]=choice;
  }
  free_result_list(rows);
  return count;
}

typedef struct { size_t count; ledger_demo_choice_t choices[MAX_COMBOBOX_STRINGS]; } demo_picker_t;
static result_t demo_picker_proc(window_t *w,uint32_t msg,uint32_t wp,void *arg) {
  demo_picker_t *picker=w->userdata;
  if(msg==evCreate){
    picker=w->userdata=arg;
    window_t *selector=get_window_item(w,ID_DEMO_PICK_DATABASE);
    for(size_t i=0;i<picker->count;i++){
      char label[352];
      snprintf(label,sizeof(label),"%s — %s",picker->choices[i].organization,picker->choices[i].country);
      if(strlen(label)>=sizeof(combobox_string_t)){
        const char *code=picker->choices[i].code;
        char region[3]={(char)toupper((unsigned char)code[0]),(char)toupper((unsigned char)code[1]),0};
        snprintf(label,sizeof(label),"%s — %s",picker->choices[i].organization,region);
      }
      send_message(selector,cbAddString,0,label);
    }
    if(picker->count)send_message(selector,cbSetCurrentSelection,0,NULL);
    enable_window(get_window_item(w,ID_DEMO_PICK_OPEN),picker->count!=0);
    return true;
  }
  if(msg==evClose){end_dialog(w,0);return true;}
  if(msg!=evCommand || HIWORD(wp)!=btnClicked)return false;
  if(LOWORD(wp)==ID_DEMO_PICK_CANCEL){end_dialog(w,0);return true;}
  if(LOWORD(wp)==ID_DEMO_PICK_OPEN){
    int i=(int)send_message(get_window_item(w,ID_DEMO_PICK_DATABASE),cbGetCurrentSelection,0,NULL);
    if(i>=0 && (size_t)i<picker->count)end_dialog(w,(uint32_t)picker->choices[i].configuration_id);
    return true;
  }
  return false;
}
const db_configuration_t *ledger_pick_demo(window_t *parent) {
  demo_picker_t picker={0};
  picker.count=ledger_demo_choices(g_ledger->catalog,g_ledger->share_dir,picker.choices,ARRAY_LEN(picker.choices));
  if(!picker.count){message_box(parent,ui_tr("No demo databases are installed."),ui_tr("Open demo database"),MB_OK);return NULL;}
  uint32_t id=show_dialog_from_form(&ledger_demo_pick_form,NULL,parent,demo_picker_proc,&picker);
  return picker_configuration((int)id);
}
