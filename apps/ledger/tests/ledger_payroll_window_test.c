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

static int make_payroll_for(const char *date, bool with_line, int employee, double amount) {
  db_document_t draft = { .doc_type_id = payroll_type_id() };
  snprintf(draft.date, sizeof(draft.date), "%s", date);
  const db_document_t *saved = (void *)send_db_message(payroll_window.ib, dbInsert,
    TABLE_DOCUMENTS, &draft);
  if (!saved) return 0;
  int id = saved->id;
  if (with_line) {
    db_payroll_line_t line = { .document_id = id, .employee_id = employee, .amount = amount };
    if (!send_db_message(payroll_window.ib, dbInsert, TABLE_PAYROLL_LINES, &line)) return 0;
  }
  return id;
}

static int make_payroll(const char *date, bool with_line) {
  return make_payroll_for(date, with_line, 1, 3000.00);
}

static const db_payroll_line_t *find_payroll_line(int document, int employee) {
  result_node_t *rows = (void *)send_db_message(payroll_window.ib, dbFetch,
    MAKEDWORD(TABLE_PAYROLL_LINES, ledger_field(payroll_window.ib, TABLE_PAYROLL_LINES, "document_id")),
    (void *)(intptr_t)document);
  const db_payroll_line_t *found = NULL;
  for (result_node_t *n = rows; n; n = n->next) {
    const db_payroll_line_t *line = *(db_payroll_line_t **)n->data;
    if (line->employee_id == employee) found = line;
  }
  free_result_list(rows);
  return found;
}

static bool post_payroll_for(const char *date, int employee, double amount, double *withheld) {
  int id = make_payroll_for(date, true, employee, amount);
  if (!id || !ledger_preview_entries(payroll_window.ib, payroll_window.cfg, id) ||
      !ledger_post(payroll_window.ib, payroll_window.cfg, id)) return false;
  const db_payroll_line_t *line = find_payroll_line(id, employee);
  if (!line || !withheld) return false;
  *withheld = line->withheld;
  return true;
}

static bool refused_duplicate_employee_lines(void) {
  int id = make_payroll_for("2026-04-15", false, 0, 0);
  if (!id) return false;
  db_payroll_line_t first = { .document_id = id, .employee_id = 2, .amount = 60000.00 };
  db_payroll_line_t second = { .document_id = id, .employee_id = 2, .amount = 60000.00 };
  if (!send_db_message(payroll_window.ib, dbInsert, TABLE_PAYROLL_LINES, &first) ||
      !send_db_message(payroll_window.ib, dbInsert, TABLE_PAYROLL_LINES, &second)) return false;
  bool preview_refused = !ledger_preview_entries(payroll_window.ib, payroll_window.cfg, id);
  bool post_refused = !ledger_post(payroll_window.ib, payroll_window.cfg, id);
  const db_document_t *doc = (void *)send_db_message(payroll_window.ib, dbFind,
    TABLE_DOCUMENTS, (void *)(intptr_t)id);
  result_node_t *rows = (void *)send_db_message(payroll_window.ib, dbFetch,
    MAKEDWORD(TABLE_PAYROLL_LINES, ledger_field(payroll_window.ib, TABLE_PAYROLL_LINES, "document_id")),
    (void *)(intptr_t)id);
  int unchanged_lines = 0;
  for (result_node_t *n = rows; n; n = n->next) {
    const db_payroll_line_t *line = *(db_payroll_line_t **)n->data;
    if (line->withheld == 0 && line->contributions == 0 && line->net == 0) unchanged_lines++;
  }
  free_result_list(rows);
  return preview_refused && post_refused && doc && !doc->posted && unchanged_lines == 2 &&
    ledger_count_references(payroll_window.ib, TABLE_ENTRIES, "document_id", id) == 0 &&
    ledger_count_references(payroll_window.ib, TABLE_POSTING_REVISIONS, "document_id", id) == 0;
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

static bool posted_payroll_is_unchanged_when_date_becomes_unsupported(void) {
  int id = make_payroll("2026-10-15", true);
  if (!id || !ledger_preview_entries(payroll_window.ib, payroll_window.cfg, id) ||
      !ledger_post(payroll_window.ib, payroll_window.cfg, id)) return false;
  const db_payroll_line_t *stored = (void *)send_db_message(payroll_window.ib, dbFind,
    MAKEDWORD(TABLE_PAYROLL_LINES, ledger_field(payroll_window.ib, TABLE_PAYROLL_LINES, "document_id")),
    (void *)(intptr_t)id);
  const db_document_t *document = (void *)send_db_message(payroll_window.ib, dbFind,
    TABLE_DOCUMENTS, (void *)(intptr_t)id);
  if (!stored || !document || !document->posted) return false;
  db_payroll_line_t before = *stored;
  int entries_before = ledger_count_references(payroll_window.ib, TABLE_ENTRIES, "document_id", id);
  int revisions_before = ledger_count_references(payroll_window.ib, TABLE_POSTING_REVISIONS, "document_id", id);
  db_document_t changed = *document;
  snprintf(changed.date, sizeof(changed.date), "2027-01-01");
  if (!send_db_message(payroll_window.ib, dbUpdate, TABLE_DOCUMENTS, &changed)) return false;
  stored = (void *)send_db_message(payroll_window.ib, dbFind,
    MAKEDWORD(TABLE_PAYROLL_LINES, ledger_field(payroll_window.ib, TABLE_PAYROLL_LINES, "document_id")),
    (void *)(intptr_t)id);
  document = (void *)send_db_message(payroll_window.ib, dbFind,
    TABLE_DOCUMENTS, (void *)(intptr_t)id);
  return stored && document && document->posted &&
    stored->amount == before.amount && stored->withheld == before.withheld &&
    stored->contributions == before.contributions && stored->net == before.net &&
    document->amount == changed.amount && document->total == changed.total &&
    ledger_count_references(payroll_window.ib, TABLE_ENTRIES, "document_id", id) == entries_before &&
    ledger_count_references(payroll_window.ib, TABLE_POSTING_REVISIONS, "document_id", id) == revisions_before;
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

static bool refused_mutated_payroll_tax(const char *code, bool duplicate) {
  const db_payroll_tax_t *saved = (void *)send_db_message(payroll_window.cfg, dbFind,
    MAKEDWORD(TABLE_PAYROLL_TAXES, ledger_field(payroll_window.cfg, TABLE_PAYROLL_TAXES, "code")), (void *)code);
  if (!saved) return false;
  db_payroll_tax_t original = *saved;
  int duplicate_id = 0;
  if (duplicate) {
    db_payroll_tax_t copy = original;
    copy.id = 0;
    const db_payroll_tax_t *inserted = (void *)send_db_message(payroll_window.cfg, dbInsert,
      TABLE_PAYROLL_TAXES, &copy);
    if (!inserted) return false;
    duplicate_id = inserted->id;
  } else {
    db_payroll_tax_t removed = original;
    snprintf(removed.valid_to, sizeof(removed.valid_to), "2026-12-30");
    if (!send_db_message(payroll_window.cfg, dbUpdate, TABLE_PAYROLL_TAXES, &removed)) return false;
  }

  bool refused = refused_payroll("2026-12-31", true);
  bool restored;
  if (duplicate)
    restored = send_db_message(payroll_window.cfg, dbDelete, TABLE_PAYROLL_TAXES,
                               (void *)(intptr_t)duplicate_id) != 0;
  else
    restored = send_db_message(payroll_window.cfg, dbUpdate, TABLE_PAYROLL_TAXES, &original) != 0;
  return refused && restored;
}

static bool refused_overlapping_prior_payroll_tax(const char *prior_code) {
  const db_payroll_tax_t *saved = (void *)send_db_message(payroll_window.cfg, dbFind,
    MAKEDWORD(TABLE_PAYROLL_TAXES, ledger_field(payroll_window.cfg, TABLE_PAYROLL_TAXES, "code")), (void *)prior_code);
  if (!saved) return false;
  db_payroll_tax_t original = *saved;
  db_payroll_tax_t overlapping = original;
  snprintf(overlapping.valid_to, sizeof(overlapping.valid_to), "2026-12-31");
  if (!send_db_message(payroll_window.cfg, dbUpdate, TABLE_PAYROLL_TAXES, &overlapping)) return false;
  bool refused = refused_payroll("2026-12-31", true);
  bool restored = send_db_message(payroll_window.cfg, dbUpdate, TABLE_PAYROLL_TAXES, &original) != 0;
  return refused && restored;
}

static bool refused_replaced_current_payroll_tax(const char *current_code, const char *prior_code) {
  const db_payroll_tax_t *current_saved = (void *)send_db_message(payroll_window.cfg, dbFind,
    MAKEDWORD(TABLE_PAYROLL_TAXES, ledger_field(payroll_window.cfg, TABLE_PAYROLL_TAXES, "code")), (void *)current_code);
  const db_payroll_tax_t *prior_saved = (void *)send_db_message(payroll_window.cfg, dbFind,
    MAKEDWORD(TABLE_PAYROLL_TAXES, ledger_field(payroll_window.cfg, TABLE_PAYROLL_TAXES, "code")), (void *)prior_code);
  if (!current_saved || !prior_saved) return false;
  db_payroll_tax_t current = *current_saved, prior = *prior_saved;
  db_payroll_tax_t hidden_prior = prior;
  snprintf(hidden_prior.code, sizeof(hidden_prior.code), "hidden_old");
  if (!send_db_message(payroll_window.cfg, dbUpdate, TABLE_PAYROLL_TAXES, &hidden_prior)) return false;
  db_payroll_tax_t replacement = current;
  snprintf(replacement.code, sizeof(replacement.code), "%s", prior_code);
  if (!send_db_message(payroll_window.cfg, dbUpdate, TABLE_PAYROLL_TAXES, &replacement)) {
    send_db_message(payroll_window.cfg, dbUpdate, TABLE_PAYROLL_TAXES, &prior);
    return false;
  }
  bool refused = refused_payroll("2026-12-31", true);
  bool restored_current = send_db_message(payroll_window.cfg, dbUpdate, TABLE_PAYROLL_TAXES, &current) != 0;
  bool restored_prior = send_db_message(payroll_window.cfg, dbUpdate, TABLE_PAYROLL_TAXES, &prior) != 0;
  return refused && restored_current && restored_prior;
}

static bool refused_early_soli(void) {
  const db_payroll_tax_t *saved = (void *)send_db_message(payroll_window.cfg, dbFind,
    MAKEDWORD(TABLE_PAYROLL_TAXES, ledger_field(payroll_window.cfg, TABLE_PAYROLL_TAXES, "code")), "soli");
  if (!saved) return false;
  db_payroll_tax_t original = *saved;
  db_payroll_tax_t premature = original;
  snprintf(premature.valid_from, sizeof(premature.valid_from), "2025-01-01");
  if (!send_db_message(payroll_window.cfg, dbUpdate, TABLE_PAYROLL_TAXES, &premature)) return false;
  bool refused = refused_payroll("2025-11-30", true);
  bool restored = send_db_message(payroll_window.cfg, dbUpdate, TABLE_PAYROLL_TAXES, &original) != 0;
  return refused && restored;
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
  const char *mutated_tax = !strcmp(config, "ru-2026") ? "contributions" : "lst";
  const char *prior_tax = !strcmp(config, "ru-2026") ? "contributions_2" : "lst_2025";
  ASSERT_TRUE(refused_mutated_payroll_tax(mutated_tax, false));
  ASSERT_TRUE(refused_mutated_payroll_tax(mutated_tax, true));
  ASSERT_TRUE(refused_overlapping_prior_payroll_tax(prior_tax));
  ASSERT_TRUE(refused_replaced_current_payroll_tax(mutated_tax, prior_tax));
  if (!strcmp(config, "de-2026")) ASSERT_TRUE(refused_early_soli());
  ASSERT_TRUE(supported_payroll("2026-12-31"));
  ASSERT_TRUE(posted_payroll_is_unchanged_when_date_becomes_unsupported());
  ASSERT_TRUE(refused_payroll("2024-12-31", true));
  ASSERT_TRUE(refused_payroll("2027-01-01", true));
  ASSERT_TRUE(refused_payroll("2027-01-01", false));
  ledger_script_close();
  destroy_database(payroll_window.ib);
  destroy_database(payroll_window.cfg);
  PASS();
}

static void russian_monthly_deduction_case(void) {
  TEST("RU cumulative NDFL uses one allowance per calendar month and actual prior withholding");
  memset(&payroll_window, 0, sizeof(payroll_window));
  g_ledger = &payroll_window;
  snprintf(payroll_window.configuration, sizeof(payroll_window.configuration), "ru-2026");
  snprintf(payroll_window.config_dir, sizeof(payroll_window.config_dir), "%sru-2026", CONFIGS);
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
  const db_payroll_line_t *march = find_payroll_line(14, 2);
  ASSERT(march && march->withheld == 15418, "existing March 2026 allowance and withholding are preserved");
  ASSERT_TRUE(refused_duplicate_employee_lines());

  const db_employee_t *employee = (void *)send_db_message(payroll_window.ib, dbFind,
    TABLE_EMPLOYEES, (void *)(intptr_t)2);
  ASSERT_NOT_NULL(employee);
  db_employee_t comparison_employee = *employee;
  comparison_employee.id = 0;
  snprintf(comparison_employee.name, sizeof(comparison_employee.name), "Synthetic monthly tax comparison");
  snprintf(comparison_employee.position, sizeof(comparison_employee.position), "Synthetic payroll comparison");
  snprintf(comparison_employee.tax_id, sizeof(comparison_employee.tax_id), "770000000004");
  const db_employee_t *saved_comparison = (void *)send_db_message(payroll_window.ib, dbInsert,
    TABLE_EMPLOYEES, &comparison_employee);
  ASSERT_NOT_NULL(saved_comparison);
  int comparison_id = saved_comparison->id;
  double comparison_march = 0, comparison_april = 0;
  ASSERT_TRUE(post_payroll_for("2026-03-31", comparison_id, 120000.00, &comparison_march));
  ASSERT(comparison_march == 15418, "comparison employee receives the same one-month allowance");
  ASSERT_TRUE(post_payroll_for("2026-04-30", comparison_id, 120000.00, &comparison_april));
  double split_first = 0, split_second = 0;
  ASSERT_TRUE(post_payroll_for("2026-04-30", 2, 60000.00, &split_first));
  ASSERT_TRUE(post_payroll_for("2026-04-30", 2, 60000.00, &split_second));
  ASSERT(split_first + split_second == comparison_april,
    "same-day split payroll has the same cumulative withholding as one monthly accrual");

  double other_employee = 0;
  ASSERT_TRUE(post_payroll_for("2026-04-30", 1, 100000.00, &other_employee));
  ASSERT(other_employee == 13000, "another employee's cumulative income and withholding remain separate");
  double may = 0;
  ASSERT_TRUE(post_payroll_for("2026-05-31", 2, 120000.00, &may));
  ASSERT(may == 15418, "the next calendar month receives one new monthly allowance");

  double june_first = 0, june_at_limit = 0, june_over_limit = 0;
  ASSERT_TRUE(post_payroll_for("2026-06-30", 2, 89999.00, &june_first));
  ASSERT_TRUE(post_payroll_for("2026-06-30", 2, 1.00, &june_at_limit));
  ASSERT_TRUE(post_payroll_for("2026-06-30", 2, 1.00, &june_over_limit));
  ASSERT(june_first == 11518 && june_at_limit == 0 && june_over_limit == 182,
    "450,000 keeps the June allowance; one ruble above it removes June's allowance and catches up actual withholding");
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
  russian_monthly_deduction_case();
  TEST_END();
}
