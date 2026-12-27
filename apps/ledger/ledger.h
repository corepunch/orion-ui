#ifndef __LEDGER_H__
#define __LEDGER_H__

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#include <orion/ui.h>
#include <orion/script/script.h>
#include <orion/commctl/commctl.h>
#include <orion/user/accel.h>
#include <orion/user/page_host.h>

// Schemas, forms, menus and command IDs generated from ledger.orion.
#include "build/generated/apps/ledger/ledger.h"

#define LEDGER_SCREEN_W   1280
#define LEDGER_SCREEN_H   800
#define LEDGER_PATH_MAX   1024
#define LEDGER_DEFAULT_CONFIGURATION "de-2026"
#define LEDGER_MISSING_GOODS_BASIS "A priced goods line has no stored posting amount. Check it against the original document before posting. No entries were changed."
#define LEDGER_EXACT_PAYMENT_INVALID "Check the local-currency bank account, transaction ID, amount and allocations to supported open invoices. The payment was not posted."
#define LEDGER_EXACT_PAYMENT_AMBIGUOUS "Review unmatched trade-control movements for this counterparty before posting a bank allocation."
#define LEDGER_EXACT_PAYMENT_DUPLICATE "This bank transaction ID already has a posting in this book."
#define LEDGER_EXACT_PAYMENT_UNSUPPORTED "Exact bank receipts and supplier payments are not supported yet. A durable invoice allocation cannot be recorded, so no accounting entries were posted."

typedef struct {
  script_runtime_t *runtime;
  int controller;
  hinstance_t    hinstance;
  database_t    *cfg;      // active configuration (read-only)
  database_t    *ib;       // infobase: the organization's data
  database_t    *report_session_book; // view-only settings, scoped to this opened book
  db_report_setting_t report_session;
  database_t    *catalog;  // installed configurations
  window_t      *main_win;
  window_t      *menubar_win;
  window_t      *chrome_win;
  accel_table_t *accel;
  bool import_on_open;                  // explicit one-time welcome choice, never persisted
  bool demo_mode;                       // authenticated isolated cloud demo, never a normal book
  uint8_t assistant_index;              // user preference, independent of the books
  char archive_actor[128];              // authenticated provider owner; empty if no verified actor
  bool trusted_transient_intent;        // explicit server-owned computation; never set by UI/provider
  char configuration[32];               // active configuration code
  char config_dir[LEDGER_PATH_MAX];     // share/configurations/<code>
  char data_dir[LEDGER_PATH_MAX];       // explicit developer fixture directory; empty for cloud
  char share_dir[LEDGER_PATH_MAX];      // share/ledger: configurations, add-ons
} ledger_t;

extern ledger_t *g_ledger;
const db_schema_def_t *ledger_local_book_schema(void);
const db_schema_def_t *ledger_cloud_book_schema(void);
database_t *ledger_open_configuration(const char *name,const char *path);
database_t *ledger_open_archived_chart(const char *path);
// Source conventions belong to the book configuration, not the language or primary store.
typedef enum { LEDGER_IMPORT_EXCHANGE=1, LEDGER_IMPORT_ONECD=2, LEDGER_IMPORT_STAGE=4, LEDGER_IMPORT_ODATA=8 } ledger_import_format_t;
#define LEDGER_IMPORT_FILES (LEDGER_IMPORT_EXCHANGE|LEDGER_IMPORT_ONECD|LEDGER_IMPORT_STAGE)
static inline unsigned ledger_import_formats(database_t *cfg) {
  const db_import_option_t *r=cfg?(const void *)send_db_message(cfg,dbFind,MAKEDWORD(TABLE_IMPORT_OPTIONS,0),(void *)(intptr_t)1):NULL;
  return r?((r->enterprise_data_xml?LEDGER_IMPORT_EXCHANGE:0)|(r->onecd_file?LEDGER_IMPORT_ONECD:0)|
            (r->onecd_stage_xml?LEDGER_IMPORT_STAGE:0)|(r->unf_odata_catalogs?LEDGER_IMPORT_ODATA:0)):0;
}
static inline bool ledger_import_allowed(database_t *cfg,unsigned format){return (ledger_import_formats(cfg)&format)!=0;}
static inline const char *ledger_r1_country(database_t *cfg){
  const db_setting_t *profile=cfg?(const void*)send_db_message(cfg,dbFind,TABLE_SETTINGS,(void*)(intptr_t)1):NULL;
  if(!profile)return NULL;
  if(!strcmp(profile->code,"de-2026")&&!strcmp(profile->currency_code,"EUR"))return "DE";
  if(!strcmp(profile->code,"gb-2026")&&!strcmp(profile->currency_code,"GBP"))return "GB";
  if(!strcmp(profile->code,"ie-2026")&&!strcmp(profile->currency_code,"EUR"))return "IE";
  if(!strcmp(profile->code,"mt-2026")&&!strcmp(profile->currency_code,"EUR"))return "MT";
  return NULL;
}
// A separate read-only statement preview; never a 1C import capability.
static inline const char *ledger_camt053_country(database_t *cfg){
  const db_import_option_t *r=cfg?(const void*)send_db_message(cfg,dbFind,TABLE_IMPORT_OPTIONS,(void*)(intptr_t)1):NULL;
  return r && r->camt053_v08_preview ? ledger_r1_country(cfg) : NULL;
}
static inline bool ledger_camt053_allowed(database_t *cfg){return ledger_camt053_country(cfg)!=NULL;}
enum { LEDGER_CAMT053_MAX_BYTES=1024*1024,LEDGER_CAMT053_MAX_ENTRIES=1000,LEDGER_IBAN_MAX=34 };
bool ledger_camt053_iban(const char *text, const char *country, char out[LEDGER_IBAN_MAX+1]);
typedef struct {
  char reference[129],entry_reference[129],booking_date[11],memo[141];
  int64_t minor;
  int document_id,revision_id;
} ledger_camt053_entry_t;
typedef struct {
  char message_id[36],statement_id[36],iban[LEDGER_IBAN_MAX+1],currency[4],from[32],to[32],opening_date[11],closing_date[11];
  int own_account_id;
  bool ledger_matched;
  size_t count;
  int64_t opening_minor,closing_minor,credit_minor,debit_minor;
  ledger_camt053_entry_t entries[LEDGER_CAMT053_MAX_ENTRIES];
} ledger_camt053_preview_t;
bool ledger_bank_posting_matches(database_t *cfg,const db_document_t *doc,const db_entry_t *entry);
bool ledger_bank_statement_matches(database_t *ib,database_t *cfg,const ledger_camt053_preview_t *statement);
bool ledger_camt053_review(database_t *ib,database_t *cfg,const void *bytes,size_t size,ledger_camt053_preview_t *out,char *error,size_t cap);
bool ledger_camt053_review_file(database_t *ib,database_t *cfg,const char *path,ledger_camt053_preview_t *out,char *error,size_t cap);
char *ledger_camt053_text(const ledger_camt053_preview_t *preview);
#define LEDGER_IMPORT_DISABLED "This import format is not supported by the selected accounting configuration."

void ledger_sha256(const unsigned char *data, size_t len, char hex[65]);
bool ledger_attachment_export(database_t *ib, int attachment_id, const char *path);
// Shared fixed-size binary packing for attachment and issued-original rows.
enum { LEDGER_BLOB_CHARS = 2044, LEDGER_BLOB_BYTES = 1533 };
bool ledger_blob_decode(const char *text, size_t length, unsigned char *data, size_t capacity, size_t *bytes);
void ledger_blob_encode(const unsigned char *data, size_t length, char out[LEDGER_BLOB_CHARS + 1]);

// One explicitly issued original per posted document. The returned row is a copy;
// its bytes are read only from the archive and independently checked on export.
int ledger_original_find(database_t *ib, int document_id, db_issued_original_t *out);
bool ledger_original_issue(int document_id, int form_id, db_issued_original_t *out, char *error, size_t cap);
bool ledger_original_export(database_t *ib, int original_id, const char *path);
bool ledger_de_credit_available(void);
bool ledger_de_issue_full_service_credit(int source_id,const char *date,const char *reason,
                                         db_issued_original_t *out,char *error,size_t cap);
// Internal German structured-credit candidate. Read-only; caller owns bytes.
bool ledger_de_credit_candidate(int source_id,const char *candidate_number,const char *date,const char *reason,
                               char **bytes,size_t *length,char *error,size_t cap);

// Restricted local NZ full cancellation with a separately retained original.
bool ledger_nz_correction_available(void);
bool ledger_gb_credit_available(void);
bool ledger_ie_credit_available(void);
bool ledger_mt_credit_available(void);
bool ledger_mt_issue_full_service_credit(int document_id,const char *operating_date,const char *reason,
                                         db_issued_original_t *out,char *error,size_t cap);
bool ledger_ie_issue_full_service_credit(int document_id,const char *operating_date,const char *reason,
                                         db_issued_original_t *out,char *error,size_t cap);
bool ledger_gb_issue_full_offset_credit(int document_id,const char *operating_date,const char *reason,
                                        db_issued_original_t *out,char *error,size_t cap);
bool ledger_nz_cancel_issued_supply(int document_id, const char *provided_date, const char *reason,
                                   db_issued_original_t *out, char *error, size_t cap);
bool ledger_render_supply_correction(const db_document_t *reversal, const db_document_t *source,
                                        const db_print_form_t *form, char **bytes, size_t *length,
                                        char filename[256], char template_hash[65], char *error, size_t cap);

bool ledger_originals_validate(database_t *ib);
int ledger_supplier_original_find(database_t *ib,int document_id,db_supplier_original_t *out);
bool ledger_supplier_review(database_t *ib,database_t *cfg,int document_id,const unsigned char *bytes,size_t size,db_supplier_original_t *out);
bool ledger_supplier_retain(database_t *ib,database_t *cfg,int document_id,const unsigned char *bytes,size_t size,const db_supplier_original_t *reviewed);
bool ledger_supplier_export(database_t *ib,int id,const char *path);
bool ledger_supplier_originals_validate(database_t *ib);
bool ledger_supplier_profile_ok(database_t *ib,const char *profile);
bool ledger_supplier_portability_source_verify(const db_supplier_original_t *receipt,const db_revision_line_t *line,const void *bytes,size_t size);
bool ledger_render_original(const db_document_t *doc, int form_id, char **bytes, size_t *length,
                            char filename[256], char template_hash[65], char *error, size_t cap);


// posting.c — accounting rules over the cfg and ib databases.
// A posting in progress: the document, its type and its currency rate. Scripts
// and plugins (ledger_script.c) add entries through the same functions.
typedef struct {
  database_t *ib, *cfg;
  db_document_t *doc;
  const db_doc_type_t *type;
  double rate;  // national units per document currency unit
  bool *entry_failed;  // transaction-local failure latch, when posting
} ledger_post_t;
// What a posting is about; each side of an entry takes the object its account is analysed by.
typedef struct {
  int counterparty, item, employee, asset, warehouse, contract;
  int debit_subconto2, debit_subconto3, credit_subconto2, credit_subconto3;
} ledger_subjects_t;
typedef struct { double dr, cr, dr_qty, cr_qty, dr_cur, cr_cur; } ledger_turnover_t;
typedef struct { const db_payroll_tax_t *tax; double amount; } ledger_tax_amount_t;
void ledger_add_entry(const ledger_post_t *p, int debit, int credit, double amount, const ledger_subjects_t *s,
                      double quantity, int currency_id, double currency_amount, const char *content);
// Turnovers of account (with subaccounts) before the document being posted plus
// its own entries so far; subconto and currency filter when >= 0.
ledger_turnover_t ledger_turnover(const ledger_post_t *p, int account_id, int subconto_id, int currency_id);
ledger_turnover_t ledger_turnover_slot(const ledger_post_t *p, int account_id, int subconto_id, int currency_id, int slot);
double ledger_rate_on(database_t *ib, int currency_id, const char *date);
int  ledger_field(database_t *db, int table_id, const char *field);
// The account or one of its subaccounts (41.01 is within 41).
bool ledger_account_within(database_t *cfg, int account_id, int parent_id);
// Entries of posted documents in date order, as reports count them. The
// caller frees the array; the entries stay the infobase's.
int  ledger_posted_entries(database_t *ib, db_entry_t ***out);
// Exact UK service invoices use captured allocations. Other documents use the
// settlement account group FIFO. False when no supported debt is available.
bool ledger_document_settlement(database_t *ib, database_t *cfg, int doc_id, double *due, double *paid);
typedef struct {
  int invoice_id;
  int64_t open_minor, limit_minor;
  char number[24], date[16];
} ledger_bank_choice_t;
// Same dated invoice and balance checks as posting, without writing a record.
// Returns a complete list or a negative result; never presents a truncation.
int ledger_bank_choices(database_t *ib, database_t *cfg, const db_document_t *payment,
                        int editing_allocation, ledger_bank_choice_t *choices, size_t capacity,
                        const char **error);
// The infobase table an account is analysed by ("counterparties"), or "".
const char *ledger_subconto_table(database_t *cfg, int account_id);
// The same for analytics slot 1..3 (1C allows three kinds per account); empty or NULL when the slot is unused.
const char *ledger_subconto_slot_table(database_t *cfg, int account_id, int slot);
const db_subconto_kind_t *ledger_subconto_kind(database_t *cfg, int account_id, int slot);
void ledger_recalc_document(database_t *ib, database_t *cfg, int doc_id);
bool ledger_post(database_t *ib, database_t *cfg, int doc_id);
bool ledger_posting_active(void);
bool ledger_exact_posted(database_t *ib, int doc_id);
bool ledger_reversal_linked(database_t *ib, int doc_id);
bool ledger_close_through(database_t *ib, const char *date);
bool ledger_period_closed(database_t *ib, const char *date);
bool ledger_valid_date(const char *date);
bool ledger_period_boundary(database_t *db, char *boundary, size_t size);
bool ledger_close_document_blocks(const db_document_t *doc, const char *date);
int ledger_record_revision(database_t *ib, const db_document_t *doc, const char *action);
int ledger_reverse_posting(database_t *ib, database_t *cfg, int original_id, const char *date, const char *reason);
int ledger_reverse_posting_numbered(database_t *ib, database_t *cfg, int original_id, const char *date,
                                   const char *reason, const char *number);
// Writes the entries posting would, leaving the posted flag and plugins alone:
// the document form previews them in its editing context.
bool ledger_preview_entries(database_t *ib, database_t *cfg, int doc_id);
void ledger_unpost(database_t *ib, database_t *cfg, int doc_id);
bool ledger_number_document(database_t *ib, database_t *cfg, int doc_id);
bool ledger_repost_all(database_t *ib, database_t *cfg);
// Ids of accounts and analytics kinds an infobase adds to its configuration start here.
#define LEDGER_EXT_ID_BASE 1000000
bool ledger_apply_extensions(database_t *ib, database_t *cfg);
// True for a document imported from a 1CD staging file: it keeps its 1C entries.
bool ledger_document_imported(const db_document_t *doc);
// Fills a payroll document: salaries for an accrual, what is owed for a payout.
bool ledger_fill_payroll(database_t *ib, database_t *cfg, int doc_id);
// Rebuilds the transient report tables for the period in report settings.
void ledger_build_reports(database_t *ib, database_t *cfg);
bool ledger_report_session_start(database_t *ib,database_t *cfg);
bool ledger_report_session_set(const db_report_setting_t *selection);
db_report_setting_t *ledger_report_settings(database_t *ib, database_t *cfg);
int  ledger_count_references(database_t *ib, int table_id, const char *field, int id);

// inventory.c — physical stock and holds over Ledger's native accounting journal.
typedef struct { int64_t on_hand, reserved, available; } ledger_stock_t;
bool ledger_stock_balance(database_t *ib, database_t *cfg, int item, int warehouse, ledger_stock_t *out);
// Observation against the current authoritative book only. No correction, valuation, reservation or persisted count.
typedef struct { int item, warehouse, unit; int64_t counted, variance, reserved_shortfall; ledger_stock_t book; } ledger_stocktake_t;
bool ledger_stocktake_preview(database_t *ib, database_t *cfg, int item, int warehouse, int counted_unit,
                              int64_t counted_milli, ledger_stocktake_t *out);

int ledger_stock_reserve(database_t *ib, database_t *cfg, const char *key, int item, int warehouse, int64_t quantity);
int ledger_stock_transfer(database_t *ib, database_t *cfg, const char *key, int item, int warehouse, int destination, int64_t quantity);
int ledger_stock_release(database_t *ib, database_t *cfg, const char *key, int reservation);
int ledger_stock_release_quantity(database_t *ib,database_t *cfg,const char *amendment_key,
                                  int reservation,int64_t expected_remaining,int64_t quantity);
int ledger_stock_reverse_transfer(database_t *ib, database_t *cfg, const char *key, int transfer);
#define LEDGER_MAX_STOCK_ALLOCATIONS 128
typedef struct { int reservation_id; int64_t quantity_milli; } ledger_stock_allocation_t;
int ledger_stock_fulfill_batch(database_t *ib, database_t *cfg, const char *key, int document,
    const ledger_stock_allocation_t *parts, size_t count);
int ledger_stock_fulfill(database_t *ib, database_t *cfg, const char *key, int reservation, int document);
bool ledger_stock_validate_posting(database_t *ib, database_t *cfg, const db_document_t *doc, bool remove);
bool ledger_stock_document_fulfilled(database_t *ib, int document);
bool ledger_stock_workspace(window_t *parent, int item, int warehouse);
// Find one original reservation by its exact source key. A zero remaining
// amount still identifies the original, including after release/fulfillment.
bool ledger_stock_amendment(database_t *ib,const char *key,int reservation,int *id,int64_t *quantity);
bool ledger_stock_hold(database_t *ib, const char *key, int item, int warehouse,
                       int *id, int64_t *original, int64_t *remaining);

// home.c — the start page: the books' checks, money, settlements, documents
// to create and the latest documents, into ib.home_rows and recent_documents.
// entries are the posted entries in date order; period_end bounds the
// balances (empty = the latest document's date, ledger_home_asof()).
void ledger_build_home(database_t *ib, database_t *cfg, db_entry_t **entries, int count, const char *period_end);
const char *ledger_home_asof(void);
// evCommand notification: LOWORD(wparam) names an ib.home_rows row to settle.
#define LEDGER_HOME_SETTLE 0x7e01

// ledger_script.c — the configuration's rules.lua and plugins/*.lua: document
// types, payroll taxes and closing steps the configuration scripts (like a 1C
// configuration's modules), and event subscriptions. Every call is a no-op
// when no script defines the function.
bool ledger_script_open(const char *config_dir, const char *data_dir);
void ledger_script_close(void);
bool ledger_script_in_executor(void);
bool ledger_execute_document(database_t *ib, database_t *cfg, const char *operation, int document_id);
// Execute trusted local Lua; the entire run rolls back on error.
bool ledger_script_run(const char *path, bool writable, char *error, size_t error_sz);
struct lua_State;
// Copies the read-only preview and its media flag to the calling Lua VM.
int ledger_script_recipe_preview(struct lua_State *target, const char *id, const char *payload);
bool ledger_script_service(const char *path, const char *request, bool writable, char *response, size_t response_sz);
bool ledger_script_has(const char *function);
bool ledger_script_post(const ledger_post_t *p, const char *function);
bool ledger_script_validate(const ledger_post_t *p, const char *function);
bool ledger_script_closing(const ledger_post_t *p, const db_closing_rule_t *rule);
bool ledger_script_tax(const ledger_post_t *p, const db_payroll_tax_t *tax, const db_payroll_line_t *line, double ytd, int accruals,
                       double withheld, const ledger_tax_amount_t *so_far, int so_far_count, double *amount);
bool ledger_script_print(const ledger_post_t *p, const db_print_form_t *form, char *error, size_t error_sz);
bool ledger_script_event(const char *event, const ledger_post_t *p);

// ledger_ib.c — the infobase datasource class (db_schema_xml with Ledger's rules).
lresult_t ledger_ib(database_t *db, uint32_t msg, uint32_t wparam, void *lparam);

// print.c — fills the configuration's HTML print-form templates.
// A dated output policy may require a particular form. -1 means invalid policy.
int ledger_required_output(const db_document_t *doc);
int  ledger_print_form(int doc_id, int form_id, char *report, size_t report_sz);
bool ledger_management_report_form(database_t *cfg,const db_print_form_t *form);
bool ledger_management_report_render(const db_print_form_t *form,const char *template_text,char **out,char *error,size_t cap);
bool ledger_preview_report_to(int form_id,const char *path,char *error,size_t cap);
bool ledger_preview_form_to(int doc_id,int form_id,const char *path,char *error,size_t cap);
int  ledger_print_document(int doc_id, char *report, size_t report_sz);
// Writes the configuration's report forms (cash book) for the report period.
int  ledger_print_reports(char *report, size_t report_sz);

// import_1c.c — 1C:Enterprise 8 exchange files (EnterpriseData XML): catalogs
// and opening balances, in one editing context.
typedef struct {
  int counterparties, items, employees, assets, currencies;  // added
  int matched;            // objects already in the infobase
  int entries;            // opening entries written
  int ignored;            // objects of other kinds in the file
  double debit, credit;   // the opening entries' totals
  bool balances_present;  // the file's balances were imported before
  char skipped[256];      // balance documents the configuration has no rule for
  char error[256];
} ledger_import_t;
bool ledger_import_enterprisedata(database_t *ib, database_t *cfg, const char *path, ledger_import_t *out);

// Copies into a record field, cutting at a UTF-8 character boundary: the stores
// write UTF-8, and a name cut inside a Cyrillic letter would not load again.
void ledger_copy_text(char *dst, size_t sz, const char *src);

// import_stage.c — the staging file `inspect_1cd.py export-stage` writes from a
// 1CD file database (orion-1cd-stage-v1). Imported postings keep their 1C
// accounts: the ones the configuration lacks join the infobase (ext_accounts).
// A document found again is rewritten from the file; one 1C marks deleted is
// removed (a closed period or a linked reversal keeps it as it is).
typedef struct {
  int accounts_added, accounts_matched;  // by code against the configuration
  int kinds_added, kinds_mapped;         // analytics kinds: new, or onto a Ledger table
  int updated;                           // records found again through their source identity
  int entries;                           // register movements written as entries
  int lines;                             // rows of tabular sections written as document lines
  int detail_fields;                     // source fields written as document details
  struct { char type[128]; int added, updated, removed, held; } counts[48];  // per 1C metadata type
  int count_types;
  char notes[4096];                      // held-back or unmapped items, one per line
  char error[256];
} ledger_stage_import_t;
bool ledger_import_stage(database_t *ib, database_t *cfg, const char *path, ledger_stage_import_t *out);
// A single import transaction targets the already-open provider; exactly one report is supplied.
bool ledger_import_publish(database_t *ib, database_t *cfg, const char *path,
                           ledger_import_t *exchange, ledger_stage_import_t *stage);
bool ledger_import_converted_1cd(database_t *ib,database_t *cfg,const char *path,ledger_stage_import_t *out);
bool ledger_publish_converted_1cd(database_t *ib,database_t *cfg,const char *path,ledger_stage_import_t *out);
bool ledger_import_stage_memory(database_t *ib,database_t *cfg,const void *bytes,size_t n,ledger_stage_import_t *report);
bool ledger_publish_catalog_stage(database_t *ib,database_t *cfg,const void *bytes,size_t n,ledger_stage_import_t *report);
bool ledger_file_is_stage(const char *path);  // the file's first line names the staging format
// The report as text: the totals alone when summary, else a line per 1C type and every note.
size_t ledger_stage_report(const ledger_stage_import_t *r, char *buf, size_t sz, bool summary);
// Source metadata from the staging file header; does not import anything.
typedef struct {
  char source_file[256];
  char source_size[20];
  char source_sha256[65];
  char format_version[16];
  char locale[8];
  char config_name[64];
  char config_version[16];
  int accounts, records, documents, movements, skipped, external_attachments;
} ledger_stage_header_t;
bool ledger_stage_header(const char *path, ledger_stage_header_t *out);

// A review owns one parsed snapshot; confirm or discard it without reopening the selected path.
typedef struct ledger_import_review_s ledger_import_review_t;
typedef struct { ledger_stage_header_t stage; char format[160]; int objects, catalogs, documents; } ledger_import_summary_t;
ledger_import_review_t *ledger_import_review_open(database_t *ib,database_t *cfg,const char *path,ledger_import_format_t kind,ledger_import_summary_t *summary);
void ledger_import_review_close(ledger_import_review_t *review);
bool ledger_import_review_publish(database_t *ib,database_t *cfg,ledger_import_review_t *review,ledger_import_t *exchange,ledger_stage_import_t *stage);

// ledger_addons.c — external processings: an add-on's .orion form driven by
// its Lua script, with the "ledger" module for accounts, turnovers and posting.
void ledger_addons_init(void);
void ledger_open_addon(void);
void ledger_open_assistant(void);
void ledger_show_assistant(void);
void ledger_position_assistant(void);
void ledger_close_assistant(void);
void ledger_assistant_books_changed(void);
bool ledger_open_record(const char *table, int id);

// controller.c — commands and views.
bool ledger_ui_open(const char *directory);
void ledger_ui_close(void);
bool     ledger_command_allowed(uint16_t id);
bool     ledger_document_type_allowed(const db_doc_type_t *type);
void     ledger_command(uint16_t id);
void     ledger_refresh_views(void);
// Does what a row of ib.home_rows offers: the Home page's click, the assistant's choice.
void     ledger_home_perform(int row_id);
void     ledger_update_status(void);
result_t ledger_main_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
result_t ledger_ribbon_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
result_t ledger_quick_access_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);

#endif // __LEDGER_H__
