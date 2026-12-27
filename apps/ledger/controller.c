// Controller: command routing, document editing and view refresh.
// Screens, menus and bindings are declared in ledger.orion; this file holds
// only behavior the declarations cannot express.

#include "cloud_store.h"
#include "cloud_native.h"
#include "account_data_ui.h"
#include "one_c_odata.h"
#include "storage_progress.h"
#include "storage_provider.h"
#include "ledger.h"
#include "country_picker.h"
#include "marketplace_host.h"
#include <orion/commdlg/commdlg.h>
#include <orion/user/file.h>
#include <orion/user/money.h>
#include <inttypes.h>
#include <orion/user/process.h>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif
#include <time.h>
#include <ctype.h>
#include <orion/script/script_internal.h>

ledger_t *g_ledger = NULL;

static window_t *view(uint32_t id) { return g_ledger->main_win ? get_window_item(g_ledger->main_win, id) : NULL; }

static void *selected(uint32_t table_view) {
  window_t *tv = view(table_view);
  return tv ? (void *)send_message(tv, tvGetSelectedRecord, 0, NULL) : NULL;
}

static void update_home(void);

static void update_journal_actions(void) {
  const db_document_t *doc = selected(ID_JOURNAL_PAGE_DOCUMENTS);
  window_t *unpost = view(ID_DOC_UNPOST), *reverse = view(ID_DOC_REVERSE);
  if (unpost) enable_window(unpost, ledger_command_allowed(ID_DOC_UNPOST) && doc && doc->posted && !ledger_document_imported(doc) && !ledger_exact_posted(g_ledger->ib, doc->id) && !ledger_reversal_linked(g_ledger->ib, doc->id) && !ledger_period_closed(g_ledger->ib, doc->date));
  if (reverse) enable_window(reverse, ledger_command_allowed(ID_DOC_REVERSE) && doc && doc->posted && !doc->correction_of);
}

static void refresh_tree(window_t *win) {
  for (window_t *c = win ? win->children : NULL; c; c = c->next) {
    if (c->proc == win_tableview) send_message(c, tvRefresh, 0, NULL);
    refresh_tree(c);
  }
}

void ledger_refresh_views(void) {
  refresh_tree(g_ledger->main_win);
  update_journal_actions();
  ledger_update_status();
}

void ledger_update_status(void) {
  if (!g_ledger->main_win || !g_ledger->runtime) return;
  char error[2048];
  script_runtime_invoke(g_ledger->runtime, g_ledger->controller, "status", NULL, error, sizeof(error));  // the runtime logs faults
}

// ── Document dialogs ───────────────────────────────────────────────────────
// Lines, entries and assets are declared in ledger.orion: each detail
// TableView follows the edited document, its buttons insert, edit and delete
// through the row's form, and the ledger_ib datasource recalculates the
// document, whose totals the dialog then shows.

static db_document_t *find_document(int doc_id) {
  return (db_document_t *)send_db_message(g_ledger->ib, dbFind, MAKEDWORD(TABLE_DOCUMENTS, 0), (void *)(intptr_t)doc_id);
}

static db_doc_type_t *document_type(const db_document_t *doc) {
  return doc ? (db_doc_type_t *)send_db_message(g_ledger->cfg, dbFind, MAKEDWORD(TABLE_DOC_TYPES, 0),
                                               (void *)(intptr_t)doc->doc_type_id) : NULL;
}

typedef struct { char reviewed[11]; } period_dialog_t;

static result_t lock_period_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  period_dialog_t *state = win->userdata;
  switch (msg) {
    case evCreate: {
      state = allocate_window_data(win, sizeof(*state));
      if (!state) return false;
      char iso[16] = "", date[32] = ""; time_t now = time(NULL); struct tm *today = localtime(&now);
      if (today) strftime(iso, sizeof(iso), "%Y-%m-%d", today);
      set_window_item_text(win, ID_LOCK_PERIOD_DATE, "%s", ui_format_date(iso, date, sizeof(date)));
      char boundary[11];
      if (!ledger_period_boundary(g_ledger->ib, boundary, sizeof(boundary))) return false;
      if (*boundary)
        set_window_item_text(win, ID_LOCK_PERIOD_BOUNDARY, ui_tr("Already locked through %s"), ui_format_date(boundary, date, sizeof(date)));
      else set_window_item_text(win, ID_LOCK_PERIOD_BOUNDARY, "%s", ui_tr("No dates are locked yet."));
      enable_window(get_window_item(win, ID_LOCK_PERIOD_CONFIRM), false);
      return true;
    }
    case evCommand: {
      if (LOWORD(wparam) == ID_LOCK_PERIOD_DATE && HIWORD(wparam) == edUpdate) {
        state->reviewed[0] = '\0';
        enable_window(get_window_item(win, ID_LOCK_PERIOD_CONFIRM), false);
        set_window_item_text(win, ID_LOCK_PERIOD_REVIEW, "%s", "");
        return true;
      }
      if (HIWORD(wparam) != btnClicked) return false;
      if (LOWORD(wparam) == ID_LOCK_PERIOD_CANCEL) { end_dialog(win, 0); return true; }
      if (LOWORD(wparam) != ID_LOCK_PERIOD_PREPARE && LOWORD(wparam) != ID_LOCK_PERIOD_CONFIRM) return false;
      char entered[64] = "", date[16] = "";
      send_message(get_window_item(win, ID_LOCK_PERIOD_DATE), edGetText, sizeof(entered), entered);
      if (!ui_parse_date(entered, date, sizeof(date)) || !ledger_valid_date(date) ||
          ledger_period_closed(g_ledger->ib, date)) {
        message_box(win, ui_tr("Choose a valid date in an open period."), ui_tr("Close Accounting Period"), MB_OK); return true;
      }
      if (LOWORD(wparam) == ID_LOCK_PERIOD_PREPARE) {
        snprintf(state->reviewed, sizeof(state->reviewed), "%s", date);
        char formatted[32];
        set_window_item_text(win, ID_LOCK_PERIOD_REVIEW, ui_tr("Review: close through %s. Confirm to continue."), ui_format_date(date, formatted, sizeof(formatted)));
        enable_window(get_window_item(win, ID_LOCK_PERIOD_CONFIRM), true);
        return true;
      }
      if (strcmp(state->reviewed, date)) return true;
      if (!send_db_message(g_ledger->ib, dbBeginChanges, 0, NULL)) {
        message_box(win, ui_tr("The period could not be closed. Check unposted documents and the close date."), ui_tr("Close Accounting Period"), MB_OK); return true;
      }
      bool ok = ledger_close_through(g_ledger->ib, date);
      bool closed = ok;
      if (ok) ok = send_db_message(g_ledger->ib, dbSave, 0, NULL) != 0;
      if (ok) ok = send_db_message(g_ledger->ib, dbCommitChanges, 0, NULL) != 0;
      if (!ok) {
        send_db_message(g_ledger->ib, dbRevertChanges, 0, NULL);
        if (closed && ledger_cloud_active()) {
          message_box(win, ui_tr("Reopen the cloud book to check the lock before retrying."), ui_tr("Close Accounting Period"), MB_OK);
          end_dialog(win, 0);
          return true;
        }
        message_box(win, closed ? ui_tr("The close could not be saved. Check the infobase before trying again; the file's state may be uncertain.") :
          ui_tr("The period could not be closed. Check unposted documents and the close date."), ui_tr("Close Accounting Period"), MB_OK); return true;
      }
      end_dialog(win, 1); return true;
    }
    case evClose: end_dialog(win, 0); return true;
    case evPaint: case evDestroy: return false;
    default: return false;
  }
}

static result_t reverse_posting_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  switch (msg) {
    case evCreate: {
      win->userdata = lparam;
      char iso[16] = "", date[32] = ""; time_t now = time(NULL); struct tm *today = localtime(&now);
      if (today) strftime(iso, sizeof(iso), "%Y-%m-%d", today);
      set_window_item_text(win, ID_REVERSE_POSTING_DATE, "%s", ui_format_date(iso, date, sizeof(date)));
      return true;
    }
    case evCommand: {
      if (HIWORD(wparam) != btnClicked) return false;
      if (LOWORD(wparam) == ID_REVERSE_POSTING_CANCEL) { end_dialog(win, 0); return true; }
      if (LOWORD(wparam) != ID_REVERSE_POSTING_CONFIRM) return false;
      window_t *date_input = get_window_item(win, ID_REVERSE_POSTING_DATE);
      window_t *reason_input = get_window_item(win, ID_REVERSE_POSTING_REASON);
      char entered[64] = "", date[16] = "", reason[256] = "";
      size_t reason_length = (size_t)send_message(reason_input, edGetText, 0, NULL);
      send_message(date_input, edGetText, sizeof(entered), entered);
      send_message(reason_input, edGetText, sizeof(reason), reason);
      const char *nonspace = reason; while (*nonspace && isspace((unsigned char)*nonspace)) nonspace++;
      if (reason_length >= sizeof(reason) || !*nonspace || !ui_parse_date(entered, date, sizeof(date)) || !ledger_valid_date(date)) {
        message_box(win, ui_tr("Enter a valid reversal date and a short, non-empty reason."), ui_tr("Reverse Posting"), MB_OK); return true;
      }
      if (!send_db_message(g_ledger->ib, dbBeginChanges, 0, NULL)) {
        message_box(win, ui_tr("The reversal could not be created. Check the open period, posting history and existing reversals."), ui_tr("Reverse Posting"), MB_OK); return true;
      }
      int id = ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, (int)(intptr_t)win->userdata, date, reason);
      if (!id) {
        send_db_message(g_ledger->ib, dbRevertChanges, 0, NULL);
        message_box(win, ui_tr("The reversal could not be created. Check the open period, posting history and existing reversals."), ui_tr("Reverse Posting"), MB_OK); return true;
      }
      if (!send_db_message(g_ledger->ib, dbSave, 0, NULL)) {
        send_db_message(g_ledger->ib, dbRevertChanges, 0, NULL);
        message_box(win, ui_tr("The reversal could not be saved. Check the infobase before trying again; the file's state may be uncertain."), ui_tr("Reverse Posting"), MB_OK); return true;
      }
      if (!send_db_message(g_ledger->ib, dbCommitChanges, 0, NULL)) {
        send_db_message(g_ledger->ib, dbRevertChanges, 0, NULL);
        message_box(win, ui_tr("The reversal could not be saved. Check the infobase before trying again; the file's state may be uncertain."), ui_tr("Reverse Posting"), MB_OK); return true;
      }
      end_dialog(win, (uint32_t)id); return true;
    }
    case evClose: end_dialog(win, 0); return true;
    case evPaint: case evDestroy: return false;
    default: return false;
  }
}

// Fill takes the type and date the dialog shows, which may not be saved yet.
static result_t payroll_hook(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  if (msg != evCommand || HIWORD(wparam) != btnClicked || !lparam || ((window_t *)lparam)->id != ID_PAYROLL_FILL) return false;
  int doc_id = db_dialog_record_id(win);
  database_t *database = db_dialog_database(win);
  db_document_t *doc = database ? (db_document_t *)send_db_message(database, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)doc_id) : NULL;
  db_document_t *edited = db_dialog_record(win);
  if (!doc || !edited) return true;
  dialog_pull(win, edited, ledger_payroll_form.bindings, ledger_payroll_form.binding_count);
  doc->doc_type_id = edited->doc_type_id;
  snprintf(doc->date, sizeof(doc->date), "%s", edited->date);
  snprintf(doc->shipper, sizeof(doc->shipper), "%s", edited->shipper);
  snprintf(doc->consignee, sizeof(doc->consignee), "%s", edited->consignee);
  snprintf(doc->supply_date, sizeof(doc->supply_date), "%s", edited->supply_date);
  snprintf(doc->tax_date, sizeof(doc->tax_date), "%s", edited->tax_date);
  snprintf(doc->due_date, sizeof(doc->due_date), "%s", edited->due_date);
  snprintf(doc->supply_kind, sizeof(doc->supply_kind), "%s", edited->supply_kind);
  snprintf(doc->tax_scheme, sizeof(doc->tax_scheme), "%s", edited->tax_scheme);
  snprintf(doc->shipment_reference, sizeof(doc->shipment_reference), "%s", edited->shipment_reference);
  snprintf(doc->payment_reference, sizeof(doc->payment_reference), "%s", edited->payment_reference);
  snprintf(doc->advance_invoice_refs, sizeof(doc->advance_invoice_refs), "%s", edited->advance_invoice_refs);
  snprintf(doc->contract_reference, sizeof(doc->contract_reference), "%s", edited->contract_reference);
  snprintf(doc->discount_terms, sizeof(doc->discount_terms), "%s", edited->discount_terms);
  snprintf(doc->legal_note, sizeof(doc->legal_note), "%s", edited->legal_note);
  ledger_fill_payroll(database, g_ledger->cfg, doc_id);
  window_t *lines = get_window_item(win, ID_PAYROLL_LINES);
  send_message(lines, tvRefresh, 0, NULL);
  send_message(win, evCommand, MAKEDWORD(ID_PAYROLL_LINES, tvnChanged), lines);
  return true;
}

// The caption names the document as 1C does: "Sale RT-0001 dated 10.03.2003".
static bool document_caption(const db_document_t *doc, char *out, size_t out_sz) {
  const db_doc_type_t *type = document_type(doc);
  char date[16] = "";
  if (!type || !doc->number[0]) return false;
  ui_format_date(doc->date, date, sizeof(date));
  snprintf(out, out_sz, ui_tr("%s %s dated %s"), type->name, doc->number, date);
  return true;
}

static void ledger_cloud_scope_notice(void) {
  message_box(g_ledger->main_win,
      ui_tr("This action is unavailable in cloud books. See Cloud accounting in Help for supported workflows."),
      ui_tr("Cloud book"), MB_OK);
}

bool ledger_document_type_allowed(const db_doc_type_t *type) {
  return !ledger_cloud_active() ||
    (type && !strcmp(type->form, "document") && type->exact_money && type->vat_book);
}

static bool document_action_allowed(const db_doc_type_t *type) {
  if (ledger_document_type_allowed(type)) return true;
  ledger_cloud_scope_notice();
  return false;
}

// The goods form previews the entries posting will write. They are written in
// the form's own editing context from what the form shows, so the books change
// only when the document is saved.
static void preview_entries(window_t *win) {
  database_t *database = db_dialog_database(win);
  int doc_id = db_dialog_record_id(win);
  db_document_t *doc = database ? (db_document_t *)send_db_message(database, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)doc_id) : NULL;
  db_document_t *edited = db_dialog_record(win);
  if (!doc || !edited) return;
  dialog_pull(win, edited, ledger_document_form.bindings, ledger_document_form.binding_count);
  doc->doc_type_id = edited->doc_type_id;
  doc->counterparty_id = edited->counterparty_id;
  doc->currency_id = edited->currency_id;
  doc->rate = edited->rate;
  snprintf(doc->date, sizeof(doc->date), "%s", edited->date);
  snprintf(doc->shipper, sizeof(doc->shipper), "%s", edited->shipper);
  snprintf(doc->consignee, sizeof(doc->consignee), "%s", edited->consignee);
  snprintf(doc->supply_date, sizeof(doc->supply_date), "%s", edited->supply_date);
  snprintf(doc->tax_date, sizeof(doc->tax_date), "%s", edited->tax_date);
  snprintf(doc->due_date, sizeof(doc->due_date), "%s", edited->due_date);
  snprintf(doc->supply_kind, sizeof(doc->supply_kind), "%s", edited->supply_kind);
  snprintf(doc->tax_scheme, sizeof(doc->tax_scheme), "%s", edited->tax_scheme);
  snprintf(doc->shipment_reference, sizeof(doc->shipment_reference), "%s", edited->shipment_reference);
  snprintf(doc->payment_reference, sizeof(doc->payment_reference), "%s", edited->payment_reference);
  snprintf(doc->advance_invoice_refs, sizeof(doc->advance_invoice_refs), "%s", edited->advance_invoice_refs);
  snprintf(doc->contract_reference, sizeof(doc->contract_reference), "%s", edited->contract_reference);
  snprintf(doc->discount_terms, sizeof(doc->discount_terms), "%s", edited->discount_terms);
  snprintf(doc->legal_note, sizeof(doc->legal_note), "%s", edited->legal_note);
  snprintf(doc->comment, sizeof(doc->comment), "%s", edited->comment);
  ledger_preview_entries(database, g_ledger->cfg, doc_id);
  send_message(get_window_item(win, ID_DOCUMENT_POSTINGS), tvRefresh, 0, NULL);
}

// The heading names the document; the badge says whether the books hold it.
// Saving keeps that state.
static void show_document_state(window_t *win) {
  const db_document_t *doc = db_dialog_record(win);
  window_t *badge = get_window_item(win, ID_DOCUMENT_STATE), *caption = get_window_item(win, ID_DOCUMENT_CAPTION);
  char title[256];
  if (!doc || !badge || !caption) return;
  bool named = document_caption(doc, title, sizeof(title));
  set_window_title(caption, named ? title : ui_tr("New Document"));
  if (named) set_window_title(win, title);
  set_window_title(badge, doc->posted ? ui_tr("Posted") : ui_tr("Not posted"));
  send_message(badge, bdSetColor, doc->posted ? brTextSuccess : brTextWarning, NULL);
  send_message(badge, btnSetIconName, 0, doc->posted ? "ledger-doc-posted" : "ledger-doc-draft");
  // Settlement comes from the books, so a sale shows whether its customer has paid.
  window_t *payment = get_window_item(win, ID_DOCUMENT_PAYMENT);
  double due = 0, paid = 0;
  bool settles = payment && ledger_document_settlement(g_ledger->ib, g_ledger->cfg, db_dialog_record_id(win), &due, &paid);
  if (payment) show_window(payment, settles);
  if (settles) {
    set_window_title(payment, paid >= due ? ui_tr("Paid") : paid > 0 ? ui_tr("Partly paid") : ui_tr("Not paid"));
    send_message(payment, bdSetColor, paid >= due ? brTextInfo : paid > 0 ? brTextWarning : brTextSecondary, NULL);
  }
  window_t *source = get_window_item(win, ID_DOCUMENT_SUPPLIER_ORIGINAL);
  const db_doc_type_t *kind = document_type(doc);
  if(source)show_window(source,kind&&!strcmp(kind->code,"consultancy_purchase")&&
      db_schema_table_named(g_ledger->ib->schema,"supplier_originals"));
  window_layout_sync(caption->parent);
}

// Post and Close, and Post, save the document as posted; Save keeps its state.
static void save_document(window_t *win, bool post, bool close) {
  db_document_t *edited = db_dialog_record(win);
  if (!edited) return;
  if (post) edited->posted = true;
  db_form_save(win, close);
}

typedef struct { int document_type; } print_picker_t;

static result_t print_picker_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  switch (msg) {
    case evCreate: {
      const print_picker_t *picker = lparam;
      if(!picker->document_type){
        set_window_item_text(win,ID_SELECT_PRINT_FORM_HINT,"%s",ui_tr("Choose an internal report to export for the selected period."));
        set_window_item_text(win,ID_SELECT_PRINT_FORM_PRINT,"%s",ui_tr("Export"));
      }
      send_message(get_window_item(win, ID_SELECT_PRINT_FORM_FORMS), tvSetFilter,
        (uint32_t)ledger_field(g_ledger->cfg, TABLE_PRINT_FORMS, "doc_type_id"), (void *)(intptr_t)picker->document_type);
      return true;
    }
    case evCommand:
      if (LOWORD(wparam) == ID_SELECT_PRINT_FORM_PRINT && HIWORD(wparam) == btnClicked) {
        const db_print_form_t *form = (const db_print_form_t *)send_message(get_window_item(win, ID_SELECT_PRINT_FORM_FORMS), tvGetSelectedRecord, 0, NULL);
        if (form) end_dialog(win, (uint32_t)form->id);
        return true;
      }
      if (LOWORD(wparam) == ID_SELECT_PRINT_FORM_CANCEL && HIWORD(wparam) == btnClicked) { end_dialog(win, 0); return true; }
      return false;
    case evClose: end_dialog(win, 0); return true;
    case evPaint: case evDestroy: return false;
    default: return false;
  }
}

static bool choose_document_output(window_t *parent,int doc_id,int *selected) {
  const db_document_t *doc=find_document(doc_id);
  if(!doc)return false;
  result_node_t *forms=(void*)send_db_message(g_ledger->cfg,dbFetch,
    MAKEDWORD(TABLE_PRINT_FORMS,ledger_field(g_ledger->cfg,TABLE_PRINT_FORMS,"doc_type_id")),(void*)(intptr_t)doc->doc_type_id);
  int count=count_result_list(forms);*selected=forms?(*(db_print_form_t**)forms->data)->id:0;
  free_result_list(forms);
  if(!count){message_box(parent,ui_tr("The configuration defines no print forms for this document type."),ui_tr("Print"),MB_OK);return false;}
  int required=ledger_required_output(doc);
  if(required<0){message_box(parent,ui_tr("Ambiguous invoice output policy."),ui_tr("Print"),MB_OK);return false;}
  if(required)*selected=required;
  else if(count>1){
    print_picker_t picker={doc->doc_type_id};
    *selected=(int)show_dialog_from_form(&ledger_select_print_form_form,NULL,parent,print_picker_proc,&picker);
  }
  return *selected!=0;
}
static bool output_path(window_t *parent,const char *name,char path[LEDGER_PATH_MAX]) {
  snprintf(path,LEDGER_PATH_MAX,"%s",name);
  for(char *p=path;*p;p++)if((unsigned char)*p<32||strchr("/\\:\"<>|?*",*p))*p='_';
  char filter[128];snprintf(filter,sizeof(filter),"%s%c*.*%c",ui_tr("All Files"),0,0);
  openfilename_t ofn={.lStructSize=sizeof(ofn),.hwndOwner=parent,.lpstrFile=path,.nMaxFile=LEDGER_PATH_MAX,
    .lpstrFilter=filter,.Flags=OFN_PATHMUSTEXIST|OFN_NOREPLACE};
  return get_save_filename(&ofn) && ledger_authorize_atomic_path(parent,path,false);
}
static void export_original(window_t *parent,const db_issued_original_t *a) {
  char path[LEDGER_PATH_MAX],report[512];
  snprintf(report,sizeof(report),ui_tr("Issued original: %s\nIssued at: %s\nChoose a new file to export the exact retained bytes."),a->form_name,a->issued_utc);
  if(message_box(parent,report,ui_tr("Export Issued Original"),MB_OKCANCEL)!=IDOK)return;
  if(!output_path(parent,a->filename,path))return;
  bool ok=ledger_original_export(g_ledger->ib,a->id,path);
  message_box(parent,ui_tr(ok?"Original exported. The book has not changed.":"The original could not be exported. Check its integrity and choose an unused filename."),
    ui_tr("Export Issued Original"),MB_OK);
}
static void original_document(window_t *parent,int doc_id) {
  db_issued_original_t a;
  int original=ledger_original_find(g_ledger->ib,doc_id,&a);
  if(original>0){export_original(parent,&a);return;}
  if(original<0){message_box(parent,ui_tr("The issued original could not be read."),ui_tr("Issued Original"),MB_OK);return;}
  if(ledger_cloud_active()){
    message_box(parent,ui_tr("New original issuance is not yet available for cloud books."),ui_tr("Issued Original"),MB_OK);
    return;
  }
  const db_document_t *stored=find_document(doc_id);
  if(!stored||!stored->posted){message_box(parent,ui_tr("Post and save the document before issuing an original."),ui_tr("Issue Original"),MB_OK);return;}
  int selected;
  if(!choose_document_output(parent,doc_id,&selected))return;
  if(message_box(parent,ui_tr("Issue this form once and retain the exact bytes in the book? The issued document cannot be edited or unposted; corrections use a reversal. Exporting a copy is separate."),ui_tr("Issue Original"),MB_YESNO)!=IDYES)return;
  char error[1024]="";
  if(!ledger_original_issue(doc_id,selected,&a,error,sizeof(error))){
    message_box(parent,error[0]?error:ui_tr("The original could not be issued."),ui_tr("Issue Original"),MB_OK);return;
  }
  export_original(parent,&a);
}
static void print_document(window_t *parent,int doc_id) {
  db_issued_original_t a;int original=ledger_original_find(g_ledger->ib,doc_id,&a);
  if(original>0){export_original(parent,&a);return;}
  if(original<0){message_box(parent,ui_tr("The issued original could not be read."),ui_tr("Print"),MB_OK);return;}
  int selected;
  if(!choose_document_output(parent,doc_id,&selected))return;
  char report[2048]="";int written=0;
  if(g_ledger->data_dir[0])written=ledger_print_form(doc_id,selected,report,sizeof(report));
  else{
    const db_print_form_t *form=(const void*)send_db_message(g_ledger->cfg,dbFind,TABLE_PRINT_FORMS,(void*)(intptr_t)selected);
    const db_document_t *doc=find_document(doc_id);
    if(!form||!doc)return;
    char name[256],path[LEDGER_PATH_MAX];
    snprintf(name,sizeof(name),"preview-%s-%s",doc->number,form->template);
    if(!output_path(parent,name,path))return;
    written=ledger_preview_form_to(doc_id,selected,path,report,sizeof(report));
    if(written)snprintf(report,sizeof(report),"%s",ui_tr("Preview saved. It has not been issued."));
  }
  message_box(parent,report[0]?report:ui_tr("The print form could not be completed. No incomplete file was published."),
    written?ui_tr("Print Forms Written"):ui_tr("Print"),MB_OK);
}

// Received source, never issued by Ledger. Read the selected file once, display
// its exact digest and identity, then commit that same in-memory buffer.
static void supplier_original_action(window_t *win,int doc_id){
  database_t *ib=g_ledger->ib;
  db_supplier_original_t source;
  int prior=ledger_supplier_original_find(ib,doc_id,&source);
  char title[128],message[1024],path[LEDGER_PATH_MAX]="";
  snprintf(title,sizeof(title),"%s",ui_tr("Supplier Source"));
  if(prior<0){message_box(win,ui_tr("Retained source could not be read."),title,MB_OK);return;}
  if(prior>0){
    snprintf(message,sizeof(message),"Supplier: %s (%s)\nOriginal invoice: %s\nDate: %s\nRecorded SHA-256: %s\n\nExport the retained original bytes to a new file?",
      source.supplier_name,source.supplier_vat,source.source_number,source.issue_date,source.sha256);
    if(message_box(win,message,title,MB_YESNO)!=IDYES)return;
    if(output_path(win,"supplier-original.xml",path))
      message_box(win,ui_tr(ledger_supplier_export(ib,prior,path)?"Supplier original exported.":"The source could not be exported. Check its integrity and choose an unused filename."),title,MB_OK);
    return;
  }
  const db_document_t *d=find_document(doc_id);
  if(!d||!d->posted||!d->exact_money){message_box(win,ui_tr("Post and save the exact supplier purchase before attaching its source."),title,MB_OK);return;}
  const char filters[]="Supplier UBL XML (*.xml)\0*.xml\0";
  openfilename_t file={.lStructSize=sizeof(file),.hwndOwner=win,.lpstrFile=path,.nMaxFile=sizeof(path),.lpstrFilter=filters,.Flags=OFN_FILEMUSTEXIST};
  if(!get_open_filename(&file))return;
  enum { LIMIT=1024*1024 };
  unsigned char *bytes=malloc(LIMIT+1);
  FILE *f=bytes?fopen(path,"rb"):NULL;
  size_t size=f?fread(bytes,1,LIMIT+1,f):0;
  bool read_ok=f&&!ferror(f)&&size>0&&size<=LIMIT;
  if(f)fclose(f);
  if(!read_ok||!ledger_supplier_review(ib,g_ledger->cfg,doc_id,bytes,size,&source)){
    free(bytes);message_box(win,ui_tr("The source is unsupported, duplicated or differs from the exact posted invoice. No evidence was retained."),title,MB_OK);return;
  }
  char net[64],tax[64],gross[64];
  ui_format_number(d->amount,2,net,sizeof(net));ui_format_number(d->vat,2,tax,sizeof(tax));ui_format_number(d->total,2,gross,sizeof(gross));
  snprintf(message,sizeof(message),
    "Supplier: %s (%s)\nBuyer: %s (%s)\nOriginal invoice: %s\nDate: %s; Due: %s\nNet: EUR %s; VAT: %s; Gross: %s\nSHA-256: %s\n\nThe supplied file matches the recorded exact amounts and parties. Verify its origin yourself. Retain the selected bytes permanently?",
    source.supplier_name,source.supplier_vat,source.buyer_name,source.buyer_vat,source.source_number,source.issue_date,source.due_date,net,tax,gross,source.sha256);
  if(message_box(win,message,title,MB_YESNO)==IDYES){
    bool ok=ledger_supplier_retain(ib,g_ledger->cfg,doc_id,bytes,size,&source);
    message_box(win,ui_tr(ok?"Supplier original retained. No accounting entries changed.":"The archive could not be confirmed. Reopen the book before retrying."),title,MB_OK);
  }
  free(bytes);
}

static result_t document_hook(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  switch (msg) {
    case evCreate:
      preview_entries(win);
      db_edit_context_mark_clean(db_dialog_database(win));  // opening is not an edit
      show_document_state(win);
      return true;
    case evCommand: {
      uint16_t code = HIWORD(wparam);
      window_t *src = (window_t *)lparam;
      if (code == cbSelectionChange && LOWORD(wparam) == ID_DOCUMENT_DOC_TYPE && src && ledger_cloud_active()) {
        db_document_t candidate = { .doc_type_id = (int)send_message(src, cbGetCurrentValue, 0, NULL) };
        if (!document_action_allowed(document_type(&candidate))) {
          const db_document_t *prior = db_dialog_record(win);
          if (prior) send_message(src, cbSetCurrentValue, (uint32_t)prior->doc_type_id, NULL);
          return true;
        }
      }
      if ((code == tvnChanged && LOWORD(wparam) == ID_DOCUMENT_LINES) || code == cbSelectionChange) {
        preview_entries(win);
        return true;
      }
      if (code == edUpdate) return true;  // Enter in a field does not close the document
      if (code != btnClicked || !src) return false;
      switch (src->id) {
        case ID_DOCUMENT_POST_CLOSE: save_document(win, true, true);   return true;
        case ID_DOCUMENT_POST:       save_document(win, true, false);  return true;
        case ID_DOCUMENT_SAVE:       save_document(win, false, false); return true;
        case ID_DOCUMENT_ENTRIES_TOGGLE: {  // Dr/Cr: the entries pane, as 1C's button shows them
          window_t *pane = get_window_item(win, ID_DOCUMENT_POSTINGS_PANE);
          if (!pane) return true;
          show_window(pane, !window_is_visible(pane));
          window_layout_sync(pane->parent);
          return true;
        }
        case ID_DOCUMENT_PRINT: {
          int doc_id = db_dialog_record_id(win);
          // A posted exact document is immutable; its saved record is the
          // source, not a non-persisted edit in a modeless window.
          const db_document_t *stored=find_document(doc_id);
          if ((stored&&stored->posted)||db_form_save(win,false))print_document(win,doc_id);
          return true;
        }
        case ID_DOCUMENT_SUPPLIER_ORIGINAL:
          supplier_original_action(win,db_dialog_record_id(win));return true;
        case ID_DOCUMENT_ORIGINAL: {
          int doc_id=db_dialog_record_id(win);
          original_document(win,doc_id);
          return true;
        }
      }
      return false;
    }
    default:
      return false;
  }
}

typedef struct {
  const ledger_bank_choice_t *choices;
  int count;
  db_bank_allocation_t row;
} bank_allocation_picker_t;

static result_t bank_allocation_picker(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  if (msg == evCreate) {
    bank_allocation_picker_t *picker = lparam;
    win->userdata = picker;
    window_t *invoice = get_window_item(win, ID_BANK_ALLOCATION_INVOICE);
    window_t *amount = get_window_item(win, ID_BANK_ALLOCATION_AMOUNT);
    int selected = 0;
    send_message(invoice, cbAddString, 0, (void *)ui_tr("Choose an invoice"));
    for (int i = 0; i < picker->count; ++i) {
      const ledger_bank_choice_t *choice = &picker->choices[i];
      char text[sizeof(combobox_string_t)];
      snprintf(text, sizeof(text), "%.16s / %.10s / %" PRId64 ".%02" PRId64 " (#%d)",
        choice->number, choice->date, choice->open_minor / 100, choice->open_minor % 100,
        choice->invoice_id);
      send_message(invoice, cbAddString, 0, text);
      if (choice->invoice_id == picker->row.invoice_id) selected = i + 1;
    }
    send_message(invoice, cbSetCurrentSelection, (uint32_t)selected, NULL);
    if (picker->row.amount[0]) send_message(amount, edSetText, 0, picker->row.amount);
    return true;
  }
  if (msg != evCommand) return false;
  int control = LOWORD(wparam), notification = HIWORD(wparam);
  if (notification == btnClicked && control == ID_BANK_ALLOCATION_CANCEL) {
    end_dialog(win, 0);
    return true;
  }
  if (!((notification == btnClicked && control == ID_BANK_ALLOCATION_OK) || notification == edUpdate)) return false;
  bank_allocation_picker_t *picker = win->userdata;
  window_t *invoice = get_window_item(win, ID_BANK_ALLOCATION_INVOICE);
  window_t *amount = get_window_item(win, ID_BANK_ALLOCATION_AMOUNT);
  int selected = -1;
  send_message(invoice, cbGetCurrentSelection, 0, &selected);
  selected--; // slot zero is a prompt, never a document
  char text[sizeof(picker->row.amount)] = "";
  size_t typed = (size_t)send_message(amount, edGetText, 0, NULL);
  if (typed < sizeof(text)) send_message(amount, edGetText, sizeof(text), text);
  int64_t minor;
  if (selected < 0 || selected >= picker->count || typed >= sizeof(text) ||
      !money_parse_decimal(text, 2, &minor) || minor <= 0 ||
      minor > picker->choices[selected].limit_minor) {
    message_box(win, ui_tr("Choose an eligible invoice and an amount within its open balance and the unallocated payment."),
      ui_tr("Invoice Allocation"), MB_OK);
    return true;
  }
  picker->row.invoice_id = picker->choices[selected].invoice_id;
  snprintf(picker->row.amount, sizeof(picker->row.amount), "%s", text);
  end_dialog(win, 1);
  return true;
}

static result_t bank_payment_hook(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  if (msg != evCommand || HIWORD(wparam) != btnClicked || !lparam) return false;
  int id = ((window_t *)lparam)->id;
  if (id != ID_BANK_PAYMENT_ADD && id != ID_BANK_PAYMENT_EDIT) return false;
  window_t *allocations = get_window_item(win, ID_BANK_PAYMENT_ALLOCATIONS);
  database_t *ib = db_dialog_database(win);
  const db_document_t *stored = db_dialog_record(win);
  if (!ib || !stored || stored->posted) return true;
  db_document_t payment = *stored;
  dialog_pull(win, &payment, ledger_bank_payment_form.bindings, ledger_bank_payment_form.binding_count);
  bank_allocation_picker_t picker = { .row = { .document_id = db_dialog_record_id(win) } };
  if (id == ID_BANK_PAYMENT_EDIT) {
    const db_bank_allocation_t *active = (void *)send_message(allocations, tvGetSelectedRecord, 0, NULL);
    if (!active || active->document_id != picker.row.document_id) return true;
    picker.row = *active;
  }
  ledger_bank_choice_t choices[MAX_COMBOBOX_STRINGS - 1];
  const char *reason = NULL;
  picker.count = ledger_bank_choices(ib, g_ledger->cfg, &payment, picker.row.id, choices, ARRAY_LEN(choices), &reason);
  picker.choices = choices;
  if (picker.count <= 0) {
    message_box(win, ui_tr(reason ? reason : "No eligible open invoices match this counterparty, direction and booking date."),
      ui_tr("Invoice Allocation"), MB_OK);
    return true;
  }
  if (!show_dialog_from_form(&ledger_bank_allocation_form, NULL, win, bank_allocation_picker, &picker)) return true;
  if (!send_db_message(ib, picker.row.id ? dbUpdate : dbInsert, TABLE_BANK_ALLOCATIONS, &picker.row)) {
    message_box(win, ui_tr("Unable to save the allocation."), ui_tr("Invoice Allocation"), MB_OK);
    return true;
  }
  send_message(allocations, tvRefresh, 0, NULL);
  send_message(win, evCommand, MAKEDWORD(ID_BANK_PAYMENT_ALLOCATIONS, tvnChanged), allocations);
  return true;
}

// Each form of document type has its dialog.
static const struct { const char *form; const form_def_t *def; winproc_t hook; const char *title, *new_title; } kDocumentForms[] = {
  { "document",  &ledger_document_form,       document_hook, "Document",        "New Document" },
  { "bank_payment", &ledger_bank_payment_form, bank_payment_hook,    "Bank Payment",    "Record Bank Payment" },
  { "operation", &ledger_operation_form,      NULL,         "Manual Operation", "New Manual Operation" },
  { "payroll",   &ledger_payroll_form,        payroll_hook, "Payroll",          "New Payroll Document" },
  { "assets",    &ledger_asset_document_form, NULL,         "Put into Service", "Put Assets into Service" },
  { "closing",   &ledger_closing_form,        NULL,         "Close Month",      "Close Month" },
};

static size_t document_form(const db_doc_type_t *type) {
  for (size_t i = 0; type && i < ARRAY_LEN(kDocumentForms); i++) if (!strcmp(type->form, kDocumentForms[i].form)) return i;
  return 0;
}

// These actions require tables or edits to history unavailable in cloud books.
// Menus, keyboard shortcuts and direct form launches must agree before the
// user enters any data, including when a home-page link opens the form.
static bool ledger_local_accounting_command(uint16_t id) {
  switch (id) {
    case ID_DOC_NEW_BANK_PAYMENT: case ID_DOC_NEW_OPERATION:
    case ID_DOC_NEW_ASSETS: case ID_DOC_NEW_PAYROLL: case ID_DOC_CLOSE_MONTH:
    case ID_DOC_REVERSE: case ID_DOC_UNPOST: case ID_REPORT_RECALC:
      return true;
    default: return false;
  }
}

static result_t imported_document_hook(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  if (msg != evCreate) return false;
  const db_document_t *doc = db_dialog_record(win);
  if (!doc) return false;
  char caption[256];
  if (document_caption(doc, caption, sizeof(caption)))
    set_window_title(get_window_item(win, ID_IMPORTED_DOCUMENT_CAPTION), caption);
  const char *state = !strcmp(doc->source_posted_state, "posted") ? ui_tr("Posted in 1C") :
    !strcmp(doc->source_posted_state, "unposted") ? ui_tr("Unposted in 1C") : ui_tr("Imported from 1C");
  set_window_title(get_window_item(win, ID_IMPORTED_DOCUMENT_SOURCE_STATE), state);
  static const struct { uint32_t id; const char *field; } values[] = {
    { ID_IMPORTED_DOCUMENT_COUNTERPARTY, "counterparty.name" },
    { ID_IMPORTED_DOCUMENT_CONTRACT, "contract.name" },
    { ID_IMPORTED_DOCUMENT_WAREHOUSE, "warehouse.name" },
    { ID_IMPORTED_DOCUMENT_BANK_ACCOUNT, "bank_account.number" },
  };
  for (size_t i = 0; i < ARRAY_LEN(values); i++) {
    char value[256] = "";
    db_get_field_text(db_dialog_database(win), TABLE_DOCUMENTS, doc, values[i].field, value, sizeof(value));
    set_window_title(get_window_item(win, values[i].id), value);
  }
  return true;
}

// OK in a document dialog saves and posts it.
static void after_save(int doc_id) {
  if (doc_id && ledger_cloud_active() && !document_action_allowed(document_type(find_document(doc_id)))) return;
  if (doc_id && !ledger_post(g_ledger->ib, g_ledger->cfg, doc_id))
    message_box(g_ledger->main_win, ui_tr(!strcmp(g_ledger->ib->error, LEDGER_MISSING_GOODS_BASIS) ?
        LEDGER_MISSING_GOODS_BASIS : !strcmp(g_ledger->ib->error, LEDGER_EXACT_PAYMENT_UNSUPPORTED) ?
        LEDGER_EXACT_PAYMENT_UNSUPPORTED : !strcmp(g_ledger->ib->error, LEDGER_EXACT_PAYMENT_INVALID) ?
        LEDGER_EXACT_PAYMENT_INVALID : !strcmp(g_ledger->ib->error, LEDGER_EXACT_PAYMENT_DUPLICATE) ?
        LEDGER_EXACT_PAYMENT_DUPLICATE : !strcmp(g_ledger->ib->error, LEDGER_EXACT_PAYMENT_AMBIGUOUS) ?
        LEDGER_EXACT_PAYMENT_AMBIGUOUS : "Posting failed. Previous accounting entries were restored. Check the configuration and document."),
        ui_tr("Posting Failed"), MB_OK);
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
  ledger_refresh_views();
  ledger_assistant_books_changed();
}

// The goods form also saves drafts: a document saved unposted leaves the books.
static void document_saved(int doc_id, void *userdata) {
  (void)userdata;
  const db_document_t *doc = find_document(doc_id);
  const db_doc_type_t *type = document_type(doc);
  if (doc && type && !strcmp(type->form, "document") && !doc->posted) {
    ledger_unpost(g_ledger->ib, g_ledger->cfg, doc_id);
    after_save(0);
    return;
  }
  after_save(doc_id);
}

static void edit_document(int doc_id) {
  const db_document_t *doc = find_document(doc_id);
  const db_doc_type_t *type = document_type(doc);
  if (!ledger_document_imported(doc) && !document_action_allowed(type)) return;
  size_t f = document_form(type);
  char title[256];
  if (!doc || !document_caption(doc, title, sizeof(title))) snprintf(title, sizeof(title), "%s", ui_tr(kDocumentForms[f].title));
  bool imported = ledger_document_imported(doc);
  db_dialog_opts_t opts = { .hook = imported ? imported_document_hook : kDocumentForms[f].hook };
  db_form_open(imported ? &ledger_imported_document_form : kDocumentForms[f].def, title,
              view(ID_MAIN_WINDOW_DOCUMENTS_CLIENT), doc_id, &opts, imported ? NULL : document_saved, NULL);
}

// A named record, for trusted Lua add-ons. Opening never creates a record.
bool ledger_open_record(const char *table, int id) {
  if (!g_ledger || !g_ledger->main_win || id <= 0) return false;
  if (!strcmp(table, "documents")) {
    if (!find_document(id)) return false;
    edit_document(id);
    return true;
  }
  const form_def_t *form = NULL;
  int table_id = 0;
  if (!strcmp(table, "counterparties")) { form = &ledger_counterparty_form; table_id = TABLE_COUNTERPARTIES; }
  else if (!strcmp(table, "items")) { form = &ledger_item_form; table_id = TABLE_ITEMS; }
  else return false;
  if (!send_db_message(g_ledger->ib, dbFind, MAKEDWORD(table_id, 0), (void *)(intptr_t)id)) return false;
  if (show_db_dialog(form, NULL, g_ledger->main_win, id)) ledger_refresh_views();
  return true;
}

// New documents start as the selected document's type, or the first type of
// the wanted form in the configuration.
static int first_doc_type(const char *form) {
  int id = 0;
  result_node_t *types = (result_node_t *)send_db_message(g_ledger->cfg, dbFetch, MAKEDWORD(TABLE_DOC_TYPES, 0), NULL);
  for (result_node_t *n = types; n && !id; n = n->next) {
    db_doc_type_t *t = *(db_doc_type_t **)n->data;
    if (!strcmp(t->form, form)) id = t->id;
  }
  free_result_list(types);
  return id;
}

// The document is created by its dialog, inside the dialog's editing context:
// Cancel leaves no trace. date (ISO) may be empty.
static void new_document_of(int type_id, const char *date) {
  const db_doc_type_t *type = document_type(&(db_document_t){ .doc_type_id = type_id });
  if (!document_action_allowed(type)) return;
  if (type && !strcmp(type->form, "bank_payment") &&
      !db_schema_table(g_ledger->ib->schema, TABLE_BANK_ALLOCATIONS)) {
    message_box(g_ledger->main_win, ui_tr("Exact bank payments require a local book."), ui_tr("Bank Payment"), MB_OK);
    return;
  }
  char defaults[64];
  snprintf(defaults, sizeof(defaults), "doc_type_id=%d%s%s", type_id, date && date[0] ? ";date=" : "", date ? date : "");
  size_t f = document_form(type);
  db_dialog_opts_t opts = { .hook = kDocumentForms[f].hook, .defaults = defaults };
  db_form_open(kDocumentForms[f].def, ui_tr(kDocumentForms[f].new_title), view(ID_MAIN_WINDOW_DOCUMENTS_CLIENT), 0, &opts, document_saved, NULL);
}

static void open_account_card(int account_id) {
  db_report_setting_t *rs = ledger_report_settings(g_ledger->ib, g_ledger->cfg);
  if (!account_id || !rs) return;
  db_report_setting_t selection=*rs;selection.account_id=account_id;
  if(!ledger_report_session_set(&selection))return;
  ledger_build_reports(g_ledger->ib,g_ledger->cfg);
  ledger_refresh_views();
  page_host_select(g_ledger->main_win, ID_VIEW_REPORTS);
  send_message(view(ID_REPORTS_PAGE_REPORT_TABS), tcSetSelection, 1, NULL);  // the card tab
}

// The account card of the account chosen on the current page: the selected
// account, or the debit account of the selected entry.
static void show_account_card(void) {
  window_t *page = window_active_page(g_ledger->main_win);
  db_entry_t *entry = page && get_window_item(page, ID_ENTRIES_PAGE_ENTRIES) ? selected(ID_ENTRIES_PAGE_ENTRIES) : NULL;
  db_account_t *account = entry ? NULL : selected(ID_ACCOUNTS_PAGE_ACCOUNTS);
  open_account_card(entry ? entry->debit_id : account ? account->id : 0);
}

// ── Home ────────────────────────────────────────────────────────────────────

// Posts every draft after saying which, as 1C's group reposting does.
static void post_drafts(void) {
  char list[1024] = "", line[160], date[16], total[48], text[1400];
  int count = 0;
  result_node_t *docs = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_DOCUMENTS, 0), NULL);
  for (result_node_t *n = docs; n; n = n->next) {
    const db_document_t *d = *(db_document_t **)n->data;
    if (d->posted || ledger_document_imported(d)) continue;
    if (ledger_cloud_active() && !document_action_allowed(document_type(d))) {
      free_result_list(docs);
      return;
    }
    ui_format_date(d->date, date, sizeof(date));
    snprintf(line, sizeof(line), "%s %s, %s\n", d->number, date, ui_format_number(d->total, 2, total, sizeof(total)));
    if (++count <= 12) { size_t used = strlen(list); snprintf(list + used, sizeof(list) - used, "%s", line); }
  }
  if (!count) { free_result_list(docs); return; }
  snprintf(text, sizeof(text), ui_tr("Post the documents that are not posted (%d)?\n\n%s"), count, list);
  if (message_box(g_ledger->main_win, text, ui_tr("Post Documents"), MB_YESNO) == IDYES) {
    int failed = 0;
    for (result_node_t *n = docs; n; n = n->next) {
      const db_document_t *d = *(db_document_t **)n->data;
      if (!d->posted && !ledger_document_imported(d) && !ledger_post(g_ledger->ib, g_ledger->cfg, d->id)) failed++;
    }
    after_save(0);
    if (failed) {
      snprintf(text, sizeof(text), ui_tr("Documents that could not be posted: %d. Open them to see why."), failed);
      message_box(g_ledger->main_win, text, ui_tr("Post Documents"), MB_OK);
    }
  }
  free_result_list(docs);
}

void ledger_home_perform(int row_id) {
  const db_home_row_t *row = (const db_home_row_t *)send_db_message(g_ledger->ib, dbFind, MAKEDWORD(TABLE_HOME_ROWS, 0), (void *)(intptr_t)row_id);
  if (!row) {
    fprintf(stderr, "[ledger] home: no row %d to settle\n", row_id);
    fflush(stderr);
    return;
  }
  if      (!strcmp(row->command, "post"))  post_drafts();
  else if (!strcmp(row->command, "close")) { int type = first_doc_type("closing"); if (type) new_document_of(type, row->date); }
  else if (!strcmp(row->command, "open") && row->document_id) edit_document(row->document_id);
  else if (!strcmp(row->command, "new") && row->doc_type_id)  new_document_of(row->doc_type_id, "");
  else if (!strcmp(row->command, "card") && row->account_id)  open_account_card(row->account_id);
  else if (!strcmp(row->command, "repost"))                    ledger_command(ID_REPORT_RECALC);
}

// A row of the home page was clicked: do what it offers.
static void home_activate(window_t *table) {
  if (table->id == ID_HOME_PAGE_RECENT) {
    db_recent_document_t *recent = (db_recent_document_t *)send_message(table, tvGetSelectedRecord, 0, NULL);
    if (recent) edit_document(recent->document_id);
    return;
  }
  db_home_row_t *row = (db_home_row_t *)send_message(table, tvGetSelectedRecord, 0, NULL);
  if (row) ledger_home_perform(row->id);
}

static bool is_home_table(uint32_t id) {
  return id == ID_HOME_PAGE_ATTENTION || id == ID_HOME_PAGE_MONEY || id == ID_HOME_PAGE_SETTLEMENTS ||
         id == ID_HOME_PAGE_CREATE || id == ID_HOME_PAGE_RECENT;
}

// The figures the tables cannot show: the money total, the count of tasks.
static void update_home(void) {
  window_t *total = view(ID_HOME_PAGE_MONEY_TOTAL), *count = view(ID_HOME_PAGE_ATTENTION_COUNT), *none = view(ID_HOME_PAGE_ATTENTION_NONE);
  if (!total) return;
  double money = 0;
  int tasks = 0;
  result_node_t *rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_HOME_ROWS, 0), NULL);
  for (result_node_t *n = rows; n; n = n->next) {
    const db_home_row_t *r = *(db_home_row_t **)n->data;
    if (r->card == 2) money += r->amount;
    if (r->card == 1) tasks++;
  }
  free_result_list(rows);
  char text[64];
  set_window_title(total, ui_format_number(money, 2, text, sizeof(text)));
  snprintf(text, sizeof(text), "%d", tasks);
  set_window_title(count, tasks ? text : "");
  set_window_title(none, tasks ? "" : ui_tr("The books are in order: nothing is waiting."));
  window_layout_sync(total->parent);
  window_layout_sync(count->parent);
}

// Catalog commands act on the page's TableView, which owns the row form.
static void catalog_action(uint32_t table_view, uint32_t action) {
  if (send_message(view(table_view), action, 0, NULL)) ledger_refresh_views();
}

static void select_configuration(void) {
  const db_configuration_t *c = ledger_pick_configuration(g_ledger->main_win);
  if (!c || !strcmp(c->code, g_ledger->configuration)) return;
  axSettingsSave("ledger_configuration", c->code, strlen(c->code) + 1);
  message_box(g_ledger->main_win, ui_tr("The selected configuration opens with its own infobase\n"
              "the next time Ledger starts."), ui_tr("Select Configuration"), MB_OK);
}

static void select_language(void) {
  db_choice_t choice = {0};
  result_node_t *all = (result_node_t *)send_db_message(g_ledger->catalog, dbFetch, MAKEDWORD(TABLE_LANGUAGES, 0), NULL);
  for (result_node_t *n = all; n; n = n->next) {
    db_language_t *l = *(db_language_t **)n->data;
    if (!strcmp(l->code, ui_get_language())) choice.language_id = l->id;
  }
  free_result_list(all);
  if (!show_ddx_dialog(&ledger_select_language_form, NULL, g_ledger->main_win, &choice)) return;
  db_language_t *l = (db_language_t *)send_db_message(g_ledger->catalog, dbFind,
    MAKEDWORD(TABLE_LANGUAGES, 0), (void *)(intptr_t)choice.language_id);
  if (!l || !strcmp(l->code, ui_get_language())) return;
  axSettingsSave("ledger_language", l->code, strlen(l->code) + 1);
  message_box(g_ledger->main_win, ui_tr("The new language applies the next time Ledger starts."),
              ui_tr("Language"), MB_OK);
}

// Writes the full import report beside the infobase; its path is shown to the user.
static bool save_stage_report(const ledger_stage_import_t *r, char *path, size_t sz) {
  if (!g_ledger->data_dir[0]) return false;
  snprintf(path, sz, "%s/import-1cd-report.txt", g_ledger->data_dir);
  char *text = malloc(65536);
  FILE *f = text ? fopen(path, "wb") : NULL;
  bool ok = f != NULL;
  if (ok) { size_t n = ledger_stage_report(r, text, 65536, false); ok = fwrite(text, 1, n, f) == n; }
  if (f) ok = fclose(f) == 0 && ok;
  free(text);
  return ok;
}

// A modal review never owns or changes either store. The caller retains the
// parsed document until this explicit decision and does not reopen the file.
typedef struct {
  const char *selected;
  ledger_import_format_t kind;
  ledger_import_summary_t summary;
} import_review_ui_t;
static result_t import_review_proc(window_t *w,uint32_t msg,uint32_t wp,void *arg){
  if(msg==evCreate){
    import_review_ui_t *ui=arg;
    const ledger_stage_header_t *h=&ui->summary.stage;
    const char *base=ui->selected;
    for(const char *p=base;*p;p++)if(*p=='/' || *p=='\\')base=p+1;
    const db_organization_t *org=(void *)send_db_message(g_ledger->ib,dbFind,MAKEDWORD(TABLE_ORGANIZATIONS,0),(void *)(intptr_t)1);
    set_window_item_text(w,ID_ONE_C_REVIEW_FILE,ui_tr("Selected file: %s"),base);
    set_window_item_text(w,ID_ONE_C_REVIEW_TARGET,ui_tr("Destination: %s • %s • %s"),org ? org->name : "",g_ledger->configuration,ledger_cloud_active() ? "Appwrite" : ui_tr("Offline file"));
    if(ui->kind==LEDGER_IMPORT_EXCHANGE){
      const char *version=strrchr(ui->summary.format,'/');
      set_window_item_text(w,ID_ONE_C_REVIEW_FORMAT,"EnterpriseData • %s",version ? version+1 : ui->summary.format);
      set_window_item_text(w,ID_ONE_C_REVIEW_COUNTS,ui_tr("Source: %d objects, including %d catalogs and %d documents."),ui->summary.objects,ui->summary.catalogs,ui->summary.documents);
      set_window_item_text(w,ID_ONE_C_REVIEW_DETAIL,"%s",ui_tr("Existing records are matched; unsupported objects are not posted."));
    }else{
      set_window_item_text(w,ID_ONE_C_REVIEW_FORMAT,ui_tr("1CD staging • %s %s"),h->config_name,h->config_version);
      set_window_item_text(w,ID_ONE_C_REVIEW_COUNTS,ui_tr("Source: %d accounts, %d catalog records, %d documents, %d movements."),h->accounts,h->records,h->documents,h->movements);
      set_window_item_text(w,ID_ONE_C_REVIEW_DETAIL,ui_tr("Declared source: %s • Tables outside export: %d"),h->source_file[0] ? h->source_file : ui_tr("(unknown)"),h->skipped);
    }
    return true;
  }
  if(msg==evClose){end_dialog(w,0);return true;}
  if(msg==evCommand && HIWORD(wp)==btnClicked && (LOWORD(wp)==ID_ONE_C_REVIEW_CANCEL || LOWORD(wp)==ID_ONE_C_REVIEW_COMMIT)){
    end_dialog(w,LOWORD(wp)==ID_ONE_C_REVIEW_COMMIT);return true;
  }
  return false;
}
static ledger_import_review_t *confirm_import(const char *parsed,const char *selected,ledger_import_format_t kind){
  import_review_ui_t ui={.selected=selected,.kind=kind};
  ledger_import_review_t *review=ledger_import_review_open(g_ledger->ib,g_ledger->cfg,parsed,kind,&ui.summary);
  if(!review){message_box(g_ledger->main_win,ui_tr("The file cannot be read as the selected 1C format."),ui_tr("Import from 1C"),MB_OK);return NULL;}
  if(!show_dialog_from_form(&ledger_one_c_review_form,NULL,g_ledger->main_win,import_review_proc,&ui)){
    ledger_import_review_close(review);return NULL;
  }
  return review;
}
static void import_stage_file(const char *path,const char *original,ledger_import_format_t kind) {
  ledger_import_review_t *review=confirm_import(path,original,kind);
  if(!review)return;
  ledger_stage_import_t *r = calloc(1, sizeof(*r));
  char text[1024], report[LEDGER_PATH_MAX + 16];
  if (!r){ledger_import_review_close(review);return;}
  bool ok=ledger_import_review_publish(g_ledger->ib,g_ledger->cfg,review,NULL,r);
  ledger_import_review_close(review);
  if(!ok){
    message_box(g_ledger->main_win, r->error, ui_tr("Import from 1C"), MB_OK);
    free(r); return;
  }
  after_save(0);
  ledger_update_status();
  size_t n = ledger_stage_report(r, text, sizeof(text), true);
  if (save_stage_report(r, report, sizeof(report)) && n + 1 < sizeof(text))
    snprintf(text + n, sizeof(text) - n, ui_tr("\n\nThe full report is in %s"), report);
  message_box(g_ledger->main_win, text, ui_tr("Import from 1C"), MB_OK);
  free(r);
}

typedef struct {
  ui_process_t *child;
  uint32_t timer;
  int exit_code;
} ledger_1cd_reader_t;

static result_t ledger_read_1cd_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  ledger_1cd_reader_t *reader = win->userdata;
  switch (msg) {
    case evCreate:
      reader = win->userdata = lparam;
      reader->timer = axSetTimer(win, 100, NULL, true);
      return reader->timer != 0;
    case evTimer:
      if (reader && wparam == reader->timer && ui_process_poll(reader->child, &reader->exit_code))
        end_dialog(win, 1);
      return true;
    case evCommand:
      if (LOWORD(wparam) != ID_READ_1CD_CANCEL || HIWORD(wparam) != btnClicked) return false;
      end_dialog(win, 0);
      return true;
    case evClose:
      end_dialog(win, 0);
      return true;
    case evDestroy:
      if (reader && reader->timer) axCancelTimer(reader->timer);
      return false;
    case evPaint: default: return false;
  }
}

static bool convert_1cd_to_stage(const char *stage_dir,const char *path_1cd, const char *manifest, char *stage_path, size_t stage_sz) {
  char script[LEDGER_PATH_MAX * 2];
  snprintf(script, sizeof(script), "%s/tools/inspect_1cd.py", g_ledger->share_dir);
  if (!axPathExists(script)) snprintf(script, sizeof(script), "%s/../tools/inspect_1cd.py", g_ledger->share_dir);
  if (!axPathExists(script)) {
    message_box(g_ledger->main_win, ui_tr("The 1CD conversion tool (inspect_1cd.py) could not be found."), ui_tr("Import from 1C"), MB_OK);
    return false;
  }
  static unsigned sequence;
#ifdef _WIN32
  const char *python = "python.exe";
  int pid = _getpid();
#else
  const char *python = "python3";
  int pid = (int)getpid();
#endif
  int length = snprintf(stage_path, stage_sz, "%s/.import-1cd-%d-%lld-%u.xml",
                        stage_dir, pid, (long long)time(NULL), ++sequence);
  if (length < 0 || (size_t)length >= stage_sz) {
    message_box(g_ledger->main_win, ui_tr("The import folder path is too long."), ui_tr("Import from 1C"), MB_OK);
    return false;
  }
  char log[LEDGER_PATH_MAX + 8], partial[LEDGER_PATH_MAX + 8];
  snprintf(log, sizeof(log), "%s.log", stage_path);
  snprintf(partial, sizeof(partial), "%s.tmp", stage_path);
  const char *argv[] = { python, "-I", "-B", script, "--diagnostics", log,
                         "--", path_1cd, "export-stage", "--output", stage_path,
                         manifest ? "--attachment-manifest" : NULL, manifest, NULL };
  ledger_1cd_reader_t reader = { .child = ui_process_start(argv), .exit_code = -1 };
  if (!reader.child) {
    message_box(g_ledger->main_win, ui_tr("Python 3 could not be started. Install Python 3 or import a prepared staging XML."),
                ui_tr("Import from 1C"), MB_OK);
    return false;
  }
  bool finished = show_dialog_from_form(&ledger_read_1cd_form, NULL, g_ledger->main_win, ledger_read_1cd_proc, &reader) != 0;
  ui_process_close(reader.child);
  bool converted = finished && reader.exit_code == 0;
  if (finished && !converted) {
    char error_text[2048] = "";
    FILE *fp = fopen(log, "rb");
    if (fp) {
      error_text[fread(error_text, 1, sizeof(error_text) - 1, fp)] = '\0';
      fclose(fp);
    }
    char msg[2560];
    snprintf(msg, sizeof(msg), "%s%s%s", ui_tr("The 1CD conversion failed."), error_text[0] ? "\n\n" : "", error_text);
    message_box(g_ledger->main_win, msg, ui_tr("Import from 1C"), MB_OK);
  }
  remove(log);
  remove(partial);
  if (!converted) remove(stage_path);
  return converted;
}

static bool pick_attachment_manifest(const char *stage_path, char *path, size_t size) {
  ledger_stage_header_t hdr;
  if (!ledger_stage_header(stage_path, &hdr) || !hdr.external_attachments) return false;
  char text[512], count[32], filters[256];
  snprintf(text, sizeof(text),
    ui_tr("External attachment records found: %s. Select a manifest for the copied files?"),
    ui_format_number(hdr.external_attachments, 0, count, sizeof(count)));
  if (message_box(g_ledger->main_win, text, ui_tr("Import from 1C"), MB_YESNO) != IDYES) return false;
  snprintf(filters, sizeof(filters), "%s%c*.json%c", ui_tr("Attachment manifests (*.json)"), 0, 0);
  openfilename_t ofn = { .lStructSize = sizeof(ofn), .hwndOwner = g_ledger->main_win,
    .lpstrFile = path, .nMaxFile = (uint32_t)size, .lpstrFilter = filters, .Flags = OFN_FILEMUSTEXIST };
  return get_open_filename(&ofn);
}

// Catalogs and opening balances from a 1C:Enterprise 8 exchange file, with a
// summary of what was added, found, and left out; a 1CD staging file; or a
// raw 1CD database converted to staging by inspect_1cd.py export-stage.
static void import_from_1c(ledger_import_format_t selected) {
  if(!ledger_import_allowed(g_ledger->cfg,selected))return;
  char path[LEDGER_PATH_MAX] = "", money_dr[32], money_cr[32], text[1024], filters[512];
  bool binary=(selected==LEDGER_IMPORT_ONECD);
  snprintf(filters,sizeof(filters),"%s%c%s%c",binary?ui_tr("1C infobases (*.1CD)"):ui_tr("1C XML files (*.xml)"),0,binary?"*.1cd":"*.xml",0);
  openfilename_t ofn = { .lStructSize = sizeof(ofn), .hwndOwner = g_ledger->main_win, .lpstrFile = path, .nMaxFile = sizeof(path),
                         .lpstrFilter = filters, .Flags = OFN_FILEMUSTEXIST };
  if (!get_open_filename(&ofn)) return;
  // .1CD database: convert to staging XML first, then import the XML.
  size_t plen = strlen(path);
  bool is_1cd = plen > 4 && path[plen-4] == '.' &&
    (path[plen-3] == '1') && (path[plen-2] == 'C' || path[plen-2] == 'c') &&
    (path[plen-1] == 'D' || path[plen-1] == 'd');
  // The XML document itself is checked once by the selected format's parser.
  if(is_1cd!=binary){message_box(g_ledger->main_win,ui_tr("This file does not match the selected import format."),ui_tr("Import from 1C"),MB_OK);return;}
  ledger_import_format_t kind=selected;
  if (is_1cd) {
    char stage_path[LEDGER_PATH_MAX], manifest[LEDGER_PATH_MAX] = "";
    const char *stage_dir=g_ledger->data_dir;
#ifndef _WIN32
    char private_tmp[]="/tmp/orion-ledger-1cd-XXXXXX";
    if(!stage_dir[0]){
      stage_dir=mkdtemp(private_tmp); // 0700, only during the explicit conversion
      if(!stage_dir){message_box(g_ledger->main_win,ui_tr("Cannot create private conversion workspace."),ui_tr("Import from 1C"),MB_OK);return;}
    }
#endif
    if (!convert_1cd_to_stage(stage_dir,path, NULL, stage_path, sizeof(stage_path))) goto conversion_done;
    if (pick_attachment_manifest(stage_path, manifest, sizeof(manifest))) {
      remove(stage_path);
      if (!convert_1cd_to_stage(stage_dir,path, manifest, stage_path, sizeof(stage_path))) goto conversion_done;
    }
    import_stage_file(stage_path,path,LEDGER_IMPORT_ONECD);
    remove(stage_path);
conversion_done:
#ifndef _WIN32
    if(stage_dir==private_tmp)rmdir(private_tmp);
#endif
    return;
  }
  if (kind==LEDGER_IMPORT_STAGE) { import_stage_file(path,path,LEDGER_IMPORT_STAGE); return; }
  ledger_import_review_t *review=confirm_import(path,path,kind);
  if(!review)return;
  ledger_import_t r={0};
  bool ok=ledger_import_review_publish(g_ledger->ib,g_ledger->cfg,review,&r,NULL);
  ledger_import_review_close(review);
  if(!ok){
    message_box(g_ledger->main_win, r.error, ui_tr("Import from 1C"), MB_OK);
    return;
  }
  after_save(0);
  ledger_update_status();
  ui_format_number(r.debit, 2, money_dr, sizeof(money_dr));
  ui_format_number(r.credit, 2, money_cr, sizeof(money_cr));
  int n = snprintf(text, sizeof(text), ui_tr("Counterparties: %d\nItems: %d\nEmployees: %d\nFixed assets: %d\nCurrencies: %d\n"
                                             "Already in the infobase: %d\nOpening entries: %d (debit %s, credit %s)"),
                   r.counterparties, r.items, r.employees, r.assets, r.currencies, r.matched, r.entries, money_dr, money_cr);
  if (r.balances_present && n > 0 && n < (int)sizeof(text))
    n += snprintf(text + n, sizeof(text) - (size_t)n, "\n\n%s", ui_tr("The balances in this exchange file were imported before and were not entered again."));
  if (r.skipped[0] && n > 0 && n < (int)sizeof(text))
    snprintf(text + n, sizeof(text) - (size_t)n, ui_tr("\n\nBalances the configuration has no account for, left out: %s"), r.skipped);
  message_box(g_ledger->main_win, text, ui_tr("Import from 1C"), MB_OK);
}

static bool ledger_ui_dirty(lua_State *L) { return send_db_message(g_ledger->ib, dbGetDirty, 0, NULL); }
static const char *ledger_ui_report_from(lua_State *L){const db_report_setting_t *p=ledger_report_settings(g_ledger->ib,g_ledger->cfg);return p?p->date_from:"";}
static const char *ledger_ui_report_to(lua_State *L){const db_report_setting_t *p=ledger_report_settings(g_ledger->ib,g_ledger->cfg);return p?p->date_to:"";}
static const char *ledger_ui_asof(lua_State *L) { return page_host_selection(g_ledger->main_win) == ID_VIEW_HOME ? ledger_home_asof() : ""; }
static void ledger_ui_status(lua_State *L, const char *text, const char *subtitle) {
  char demo_status[2048],demo_subtitle[512];
  if(g_ledger->demo_mode){
    snprintf(demo_status,sizeof(demo_status),"%s · %s",ui_tr("Cloud demo"),text);
    snprintf(demo_subtitle,sizeof(demo_subtitle),"%s · %s",ui_tr("Cloud demo"),subtitle);
    text=demo_status;subtitle=demo_subtitle;
  }
  send_message(g_ledger->main_win, evStatusBar, 0, (void *)text);
  update_home();
  window_t *page = window_active_page(g_ledger->main_win);
  set_window_title(g_ledger->main_win, page && page->title[0] ? page->title : ui_tr("Ledger"));
  set_window_subtitle(g_ledger->main_win, subtitle);
  send_message(g_ledger->main_win, tbEnableItem, ID_VIEW_BACK, (void *)(intptr_t)page_host_can_go(g_ledger->main_win, -1));
  send_message(g_ledger->main_win, tbEnableItem, ID_VIEW_FORWARD, (void *)(intptr_t)page_host_can_go(g_ledger->main_win, 1));
}
// Native capabilities retain window/storage ownership. Workflow lives in controller.lua.
static int ledger_ui_selected(lua_State *L, const char *name) {
  uint32_t id = !strcmp(name, "entries") ? ID_ENTRIES_PAGE_ENTRIES : !strcmp(name, "documents") ? ID_JOURNAL_PAGE_DOCUMENTS :
                !strcmp(name, "items") ? ID_ITEMS_PAGE_ITEMS : 0;
  if (!id) return luaL_error(L, "unknown selection '%s'", name);
  const int *record = selected(id);
  return record ? *record : 0;
}
static void ledger_ui_new_document(lua_State *L, int type, const char *date) { new_document_of(type, date); }
static void ledger_ui_edit_document(lua_State *L, int id) { if (id) edit_document(id); }
static void ledger_ui_print_document(lua_State *L, int id) { if (id) print_document(g_ledger->main_win, id); }
static void ledger_ui_original_document(lua_State *L, int id) { if (id) original_document(g_ledger->main_win,id); }
static void ledger_ui_changed(lua_State *L, int id) { after_save(id); }
static void ledger_ui_unpost(lua_State *L, int id) {
  if (ledger_cloud_active()) { ledger_cloud_scope_notice(); return; }
  const db_document_t *doc = find_document(id);
  if (doc && (ledger_exact_posted(g_ledger->ib, id) || ledger_reversal_linked(g_ledger->ib, id) || ledger_period_closed(g_ledger->ib, doc->date))) {
    message_box(g_ledger->main_win, ui_tr("This posting cannot be cancelled. Create a reversal in an open period."), ui_tr("Cancel Posting"), MB_OK); return;
  }
  ledger_unpost(g_ledger->ib, g_ledger->cfg, id);
}
static void ledger_ui_reverse(lua_State *L, int id) {
  if(ledger_cloud_active()){
    message_box(g_ledger->main_win,ui_tr("Posting reversals are not yet available for cloud books."),ui_tr("Reverse Posting"),MB_OK);
    return;
  }
  const db_document_t *doc = find_document(id);
  if (!doc || !doc->posted || doc->correction_of) {
    message_box(g_ledger->main_win, ui_tr("Select a posted document to reverse."), ui_tr("Reverse Posting"), MB_OK); return;
  }
  int reversed = (int)show_dialog_from_form(&ledger_reverse_posting_form, NULL, g_ledger->main_win,
                                             reverse_posting_proc, (void *)(intptr_t)id);
  if (!reversed) return;
  after_save(0);
  window_t *table = view(ID_JOURNAL_PAGE_DOCUMENTS);
  int count = table ? (int)send_message(table, RVM_GETITEMCOUNT, 0, NULL) : 0;
  for (int row = 0; row < count; row++) {
    const db_document_t *item = (const void *)send_message(table, tvGetRecord, (uint32_t)row, NULL);
    if (item && item->id == reversed) {
      send_message(table, RVM_SETSELECTION, (uint32_t)row, NULL);
      tableview_handle_master_selection(g_ledger->main_win, table);
      update_journal_actions();
      break;
    }
  }
  const db_document_t *result = find_document(reversed);
  char message[160];
  snprintf(message, sizeof(message), ui_tr("Reversal %s was posted and saved."), result ? result->number : "");
  message_box(g_ledger->main_win, message, ui_tr("Reverse Posting"), MB_OK);
}
static void ledger_ui_stock(lua_State *L) {
  (void)L;
  const db_item_t *item = selected(ID_ITEMS_PAGE_ITEMS);
  const db_warehouse_t *warehouse = selected(ID_ITEMS_PAGE_WAREHOUSES);
  if (!item || !warehouse) {
    message_box(g_ledger->main_win, ui_tr("On the Items page, select an item and a warehouse first."),
                ui_tr("Warehouse Stock"), MB_OK);
    return;
  }
  if (ledger_stock_workspace(g_ledger->main_win, item->id, warehouse->id)) after_save(0);
}

static void ledger_ui_lock_period(lua_State *L) {
  if (!ledger_command_allowed(ID_DOC_LOCK_PERIOD)) { ledger_cloud_scope_notice(); return; }
  // The R1 lock and history row must commit together, without unrelated edits.
  if (ledger_cloud_active() && g_ledger->ib->dirty && !send_db_message(g_ledger->ib, dbSave, 0, NULL)) return;
  if (show_dialog_from_form(&ledger_lock_period_form, NULL, g_ledger->main_win, lock_period_proc, NULL)) after_save(0);
}
static bool ledger_ui_repost(lua_State *L) { return ledger_command_allowed(ID_REPORT_RECALC) && ledger_repost_all(g_ledger->ib, g_ledger->cfg); }
static bool ledger_ui_confirm(lua_State *L, const char *text, const char *title) { return message_box(g_ledger->main_win, text, title, MB_YESNO) == IDYES; }
static void ledger_ui_message(lua_State *L, const char *text, const char *title) { message_box(g_ledger->main_win, text, title, MB_OK); }
// Portable read-only export of the currently open in-memory view, even after
// a network failure. The product never opens the exported file as an editable book.
static void ledger_ui_export_book(lua_State *L) {
  (void)L;if(!ledger_command_allowed(ID_FILE_EXPORT_BOOK))return;
  char path[LEDGER_PATH_MAX]="infobase.xml";
  const char filters[]="Ledger XML (*.xml)\0*.xml\0";
  openfilename_t file={.lStructSize=sizeof(file),.hwndOwner=g_ledger->main_win,
    .lpstrFile=path,.nMaxFile=sizeof(path),.lpstrFilter=filters,.Flags=OFN_PATHMUSTEXIST|OFN_NOREPLACE};
  if(!get_save_filename(&file) || !ledger_authorize_atomic_path(g_ledger->main_win,path,false))return;
  if(!db_schema_xml_export_copy(g_ledger->ib,path))
    message_box(g_ledger->main_win,ui_tr("The copy could not be written. Choose a new filename; existing books are never replaced."),ui_tr("Export Book Copy"),MB_OK);
  else message_box(g_ledger->main_win,ui_tr("Book copy saved. Store it privately. Your open book and its storage provider have not changed."),ui_tr("Export Book Copy"),MB_OK);
}
static void ledger_ui_account_data(lua_State *L) {
  if(!ledger_command_allowed(ID_FILE_ACCOUNT_DATA)||!g_ledger->ib)return;
  bool deletion_available=false;
#ifdef LEDGER_NATIVE_APPWRITE
  deletion_available=ledger_cloud_native_account_deletion_available();
#endif
  ledger_account_action_t action=ledger_account_data_action(g_ledger->main_win,ledger_cloud_account_export_available(),deletion_available);
  if(action==LEDGER_ACCOUNT_CURRENT_EXPORT){ledger_ui_export_book(L);return;}
  if(action==LEDGER_ACCOUNT_REQUEST_DELETION && deletion_available){
    if(mdi_active_document(view(ID_MAIN_WINDOW_DOCUMENTS_CLIENT)) ||
        (g_ledger->ib->dirty && !send_db_message(g_ledger->ib,dbSave,0,NULL))){
      message_box(g_ledger->main_win,ui_tr("Save your changes and close all open document editors before requesting account deletion."),
                  ui_tr("Request account deletion"),MB_OK);
      return;
    }
    if(ledger_account_request_deletion(g_ledger->main_win))ui_request_quit();
    return;
  }
  if(action!=LEDGER_ACCOUNT_COMMITTED_EXPORT||!ledger_cloud_account_export_available())return;
  char path[LEDGER_PATH_MAX]="ledger-account.ndjson",error[512]="";
  const char filters[]="Ledger account archive (*.ndjson)\0*.ndjson\0";
  openfilename_t file={.lStructSize=sizeof(file),.hwndOwner=g_ledger->main_win,
    .lpstrFile=path,.nMaxFile=sizeof(path),.lpstrFilter=filters,.Flags=OFN_PATHMUSTEXIST|OFN_NOREPLACE};
  // Selection and the exact native same-parent permission precede every
  // account RPC. Keep current-view book export independently available.
  if(!get_save_filename(&file)||!ledger_authorize_atomic_path(g_ledger->main_win,path,false))return;
  port_result_t result=ledger_cloud_export_account(g_ledger->main_win,path,error,sizeof(error));
  if(result==PORT_COMPLETE)message_box(g_ledger->main_win,ui_tr("Committed account archive saved. Store it privately. Your open book and provider have not changed."),ui_tr("Export committed account books"),MB_OK);
  else message_box(g_ledger->main_win,error,ui_tr(result==PORT_PUBLISH_UNCONFIRMED?"Archive publication unconfirmed":"Account archive not saved"),MB_OK);
}

static void ledger_ui_save(lua_State *L) {
  window_t *document = mdi_active_document(view(ID_MAIN_WINDOW_DOCUMENTS_CLIENT));
  if (document) {
    if (!ledger_document_imported(db_dialog_record(document))) db_form_save(document, false);
  }
  else { if (!send_db_message(g_ledger->ib, dbSave, 0, NULL)) message_box(g_ledger->main_win, ui_tr("Save failed; your changes are still open."), ui_tr("Save book"), MB_OK); else ledger_update_status(); }
}
static result_t reference_catalogs_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  switch (msg) {
    case evCreate: case evPaint: case evDestroy: return false;
    case evCommand:
      if (LOWORD(wparam) != ID_REFERENCE_CATALOGS_CLOSE || HIWORD(wparam) != btnClicked) return false;
      end_dialog(win, 0);
      return true;
    case evClose: end_dialog(win, 0); return true;
    default: return false;
  }
}

static void save_imported_attachment(window_t *win, const db_import_attachment_t *file) {
  char path[LEDGER_PATH_MAX], filters[256];
  const char *name = file->name[0] && strcmp(file->name, ".") && strcmp(file->name, "..") ? file->name : "attachment";
  const char *extension = strrchr(name, '.');
  bool append_extension = file->extension[0] && (!extension || strcmp(extension + 1, file->extension));
  snprintf(path, sizeof(path), "%s%s%s", name, append_extension ? "." : "", append_extension ? file->extension : "");
  for (char *p = path; *p; p++)
    if ((unsigned char)*p < 32 || strchr("/\\:\"<>|?*", *p)) *p = '_';
  snprintf(filters, sizeof(filters), "%s%c*.*%c", ui_tr("All Files"), 0, 0);
  openfilename_t ofn = { .lStructSize = sizeof(ofn), .hwndOwner = win, .lpstrFile = path,
    .nMaxFile = sizeof(path), .lpstrFilter = filters, .Flags = OFN_PATHMUSTEXIST };
  if (get_save_filename(&ofn) && !ledger_attachment_export(g_ledger->ib, file->id, path))
    message_box(win, ui_tr("The attachment could not be saved. Check that the selected file does not already exist."),
      ui_tr("Save Attachment"), MB_OK);
}

static result_t imported_attachments_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  switch (msg) {
    case evCreate:
    case evCommand: {
      uint32_t id = LOWORD(wparam), code = HIWORD(wparam);
      if (msg == evCommand && id == ID_IMPORTED_ATTACHMENTS_CLOSE && code == btnClicked) {
        end_dialog(win, 0);
        return true;
      }
      window_t *files = get_window_item(win, ID_IMPORTED_ATTACHMENTS_FILES);
      if (msg == evCommand && !(lparam == files && code == RVN_SELCHANGE) &&
          !(id == ID_IMPORTED_ATTACHMENTS_SAVE_AS && code == btnClicked)) return false;
      window_t *save = get_window_item(win, ID_IMPORTED_ATTACHMENTS_SAVE_AS);
      const db_import_attachment_t *file = files ? (const db_import_attachment_t *)
        send_message(files, tvGetSelectedRecord, 0, NULL) : NULL;
      bool available = file && !file->unavailable[0];
      if (save) enable_window(save, available);
      if (msg == evCommand && id == ID_IMPORTED_ATTACHMENTS_SAVE_AS && available)
        save_imported_attachment(win, file);
      return msg == evCommand;
    }
    case evClose: end_dialog(win, 0); return true;
    case evPaint: case evDestroy: return false;
    default: return false;
  }
}

// A dedicated view-only editor: no db_dialog, no writes, no posting and no
// after_save. Invalid input stays in the dialog; Cancel preserves the view.
static result_t report_settings_proc(window_t *win,uint32_t msg,uint32_t wp,void *arg){
  if(msg==evCreate){
    const db_report_setting_t *current=ledger_report_settings(g_ledger->ib,g_ledger->cfg);
    if(current)dialog_push(win,current,ledger_report_settings_form.bindings,ledger_report_settings_form.binding_count);
    return true;
  }
  if(msg==evClose){end_dialog(win,0);return true;}
  if(msg!=evCommand||HIWORD(wp)!=btnClicked)return false;
  uint16_t cmd=LOWORD(wp);
  if(cmd==ID_REPORT_SETTINGS_CANCEL){end_dialog(win,0);return true;}
  if(cmd!=ID_REPORT_SETTINGS_OK)return false;
  db_report_setting_t selection={.id=1};
  dialog_pull(win,&selection,ledger_report_settings_form.bindings,ledger_report_settings_form.binding_count);
  const window_t *from=get_window_item(win,ID_REPORT_SETTINGS_DATE_FROM),*to=get_window_item(win,ID_REPORT_SETTINGS_DATE_TO);
  if(!from||!to||(from->title[0]&&!selection.date_from[0])||(to->title[0]&&!selection.date_to[0])||
     !ledger_report_session_set(&selection)){
    message_box(win,ui_tr("Check the report dates, account and analytics slot."),ui_tr("Report Settings"),MB_OK);
    return true;
  }
  ledger_build_reports(g_ledger->ib,g_ledger->cfg);
  end_dialog(win,1);return true;
}
static void ledger_ui_form(lua_State *L, const char *name) {
  if (!strcmp(name, "reference_catalogs")) {
    show_dialog_from_form(&ledger_reference_catalogs_form, NULL, g_ledger->main_win, reference_catalogs_proc, NULL);
    return;
  }
  if (!strcmp(name, "imported_attachments")) {
    show_dialog_from_form(&ledger_imported_attachments_form, NULL, g_ledger->main_win, imported_attachments_proc, NULL);
    return;
  }
  if(!strcmp(name,"report_settings")){
    if(show_dialog_from_form(&ledger_report_settings_form,NULL,g_ledger->main_win,report_settings_proc,NULL)==1)
      ledger_refresh_views();
    return;
  }
  const form_def_t *form = !strcmp(name, "organization") ? &ledger_organization_form : NULL;
  if (!form) { luaL_error(L, "unknown form '%s'", name); return; }
  if (show_db_dialog(form, NULL, g_ledger->main_win, 1)) after_save(0);
}
// The counterparty grid supplies a counterparty_id. Statement setup belongs
// to the book's organization and must be its own cloud mutation.
static bool statement_account_save(database_t *ib, db_bank_account_t *account) {
  if (ib->dirty || !send_db_message(ib, dbBeginChanges, 0, NULL)) return false;
  const db_bank_account_t *saved = (const void *)send_db_message(ib, dbInsert, TABLE_BANK_ACCOUNTS, account);
  bool ok = saved && saved->id == 1 && send_db_message(ib, dbSave, 0, NULL);
  send_db_message(ib, ok ? dbCommitChanges : dbRevertChanges, 0, NULL);
  return ok;
}

static result_t statement_account_proc(window_t *win, uint32_t msg, uint32_t wp, void *arg) {
  if (msg == evCreate) {
    const db_organization_t *org = arg;
    const db_setting_t *profile = (const void *)send_db_message(g_ledger->cfg, dbFind, TABLE_SETTINGS, (void *)(intptr_t)1);
    set_window_item_text(win, ID_STATEMENT_ACCOUNT_COMPANY, "%s • %s • %s", org->country_code, profile->currency_code, org->name);
    return true;
  }
  if (msg == evClose) { end_dialog(win, 0); return true; }
  if (msg != evCommand) return false;
  if (HIWORD(wp) == ednChange) { set_window_item_text(win, ID_STATEMENT_ACCOUNT_HINT, "%s", ""); return true; }
  if (HIWORD(wp) != btnClicked) return false;
  if (LOWORD(wp) == ID_STATEMENT_ACCOUNT_CANCEL) { end_dialog(win, 0); return true; }
  if (LOWORD(wp) != ID_STATEMENT_ACCOUNT_SUBMIT) return false;
  window_t *iban = get_window_item(win, ID_STATEMENT_ACCOUNT_IBAN);
  window_t *label = get_window_item(win, ID_STATEMENT_ACCOUNT_LABEL);
  db_bank_account_t account = { .organization_id = 1 };
  char input[96], normalized[LEDGER_IBAN_MAX+1];
  const char *country = ledger_camt053_country(g_ledger->cfg);
  if (!country || (size_t)send_message(iban, edGetText, 0, NULL) >= sizeof(input) ||
      !send_message(iban, edGetText, sizeof(input), input) ||
      !ledger_camt053_iban(input, country, normalized) || strlen(normalized) >= sizeof(account.number)) {
    set_window_item_text(win, ID_STATEMENT_ACCOUNT_HINT, "%s", ui_tr("Enter a valid domestic IBAN in uppercase."));
    set_focus(iban);
    return true;
  }
  if ((size_t)send_message(label, edGetText, 0, NULL) >= sizeof(account.name)) {
    set_window_item_text(win, ID_STATEMENT_ACCOUNT_HINT, "%s", ui_tr("Shorten the account name."));
    set_focus(label);
    return true;
  }
  strcpy(account.number, normalized);
  send_message(label, edGetText, sizeof(account.name), account.name);
  if (statement_account_save(g_ledger->ib, &account)) end_dialog(win, 1);
  else set_window_item_text(win, ID_STATEMENT_ACCOUNT_HINT, "%s", ui_tr("Save unconfirmed. Reopen the book to check."));
  return true;
}

static void statement_account_setup(void) {
  if (!ledger_command_allowed(ID_CATALOG_NEW_BANK_ACCOUNT)) return;
  database_t *ib = g_ledger->ib;
  if (ib->dirty && !send_db_message(ib, dbSave, 0, NULL)) return;
  const db_organization_t *org = (const void *)send_db_message(ib, dbFind, TABLE_ORGANIZATIONS, (void *)(intptr_t)1);
  const char *title = ui_tr("Bank account for statements");
  if (!org || strcmp(org->country_code, ledger_camt053_country(g_ledger->cfg))) {
    message_box(g_ledger->main_win, ui_tr("Check the company country before adding an account."), title, MB_OK);
    return;
  }
  const db_bank_account_t *existing = (const void *)send_db_message(ib, dbFind, TABLE_BANK_ACCOUNTS, (void *)(intptr_t)1);
  if (existing) {
    char text[512];
    snprintf(text, sizeof(text), "%s\n%s\n%s", ui_tr("This book already has a statement account."), existing->number, existing->name);
    message_box(g_ledger->main_win, text, title, MB_OK);
    return;
  }
  if (show_dialog_from_form(&ledger_statement_account_form, NULL, g_ledger->main_win, statement_account_proc, (void *)org))
    ledger_refresh_views();
}

static void ledger_ui_catalog(lua_State *L, const char *name, const char *verb) {
  if (ledger_cloud_active() && !strcmp(name, "bank_account")) {
    if (!strcmp(verb, "new")) statement_account_setup();
    return;
  }
  static const struct { const char *name; int id; } tables[] = {
    {"counterparty", ID_COUNTERPARTIES_PAGE_COUNTERPARTIES}, {"item", ID_ITEMS_PAGE_ITEMS},
    {"employee", ID_EMPLOYEES_PAGE_EMPLOYEES}, {"asset", ID_ASSETS_PAGE_ASSETS},
    {"currency", ID_CURRENCIES_PAGE_CURRENCIES}, {"rate", ID_CURRENCIES_PAGE_RATES},
    {"contract", ID_COUNTERPARTIES_PAGE_CONTRACTS}, {"bank_account", ID_COUNTERPARTIES_PAGE_BANK_ACCOUNTS},
    {"warehouse", ID_ITEMS_PAGE_WAREHOUSES}
  };
  for (size_t i = 0; i < ARRAY_LEN(tables); i++) if (!strcmp(name, tables[i].name)) {
    catalog_action(tables[i].id, !strcmp(verb, "new") ? tvInsertRecord : !strcmp(verb, "edit") ? tvEditRecord : tvDeleteRecord); return;
  }
  luaL_error(L, "unknown catalog '%s'", name);
}
static void ledger_ui_page(lua_State *L, const char *name) {
  if (!strcmp(name, "back") || !strcmp(name, "forward")) {
    int direction = !strcmp(name, "back") ? -1 : 1;
    if (page_host_can_go(g_ledger->main_win, direction)) page_host_go(g_ledger->main_win, direction);
  } else if (!strcmp(name, "journal_entries")) {
    page_host_select(g_ledger->main_win, ID_VIEW_JOURNAL);
    send_message(view(ID_JOURNAL_PAGE_DETAILS), tcSetSelection, 1, NULL);
  } else if (!strcmp(name, "sidebar")) page_host_set_sidebar_collapsed(g_ledger->main_win, !page_host_sidebar_collapsed(g_ledger->main_win));
  else {
    for (int i = 0; i < ledger_action_meta_count; i++) if (!strncmp(ledger_action_meta[i].name, "view.", 5) && !strcmp(ledger_action_meta[i].name + 5, name)) {
      page_host_select(g_ledger->main_win, ledger_action_meta[i].id); return;
    }
    luaL_error(L, "unknown page '%s'", name);
  }
}
static void ledger_ui_window(lua_State *L, const char *operation) {
  window_t *client = view(ID_MAIN_WINDOW_DOCUMENTS_CLIENT), *document = mdi_active_document(client);
  if (!strcmp(operation, "next_document")) mdi_cycle_document(client, 1);
  else if (!strcmp(operation, "previous_document")) mdi_cycle_document(client, -1);
  else if (!strcmp(operation, "cascade")) mdi_arrange_documents(client, false);
  else if (!strcmp(operation, "tile")) mdi_arrange_documents(client, true);
  else if (!strcmp(operation, "close_document") && document) send_message(document, evClose, 0, NULL);
  else if (!strcmp(operation, "quit")) send_message(g_ledger->main_win, evClose, 0, NULL);
  else if (!strcmp(operation, "post_close")) {
    db_document_t *edited = document ? db_dialog_record(document) : NULL;
    const db_doc_type_t *type = document_type(edited);
    window_t *button = type && !strcmp(type->form, "document") ? get_window_item(document, ID_DOCUMENT_POST_CLOSE) : NULL;
    if (button) send_message(document, evCommand, MAKEDWORD(button->id, btnClicked), button);
  } else if (strcmp(operation, "close_document")) luaL_error(L, "unknown window operation '%s'", operation);
}
static void ledger_ui_configuration(lua_State *L) { if(ledger_command_allowed(ID_FILE_CONFIGURATION))select_configuration(); }
static void ledger_ui_language(lua_State *L) { select_language(); }
static result_t one_c_source_proc(window_t *w,uint32_t msg,uint32_t wp,void *arg){
  (void)arg;
  if(msg==evCreate){
    show_window(get_window_item(w,ID_ONE_C_SOURCE_EXCHANGE),ledger_import_allowed(g_ledger->cfg,LEDGER_IMPORT_EXCHANGE));
    show_window(get_window_item(w,ID_ONE_C_SOURCE_ONECD),ledger_import_allowed(g_ledger->cfg,LEDGER_IMPORT_ONECD));
    show_window(get_window_item(w,ID_ONE_C_SOURCE_STAGE),ledger_import_allowed(g_ledger->cfg,LEDGER_IMPORT_STAGE));
    show_window(get_window_item(w,ID_ONE_C_SOURCE_ODATA),ledger_import_allowed(g_ledger->cfg,LEDGER_IMPORT_ODATA));return true;
  }
  if(msg==evClose){end_dialog(w,0);return true;}
  if(msg==evCommand && HIWORD(wp)==btnClicked){end_dialog(w,LOWORD(wp));return true;}return false;
}
typedef struct {const char *share,*url,*user,*pass;char **xml;size_t *n;int *count;char *err;size_t cap;} odata_job;
static bool odata_read_job(void *ctx){odata_job *j=ctx;return ledger_odata_catalogs(j->share,j->url,j->user,j->pass,j->xml,j->n,j->count,j->err,j->cap);}
static result_t odata_login_proc(window_t *w,uint32_t msg,uint32_t wp,void *arg){
  (void)arg;
  if(msg==evClose){end_dialog(w,0);return true;}
  if(msg!=evCommand || HIWORD(wp)!=btnClicked)return false;
  if(LOWORD(wp)==ID_ODATA_LOGIN_CANCEL){end_dialog(w,0);return true;}
  if(LOWORD(wp)!=ID_ODATA_LOGIN_READ)return false;
  char url[1025]={0},user[320]={0},pass[512]={0},err[256]="Could not start the 1C request.";char *xml=NULL;size_t n=0;int count=0;
  send_message(get_window_item(w,ID_ODATA_LOGIN_ENDPOINT),edGetText,sizeof(url),url);
  send_message(get_window_item(w,ID_ODATA_LOGIN_USER),edGetText,sizeof(user),user);
  if(!url[0] || !user[0] || !textedit_take_password(get_window_item(w,ID_ODATA_LOGIN_PASSWORD),pass,sizeof(pass))){
    message_box(w,ui_tr("Enter the HTTPS endpoint, username and password for the 1C service."),ui_tr("Read 1C catalogs"),MB_OK);return true;}
  odata_job job={g_ledger->share_dir,url,user,pass,&xml,&n,&count,err,sizeof(err)};
  bool ok=ledger_storage_wait(w,"Reading catalogs from 1C…",odata_read_job,&job);
  for(volatile char *p=pass;p<pass+sizeof(pass);++p)*p=0;
  if(!ok){message_box(w,err,ui_tr("Read 1C catalogs"),MB_OK);return true;}
  char review[320];snprintf(review,sizeof(review),ledger_cloud_active() ?
    ui_tr("Read %d catalog records. Import these into your signed-in Appwrite book? Nothing has been uploaded yet.") :
    ui_tr("Read %d catalog records. Import these into the current local book?"),count);
  if(message_box(w,review,ui_tr("Review 1C import"),MB_YESNO)!=IDYES){free(xml);end_dialog(w,0);return true;}
  ledger_stage_import_t *report=calloc(1,sizeof(*report));
  bool published=report && ledger_publish_catalog_stage(g_ledger->ib,g_ledger->cfg,xml,n,report);free(xml);
  if(!published){message_box(w,report?report->error:ui_tr("Out of memory."),ui_tr("1C import not confirmed"),MB_OK);free(report);return true;}
  char summary[800];ledger_stage_report(report,summary,sizeof(summary),true);free(report);
  after_save(0);ledger_update_status();message_box(w,summary,ui_tr("1C catalogs imported"),MB_OK);end_dialog(w,1);return true;
}
static void ledger_ui_import(lua_State *L) {
  (void)L;if(!ledger_command_allowed(ID_FILE_IMPORT_1C))return;
  int pick=show_dialog_from_form(&ledger_one_c_source_form,NULL,g_ledger->main_win,one_c_source_proc,NULL);
  if(pick==ID_ONE_C_SOURCE_EXCHANGE)import_from_1c(LEDGER_IMPORT_EXCHANGE);
  else if(pick==ID_ONE_C_SOURCE_ONECD)import_from_1c(LEDGER_IMPORT_ONECD);
  else if(pick==ID_ONE_C_SOURCE_STAGE)import_from_1c(LEDGER_IMPORT_STAGE);
  else if(pick==ID_ONE_C_SOURCE_ODATA && ledger_import_allowed(g_ledger->cfg,LEDGER_IMPORT_ODATA))show_dialog_from_form(&ledger_odata_login_form,NULL,g_ledger->main_win,odata_login_proc,NULL);
}
static void ledger_ui_addon(lua_State *L) { if(ledger_command_allowed(ID_FILE_ADDON))ledger_open_addon(); }
static void ledger_ui_labels(lua_State *L) {
  char path[LEDGER_PATH_MAX + 48], error[1024] = "";
  snprintf(path, sizeof(path), "%s/addons/labels/labels.orion", g_ledger->share_dir);
  script_page_t *page = script_page_open(path, error, sizeof(error));
  if (!page) { message_box(g_ledger->main_win, error, ui_tr("Print Item Labels"), MB_OK); return; }
  script_page_run(page, g_ledger->main_win);
  script_page_close(page);
}
static void ledger_ui_recipes(lua_State *L) {
  if(!ledger_command_allowed(ID_FILE_RECIPES))return;
  char path[LEDGER_PATH_MAX + 48], error[1024] = "";
  snprintf(path, sizeof(path), "%s/stdplugs/automation/browser.orion", g_ledger->share_dir);
  script_page_t *page = script_page_open(path, error, sizeof(error));
  if (!page) { message_box(g_ledger->main_win, error, ui_tr("Automation Recipes"), MB_OK); return; }
  script_page_run(page, g_ledger->main_win);
  script_page_close(page);
}
static int ledger_ui_recipe_preview(lua_State *L, const char *id, const char *params) {
  return ledger_script_recipe_preview(L, id, params);
}
static int ledger_ui_recipe_file(lua_State *L) {
  char path[LEDGER_PATH_MAX * 2] = "", filter[176];
  size_t n = strlen(ui_tr("Recipe data (*.json;*.csv;*.txt)"));
  if (n + sizeof("*.json;*.csv;*.txt\0") + 1 > sizeof(filter)) return luaL_error(L, "recipe filter too long");
  memcpy(filter, ui_tr("Recipe data (*.json;*.csv;*.txt)"), n + 1);
  memcpy(filter + n + 1, "*.json;*.csv;*.txt\0", sizeof("*.json;*.csv;*.txt\0"));
  openfilename_t ofn = {.lStructSize = sizeof(ofn), .hwndOwner = g_ledger->main_win,
    .lpstrFile = path, .nMaxFile = sizeof(path), .lpstrFilter = filter, .Flags = OFN_FILEMUSTEXIST};
  if (!get_open_filename(&ofn)) { lua_pushnil(L); return 1; }
  FILE *file = fopen(path, "rb");
  if (!file) return luaL_error(L, "%s", ui_tr("The recipe data file could not be opened."));
  char *bytes = malloc(1048577);
  if (!bytes) { fclose(file); return luaL_error(L, "out of memory"); }
  size_t size = fread(bytes, 1, 1048577, file);
  bool ok = !ferror(file) && size <= 1048576 && !memchr(bytes, '\0', size);
  fclose(file);
  if (!ok) { free(bytes); return luaL_error(L, "%s", ui_tr("Choose a text data file no larger than 1 MiB.")); }
  lua_pushlstring(L, bytes, size);
  free(bytes);
  return 1;
}
static void ledger_ui_marketplace(lua_State *L) {
  if(!ledger_command_allowed(ID_FILE_MARKETPLACE))return;
  (void)L;
  ledger_market_open(g_ledger->main_win,g_ledger->share_dir);
}
static int ledger_ui_market_start(lua_State *L, const char *provider, const char *options, const char *client) {
  return ledger_market_start(L,provider,options,client);
}
static int ledger_ui_market_status(lua_State *L) { return ledger_market_status(L); }
static int ledger_ui_market_dates(lua_State *L) { return ledger_market_dates(L); }
static bool ledger_ui_market_supported(lua_State *L) { (void)L; return ledger_market_supported(); }
static int ledger_ui_market_preview(lua_State *L) { return ledger_market_preview(L); }
static bool ledger_ui_market_cancel(lua_State *L) { return ledger_market_cancel(L); }
static bool ledger_ui_market_paste(lua_State *L) { return ledger_market_paste(L); }
static bool ledger_ui_save_workflow_export(lua_State *L, const char *bytes, size_t size,
    const char *basename, const char *extension, const char *description, const char *title) {
  char path[LEDGER_PATH_MAX * 2], filter[128];
  snprintf(path,sizeof(path),"%s",basename);
  size_t desc_size = strlen(ui_tr(description)), pattern_size = strlen(extension) + 1;
  if (desc_size + pattern_size + 3 > sizeof(filter)) return luaL_error(L, "export filter too long");
  memcpy(filter,ui_tr(description),desc_size+1);
  snprintf(filter+desc_size+1,pattern_size+1,"*%s",extension);
  filter[desc_size+pattern_size+2] = 0;
  openfilename_t ofn = { .lStructSize = sizeof(ofn), .hwndOwner = g_ledger->main_win,
    .lpstrFile = path, .nMaxFile = sizeof(path), .lpstrFilter = filter, .Flags = OFN_PATHMUSTEXIST };
  if (!get_save_filename(&ofn)) return false;
  const bool html = !strcmp(extension,".html");
  const char *actual = strrchr(path,'.');
  if (!actual || strcmp(actual,extension))
    return luaL_error(L,"%s",ui_tr(html ? "Use the .html extension for the printable file." :
      "Use the .json extension for the orders snapshot."));
  if (axPathExists(path) &&
      message_box(g_ledger->main_win,ui_tr(html ? "Replace the existing printable file?" : "Replace the existing orders snapshot?"),ui_tr(title),MB_YESNO) != IDYES)
    return false;
  if (!ledger_authorize_atomic_path(g_ledger->main_win,path,false)) return false;
  char temporary[sizeof(path)+8];
  snprintf(temporary,sizeof(temporary),"%s.tmp",path);
  FILE *file = fopen(temporary,"wbx");
  if (!file) return luaL_error(L,"%s",ui_tr(html ? "The printable file could not be created." : "The orders snapshot could not be created."));
  const bool written = fwrite(bytes,1,size,file) == size;
  const bool closed = fclose(file) == 0;
  if (!written || !closed || !file_replace(temporary,path)) {
    remove(temporary);
    return luaL_error(L,"%s",ui_tr(html ? "The printable file could not be saved." : "The orders snapshot could not be saved."));
  }
  return true;
}
static bool ledger_ui_save_print_html_as(lua_State *L, const char *html, const char *basename, const char *title) {
  const size_t size = strlen(html);
  if (size > 8 * 1024 * 1024 || strncmp(html,"<!doctype html>",15))
    return luaL_error(L,"invalid printable HTML");
  return ledger_ui_save_workflow_export(L,html,size,basename,".html","Printable HTML (*.html)",title);
}
static bool ledger_ui_save_print_html(lua_State *L, const char *html) {
  return ledger_ui_save_print_html_as(L,html,"item-labels.html","Print Item Labels");
}
static bool ledger_ui_market_save(lua_State *L) {
  const char *html = ledger_market_printable(L);
  return html && ledger_ui_save_print_html_as(L,html,"marketplace-pick-list.html","Marketplaces");
}
static bool ledger_ui_market_export(lua_State *L) {
  const char *snapshot = ledger_market_snapshot(L);
  return snapshot && ledger_ui_save_workflow_export(L,snapshot,strlen(snapshot),
    "marketplace-orders.json",".json","Marketplace orders (*.json)","Marketplaces");
}
static void ledger_ui_assistant(lua_State *L) { ledger_open_assistant(); }
static void ledger_ui_help(lua_State *L) {
  char path[LEDGER_PATH_MAX + 32];
  snprintf(path, sizeof(path), "%s/ledger.ohlp", g_ledger->share_dir);
  help_open(g_ledger->main_win, path, NULL);
}
static void ledger_ui_tutorial(lua_State *L, const char *name) {
  int page = !strcmp(name, "journal") ? ID_VIEW_JOURNAL : !strcmp(name, "reports") ? ID_VIEW_REPORTS : 0;
  if (!page) { luaL_error(L, "unknown tutorial '%s'", name); return; }
  if (!page_host_select(g_ledger->main_win, page)) return;
  if (page == ID_VIEW_JOURNAL) {
    send_message(view(ID_JOURNAL_PAGE_DETAILS), tcSetSelection, 0, NULL);
    tutorial_start(g_ledger->main_win, &ledger_review_journal_tutorial);
  } else if (page == ID_VIEW_REPORTS) {
    send_message(view(ID_REPORTS_PAGE_REPORT_TABS), tcSetSelection, 0, NULL);
    tutorial_start(g_ledger->main_win, &ledger_read_balance_tutorial);
  }
}
static void ledger_ui_account_card(lua_State *L) { show_account_card(); }
typedef struct {const char *summary,*details;} camt053_dialog_t;
static result_t camt053_preview_proc(window_t *win,uint32_t msg,uint32_t wp,void *arg){
  if(msg==evCreate){
    const camt053_dialog_t *state=arg;window_t *details=get_window_item(win,ID_CAMT053_PREVIEW_DETAILS);
    if(state){set_window_item_text(win,ID_CAMT053_PREVIEW_SUMMARY,"%s",state->summary);
      if(details)send_message(details,edSetText,0,(void*)state->details);}
    return true;}
  if(msg==evClose||(msg==evCommand&&LOWORD(wp)==ID_CAMT053_PREVIEW_CLOSE&&HIWORD(wp)==btnClicked)){
    end_dialog(win,0);return true;
  }
  return false;
}
static void ledger_ui_camt053_preview(lua_State *L){
  if(!ledger_command_allowed(ID_FILE_CAMT053_PREVIEW))return;
  char path[LEDGER_PATH_MAX]="",error[512]="";
  const char filters[]="ISO 20022 camt.053 XML (*.xml)\0*.xml\0";
  openfilename_t file={.lStructSize=sizeof(file),.hwndOwner=g_ledger->main_win,.lpstrFile=path,.nMaxFile=sizeof(path),.lpstrFilter=filters,.Flags=OFN_FILEMUSTEXIST};
  if(!get_open_filename(&file))return;
  ledger_camt053_preview_t *preview=calloc(1,sizeof(*preview));
  if(!preview||!ledger_camt053_review_file(g_ledger->ib,g_ledger->cfg,path,preview,error,sizeof(error))){
    message_box(g_ledger->main_win,error[0]?error:ui_tr("Bank statement preview could not be completed."),ui_tr("Bank Statement Preview"),MB_OK);
    free(preview);return;
  }
  char summary[160],*details=ledger_camt053_text(preview);
  if(preview->ledger_matched)
    snprintf(summary,sizeof(summary),"%s • %s • %s",preview->statement_id,preview->currency,ui_tr("Bank Ledger match"));
  else
    snprintf(summary,sizeof(summary),"%s • %s • %zu %s",preview->statement_id,preview->currency,preview->count,ui_tr("booked entries"));
  free(preview);
  if(details){camt053_dialog_t state={summary,details};
    show_dialog_from_form(&ledger_camt053_preview_form,NULL,g_ledger->main_win,camt053_preview_proc,&state);free(details);}
}
static void ledger_ui_print_reports(lua_State *L) {
  window_t *parent=g_ledger->main_win;
  if(g_ledger->demo_mode){message_box(parent,ui_tr("Report export is available in private account books."),ui_tr("Report Export"),MB_OK);return;}
  print_picker_t picker={.document_type=0};
  int selected=(int)show_dialog_from_form(&ledger_select_print_form_form,NULL,parent,print_picker_proc,&picker);
  if(selected<=0)return;
  const db_print_form_t *form=(const void*)send_db_message(g_ledger->cfg,dbFind,TABLE_PRINT_FORMS,(void*)(intptr_t)selected);
  if(!form||form->doc_type_id||!form->report[0])return;
  char path[LEDGER_PATH_MAX],error[2048]="";
  if(!output_path(parent,form->template,path))return;
  bool ok=ledger_preview_report_to(selected,path,error,sizeof(error));
  message_box(parent,ok?ui_tr("Report saved. The book has not changed."):error[0]?error:ui_tr("No incomplete report was exported."),ui_tr("Report Export"),MB_OK);
}

#include "build/generated/apps/ledger/controller_lua.h"

bool ledger_ui_open(const char *directory) {
  if (g_ledger->runtime) return true;
  script_register_module("ledger.ui", luaopen_ledger_ui);
  g_ledger->runtime = script_runtime_open(directory, "Ledger");
  if (!g_ledger->runtime) return false;
  char path[LEDGER_PATH_MAX * 2], error[2048];
  snprintf(path, sizeof(path), "%s/controller.lua", directory);
  g_ledger->controller = script_runtime_controller(g_ledger->runtime, path, error, sizeof(error));
  if (g_ledger->controller == LUA_NOREF) { fprintf(stderr, "[ledger] %s\n", error); ledger_ui_close(); return false; }
  return true;
}
void ledger_ui_close(void) {
  if (!g_ledger || !g_ledger->runtime) return;
  ledger_market_shutdown();
  script_runtime_release(g_ledger->runtime, g_ledger->controller);
  script_runtime_close(g_ledger->runtime); g_ledger->runtime = NULL;
}
bool ledger_command_allowed(uint16_t id) {
  if(!g_ledger)return false;
  if(id==ID_FILE_ACCOUNT_DATA && (!ledger_cloud_active() || g_ledger->demo_mode || !g_ledger->ib))return false;
  if(id==ID_FILE_IMPORT_1C && (ledger_cloud_active() || !ledger_import_formats(g_ledger->cfg)))return false;
  if(id==ID_FILE_CAMT053_PREVIEW && (!g_ledger->ib||g_ledger->demo_mode||!ledger_camt053_allowed(g_ledger->cfg)))return false;
  if (ledger_cloud_active()) {
    if (id == ID_DOC_LOCK_PERIOD)
      return g_ledger->ib && !g_ledger->demo_mode && ledger_r1_country(g_ledger->cfg);
    if (id == ID_CATALOG_EDIT_BANK_ACCOUNT || id == ID_CATALOG_DELETE_BANK_ACCOUNT) return false;
    if (id == ID_CATALOG_NEW_BANK_ACCOUNT)
      return g_ledger->ib && !g_ledger->demo_mode && ledger_camt053_allowed(g_ledger->cfg);
    if (ledger_local_accounting_command(id)) return false;
  }
  if(g_ledger->demo_mode){
    switch(id){
      case ID_FILE_EXPORT_BOOK:case ID_FILE_CONFIGURATION:case ID_FILE_IMPORT_1C:
      case ID_FILE_IMPORTED_ATTACHMENTS:case ID_FILE_RECIPES:case ID_FILE_MARKETPLACE:case ID_FILE_ADDON:
        return false;
    }
  }
  return true;
}
void ledger_command(uint16_t id) {
  if(!ledger_command_allowed(id)){
    if(g_ledger && ledger_cloud_active() && ledger_local_accounting_command(id))ledger_cloud_scope_notice();
    return;
  }
  if (!g_ledger->runtime && !ledger_ui_open(g_ledger->share_dir)) return;
  const char *name = id == ID_HOME_PAGE_ALL_DOCUMENTS ? "view.journal" : NULL;
  for (int i = 0; !name && i < ledger_action_meta_count; i++) if (ledger_action_meta[i].id == id) name = ledger_action_meta[i].name;
  if (!name) return;
  char error[2048];  // the runtime logs script faults; refusals are answers for the user
  if (!script_runtime_invoke(g_ledger->runtime, g_ledger->controller, "command", name, error, sizeof(error)))
    message_box(g_ledger->main_win, error, ui_tr("Ledger"), MB_OK);
}

// ── Windows ─────────────────────────────────────────────────────────────────

// The open page's commands are a contextual tab of the ribbon; opening the page opens the tab.
static void ledger_show_page_tab(window_t *host) {
  static const struct { uint32_t page, context; } tabs[] = {
    { ID_VIEW_COUNTERPARTIES, LEDGER_RIBBON_CONTEXT_COUNTERPARTIES }, { ID_VIEW_ITEMS,      LEDGER_RIBBON_CONTEXT_ITEMS },
    { ID_VIEW_ACCOUNTS,       LEDGER_RIBBON_CONTEXT_ACCOUNTS },       { ID_VIEW_EMPLOYEES,  LEDGER_RIBBON_CONTEXT_EMPLOYEES },
    { ID_VIEW_ASSETS,         LEDGER_RIBBON_CONTEXT_ASSETS },         { ID_VIEW_CURRENCIES, LEDGER_RIBBON_CONTEXT_CURRENCIES },
    { ID_VIEW_ENTRIES,        LEDGER_RIBBON_CONTEXT_ENTRIES },        { ID_VIEW_REPORTS,    LEDGER_RIBBON_CONTEXT_REPORTS },
    { ID_VIEW_CONFIG,         LEDGER_RIBBON_CONTEXT_CONFIG },
  };
  uint32_t page = page_host_selection(host), context = 0;
  if (page == ID_VIEW_COUNTERPARTIES && ledger_cloud_active()) {
    // The local table also opens its generic form directly on activation.
    window_t *accounts = view(ID_COUNTERPARTIES_PAGE_BANK_ACCOUNTS);
    if (accounts) enable_window(accounts, false);
  }
  if (page == ID_VIEW_REPORTS) {
    // The four service-only profiles historically display their bank account
    // in the legacy Cash Book tab. Name the view for what it actually shows.
    const db_setting_t *settings = (void *)send_db_message(g_ledger->cfg,dbFind,TABLE_SETTINGS,(void *)(intptr_t)1);
    window_t *book = view(ID_REPORTS_PAGE_CASH_BOOK);
    if(book && settings && settings->bank_account_id && settings->bank_account_id == settings->cash_account_id) {
      set_window_title(book,ui_tr("Bank Ledger"));
      invalidate_window(book->parent);
    }
  }
  for (int i = 0; i < ARRAY_LEN(tabs); i++) if (tabs[i].page == page) context = tabs[i].context;
  if (g_ledger->menubar_win) send_message(g_ledger->menubar_win, rbSetContexts, context, (void *)(uintptr_t)1);   // no ribbon in a gem
}

result_t ledger_main_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  switch (msg) {
    case evCreate:
      g_ledger->main_win = win;
      // With a ribbon, a page's commands are its contextual tab, not buttons in the title row.
      if (g_ledger->menubar_win) set_host_page_toolbars(win, false);
      if (!page_host_init(win, &ledger_main_window_form, NULL, 0)) return false;
      update_journal_actions();
      ledger_update_status();
      return true;
    case evCommand: {
      uint16_t code = HIWORD(wparam);
      window_t *src = (window_t *)lparam;
      // Catalog rows open their record form themselves; a document opens the
      // dialog of its type's form.
      if (code == RVN_DBLCLK && src) {
        if (src->id == ID_JOURNAL_PAGE_DOCUMENTS) ledger_command(ID_DOC_OPEN);
        else if (is_home_table(src->id)) home_activate(src);
        return true;
      }
      if (code == tvnChanged) { ledger_refresh_views(); return true; }
      // An operation, payroll or closing has no goods lines: show what it wrote
      // instead of an empty Lines tab.
      if (code == RVN_SELCHANGE && src && src->id == ID_JOURNAL_PAGE_DOCUMENTS) {
        update_journal_actions();
        const db_doc_type_t *type = document_type(selected(ID_JOURNAL_PAGE_DOCUMENTS));
        if (type && strcmp(type->form, "document")) send_message(view(ID_JOURNAL_PAGE_DETAILS), tcSetSelection, 1, NULL);
        return false;
      }
      if (code == LEDGER_HOME_SETTLE) { ledger_home_perform(LOWORD(wparam)); return true; }
      if (code == btnClicked || code == kMenuBarNotificationItemClick || code == kAcceleratorNotification || code == 0) {
        ledger_command(LOWORD(wparam));
        return true;
      }
      return false;
    }
    case evPageChanged:
      if (g_ledger->main_win == win) { ledger_update_status(); ledger_show_page_tab(win); }
      return true;
    case evMove:
    case evResize:
    case evDisplayChange:
      ledger_position_assistant();
      return false;
    case evClose:
      if (!mdi_close_all(view(ID_MAIN_WINDOW_DOCUMENTS_CLIENT))) return true;
      if (ledger_cloud_active() && g_ledger->ib->dirty && !send_db_message(g_ledger->ib,dbSave,0,NULL)) {
        if (message_box(win, ui_tr("Save failed. Discard unsaved changes and close? Choose No to keep the book open."), ui_tr("Cloud book"), MB_YESNO) != IDYES) return true;
        database_discard_on_destroy(g_ledger->ib);
      }
      ui_request_quit();
      return true;
    case evDestroy:
      if (g_ledger && g_ledger->main_win == win) {
        ledger_close_assistant();
        g_ledger->main_win = NULL;
      }
      return false;
    default:
      return false;
  }
}

// The ribbon's buttons, its menus and the accelerators all name the same commands.
result_t ledger_ribbon_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  if (msg == evClose && g_ledger && is_window(g_ledger->main_win))
    return send_message(g_ledger->main_win, evClose, 0, NULL);
  if (msg == evCommand && (HIWORD(wparam) == btnClicked || HIWORD(wparam) == kMenuBarNotificationItemClick ||
                           HIWORD(wparam) == kAcceleratorNotification)) {
    ledger_command(LOWORD(wparam));
    return true;
  }
  return win_ribbon(win, msg, wparam, lparam);
}

result_t ledger_quick_access_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  (void)win; (void)lparam;
  if (msg != evCommand || HIWORD(wparam) != btnClicked) return false;
  ledger_command(LOWORD(wparam));
  return true;
}
