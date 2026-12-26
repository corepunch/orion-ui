#include "test_framework.h"
#include "apps/ledger/ledger.h"
#include "apps/ledger/tests/test_databases.h"

#define CONFIGS "apps/ledger/share/configurations/"

static ledger_t payroll_window;

static int payroll_type_id(void) {
  const db_doc_type_t *type = (void *)send_db_message(payroll_window.cfg, dbFind,
    MAKEDWORD(TABLE_DOC_TYPES, ledger_field(payroll_window.cfg, TABLE_DOC_TYPES, "code")), "payroll");
  return type ? type->id : 0;
}

static int make_payroll(const char *date, bool with_line) {
  db_document_t draft = { .doc_type_id = payroll_type_id() };
  snprintf(draft.date, sizeof(draft.date), "%s", date);
  const db_document_t *saved = (void *)send_db_message(payroll_window.ib, dbInsert,
    TABLE_DOCUMENTS, &draft);
  if (!saved) return 0;
  int id = saved->id;
  if (with_line) {
    db_payroll_line_t line = { .document_id = id, .employee_id = 1, .amount = 3000.00 };
    if (!send_db_message(payroll_window.ib, dbInsert, TABLE_PAYROLL_LINES, &line)) return 0;
  }
  return id;
}

static bool supported_payroll(const char *date) {
  int id = make_payroll(date, true);
  if (!id || !ledger_preview_entries(payroll_window.ib, payroll_window.cfg, id) ||
      !ledger_post(payroll_window.ib, payroll_window.cfg, id)) return false;
  const db_payroll_line_t *line = (void *)send_db_message(payroll_window.ib, dbFind,
    MAKEDWORD(TABLE_PAYROLL_LINES, ledger_field(payroll_window.ib, TABLE_PAYROLL_LINES, "document_id")),
    (void *)(intptr_t)id);
  const db_document_t *doc = (void *)send_db_message(payroll_window.ib, dbFind,
    TABLE_DOCUMENTS, (void *)(intptr_t)id);
  return line && doc && doc->posted && line->withheld > 0 && line->contributions > 0 &&
    ledger_count_references(payroll_window.ib, TABLE_ENTRIES, "document_id", id) > 0 &&
    ledger_count_references(payroll_window.ib, TABLE_POSTING_REVISIONS, "document_id", id) == 1;
}

static bool refused_payroll(const char *date, bool with_line) {
  int id = make_payroll(date, with_line);
  if (!id) return false;
  bool preview_refused = !ledger_preview_entries(payroll_window.ib, payroll_window.cfg, id);
  bool post_refused = !ledger_post(payroll_window.ib, payroll_window.cfg, id);
  const db_document_t *doc = (void *)send_db_message(payroll_window.ib, dbFind,
    TABLE_DOCUMENTS, (void *)(intptr_t)id);
  const db_payroll_line_t *line = with_line ? (void *)send_db_message(payroll_window.ib, dbFind,
    MAKEDWORD(TABLE_PAYROLL_LINES, ledger_field(payroll_window.ib, TABLE_PAYROLL_LINES, "document_id")),
    (void *)(intptr_t)id) : NULL;
  return preview_refused && post_refused && doc && !doc->posted &&
    (!with_line || (line && line->withheld == 0 && line->contributions == 0)) &&
    ledger_count_references(payroll_window.ib, TABLE_ENTRIES, "document_id", id) == 0 &&
    ledger_count_references(payroll_window.ib, TABLE_POSTING_REVISIONS, "document_id", id) == 0;
}

static void country_case(const char *config, int known_posted_id) {
  char title[160];
  snprintf(title, sizeof(title), "%s payroll allows 2025/2026 and refuses unreviewed dates", config);
  TEST(title);
  memset(&payroll_window, 0, sizeof(payroll_window));
  g_ledger = &payroll_window;
  snprintf(payroll_window.configuration, sizeof(payroll_window.configuration), "%s", config);
  snprintf(payroll_window.config_dir, sizeof(payroll_window.config_dir), "%s%s", CONFIGS, config);
  char filename[sizeof(payroll_window.config_dir) + sizeof("/configuration.lua")];
  snprintf(filename, sizeof(filename), "%s/configuration.lua", payroll_window.config_dir);
  payroll_window.cfg = ledger_test_writable_seed("cfg", "db_schema_xml", &ledger_cfg_schema, filename);
  snprintf(filename, sizeof(filename), "%s/demo.xml", payroll_window.config_dir);
  payroll_window.ib = ledger_test_infobase(filename);
  ASSERT_NOT_NULL(payroll_window.cfg);
  ASSERT_NOT_NULL(payroll_window.ib);
  register_database("cfg", payroll_window.cfg);
  register_database("ib", payroll_window.ib);
  snprintf(payroll_window.data_dir, sizeof(payroll_window.data_dir), "%s", payroll_window.ib->source_path);
  char *last = strrchr(payroll_window.data_dir, '/');
  ASSERT_NOT_NULL(last);
  *last = 0;
  ASSERT_TRUE(ledger_script_open(payroll_window.config_dir, payroll_window.data_dir));
  ASSERT_TRUE(ledger_repost_all(payroll_window.ib, payroll_window.cfg));
  const db_document_t *existing = (void *)send_db_message(payroll_window.ib, dbFind,
    TABLE_DOCUMENTS, (void *)(intptr_t)known_posted_id);
  ASSERT(existing && existing->posted, "an already-posted demo payroll remains open and posted");
  ASSERT_TRUE(supported_payroll("2025-11-30"));
  ASSERT_TRUE(supported_payroll("2026-11-30"));
  ASSERT_TRUE(refused_payroll("2024-12-31", true));
  ASSERT_TRUE(refused_payroll("2027-01-01", true));
  ASSERT_TRUE(refused_payroll("2027-01-01", false));
  ledger_script_close();
  destroy_database(payroll_window.ib);
  destroy_database(payroll_window.cfg);
  PASS();
}

int main(void) {
  TEST_START("RU/DE payroll reviewed effective windows");
  DB_CLASS(db_schema_xml);
  DB_CLASS(ledger_ib);
  country_case("ru-2026", 14);
  country_case("de-2026", 8);
  TEST_END();
}
