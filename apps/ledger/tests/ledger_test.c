// ledger_test.c — schema-driven database, posting rules, payroll, fixed
// assets, currencies, month-end closing, reports and print forms, exercised
// on the current RU/DE configurations and demos, with isolated boundary records.
// Historical 1C imports below deliberately retain their source dates.

#include "test_framework.h"
#include "apps/ledger/ledger.h"
#include "apps/ledger/tests/test_databases.h"
#include "apps/ledger/tests/fixtures/issued_original_fixture.h"
#include <math.h>
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <orion/user/file.h>
#include <orion/user/money.h>

#define SHARE "apps/ledger/share/configurations"
#define TMP_DIR "build/test-ledger"

#define EACH_RECORD(type, var, list) \
  for (result_node_t *var##_node = (list); var##_node; var##_node = var##_node->next) \
    for (type *var = *(type **)var##_node->data; var; var = NULL)

static ledger_t g_test_ledger;

static void report_through(const char *date) {
  db_report_setting_t *rs = ledger_report_settings(g_ledger->ib, g_ledger->cfg);
  snprintf(rs->date_to, sizeof(rs->date_to), "%s", date);
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
}

static database_t *open_db(const char *name, const db_schema_def_t *schema, const char *path) {
  database_t *db = ledger_test_writable_seed(name, strcmp(name, "ib") ? "db_schema_xml" : "ledger_ib", schema, path);
  if (db) register_database(name, db);
  return db;
}

static void setup(void) {
  DB_CLASS(db_schema_xml);
  DB_CLASS(ledger_ib);
  memset(&g_test_ledger, 0, sizeof(g_test_ledger));
  g_ledger = &g_test_ledger;
  snprintf(g_ledger->config_dir, sizeof(g_ledger->config_dir), SHARE "/ru-2026");
  snprintf(g_ledger->data_dir, sizeof(g_ledger->data_dir), TMP_DIR);
  axMkDir("build");
  axMkDir(TMP_DIR);
  g_ledger->cfg = open_db("cfg", &ledger_cfg_schema, SHARE "/ru-2026/configuration.lua");
  g_ledger->ib = open_db("ib", &ledger_ib_schema, SHARE "/ru-2026/demo.xml");
  ledger_script_open(g_ledger->config_dir, TMP_DIR);
  ledger_repost_all(g_ledger->ib, g_ledger->cfg);
  report_through("2026-03-31");
}

static void *find_by(database_t *db, int table, const char *field, const char *value) {
  return (void *)send_db_message(db, dbFind, MAKEDWORD(table, ledger_field(db, table, field)), (void *)value);
}

static const db_balance_t *balance(const char *code) {
  db_account_t *a = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", code);
  return a ? (const db_balance_t *)send_db_message(g_ledger->ib, dbFind,
               MAKEDWORD(TABLE_BALANCES, ledger_field(g_ledger->ib, TABLE_BALANCES, "account_id")),
               (void *)(intptr_t)a->id) : NULL;
}

static bool approx(double a, double b) { return fabs(a - b) < 0.005; }

static void test_configuration_loads(void) {
  TEST("configuration: chart of accounts, rates and document types load from Lua");
  result_node_t *accounts = (result_node_t *)send_db_message(g_ledger->cfg, dbFetch, MAKEDWORD(TABLE_ACCOUNTS, 0), NULL);
  int n = count_result_list(accounts);
  free_result_list(accounts);
  ASSERT(n > 50, "chart of accounts should be complete");
  db_account_t *goods = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "41.01");
  ASSERT_NOT_NULL(goods);
  ASSERT_STR_EQUAL(goods->name, "Товары на складах");
  db_vat_rate_t *vat = (db_vat_rate_t *)send_db_message(g_ledger->cfg, dbFind, MAKEDWORD(TABLE_VAT_RATES, 0), (void *)(intptr_t)1);
  ASSERT(vat && approx(vat->rate, 22), "2026 standard VAT rate is 22%");
  PASS();
}

static void test_joins_cross_databases(void) {
  TEST("schema joins: ib.documents -> cfg.doc_types and nested item.unit paths");
  db_document_t *doc = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "ПТ-0001");
  ASSERT_NOT_NULL(doc);
  char buf[256];
  ASSERT_TRUE(db_get_field_text(g_ledger->ib, TABLE_DOCUMENTS, doc, "doc_type.name", buf, sizeof(buf)));
  ASSERT_STR_EQUAL(buf, "Поступление товаров");
  ASSERT_TRUE(db_get_field_text(g_ledger->ib, TABLE_DOCUMENTS, doc, "doc_type.debit.code", buf, sizeof(buf)));
  ASSERT_STR_EQUAL(buf, "41.01");
  ASSERT_TRUE(db_get_field_text(g_ledger->ib, TABLE_DOCUMENTS, doc, "total", buf, sizeof(buf)));
  ASSERT_STR_EQUAL(buf, "213880.00");
  db_doc_line_t *line = (db_doc_line_t *)send_db_message(g_ledger->ib, dbFind, MAKEDWORD(TABLE_DOC_LINES, 0), (void *)(intptr_t)1);
  ASSERT_TRUE(db_get_field_text(g_ledger->ib, TABLE_DOC_LINES, line, "item.unit.code", buf, sizeof(buf)));
  ASSERT_STR_EQUAL(buf, "778");
  ASSERT_TRUE(db_get_field_text(g_ledger->ib, TABLE_DOC_LINES, line, "quantity", buf, sizeof(buf)));
  ASSERT_STR_EQUAL(buf, "100.000");
  PASS();
}

static void test_posting_rules(void) {
  TEST("posting: receipt lines write Dt 41.01 Kt 60.01 and Dt 19.03 Kt 60.01 with subconto");
  db_document_t *doc = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "ПТ-0001");
  ASSERT(doc && doc->posted, "demo receipt is posted");
  ASSERT(approx(doc->amount, 100*450 + 10*5200 + 3*24000 + 20*350) && approx(doc->vat, 169000*.22 + 7000*.10) && approx(doc->total, 213880), "receipt totals");
  result_node_t *entries = (result_node_t *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)doc->id);
  ASSERT_EQUAL(count_result_list(entries), 8);  // goods and tax entry per line
  char dr[16], cr[16], item[64], party[64];
  db_entry_t *e = *(db_entry_t **)entries->data;
  db_get_field_text(g_ledger->ib, TABLE_ENTRIES, e, "debit.code", dr, sizeof(dr));
  db_get_field_text(g_ledger->ib, TABLE_ENTRIES, e, "credit.code", cr, sizeof(cr));
  db_get_field_text(g_ledger->ib, TABLE_ENTRIES, e, "debit_subconto.sku", item, sizeof(item));
  db_get_field_text(g_ledger->ib, TABLE_ENTRIES, e, "credit_subconto.tax_id", party, sizeof(party));
  bool ok = !strcmp(dr, "41.01") && !strcmp(cr, "60.01") && approx(e->amount, 45000) && approx(e->quantity, 100) &&
            !strcmp(item, "00001") && !strcmp(party, "7705123456");
  free_result_list(entries);
  ASSERT(ok, "net amount entry carries the item on the debit side and the supplier on the credit side");
  PASS();
}

static double entry_sum(const char *debit, const char *credit) {
  db_account_t *dr = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", debit), *cr = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", credit);
  double sum = 0;
  result_node_t *entries = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_ENTRIES, 0), NULL);
  const db_report_setting_t *rs = ledger_report_settings(g_ledger->ib, g_ledger->cfg);
  for (result_node_t *n = entries; n; n = n->next) {
    db_entry_t *e = *(db_entry_t **)n->data;
    if ((rs->date_from[0] && strcmp(e->date, rs->date_from) < 0) ||
        (rs->date_to[0] && strcmp(e->date, rs->date_to) > 0)) continue;
    if (dr && cr && e->debit_id == dr->id && e->credit_id == cr->id) sum += e->amount;
  }
  free_result_list(entries);
  return sum;
}

static void test_cost_of_sales(void) {
  TEST("sale: goods leave 41.01 for 90.02 at average cost, item and quantity on the credit side");
  ASSERT(approx(entry_sum("90.02", "41.01"), 2 * 24000 + 1500 + 5 * 350), "two monitors at 24 000, opening-stock keyboard at 1 500 and five books at 350");
  const db_balance_t *goods = balance("41.01");
  ASSERT(goods && approx(goods->balance_dr, 7500 + 176000 + 500 * 80.9 - 51250), "stock after the sale");
  PASS();
}

static void test_settlement(void) {
  TEST("settlement: a sale is paid by the customer's receipt, a purchase stays owed, a VAT deduction raises no debt");
  double due, paid;
  const db_document_t *sale = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "РТ-0001");
  const db_document_t *equipment = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "ПО-0001");
  const db_document_t *deduction = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "ВН-0001");
  ASSERT(sale && equipment && deduction, "demo documents");
  ASSERT_TRUE(ledger_document_settlement(g_ledger->ib, g_ledger->cfg, sale->id, &due, &paid));
  ASSERT(approx(due, 73938) && approx(paid, 73938), "РТ-0001 is paid by ПКО-0001");
  ASSERT_TRUE(ledger_document_settlement(g_ledger->ib, g_ledger->cfg, equipment->id, &due, &paid));
  ASSERT(approx(due, 73200) && approx(paid, 0), "the printer is still owed to the supplier");
  ASSERT_FALSE(ledger_document_settlement(g_ledger->ib, g_ledger->cfg, deduction->id, &due, &paid));
  PASS();
}

static void test_payroll(void) {
  TEST("payroll: accrual with income tax withheld and contributions; bank payout of net pay; fill");
  db_document_t *accrual = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "НЗ-0001");
  ASSERT(accrual && approx(accrual->total, 360000), "gross payroll");
  db_payroll_line_t *line = (db_payroll_line_t *)send_db_message(g_ledger->ib, dbFind, MAKEDWORD(TABLE_PAYROLL_LINES, 0), (void *)(intptr_t)1);
  ASSERT(line && approx(line->withheld, 150000 * 0.13) && approx(line->contributions, 150000 * 0.302) && approx(line->net, 130500),
         "13 % for first bracket; 30 % plus 0.2 % contributions");
  ASSERT(approx(balance("68.01")->balance_cr, 19500 + 15418 + 11154) && approx(balance("69")->balance_cr, 360000 * .302), "taxes owed");
  ASSERT(approx(balance("70")->balance_cr, 0) && approx(balance("70")->debit_turnover, 360000), "net pay paid through the bank");
  char buf[128];
  result_node_t *rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_PAYROLL_ROWS, 0), NULL);
  ASSERT(count_result_list(rows) == 3, "payroll statement per employee");
  db_get_field_text(g_ledger->ib, TABLE_PAYROLL_ROWS, *(void **)rows->data, "employee.position", buf, sizeof(buf));
  free_result_list(rows);
  ASSERT_STR_EQUAL(buf, "Генеральный директор");
  db_document_t blank = { .doc_type_id = 11 };
  snprintf(blank.date, sizeof(blank.date), "2026-04-30");
  db_document_t *april = (db_document_t *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &blank);
  int id = april->id;
  ledger_fill_payroll(g_ledger->ib, g_ledger->cfg, id);
  ASSERT(ledger_count_references(g_ledger->ib, TABLE_PAYROLL_LINES, "document_id", id) == 3 && approx(april->total, 360000), "filled with salaries");
  send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_PAYROLL_LINES, "document_id", id), 0);
  PASS();
}

static void test_polymorphic_analytics(void) {
  TEST("analytics: each side names the catalog its account is analysed by");
  db_document_t *payout = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "ВЗ-0001");
  result_node_t *entries = (result_node_t *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)payout->id);
  char dr[128], cr[128];
  db_entry_t *e = *(db_entry_t **)entries->data;
  db_get_field_text(g_ledger->ib, TABLE_ENTRIES, e, "debit_subconto.name", dr, sizeof(dr));
  db_get_field_text(g_ledger->ib, TABLE_ENTRIES, e, "credit_subconto.name", cr, sizeof(cr));
  free_result_list(entries);
  ASSERT_STR_EQUAL(dr, "Петров Петр Петрович");
  ASSERT_STR_EQUAL(cr, "");
  ASSERT_STR_EQUAL(ledger_subconto_table(g_ledger->cfg, ((db_account_t *)find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "02"))->id), "assets");
  PASS();
}

static void test_fixed_assets(void) {
  TEST("fixed assets: put into service, straight-line depreciation from the next month");
  db_asset_t *printer = (db_asset_t *)send_db_message(g_ledger->ib, dbFind, MAKEDWORD(TABLE_ASSETS, 0), (void *)(intptr_t)2);
  ASSERT_STR_EQUAL(printer->commissioned, "2026-03-14");
  ASSERT(approx(balance("01")->balance_dr, 180000+60000) && approx(balance("02")->balance_cr, 10000+5000), "computer carries January-February depreciation and its March charge");
  result_node_t *rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_ASSET_ROWS, 0), NULL);
  db_asset_row_t *computer = *(db_asset_row_t **)rows->data, *second = *(db_asset_row_t **)((result_node_t *)rows->next)->data;
  bool ok = approx(computer->depreciation, 15000) && approx(computer->residual, 165000) && approx(second->monthly, 2500) && approx(second->depreciation, 0);
  free_result_list(rows);
  ASSERT(ok, "asset register");
  db_entry_t reversal = { .document_id = 16, .debit_id = 5, .debit_subconto_id = 1, .credit_id = 78, .amount = 500 };
  snprintf(reversal.date, sizeof(reversal.date), "2026-03-31");
  db_entry_t *stored = (db_entry_t *)send_db_message(g_ledger->ib, dbInsert, TABLE_ENTRIES, &reversal);
  ASSERT_NOT_NULL(stored);
  int reversal_id = stored->id;
  report_through("2026-03-31");
  db_asset_row_t *reversed = (db_asset_row_t *)send_db_message(g_ledger->ib, dbFind,
    MAKEDWORD(TABLE_ASSET_ROWS, ledger_field(g_ledger->ib, TABLE_ASSET_ROWS, "asset_id")), (void *)(intptr_t)1);
  ASSERT(reversed && approx(reversed->depreciation, 14500) && approx(reversed->residual, 165500), "debit reversals reduce accumulated depreciation");
  send_db_message(g_ledger->ib, dbDelete, TABLE_ENTRIES, (void *)(intptr_t)reversal_id);
  db_document_t blank = { .doc_type_id = 15 };
  snprintf(blank.date, sizeof(blank.date), "2026-04-30");
  db_document_t *april = (db_document_t *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &blank);
  int id = april->id;
  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, id));
  report_through("2026-04-30");
  ASSERT(approx(balance("02")->balance_cr, 15000 + 5000 + 2500), "April charges both assets");
  send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  report_through("2026-03-31");
  PASS();
}

static void test_currency(void) {
  TEST("currencies: documents post at the day's rate; closing revalues currency accounts");
  db_document_t *import = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "ПИ-0001");
  ASSERT(import && approx(import->rate, 80.9) && approx(import->total, 500), "rate on the document date");
  ASSERT(approx(entry_sum("41.01", "60.21"), 500 * 80.9), "500 USD at 80.90");
  const db_balance_t *account = balance("52");
  ASSERT(account && approx(account->balance_dr, 500 * 80.2), "500 USD left, restated at the month-end rate");
  ASSERT(approx(entry_sum("91.02", "52"), 81500 - 500 * 80.6 - 500 * 80.2) && approx(entry_sum("60.21", "91.01"), 500 * (80.9 - 80.6)), "exchange differences");
  ASSERT(approx(balance("60.21")->balance_dr, 0) && approx(balance("60.21")->balance_cr, 0), "settled supplier");
  PASS();
}

static void test_month_closing(void) {
  TEST("closing: expenses close to 90, the month's result to 99");
  ASSERT(approx(balance("26")->balance_dr, 0) && approx(balance("44")->balance_dr, 0), "26 and 44 closed");
  ASSERT(approx(balance("90")->balance_dr, 0) && approx(balance("90")->balance_cr, 0), "90 nets to zero");
  ASSERT(approx(entry_sum("99.01", "90.09"), 51250 + 60000 + 360000 + 108720 + 5000 - 60900) && approx(entry_sum("99.01", "91.09"), 1100 - 150), "loss from sales and other expenses");
  PASS();
}

static void test_cash_book(void) {
  TEST("cash book: day opening, cash orders with payee, day totals; KO-4 report form");
  // The current demo pays salaries through the bank. Add one cash supplier payment
  // on a third day to exercise the expense column and daily totals independently.
  db_document_t payment = { .doc_type_id = 5, .counterparty_id = 1, .total = 1000 };
  snprintf(payment.date, sizeof(payment.date), "2026-03-12");
  db_document_t *doc = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &payment);
  ASSERT_NOT_NULL(doc);
  int payment_id = doc->id;
  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, payment_id));
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
  result_node_t *rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_CASH_BOOK, 0), NULL);
  int count = count_result_list(rows);
  db_cash_book_t *last = NULL;
  double receipts = 0, expenses = 0;
  bool payer = false;
  for (result_node_t *n = rows; n; n = n->next) {
    last = *(db_cash_book_t **)n->data;
    if (!last->summary) { receipts += last->receipt; expenses += last->expense; }
    if (last->document_id == payment_id) payer = last->subconto_id == 1 && approx(last->expense, 1000);
  }
  bool ok = count == 9 && payer && last && last->summary && approx(last->balance, 20000 + 73938 - 1000) &&
            approx(last->receipt, 0) && approx(last->expense, 1000);
  free_result_list(rows);
  ASSERT(ok, "three days with movements, including the supplier's cash expense");
  ASSERT(approx(receipts, 20000 + 73938) && approx(expenses, 1000), "orders alone sum to receipts and expenses");
  char report[4096];
  ASSERT_EQUAL(ledger_print_reports(report, sizeof(report)), 6);
  FILE *f = fopen(TMP_DIR "/print/cash-book.html", "rb");
  ASSERT_NOT_NULL(f);
  static char html[65536];
  size_t n = fread(html, 1, sizeof(html) - 1, f);
  fclose(f);
  html[n] = '\0';
  ASSERT(strstr(html, "КАССОВАЯ КНИГА") && strstr(html, "Торговый дом Альфа") && !strstr(html, "{{"), "filled cash book");
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)payment_id));
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
  PASS();
}

static void test_unpost_and_trial_balance(void) {
  TEST("trial balance: subaccounts roll up; opening balances; unposting removes entries");
  const db_balance_t *bank = balance("51"), *goods = balance("41"), *vat = balance("68"), *aux = balance("000");
  ASSERT(bank && approx(bank->balance_dr, 1500000 + 600000 - 213880 - 313928), "bank balance");
  ASSERT(aux && approx(aux->balance_dr, 0) && approx(aux->balance_cr, 0), "opening entries balance through 000");
  ASSERT(goods && approx(goods->debit_turnover, 7500 + 176000 + 500 * 80.9), "41 includes 41.01");
  ASSERT(vat && approx(vat->debit_turnover, 37880) && approx(vat->credit_turnover, 13038 + 46072), "68.02 and 68.01 roll into 68");
  // The totals row counts top-level accounts only: debit and credit agree.
  double dr = 0, cr = 0, open_dr = 0, open_cr = 0, close_dr = 0, close_cr = 0;
  result_node_t *rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_BALANCES, 0), NULL);
  for (result_node_t *n = rows; n; n = n->next) {
    const db_balance_t *b = *(db_balance_t **)n->data;
    if (b->subaccount) continue;
    dr += b->debit_turnover; cr += b->credit_turnover; open_dr += b->opening_dr; open_cr += b->opening_cr;
    close_dr += b->balance_dr; close_cr += b->balance_cr;
  }
  free_result_list(rows);
  ASSERT(approx(dr, cr) && approx(open_dr, open_cr) && approx(close_dr, close_cr), "trial balance totals agree");
  ASSERT(balance("41.01") && balance("41.01")->subaccount && !goods->subaccount, "subaccount rows are marked");
  db_document_t *sale = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "РТ-0002");
  ASSERT(sale && !sale->posted, "second sale is a draft");
  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, sale->id));
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
  ASSERT(approx(balance("90.01")->credit_turnover, 73938 + sale->total), "revenue includes the new sale");
  ledger_unpost(g_ledger->ib, g_ledger->cfg, sale->id);
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
  ASSERT(approx(balance("90.01")->credit_turnover, 73938), "unpost restores revenue");
  PASS();
}

static void set_period(const char *from, const char *to, const char *account) {
  db_report_setting_t *rs = ledger_report_settings(g_ledger->ib, g_ledger->cfg);
  db_account_t *a = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", account);
  snprintf(rs->date_from, sizeof(rs->date_from), "%s", from);
  snprintf(rs->date_to, sizeof(rs->date_to), "%s", to);
  rs->account_id = a ? a->id : 0;
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
}

static void test_period_reports(void) {
  TEST("reports: period opening/turnover, account card, analysis by counterparty, VAT books");
  set_period("2026-03-05", "2026-03-31", "51");
  const db_balance_t *bank = balance("51");
  ASSERT(bank && approx(bank->opening_dr, 1500000 + 600000 - 213880) && approx(bank->debit_turnover, 0), "bank opens with earlier movements");
  result_node_t *card = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_CARD, 0), NULL);
  ASSERT_EQUAL(count_result_list(card), 3);  // net salaries sent to three employees
  free_result_list(card);
  set_period("", "2026-03-31", "60");
  card = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_CARD, 0), NULL);
  double last = -1; int rows = count_result_list(card);
  for (result_node_t *n = card; n; n = n->next) last = (*(db_card_t **)n->data)->balance;
  free_result_list(card);
  ASSERT(rows == 16 && approx(last, -(73200 + 73200)), "supplier card: receipts, payments, the unpaid printer");
  result_node_t *rows_ = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_ANALYSIS_ROWS, 0), NULL);
  db_analysis_row_t *alfa = rows_ ? *(db_analysis_row_t **)rows_->data : NULL;
  char name[128] = "";
  if (alfa) db_get_field_text(g_ledger->ib, TABLE_ANALYSIS_ROWS, alfa, "subconto.name", name, sizeof(name));
  bool ok = count_result_list(rows_) == 3 && alfa && approx(alfa->credit_turnover, 213880 + 73200) && approx(alfa->debit_turnover, 213880) &&
            !strcmp(name, "ООО \"Торговый дом Альфа\"");
  free_result_list(rows_);
  ASSERT(ok, "analysis of 60 lists the suppliers");
  int sales = ledger_count_references(g_ledger->ib, TABLE_VAT_BOOK, "book", 1);
  int purchases = ledger_count_references(g_ledger->ib, TABLE_VAT_BOOK, "book", 2);
  ASSERT(sales == 2 && purchases == 4, "one mixed-rate sale and mixed-rate goods, service and equipment receipts are split by VAT rate");
  PASS();
}

static void test_manual_operation(void) {
  TEST("manual operation: typed entries count while posted and stay when unposted");
  db_document_t *op = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "ВО-0001");
  ASSERT(op && op->posted && approx(op->total, 1500000 + 20000 + 81500 + 7500 + 180000 + 10000 + 100000 + 1679000), "opening balances total their entries");
  ledger_unpost(g_ledger->ib, g_ledger->cfg, op->id);
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", op->id), 8);
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
  ASSERT(approx(balance("51")->balance_dr, 600000 - 213880 - 313928), "unposted operation leaves the reports");
  ledger_post(g_ledger->ib, g_ledger->cfg, op->id);
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
  ASSERT(approx(balance("51")->balance_dr, 1500000 + 600000 - 213880 - 313928), "posted again");
  PASS();
}

static void test_transient_tables(void) {
  TEST("db_schema_xml: transient report tables do not dirty the database or reach the file");
  send_db_message(g_ledger->ib, dbSave, 0, NULL);
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
  ASSERT_FALSE(send_db_message(g_ledger->ib, dbGetDirty, 0, NULL));
  FILE *f = fopen(g_ledger->ib->source_path, "rb");
  ASSERT_NOT_NULL(f);
  static char xml[1 << 18];
  size_t n = fread(xml, 1, sizeof(xml) - 1, f);
  fclose(f);
  xml[n] = '\0';
  ASSERT(!strstr(xml, "<balances") && strstr(xml, "<entries"), "only stored tables are written");
  PASS();
}

static void test_numbering_and_delete(void) {
  TEST("documents: numbering by configuration prefix, cascading delete");
  db_document_t blank = { .doc_type_id = 2 };
  snprintf(blank.date, sizeof(blank.date), "2026-03-20");
  db_document_t *doc = (db_document_t *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &blank);
  ASSERT_NOT_NULL(doc);
  int id = doc->id;
  ledger_number_document(g_ledger->ib, g_ledger->cfg, id);
  ASSERT_STR_EQUAL(doc->number, "РТ-0003");
  db_doc_line_t line = { .document_id = id, .item_id = 2, .quantity = 2 };
  ASSERT_NOT_NULL((void *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOC_LINES, &line));
  ledger_recalc_document(g_ledger->ib, g_ledger->cfg, id);
  ASSERT(approx(doc->amount, 2 * 6500) && approx(doc->vat, 2 * 6500 * .22), "line takes the item's price and tax rate");
  ledger_post(g_ledger->ib, g_ledger->cfg, id);
  send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_DOC_LINES, "document_id", id), 0);
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", id), 0);
  PASS();
}

static void test_record_lifecycle(void) {
  TEST("datasource: defaults on insert, numbering and recalculation by ledger_ib, delete rules, change scopes");
  database_t *ib = g_ledger->ib;
  db_document_t blank;
  ASSERT_TRUE(send_db_message(ib, dbInitRecord, TABLE_DOCUMENTS, &blank));
  ASSERT(strlen(blank.date) == 10 && !blank.number[0], "date defaults to today");
  ASSERT_TRUE(send_db_message(ib, dbBeginChanges, 0, NULL));
  blank.doc_type_id = 1;  // receipt
  snprintf(blank.date, sizeof(blank.date), "2026-03-25");
  db_document_t *doc = (db_document_t *)send_db_message(ib, dbInsert, TABLE_DOCUMENTS, &blank);
  ASSERT(doc && !strcmp(doc->number, "ПТ-0002"), "numbered when inserted");
  int id = doc->id;
  db_doc_line_t line;
  send_db_message(ib, dbInitRecord, TABLE_DOC_LINES, &line);
  ASSERT(approx(line.quantity, 1), "quantity defaults to one");
  line.document_id = id; line.item_id = 1;
  send_db_message(ib, dbInsert, TABLE_DOC_LINES, &line);
  ASSERT(approx(doc->amount, 550) && approx(doc->vat, 550*.22), "a new line recalculates its document");
  ASSERT_TRUE(send_db_message(ib, dbRevertChanges, 0, NULL));
  ASSERT(!send_db_message(ib, dbFind, MAKEDWORD(TABLE_DOCUMENTS, 0), (void *)(intptr_t)id), "revert removes the document");
  ASSERT_EQUAL(ledger_count_references(ib, TABLE_DOC_LINES, "document_id", id), 0);
  db_document_t *receipt = find_by(ib, TABLE_DOCUMENTS, "number", "ПТ-0001");
  ASSERT(receipt && approx(receipt->total, 213880), "surviving records keep their address and contents");
  int referrers = (int)send_db_message(ib, dbCountReferrers, TABLE_COUNTERPARTIES, (void *)(intptr_t)1);
  ASSERT(referrers >= 3, "documents refer to the supplier");
  ASSERT_FALSE(send_db_message(ib, dbDelete, TABLE_COUNTERPARTIES, (void *)(intptr_t)1));  // on-delete="deny"
  ASSERT_NOT_NULL((void *)send_db_message(ib, dbFind, MAKEDWORD(TABLE_COUNTERPARTIES, 0), (void *)(intptr_t)1));
  int receipt_id = receipt->id;  // a deleted record comes back at a new address
  send_db_message(ib, dbBeginChanges, 0, NULL);
  ASSERT_TRUE(send_db_message(ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)receipt_id));  // cascade
  ASSERT_EQUAL(ledger_count_references(ib, TABLE_DOC_LINES, "document_id", receipt_id), 0);
  ASSERT_EQUAL(ledger_count_references(ib, TABLE_ENTRIES, "document_id", receipt_id), 0);
  send_db_message(ib, dbRevertChanges, 0, NULL);
  ASSERT_EQUAL(ledger_count_references(ib, TABLE_DOC_LINES, "document_id", receipt_id), 4);
  ASSERT_EQUAL(ledger_count_references(ib, TABLE_ENTRIES, "document_id", receipt_id), 8);
  PASS();
}

static void test_turnover_filters(void) {
  TEST("turnover: filter each side before document lookup without changing posting order");
  database_t *ib = create_database_with_schema("turnover_ib", "db_schema_xml", &ledger_ib_schema, "");
  ASSERT_NOT_NULL(ib);
  const db_account_t *stock = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "41.01");
  const db_account_t *parent = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "41");
  const db_account_t *bank = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "51");
  const db_doc_type_t *closing = find_by(g_ledger->cfg, TABLE_DOC_TYPES, "code", "closing");
  ASSERT(stock && parent && bank && closing, "test configuration accounts and closing type");
  db_document_t docs[] = {
    { .id = 10, .doc_type_id = 1, .date = "2026-03-09", .posted = true },
    { .id = 19, .doc_type_id = 1, .date = "2026-03-10", .posted = true },
    { .id = 20, .doc_type_id = 1, .date = "2026-03-10", .posted = false },
    { .id = 21, .doc_type_id = 1, .date = "2026-03-10", .posted = true },
    { .id = 30, .doc_type_id = 1, .date = "2026-03-11", .posted = true },
    { .id = 11, .doc_type_id = 1, .date = "2026-03-08", .posted = false },
    { .id = 1, .doc_type_id = closing->id, .date = "2026-03-10", .posted = true }
  };
  for (size_t i = 0; i < sizeof(docs) / sizeof(*docs); i++)
    ASSERT_TRUE(send_db_message(ib, dbInsert, TABLE_DOCUMENTS, &docs[i]));
  db_entry_t entries[] = {
    { .document_id = 10, .debit_id = stock->id, .credit_id = bank->id, .debit_subconto_id = 1, .amount = 100, .quantity = 10, .currency_id = 1, .currency_amount = 5 },
    { .document_id = 19, .debit_id = bank->id, .credit_id = stock->id, .credit_subconto_id = 1, .amount = 20, .quantity = 2, .currency_id = 1, .currency_amount = 2 },
    { .document_id = 20, .debit_id = stock->id, .credit_id = bank->id, .debit_subconto_id = 1, .amount = 10, .quantity = 1 },
    { .document_id = 10, .debit_id = stock->id, .credit_id = stock->id, .debit_subconto_id = 2, .credit_subconto_id = 1, .amount = 30, .quantity = 3, .currency_id = 1, .currency_amount = 3 }
  };
  for (size_t i = 0; i < sizeof(entries) / sizeof(*entries); i++)
    ASSERT_TRUE(send_db_message(ib, dbInsert, TABLE_ENTRIES, &entries[i]));
  const int excluded[] = {21, 30, 11, 1, 999};
  for (size_t i = 0; i < sizeof(excluded) / sizeof(*excluded); i++) {
    db_entry_t e = { .document_id = excluded[i], .debit_id = stock->id, .credit_id = bank->id, .debit_subconto_id = 1, .amount = 999, .quantity = 999, .currency_id = 1, .currency_amount = 999 };
    ASSERT_TRUE(send_db_message(ib, dbInsert, TABLE_ENTRIES, &e));
  }
  ledger_post_t p = { .ib = ib, .cfg = g_ledger->cfg, .doc = &docs[2] };
  ledger_turnover_t t = ledger_turnover(&p, stock->id, 1, -1);
  ASSERT(approx(t.dr, 110) && approx(t.cr, 50) && approx(t.dr_qty, 11) && approx(t.cr_qty, 5) && approx(t.dr_cur, 5) && approx(t.cr_cur, 5), "filtered debit/credit, quantity and currency sides");
  t = ledger_turnover(&p, parent->id, -1, -1);
  ASSERT(approx(t.dr, 140) && approx(t.cr, 50) && approx(t.dr_qty, 14) && approx(t.cr_qty, 5) && approx(t.dr_cur, 8) && approx(t.cr_cur, 5), "parent account and wildcard analytics");
  t = ledger_turnover(&p, stock->id, 1, 1);
  ASSERT(approx(t.dr, 100) && approx(t.cr, 50) && approx(t.dr_qty, 10), "currency filter excludes own domestic entry");
  t = ledger_turnover(&p, stock->id, 2, -1);
  ASSERT(approx(t.dr, 30) && approx(t.cr, 0), "same account on both sides can have different analytics");
  ib->dirty = false; destroy_database(ib);
  PASS();
}

static void test_vat_half_cent(void) {
  TEST("VAT: a half cent rounds up from integer net cents");
  database_t *cfg = ledger_test_writable_seed("vat_cfg", "db_schema_xml", &ledger_cfg_schema, SHARE "/ru-2026/configuration.lua");
  database_t *ib = ledger_test_writable_seed("vat_ib", "db_schema_xml", &ledger_ib_schema, SHARE "/ru-2026/demo.xml");
  ASSERT(cfg && ib, "isolated databases load");
  db_vat_rate_t rate = { .id = 9999, .rate = 7 };
  ASSERT_TRUE(send_db_message(cfg, dbInsert, TABLE_VAT_RATES, &rate));
  db_document_t doc = { .doc_type_id = 1 };
  db_document_t *inserted = (void *)send_db_message(ib, dbInsert, TABLE_DOCUMENTS, &doc);
  ASSERT_NOT_NULL(inserted);
  db_doc_line_t line = { .document_id = inserted->id, .item_id = 1, .vat_rate_id = 9999, .quantity = 10, .price = 24.45 };
  ASSERT_TRUE(send_db_message(ib, dbInsert, TABLE_DOC_LINES, &line));
  ledger_recalc_document(ib, cfg, inserted->id);
  ASSERT(approx(inserted->amount, 244.50) && approx(inserted->vat, 17.12) && approx(inserted->total, 261.62), "VAT must round half a cent up");
  cfg->dirty = ib->dirty = false;
  destroy_database(ib); destroy_database(cfg);
  PASS();
}

static void test_save_and_reload(void) {
  TEST("db_schema_xml: save and reload keep records, doubles and ids");
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbSave, 0, NULL));
  database_t *copy = ledger_test_writable_seed("ib_copy", "db_schema_xml", &ledger_ib_schema, g_ledger->ib->source_path);
  ASSERT_NOT_NULL(copy);
  db_document_t *doc = (db_document_t *)send_db_message(copy, dbFind,
    MAKEDWORD(TABLE_DOCUMENTS, ledger_field(copy, TABLE_DOCUMENTS, "number")), (void *)"ПТ-0001");
  bool ok = doc && approx(doc->total, 213880) && doc->posted;
  db_document_t fresh = { .doc_type_id = 1 };
  db_document_t *added = (db_document_t *)send_db_message(copy, dbInsert, TABLE_DOCUMENTS, &fresh);
  ok = ok && added && added->id > 16;
  destroy_database(copy);
  ASSERT(ok, "reloaded infobase matches");
  PASS();
}

static void test_print_forms(void) {
  TEST("print forms: configuration templates are filled from the document");
  db_document_t *sale = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "РТ-0001");
  char report[2048];
  ASSERT_EQUAL(ledger_print_document(sale->id, report, sizeof(report)), 3);
  FILE *f = fopen(TMP_DIR "/print/РТ-0001-vat-invoice.html", "rb");
  ASSERT_NOT_NULL(f);
  static char html[65536];
  size_t n = fread(html, 1, sizeof(html) - 1, f);
  fclose(f);
  html[n] = '\0';
  ASSERT(strstr(html, "СЧЕТ-ФАКТУРА № РТ-0001 от 10.03.2026"), "header with number and date");
  ASSERT(strstr(html, "Монитор 27&quot; Samsung S27C390"), "escaped line item");
  ASSERT(strstr(html, "7701234567/770101001"), "seller tax id and KPP");
  ASSERT(!strstr(html, "{{"), "no unfilled tags");
  f = fopen(TMP_DIR "/print/РТ-0001-invoice.html", "rb");
  ASSERT_NOT_NULL(f);
  n = fread(html, 1, sizeof(html) - 1, f);
  fclose(f);
  html[n] = '\0';
  ASSERT(strstr(html, "Семьдесят три тысячи девятьсот тридцать восемь рублей 00 копеек"), "amount in words, in Russian whatever the UI language");
  db_document_t *payroll = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "НЗ-0001");
  ASSERT_EQUAL(ledger_print_document(payroll->id, report, sizeof(report)), 1);
  f = fopen(TMP_DIR "/print/НЗ-0001-payroll-statement.html", "rb");
  ASSERT_NOT_NULL(f);
  n = fread(html, 1, sizeof(html) - 1, f);
  fclose(f);
  html[n] = '\0';
  ASSERT(strstr(html, "Кузнецова Елена Николаевна") && strstr(html, "Триста шестьдесят тысяч рублей 00 копеек"), "T-51 lists employees");
  db_document_t *cash_in = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "ПКО-0001");
  ASSERT_EQUAL(ledger_print_document(cash_in->id, report, sizeof(report)), 1);
  f = fopen(TMP_DIR "/print/ПКО-0001-cash-receipt-order.html", "rb");
  ASSERT_NOT_NULL(f);
  n = fread(html, 1, sizeof(html) - 1, f);
  fclose(f);
  html[n] = '\0';
  ASSERT(strstr(html, "Принято от <span class=\"line\" style=\"width:75%\">ИП Иванова Ивана Ивановича</span>"), "the payer in the genitive");
  PASS();
}

static void test_generated_bindings(void) {
  TEST("orionc: numeric fields bind through typed DDX, combos by value, labels show without writing back");
  ASSERT(ledger_document_form.db_record_size == sizeof(db_document_t), "record size");
  bool rate = false, amount = false, doc_type = false;
  for (int i = 0; i < ledger_document_form.binding_count; i++) {
    const ctrl_binding_t *b = &ledger_document_form.bindings[i];
    if (b->ctrl_id == ID_DOCUMENT_RATE) rate = b->push == ddx_push_double && b->pull == ddx_pull_double;
    if (b->ctrl_id == ID_DOCUMENT_AMOUNT) amount = b->push == ddx_push_double && !b->pull && !b->getter;
    if (b->ctrl_id == ID_DOCUMENT_DOC_TYPE) doc_type = b->pull == ddx_pull_combo_value;
  }
  ASSERT(rate && amount && doc_type, "typed bindings");
  PASS();
}

static void test_russian_catalogs(void) {
  TEST("localization: Russian catalog is complete; the configuration renames national terms");
  xmlDocPtr doc = xmlReadFile("apps/ledger/share/locale/ru.xml", NULL, XML_PARSE_NONET);
  ASSERT_NOT_NULL(doc);
  int empty = 0, total = 0;
  for (xmlNodePtr n = xmlDocGetRootElement(doc)->children; n; n = n->next) {
    if (n->type != XML_ELEMENT_NODE) continue;
    xmlChar *text = xmlNodeGetContent(n);
    total++; empty += !text || !text[0];
    xmlFree(text);
  }
  xmlFreeDoc(doc);
  ASSERT(total > 100 && empty == 0, "every Ledger string has a Russian translation");
  ui_set_language("ru");
  ui_add_string_catalog_dir("apps/ledger/share/locale");
  ASSERT_STR_EQUAL(ui_tr("Tax ID:"), "Налоговый номер:");
  ui_add_string_catalog_dir(SHARE "/ru-2026/locale");
  ASSERT_STR_EQUAL(ui_tr("Tax ID:"), "ИНН:");
  ASSERT_STR_EQUAL(ui_tr("Trial Balance"), "Оборотно-сальдовая ведомость");
  char buf[64];
  db_document_t *doc_rec = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "ПТ-0001");
  ASSERT_TRUE(db_get_field_text(g_ledger->ib, TABLE_DOCUMENTS, doc_rec, "total", buf, sizeof(buf)));
  ASSERT_STR_EQUAL(buf, "213 880,00");
  ASSERT_TRUE(db_get_field_text(g_ledger->ib, TABLE_DOCUMENTS, doc_rec, "date", buf, sizeof(buf)));
  ASSERT_STR_EQUAL(buf, "03.03.2026");
  ui_set_language("en");
  PASS();
}

static void test_german_configuration(void) {
  TEST("de-2026: SKR 03 postings, 19 % USt and German formats from the same platform");
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  g_ledger->cfg = open_db("cfg", &ledger_cfg_schema, SHARE "/de-2026/configuration.lua");
  g_ledger->ib = open_db("ib", &ledger_ib_schema, SHARE "/de-2026/demo.xml");
  ledger_script_open(SHARE "/de-2026", TMP_DIR);
  ledger_repost_all(g_ledger->ib, g_ledger->cfg);
  report_through("2026-03-31");
  const db_balance_t *bank = balance("1200"), *ust = balance("1776"), *receivables = balance("1400");
  bool ok = bank && approx(bank->balance_dr, 25000 - 1557.53 - 1790.34 - 1613.12) && ust && approx(ust->balance_cr, 99.35) &&
            receivables && approx(receivables->balance_dr, 0);
  ok = ok && approx(balance("1741")->balance_cr, 180.91 + 121.58) && approx(balance("1740")->balance_cr, 0);
  ok = ok && approx(balance("4830")->balance_dr, 41.67) && approx(balance("0490")->balance_dr, 1500 - 166.68 - 41.67);  // AfA from the month of purchase
  ok = ok && approx(balance("1210")->balance_dr, 2000 * 0.917) && approx(balance("2150")->balance_dr, 1852 - 1834);
  ui_set_language("de");
  ui_add_string_catalog_dir("apps/ledger/share/locale");
  ui_add_string_catalog_dir(SHARE "/de-2026/locale");
  char buf[64];
  ok = ok && !strcmp(ui_tr("Tax ID:"), "Steuernummer:") && !strcmp(ui_tr("Tax"), "USt") &&
       !strcmp(ui_tr("Trial Balance"), "Summen- und Saldenliste");
  ok = ok && !strcmp(ui_format_number(2003.32, 2, buf, sizeof(buf)), "2.003,32");
  ui_set_language("en");
  destroy_database(g_ledger->ib);
  destroy_database(g_ledger->cfg);
  g_ledger->cfg = cfg; g_ledger->ib = ib;
  register_database("cfg", cfg);
  register_database("ib", ib);
  ledger_script_open(SHARE "/ru-2026", TMP_DIR);
  ASSERT(ok, "German books balance and speak German");
  PASS();
}

// Opens another configuration and its demo infobase in place of the test's.
static void switch_configuration(const char *code, const char *tmp_ib) {
  (void)tmp_ib;
  snprintf(g_ledger->config_dir, sizeof(g_ledger->config_dir), SHARE "/%s", code);
  char path[512];
  snprintf(path, sizeof(path), SHARE "/%s/configuration.lua", code);
  g_ledger->cfg = open_db("cfg", &ledger_cfg_schema, path);
  snprintf(path, sizeof(path), SHARE "/%s/demo.xml", code);
  g_ledger->ib = open_db("ib", &ledger_ib_schema, path);
  ledger_script_open(g_ledger->config_dir, TMP_DIR);
  ledger_repost_all(g_ledger->ib, g_ledger->cfg);
}

static void restore_configuration(database_t *cfg, database_t *ib) {
  destroy_database(g_ledger->ib);
  destroy_database(g_ledger->cfg);
  g_ledger->cfg = cfg; g_ledger->ib = ib;
  register_database("cfg", cfg);
  register_database("ib", ib);
  snprintf(g_ledger->config_dir, sizeof(g_ledger->config_dir), SHARE "/ru-2026");
  ledger_script_open(g_ledger->config_dir, TMP_DIR);
}

static int demo_record_count(int table) {
  result_node_t *rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(table, 0), NULL);
  int count = count_result_list(rows);
  free_result_list(rows);
  return count;
}

// Home rows (home.c) of a card and kind; account 0 matches any.
static double home_amount(int card, const char *kind, int account_id) {
  double amount = 0;
  result_node_t *rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_HOME_ROWS, 0), NULL);
  for (result_node_t *n = rows; n; n = n->next) {
    const db_home_row_t *r = *(db_home_row_t **)n->data;
    if (r->card == card && !strcmp(r->kind, kind) && (!account_id || r->account_id == account_id)) amount += r->amount;
  }
  free_result_list(rows);
  return amount;
}

static int home_count(int card, const char *kind) {
  int count = 0;
  result_node_t *rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_HOME_ROWS, 0), NULL);
  for (result_node_t *n = rows; n; n = n->next) {
    const db_home_row_t *r = *(db_home_row_t **)n->data;
    count += r->card == card && !strcmp(r->kind, kind);
  }
  free_result_list(rows);
  return count;
}

static double home_total(int card) {
  double total = 0;
  result_node_t *rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_HOME_ROWS, 0), NULL);
  for (result_node_t *n = rows; n; n = n->next) {
    const db_home_row_t *r = *(db_home_row_t **)n->data;
    if (r->card == card) total += r->amount;
  }
  free_result_list(rows);
  return total;
}

static int ledger_account_id(const char *code) {
  const db_account_t *a = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", code);
  return a ? a->id : -1;
}

// A small second-period scenario complements the current one-month demos. A
// new item avoids mixing old-format opening stock with exact-money local lines.
static int april_document(int type, int counterparty, const char *date, double total,
                          int item, double quantity, double price, bool post) {
  db_document_t value = { .doc_type_id = type, .counterparty_id = counterparty, .total = total };
  snprintf(value.date, sizeof(value.date), "%s", date);
  db_document_t *doc = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &value);
  if (!doc) return 0;
  int id = doc->id;
  if (item) {
    db_doc_line_t line = { .document_id = id, .item_id = item, .vat_rate_id = 1, .quantity = quantity, .price = price };
    if (!send_db_message(g_ledger->ib, dbInsert, TABLE_DOC_LINES, &line)) return 0;
  }
  return !post || ledger_post(g_ledger->ib, g_ledger->cfg, id) ? id : 0;
}

static void test_april_demo(const char *code) {
  bool ru = !strcmp(code, "ru-2026");
  TEST(ru ? "ru-2026: April purchases, VAT, stock costs and payments" : "de-2026: April purchases, VAT and payments");
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  switch_configuration(code, "april-boundary.xml");
  bool ok = demo_record_count(TABLE_DOCUMENTS) == (ru ? 16 : 10) &&
            demo_record_count(TABLE_COUNTERPARTIES) == (ru ? 5 : 4) && demo_record_count(TABLE_ITEMS) == (ru ? 7 : 6);
  db_item_t product = { .unit_id = 1, .vat_rate_id = 1, .price = ru ? 550 : 5.9 };
  snprintf(product.name, sizeof(product.name), "April period test item");
  snprintf(product.sku, sizeof(product.sku), "TEST-APRIL");
  const db_item_t *item = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_ITEMS, &product);
  ASSERT_NOT_NULL(item); int item_id = item->id;
  double buy_net = ru ? 4500 : 45, buy_vat = ru ? 990 : 8.55;
  double sale_net = ru ? 2200 : 23.6, sale_vat = ru ? 484 : 4.48;
  int purchase = april_document(1, 1, "2026-04-02", 0, item_id, 10, ru ? 450 : 4.5, true);
  int supplier = april_document(ru ? 6 : 5, 1, "2026-04-03", buy_net + buy_vat, 0, 0, 0, true);
  int sale = april_document(2, 3, "2026-04-04", 0, item_id, 4, ru ? 550 : 5.9, true);
  int customer = april_document(ru ? 7 : 6, 3, "2026-04-05", sale_net + sale_vat, 0, 0, 0, true);
  int deduction = ru ? april_document(8, 1, "2026-04-06", buy_vat, 0, 0, 0, true) : 1;
  int draft = april_document(2, 2, "2026-04-07", 0, item_id, 1, ru ? 550 : 5.9, false);
  ASSERT(purchase && supplier && sale && customer && deduction && draft, "isolated April transactions post and a draft survives");
  const db_document_t *receipt = (void *)send_db_message(g_ledger->ib, dbFind, MAKEDWORD(TABLE_DOCUMENTS, 0), (void *)(intptr_t)purchase);
  const db_document_t *invoice = (void *)send_db_message(g_ledger->ib, dbFind, MAKEDWORD(TABLE_DOCUMENTS, 0), (void *)(intptr_t)sale);
  ok &= receipt && approx(receipt->total, buy_net + buy_vat) && approx(receipt->vat, buy_vat);
  ok &= invoice && approx(invoice->total, sale_net + sale_vat) && approx(invoice->vat, sale_vat);
  result_node_t *docs = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_DOCUMENTS, 0), NULL);
  int drafts = 0;
  for (result_node_t *n = docs; n; n = n->next) {
    const db_document_t *doc = *(db_document_t **)n->data;
    int entries = ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", doc->id);
    ok &= doc->posted ? entries > 0 : entries == 0;
    drafts += !doc->posted;
  }
  free_result_list(docs);
  ok &= drafts == 2;
  set_period("2026-04-01", "2026-04-30", ru ? "51" : "1200");
  const db_balance_t *bank = balance(ru ? "51" : "1200"), *cash = balance(ru ? "50.01" : "1000");
  double march_bank = ru ? 1500000 + 600000 - 213880 - 313928 : 25000 - 1557.53 - 1790.34 - 1613.12;
  double april_bank = march_bank - buy_net - buy_vat + sale_net + sale_vat;
  double cash_total = ru ? 20000 + 73938 : 750.33;
  ok &= bank && approx(bank->opening_dr, march_bank) && approx(bank->debit_turnover, sale_net + sale_vat) &&
        approx(bank->credit_turnover, buy_net + buy_vat) && approx(bank->balance_dr, april_bank);
  ok &= cash && approx(cash->balance_dr, cash_total);
  if (ru) {
    const db_balance_t *goods = balance("41.01"), *vat = balance("68.02");
    double march_goods = 7500 + 176000 + 500 * 80.9 - 51250;
    ok &= goods && approx(goods->opening_dr, march_goods) && approx(goods->debit_turnover, buy_net) &&
          approx(goods->credit_turnover, 4 * 450) && approx(goods->balance_dr, march_goods + buy_net - 4 * 450);
    ok &= vat && approx(vat->debit_turnover, buy_vat) && approx(vat->credit_turnover, sale_vat);
  } else {
    const db_balance_t *purchases = balance("3400"), *input = balance("1576"), *output = balance("1776");
    ok &= purchases && approx(purchases->debit_turnover, buy_net) && input && approx(input->debit_turnover, buy_vat) &&
          output && approx(output->credit_turnover, sale_vat);
  }
  double debit = 0, credit = 0;
  result_node_t *rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_BALANCES, 0), NULL);
  for (result_node_t *n = rows; n; n = n->next) {
    const db_balance_t *row = *(db_balance_t **)n->data;
    if (!row->subaccount) { debit += row->balance_dr; credit += row->balance_cr; }
  }
  free_result_list(rows);
  ok &= debit > 0 && approx(debit, credit);
  ok &= approx(home_amount(2, "money", ledger_account_id(ru ? "51" : "1200")), april_bank);
  ok &= approx(home_amount(2, "money", ledger_account_id(ru ? "50.01" : "1000")), cash_total);
  ok &= approx(home_amount(1, "draft", 0), 2) && home_amount(1, "month", 0) == 0 && home_count(1, "month") == 1;
  if (ru) {
    ok &= approx(home_total(2), april_bank + cash_total + 500 * 80.2) &&
          home_count(1, "tip") == 2 && approx(home_amount(3, "advance", 0), 600000) &&
          approx(home_amount(3, "payable", 0), 73200 + 73200);
    ok &= home_count(1, "error") == 0;
    // Posting the March draft after closing invalidates the closing. That
    // earlier draft was authored before exact-money transactions existed.
    const db_document_t *march = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "РТ-0002");
    ASSERT(march && ledger_post(g_ledger->ib, g_ledger->cfg, march->id), "post the March draft");
    ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, draft));
    ledger_build_reports(g_ledger->ib, g_ledger->cfg);
    // Both sales reduce the same customer's advance: 60 000 * 1.22 and 550 * 1.22.
    ok &= home_count(1, "draft") == 0 && home_count(1, "error") == 1 &&
          approx(home_amount(3, "advance", 0), 600000 - 60000 * 1.22 - 550 * 1.22);
    ledger_repost_all(g_ledger->ib, g_ledger->cfg);
    ok &= home_count(1, "error") == 0;
  }
  restore_configuration(cfg, ib);
  ASSERT(ok, "second-period purchases and paid sales retain drafts, balance and report consistent totals");
  PASS();
}

static const db_payroll_line_t *payroll_line(int document_id, int employee_id) {
  const db_payroll_line_t *found = NULL;
  result_node_t *lines = (result_node_t *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_PAYROLL_LINES, ledger_field(g_ledger->ib, TABLE_PAYROLL_LINES, "document_id")), (void *)(intptr_t)document_id);
  for (result_node_t *n = lines; n; n = n->next) {
    const db_payroll_line_t *l = *(db_payroll_line_t **)n->data;
    if (l->employee_id == employee_id) found = l;
  }
  free_result_list(lines);
  return found;
}

// Posts an accrual of amount for employee on date and returns its line.
static const db_payroll_line_t *accrue(int doc_type_id, const char *date, int employee_id, double amount, int *doc_id) {
  db_document_t blank = { .doc_type_id = doc_type_id };
  snprintf(blank.date, sizeof(blank.date), "%s", date);
  db_document_t *doc = (db_document_t *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &blank);
  *doc_id = doc->id;
  db_payroll_line_t line = { .document_id = doc->id, .employee_id = employee_id, .amount = amount };
  send_db_message(g_ledger->ib, dbInsert, TABLE_PAYROLL_LINES, &line);
  ledger_post(g_ledger->ib, g_ledger->cfg, doc->id);
  return payroll_line(doc->id, employee_id);
}

static const db_vat_summary_t *vat_summary(int book, double rate) {
  const db_vat_summary_t *found = NULL;
  result_node_t *rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_VAT_SUMMARY, 0), NULL);
  for (result_node_t *n = rows; n; n = n->next) {
    const db_vat_summary_t *s = *(db_vat_summary_t **)n->data;
    const db_vat_rate_t *r = (const db_vat_rate_t *)send_db_message(g_ledger->cfg, dbFind, MAKEDWORD(TABLE_VAT_RATES, 0), (void *)(intptr_t)s->vat_rate_id);
    if (s->book == book && (r ? approx(r->rate, rate) : rate < 0)) found = s;
  }
  free_result_list(rows);
  return found;
}

static bool file_contains(const char *path, const char *a, const char *b) {
  static char text[1 << 16];
  FILE *f = fopen(path, "rb");
  if (!f) return false;
  size_t n = fread(text, 1, sizeof(text) - 1, f);
  fclose(f);
  text[n] = '\0';
  return strstr(text, a) && (!b || strstr(text, b)) && !strstr(text, "{{");
}

static bool file_lacks(const char *path, const char *token) {
  static char text[1 << 16];
  FILE *f = fopen(path, "rb");
  if (!f) return false;
  size_t n = fread(text, 1, sizeof(text) - 1, f);
  fclose(f);
  text[n] = '\0';
  return !strstr(text, token) && !strstr(text, "{{");
}

static void test_ru_2026(void) {
  TEST("ru-2026: VAT 22 % and 10 % books, progressive income tax, contribution cap, 2026 forms");
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  switch_configuration("ru-2026", "infobase-ru-2026.xml");
  db_document_t *receipt = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "ПТ-0001");
  bool ok = receipt && approx(receipt->amount, 176000) && approx(receipt->vat, 37880) && approx(receipt->total, 213880);
  ok = ok && approx(balance("19.04")->balance_dr, 13200);  // input tax on services waits for its deduction document
  ok = ok && approx(balance("68.02")->credit_turnover, 13038) && approx(balance("68.02")->debit_turnover, 37880);
  const db_vat_summary_t *purchases22 = vat_summary(2, 22), *sales10 = vat_summary(1, 10), *purchases_norate = vat_summary(2, -1);
  ok = ok && purchases22 && approx(purchases22->vat, 37180 + 13200) && purchases22->documents == 2;
  ok = ok && sales10 && approx(sales10->amount, 3000) && approx(sales10->vat, 300);
  ok = ok && purchases_norate && approx(purchases_norate->vat, 13200);  // the equipment receipt has no lines
  // Payroll: 13 % after the child deduction, rounded to roubles; 30 % and 0.2 % on top.
  const db_payroll_line_t *sidorova = payroll_line(14, 2), *petrov = payroll_line(14, 1);
  ok = ok && sidorova && approx(sidorova->withheld, 15418) && approx(sidorova->contributions, 36240) && petrov && approx(petrov->net, 130500);
  ok = ok && approx(balance("68.01")->balance_cr, 46072) && approx(balance("69.09")->balance_cr, 108000) && approx(balance("69.11")->balance_cr, 720);
  ok = ok && approx(balance("70")->balance_cr, 0) && approx(balance("02.01")->balance_cr, 15000);
  ASSERT(ok, "March 2026 of the demo company balances");
  // A high earner in April: the 15 % bracket on the year's income so far and the 15.1 % rate above the cap.
  int id = 0;
  const db_payroll_line_t *rich = accrue(11, "2026-04-30", 1, 3000000, &id);
  ASSERT(rich && approx(rich->withheld, 405000), "cumulative scale: 312 000 + 15 % of the part above 2.4 million, less March's tax");
  ASSERT(rich && approx(rich->contributions, 874521 + 6000), "30 % up to the 2 979 000 base, 15.1 % above, 0.2 % injury insurance");
  send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
  // Print forms of 2026: Decree 1137 invoice, UPD, books, VAT summary, trial balance, journal.
  db_document_t *sale = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "РТ-0001");
  char report[4096];
  ASSERT_EQUAL(ledger_print_document(sale->id, report, sizeof(report)), 3);
  ASSERT(file_contains(TMP_DIR "/print/РТ-0001-vat-invoice.html", "СЧЕТ-ФАКТУРА № РТ-0001 от 10.03.2026", "Российский рубль, 643"), "invoice per Decree 1137");
  ASSERT(file_contains(TMP_DIR "/print/РТ-0001-universal-transfer-document.html", "Статус:", "ИП Иванов Иван Иванович"), "UPD");
  set_period("2026-03-01", "2026-03-31", "51");
  ASSERT_EQUAL(ledger_print_reports(report, sizeof(report)), 6);
  ASSERT(file_contains(TMP_DIR "/print/sales-book.html", "КНИГА ПРОДАЖ", "ИП Иванов Иван Иванович"), "sales book");
  ASSERT(file_contains(TMP_DIR "/print/purchase-book.html", "КНИГА ПОКУПОК", "Торговый дом Альфа"), "purchase book");
  ASSERT(file_contains(TMP_DIR "/print/vat-summary.html", "за период с 01.03.2026 по 31.03.2026", "Продажи (книга продаж)"),
         "internal VAT summary shows the selected date range");
  ASSERT(file_contains(TMP_DIR "/print/vat-summary.html",
         "<td class=\"c\">10%</td><td class=\"c\">1</td><td class=\"r\">3000.00</td><td class=\"r b\">300.00</td>", NULL) &&
         file_contains(TMP_DIR "/print/vat-summary.html",
         "<td class=\"c\">22%</td><td class=\"c\">2</td><td class=\"r\">229000.00</td><td class=\"r b\">50380.00</td>", NULL),
         "internal VAT summary preserves totals from sales and purchase books");
  ASSERT(file_lacks(TMP_DIR "/print/vat-summary.html", "Код строки раздела 3") &&
         file_lacks(TMP_DIR "/print/vat-summary.html", "010 (22%)") &&
         file_lacks(TMP_DIR "/print/vat-summary.html", "020 (10%)") &&
         file_lacks(TMP_DIR "/print/vat-summary.html", "030–040") &&
         file_lacks(TMP_DIR "/print/vat-summary.html", ">120</td>") &&
         file_lacks(TMP_DIR "/print/vat-summary.html", "строка 200") &&
         file_lacks(TMP_DIR "/print/vat-summary.html", "строка 210") &&
         file_lacks(TMP_DIR "/print/vat-summary.html", "к возмещению") &&
         file_lacks(TMP_DIR "/print/vat-summary.html", "Срок уплаты") &&
         file_lacks(TMP_DIR "/print/vat-summary.html", "558@"),
         "internal VAT summary contains no unverified return codes or payment claim");
  ASSERT(file_contains(TMP_DIR "/print/trial-balance.html", "ОБОРОТНО-САЛЬДОВАЯ ВЕДОМОСТЬ", "Расчетные счета"), "trial balance form");
  ASSERT(file_contains(TMP_DIR "/print/general-journal.html", "ЖУРНАЛ ОПЕРАЦИЙ", "Реализация товаров РТ-0001"), "journal form");
  ASSERT(ledger_count_references(g_ledger->cfg, TABLE_REGULATIONS, "area", 0) == 0, "regulations filter by text, not by number");
  result_node_t *rules = (result_node_t *)send_db_message(g_ledger->cfg, dbFetch, MAKEDWORD(TABLE_REGULATIONS, 0), NULL);
  int nrules = count_result_list(rules);
  free_result_list(rules);
  ASSERT(nrules >= 20, "legal basis listed");
  restore_configuration(cfg, ib);
  PASS();
}

static char *archive_read(const char *path, size_t *size);
static void test_de_2026(void) {
  TEST("de-2026: automatic accounts per rate, 2026 social insurance caps, § 32a tariff, effective dating, DATEV export");
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  switch_configuration("de-2026", "infobase-de-2026.xml");
  bool ok = approx(balance("1776")->balance_cr, 99.35) && approx(balance("1771")->balance_cr, 8.38);
  ok = ok && approx(balance("1576")->balance_dr, 197.60 + 228) && approx(balance("1571")->balance_dr, 20.93);
  ok = ok && approx(balance("8400")->balance_cr, 522.90) && approx(balance("8300")->balance_cr, 119.70);
  ok = ok && approx(balance("3400")->balance_dr, 1040) && approx(balance("3300")->balance_dr, 299) && approx(balance("4210")->balance_dr, 1200);
  ASSERT(ok, "7 % lines post to 3300/1571 and 8300/1771, 19 % lines to 3400/1576 and 8400/1776; a service invoice keeps its expense account");
  const db_payroll_line_t *anna = payroll_line(8, 1), *thomas = payroll_line(8, 2);
  ok = anna && approx(anna->withheld, 528.75 + 180.91) && approx(anna->contributions, 532.50) && approx(anna->net, 1790.34);
  ok = ok && thomas && approx(thomas->withheld, 465.30 + 121.58) && approx(thomas->net, 1613.12);
  ok = ok && approx(balance("1741")->balance_cr, 302.49) && approx(balance("1742")->balance_cr, 1995.15) && approx(balance("1740")->balance_cr, 0);
  ASSERT(ok, "21.15 % employee insurance, Lohnsteuer on twelve monthly bases less Vorsorgepauschale and Pauschbeträge, employer 21.3 %");
  int id = 0;
  const db_payroll_line_t *rich = accrue(9, "2026-04-30", 1, 9000, &id);
  ASSERT(rich && approx(rich->withheld, 508.59 + 104.63 + 785.85 + 109.85 + 2173.91 + 56.89),
         "insurance capped at 5 812,50 / 8 450; 42 % zone; Solidaritätszuschlag from rules.lua in the Milderungszone");
  ASSERT(rich && approx(rich->contributions, 508.59 + 104.63 + 785.85 + 109.85 + 12.68), "employer shares and Insolvenzgeldumlage capped too");
  send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  const db_payroll_line_t *last_year = accrue(9, "2025-06-30", 1, 2500, &id);
  ASSERT(last_year && approx(last_year->withheld, 523.75 + 188.25), "a 2025 document applies the 2025 rows: Zusatzbeitrag 2.5 %, tariff 2025");
  send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
  ui_set_language("de");
  ui_add_string_catalog_dir("apps/ledger/share/locale");
  db_document_t *sale = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "AR-0001");
  char report[4096];
  ASSERT_EQUAL(ledger_print_document(sale->id, report, sizeof(report)), 2);
  ASSERT(file_contains(TMP_DIR "/print/AR-0001-invoice.html", "Rechnung AR-0001", "DE123456789"), "Rechnung per § 14 UStG");
  ASSERT(file_contains(TMP_DIR "/print/AR-0001-invoice-ubl.xml", "unitCode=\"C62\"", NULL), "reviewed native unit rendered");
  // A future nonempty but unreviewed configuration code must stop UBL output,
  // not merely pass the existence check or overwrite prior preview bytes.
  db_unit_t *unit=find_by(g_ledger->cfg,TABLE_UNITS,"code","C62");
  ASSERT_NOT_NULL(unit);
  char saved_unit[sizeof(unit->code)];memcpy(saved_unit,unit->code,sizeof(saved_unit));
  snprintf(unit->code,sizeof(unit->code),"UNKNOWN");
  size_t before_size=0;char *before=archive_read(TMP_DIR "/print/AR-0001-invoice-ubl.xml",&before_size);
  ASSERT_NOT_NULL(before);
  ASSERT_EQUAL(ledger_print_form(sale->id,9,report,sizeof(report)),0);
  ASSERT(strstr(report,"EN16931")!=NULL,"unmapped UBL unit reports why it failed");
  size_t after_size=0;char *after=archive_read(TMP_DIR "/print/AR-0001-invoice-ubl.xml",&after_size);
  ASSERT(after&&before_size==after_size&&!memcmp(before,after,before_size),"unsupported unit cannot overwrite prior output");
  free(before);free(after);memcpy(unit->code,saved_unit,sizeof(saved_unit));

  ASSERT_EQUAL(ledger_print_reports(report, sizeof(report)), 5);
  ASSERT(file_contains(TMP_DIR "/print/vat-return.html", "<td class=\"c\">81</td><td class=\"c\">1</td><td class=\"r\">522,90</td><td class=\"r b\">99,35</td>",
                       "<td class=\"c\">86</td><td class=\"c\">1</td><td class=\"r\">119,70</td><td class=\"r b\">8,38</td>"), "UStVA figures per rate under their Kennzahl");
  ASSERT(file_contains(TMP_DIR "/print/datev-buchungsstapel.csv", "\"EXTF\";700;21;\"Buchungsstapel\"", "498,00;\"S\";\"EUR\";;;;1400;8400;;1003;\"AR-0001\""), "DATEV Buchungsstapel rows");
  ASSERT(file_contains(TMP_DIR "/print/trial-balance.html", "Summen- und Saldenliste", "Umsatzsteuer 19 %"), "SuSa");
  db_document_t *receipt = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "KE-0001");
  ASSERT_NOT_NULL(receipt);
  ASSERT_EQUAL(ledger_print_document(receipt->id, report, sizeof(report)), 1);
  ASSERT(file_contains(TMP_DIR "/print/KE-0001-receipt.html", "keine Umsatzsteuerrechnung", "§ 368 BGB"), "receipt acknowledges payment without inventing a VAT invoice");
  ASSERT_FALSE(file_contains(TMP_DIR "/print/KE-0001-receipt.html", "darin enthaltene USt", NULL));
  ui_set_language("en");
  restore_configuration(cfg, ib);
  PASS();
}

// rules.lua of a configuration posts document types, computes taxes and
// closes the month; plugins subscribe to postings.
static void test_scripted_rules(void) {
  TEST("rules.lua: scripted document posting at average cost, scripted payroll tax, plugin event, errors stay contained");
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  switch_configuration("ru-2026", "infobase-ru-2026-script.xml");
  ASSERT(ledger_script_has("post_writeoff") && ledger_script_has("contributions_sme") && !ledger_script_has("no_such_rule"), "rules.lua loaded");
  // Inventory write-off: Dt 94 Kt 41.01 per line at the average cost on the date (ФСБУ 5/2019).
  db_doc_type_t *writeoff = find_by(g_ledger->cfg, TABLE_DOC_TYPES, "code", "writeoff");
  ASSERT(writeoff && !strcmp(writeoff->script, "post_writeoff"), "document type posts by script");
  db_document_t blank = { .doc_type_id = writeoff->id };
  snprintf(blank.date, sizeof(blank.date), "2026-03-25");
  db_document_t *doc = (db_document_t *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &blank);
  db_doc_line_t line = { .document_id = doc->id, .item_id = 1, .quantity = 10, .price = 0 };  // paper bought at 450
  send_db_message(g_ledger->ib, dbInsert, TABLE_DOC_LINES, &line);
  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, doc->id));
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
  ASSERT(approx(entry_sum("94", "41.01"), 4500) && approx(doc->total, 4500), "ten sheets of paper written off at 450 each");
  // A scripted tax row: the SME reduced tariff, 30 % up to 1.5 МРОТ and 15 % above it.
  db_payroll_tax_t *tax = find_by(g_ledger->cfg, TABLE_PAYROLL_TAXES, "code", "contributions");
  snprintf(tax->script, sizeof(tax->script), "contributions_sme");
  send_db_message(g_ledger->cfg, dbUpdate, TABLE_PAYROLL_TAXES, tax);
  int id = 0;
  const db_payroll_line_t *petrov = accrue(11, "2026-04-30", 1, 150000, &id);
  ASSERT(petrov && approx(petrov->contributions, 40639.50 * 0.30 + (150000 - 40639.50) * 0.15 + 300), "scripted tariff plus the built-in injury row");
  send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  tax->script[0] = '\0';
  send_db_message(g_ledger->cfg, dbUpdate, TABLE_PAYROLL_TAXES, tax);
  // A missing tax function rejects the whole posting, never silently omits a levy.
  db_payroll_tax_t *injury = find_by(g_ledger->cfg, TABLE_PAYROLL_TAXES, "code", "injury");
  snprintf(injury->script, sizeof(injury->script), "no_such_rule");
  send_db_message(g_ledger->cfg, dbUpdate, TABLE_PAYROLL_TAXES, injury);
  petrov = accrue(11, "2026-05-31", 1, 150000, &id);
  db_document_t *failed = (db_document_t *)send_db_message(g_ledger->ib, dbFind, MAKEDWORD(TABLE_DOCUMENTS, 0), (void *)(intptr_t)id);
  ASSERT(petrov && failed && !failed->posted, "a broken tax leaves the accrual unposted");
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", id), 0);
  send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  injury->script[0] = '\0';
  send_db_message(g_ledger->cfg, dbUpdate, TABLE_PAYROLL_TAXES, injury);
  // The cash-limit plugin ran on every posting (it logs; posting is unaffected).
  db_document_t *cash = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "ПКО-0001");
  ASSERT(cash && cash->posted, "plugins do not block postings");
  restore_configuration(cfg, ib);
  PASS();
}

static void test_posting_rollback(void) {
  TEST("posting failures restore existing entries, flags and amounts; previews and hooks fail atomically");
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  switch_configuration("ru-2026", "rollback.xml");
  char error[512];
  ASSERT_TRUE(ledger_script_run("apps/ledger/tests/fixtures/posting-failures.lua", false, error, sizeof(error)));
  db_document_t *doc = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "РТ-0001");
  db_doc_type_t *type = (db_doc_type_t *)send_db_message(g_ledger->cfg, dbFind, MAKEDWORD(TABLE_DOC_TYPES, 0), (void *)(intptr_t)doc->doc_type_id);
  ASSERT_NOT_NULL(doc);
  int count = ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", doc->id);
  int revisions = ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", doc->id);
  double total = doc->total, settlements = entry_sum("51", "62.01");
  snprintf(type->script, sizeof(type->script), "fail_after_entry");
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, doc->id));
  ASSERT(doc->posted && approx(doc->total, total), "failed repost preserves the previous posted document");
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", doc->id), count);
  const char *invalid_entries[] = { "invalid_entry_nan", "invalid_entry_infinite" };
  for (int i = 0; i < 2; i++) {
    snprintf(type->script, sizeof(type->script), "%s", invalid_entries[i]);
    ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, doc->id));
    ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", doc->id), count);
    ASSERT(approx(entry_sum("51", "62.01"), settlements), "invalid entry restores previous postings");
  }
  ASSERT(approx(entry_sum("51", "62.01"), settlements), "failed hook leaves no injected entry");
  ASSERT_FALSE(ledger_preview_entries(g_ledger->ib, g_ledger->cfg, doc->id));
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", doc->id), count);
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", doc->id), revisions);
  ASSERT(doc->posted && approx(doc->total, total), "failed posted preview leaves document totals and state unchanged");
  type->script[0] = '\0';
  db_document_t *closing = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "ЗМ-0001");
  db_closing_rule_t bad = { .id = 999 };
  snprintf(bad.kind, sizeof(bad.kind), "script");
  snprintf(bad.script, sizeof(bad.script), "fail_after_entry");
  ASSERT_TRUE(send_db_message(g_ledger->cfg, dbInsert, TABLE_CLOSING_RULES, &bad));
  int closing_count = ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", closing->id);
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, closing->id));
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", closing->id), closing_count);
  ASSERT(approx(entry_sum("51", "62.01"), settlements), "closing failure reverts earlier closing steps");
  send_db_message(g_ledger->cfg, dbDelete, TABLE_CLOSING_RULES, (void *)(intptr_t)999);
  db_payroll_tax_t *injury = find_by(g_ledger->cfg, TABLE_PAYROLL_TAXES, "code", "injury");
  const char *invalid[] = { "invalid_tax_string", "invalid_tax_nil", "invalid_tax_nan", "invalid_tax_infinite" };
  for (int i = 0; i < 4; i++) {
    snprintf(injury->script, sizeof(injury->script), "%s", invalid[i]);
    int id;
    accrue(11, "2026-05-31", 1, 150000, &id);
    const db_document_t *failed = (const db_document_t *)send_db_message(g_ledger->ib, dbFind, MAKEDWORD(TABLE_DOCUMENTS, 0), (void *)(intptr_t)id);
    ASSERT(failed && !failed->posted, "invalid tax result rejects the entire posting");
    ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", id), 0);
    send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  }
  injury->script[0] = '\0';
  ASSERT_TRUE(ledger_script_run("apps/ledger/tests/fixtures/posting-event-failure.lua", false, error, sizeof(error)));
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, doc->id));
  ASSERT(doc->posted && approx(doc->total, total), "event failure rolls back the full posting");
  ASSERT(approx(entry_sum("51", "62.01"), settlements), "event entry was reverted");
  ASSERT_FALSE(ledger_repost_all(g_ledger->ib, g_ledger->cfg));
  ASSERT(approx(entry_sum("51", "62.01"), settlements), "whole-ledger recalculation rolls back on error");
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", doc->id), count);
  restore_configuration(cfg, ib);
  PASS();
}

static void test_closed_period(void) {
  TEST("closed period persists and rejects posting, document and line mutations");
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  switch_configuration("ru-2026", "closed-period.xml");
  db_document_t *doc = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "РТ-0001");
  ASSERT_NOT_NULL(doc);
  int id = doc->id;
  char date[sizeof(doc->date)]; snprintf(date, sizeof(date), "%s", doc->date);
  int revisions = ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", id);
  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, id));
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", id), revisions + 1);
  result_node_t *history = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_POSTING_REVISIONS, ledger_field(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id")), (void *)(intptr_t)id);
  db_posting_revision_t *revision = history ? *(db_posting_revision_t **)history->data : NULL;
  ASSERT(revision && revision->recorded_utc[0] && !revision->actor[0], "local revision records time without inventing an actor");
  int revision_id = revision->id;
  ASSERT(ledger_count_references(g_ledger->ib, TABLE_REVISION_ENTRIES, "revision_id", revision_id) > 0, "revision retains entry values");
  ASSERT_FALSE(send_db_message(g_ledger->ib, dbDelete, TABLE_POSTING_REVISIONS, (void *)(intptr_t)revision_id));
  free_result_list(history);
  ASSERT_FALSE(ledger_close_through(g_ledger->ib, "2026-02-30"));
  db_document_t draft = { .doc_type_id = 1, .counterparty_id = 1 };
  snprintf(draft.date, sizeof(draft.date), "2026-03-10");
  const db_document_t *inserted = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &draft);
  ASSERT_NOT_NULL(inserted); int draft_id = inserted->id;
  ASSERT_FALSE(ledger_close_through(g_ledger->ib, "2026-03-10"));
  ASSERT_FALSE(ledger_period_closed(g_ledger->ib, "2026-03-10"));
  db_document_t moved = *inserted;
  snprintf(moved.date, sizeof(moved.date), "2026-03-11");
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbUpdate, TABLE_DOCUMENTS, &moved));
  db_document_t *malformed = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)draft_id);
  ASSERT_NOT_NULL(malformed); snprintf(malformed->date, sizeof(malformed->date), "2026-02-30");
  ASSERT_FALSE(ledger_close_through(g_ledger->ib, "2026-03-10"));
  ASSERT_FALSE(ledger_period_closed(g_ledger->ib, "2026-03-10"));
  snprintf(malformed->date, sizeof(malformed->date), "2026-03-11");
  char error[512];
  ASSERT_FALSE(ledger_script_run("apps/ledger/tests/fixtures/close-period.lua", false, error, sizeof(error)));
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbBeginChanges, 0, NULL));
  g_ledger->ib->access_enabled = true;
  snprintf(g_ledger->ib->access_actor, sizeof(g_ledger->ib->access_actor), "accountant-1");
  ASSERT_TRUE(ledger_close_through(g_ledger->ib, date));
  g_ledger->ib->access_enabled = false;
  result_node_t *closures = (void *)send_db_message(g_ledger->ib, dbFetch, TABLE_PERIOD_CLOSURES, NULL);
  db_period_closure_t *closure = closures ? *(db_period_closure_t **)closures->data : NULL;
  ASSERT(closure && !strcmp(closure->actor, "accountant-1"), "close records authenticated actor");
  free_result_list(closures);
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbRevertChanges, 0, NULL));
  ASSERT_FALSE(ledger_period_closed(g_ledger->ib, date));
  closures = (void *)send_db_message(g_ledger->ib, dbFetch, TABLE_PERIOD_CLOSURES, NULL);
  ASSERT(closures == NULL, "rolled-back close leaves no history");
  ASSERT_TRUE(ledger_script_run("apps/ledger/tests/fixtures/close-period.lua", true, error, sizeof(error)));
  closures = (void *)send_db_message(g_ledger->ib, dbFetch, TABLE_PERIOD_CLOSURES, NULL);
  closure = closures ? *(db_period_closure_t **)closures->data : NULL;
  ASSERT(closure && !closure->previous_through[0] && !strcmp(closure->closed_through, date) &&
    closure->recorded_utc[0] && !closure->actor[0], "close records boundary and time without inventing an actor");
  int closure_id = closure->id;
  ASSERT_FALSE(send_db_message(g_ledger->ib, dbDelete, TABLE_PERIOD_CLOSURES, (void *)(intptr_t)closure_id));
  free_result_list(closures);
  ASSERT_FALSE(ledger_close_through(g_ledger->ib, date));
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, id));
  db_document_t changed = *doc;
  snprintf(changed.comment, sizeof(changed.comment), "changed");
  ASSERT_FALSE(send_db_message(g_ledger->ib, dbUpdate, TABLE_DOCUMENTS, &changed));
  ASSERT_FALSE(send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)id));
  db_doc_line_t line = { .document_id = id, .quantity = 1, .price = 10 };
  ASSERT_FALSE(send_db_message(g_ledger->ib, dbInsert, TABLE_DOC_LINES, &line));
  snprintf(changed.date, sizeof(changed.date), "2026-03-11");
  changed.id = 0; changed.posted = false;
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &changed));
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbSave, 0, NULL));
  char saved_path[sizeof(g_ledger->ib->source_path)];
  snprintf(saved_path, sizeof(saved_path), "%s", g_ledger->ib->source_path);
  destroy_database(g_ledger->ib);
  g_ledger->ib = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, saved_path);
  ASSERT_NOT_NULL(g_ledger->ib);
  register_database("ib", g_ledger->ib);
  ASSERT_TRUE(ledger_period_closed(g_ledger->ib, date));
  closure = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_PERIOD_CLOSURES, (void *)(intptr_t)closure_id);
  ASSERT(closure && !strcmp(closure->closed_through, date) && closure->recorded_utc[0], "close history persists");
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", id), revisions + 1);
  ASSERT(ledger_count_references(g_ledger->ib, TABLE_REVISION_ENTRIES, "revision_id", revision_id) > 0, "revision entries persist");
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, id));
  restore_configuration(cfg, ib);
  PASS();
}

static void test_infobase_migration(void) {
  TEST("infobase migration preserves history and supports backup recovery");
  char dir[128], path[160], backup[168];
  ASSERT_TRUE(ledger_test_directory(dir, sizeof(dir)));
  snprintf(path, sizeof(path), "%s/migration.xml", dir);
  snprintf(backup, sizeof(backup), "%s.bak", path);
  FILE *f = fopen(path, "wb");
  ASSERT_NOT_NULL(f);
  fputs("<ib><documents><document id=\"17\" number=\"MIG-17\" date=\"2026-03-10\"/></documents></ib>", f);
  ASSERT_EQUAL(fclose(f), 0);
  database_t *db = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, path);
  ASSERT_NOT_NULL(db);
  const db_document_t *doc = (const db_document_t *)send_db_message(db, dbFind, MAKEDWORD(TABLE_DOCUMENTS, 0), (void *)(intptr_t)17);
  ASSERT(doc && !strcmp(doc->number, "MIG-17"), "migration preserves documents");
  ASSERT_FALSE(ledger_period_closed(db, "2026-03-10"));
  ASSERT_TRUE(send_db_message(db, dbSave, 0, NULL));
  destroy_database(db);
  f = fopen(backup, "rb"); ASSERT_NOT_NULL(f); fclose(f);
  db_schema_def_t old_schema = ledger_ib_schema;
  old_schema.version = 1; old_schema.migrate_xml = NULL;
  db = create_database_with_schema_readonly("ib", "ledger_ib", &old_schema, path);
  ASSERT(db == NULL, "version-aware v1 schema rejects current version");
  f = fopen(path, "wb"); ASSERT_NOT_NULL(f); fputs("<broken", f); fclose(f);
  db = db_schema_xml_open_backup("ib", "ledger_ib", &ledger_ib_schema, path);
  ASSERT_NOT_NULL(db);
  doc = (const db_document_t *)send_db_message(db, dbFind, MAKEDWORD(TABLE_DOCUMENTS, 0), (void *)(intptr_t)17);
  ASSERT(doc && !strcmp(doc->number, "MIG-17"), "recovery restores and migrates v1 backup");
  destroy_database(db);
  char preserved[192];snprintf(preserved,sizeof(preserved),"%s.pre-restore",path);
  ASSERT(file_contains(preserved,"<broken",NULL),"unreadable original retained before explicit older backup restore");
  ASSERT_EQUAL(remove(preserved),0);
  f = fopen(path, "wb"); ASSERT_NOT_NULL(f);
  fputs("<ib orion-version=\"3\"><posting_revisions><posting_revision id=\"1\" document_id=\"17\" action=\"post\"/></posting_revisions></ib>", f);
  ASSERT_EQUAL(fclose(f), 0);
  db = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, path);
  ASSERT_NOT_NULL(db);
  const db_posting_revision_t *revision = (void *)send_db_message(db, dbFind, TABLE_POSTING_REVISIONS, (void *)(intptr_t)1);
  ASSERT(revision && !revision->actor[0], "v3 history retains an unknown actor");
  ASSERT_TRUE(send_db_message(db, dbSave, 0, NULL));
  destroy_database(db);
  db = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, path);
  ASSERT_NOT_NULL(db);
  revision = (void *)send_db_message(db, dbFind, TABLE_POSTING_REVISIONS, (void *)(intptr_t)1);
  ASSERT(revision && !revision->actor[0], "migrated unknown actor survives reload");
  destroy_database(db);
  ASSERT_EQUAL(remove(path), 0);
  f = fopen(path, "wb"); ASSERT_NOT_NULL(f);
  fputs("<ib orion-version=\"5\"><posting_revisions><posting_revision id=\"9\" document_id=\"17\" action=\"post\"/></posting_revisions><unknown_table><unknown id=\"1\"/></unknown_table></ib>", f);
  ASSERT_EQUAL(fclose(f), 0);
  db = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, path);
  ASSERT(!db && file_contains(path, "unknown_table", NULL), "unknown historical table is refused without changing source");
  f = fopen(path, "wb"); ASSERT_NOT_NULL(f);
  fputs("<ib orion-version=\"5\"><posting_revisions><posting_revision id=\"9\" document_id=\"17\" action=\"post\"/></posting_revisions></ib>", f);
  ASSERT_EQUAL(fclose(f), 0);
  db = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, path); ASSERT_NOT_NULL(db);
  revision = (void *)send_db_message(db, dbFind, TABLE_POSTING_REVISIONS, (void *)(intptr_t)9);
  ASSERT(revision && !revision->lines_captured, "v5 snapshots explicitly have no captured lines");
  ASSERT_FALSE(send_db_message(db, dbFetch, TABLE_REVISION_LINES, NULL));
  ASSERT_TRUE(send_db_message(db, dbSave, 0, NULL)); destroy_database(db);
  db_schema_def_t v5 = ledger_ib_schema;
  v5.version = 5; v5.table_count--; v5.migrate_xml = NULL;
  db = create_database_with_schema_readonly("ib", "ledger_ib", &v5, path);
  ASSERT(!db, "v5 reader rejects migrated v6 before opening data");
  db = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, path); ASSERT_NOT_NULL(db);
  revision = (void *)send_db_message(db, dbFind, TABLE_POSTING_REVISIONS, (void *)(intptr_t)9);
  ASSERT(revision && !revision->lines_captured, "unknown source lines remain unavailable after migration and reopen");
  destroy_database(db);
  ASSERT_EQUAL(remove(path), 0);
  db_schema_def_t v4 = ledger_ib_schema;
  v4.version = 4; v4.table_count -= 2;
  db = create_database_with_schema("ib", "db_schema_xml", &v4, path);
  ASSERT_NOT_NULL(db);
  db_period_lock_t old_lock = { .id = 1 };
  snprintf(old_lock.closed_through, sizeof(old_lock.closed_through), "2026-03-31");
  ASSERT_TRUE(send_db_message(db, dbInsert, TABLE_PERIOD_LOCKS, &old_lock));
  db_document_t old_doc = { .id = 17, .posted = true };
  snprintf(old_doc.number, sizeof(old_doc.number), "V4-17");
  snprintf(old_doc.date, sizeof(old_doc.date), "2026-03-01");
  ASSERT_TRUE(send_db_message(db, dbInsert, TABLE_DOCUMENTS, &old_doc));
  ASSERT_TRUE(send_db_message(db, dbSave, 0, NULL));
  destroy_database(db);
  db = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, path);
  ASSERT_NOT_NULL(db);
  ASSERT_TRUE(ledger_period_closed(db, "2026-03-31"));
  doc = (void *)send_db_message(db, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)17);
  ASSERT(doc && !strcmp(doc->number, "V4-17") && doc->posted, "migration retains v4 document");
  ASSERT_FALSE(send_db_message(db, dbFetch, TABLE_PERIOD_CLOSURES, NULL));
  ASSERT_TRUE(ledger_close_through(db, "2026-04-30"));
  result_node_t *closures = (void *)send_db_message(db, dbFetch, TABLE_PERIOD_CLOSURES, NULL);
  const db_period_closure_t *closure = closures ? *(db_period_closure_t **)closures->data : NULL;
  ASSERT(closure && !strcmp(closure->previous_through, "2026-03-31") &&
    !strcmp(closure->closed_through, "2026-04-30"), "migration retains old boundary without inventing history");
  int closure_id = closure->id;
  free_result_list(closures);
  ASSERT_TRUE(send_db_message(db, dbSave, 0, NULL));
  destroy_database(db);
  db = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, path);
  ASSERT_NOT_NULL(db);
  closure = (void *)send_db_message(db, dbFind, TABLE_PERIOD_CLOSURES, (void *)(intptr_t)closure_id);
  ASSERT(closure && !strcmp(closure->previous_through, "2026-03-31") &&
    !strcmp(closure->closed_through, "2026-04-30") && closure->recorded_utc[0], "migrated history survives restart");
  ASSERT_TRUE(ledger_period_closed(db, "2026-04-30"));
  destroy_database(db);
  PASS();
}

static void test_corrupt_period_lock(void) {
  TEST("invalid period locks fail closed and cannot be advanced");
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  switch_configuration("ru-2026", "corrupt-period.xml");
  db_period_lock_t lock = { .id = 1 };
  snprintf(lock.closed_through, sizeof(lock.closed_through), "2026-02-30");
  ASSERT_TRUE(db_schema_xml(g_ledger->ib, dbInsert, TABLE_PERIOD_LOCKS, &lock));
  ASSERT_TRUE(ledger_period_closed(g_ledger->ib, "2027-01-01"));
  ASSERT_FALSE(ledger_close_through(g_ledger->ib, "2027-01-01"));
  db_document_t draft = { .doc_type_id = 1, .counterparty_id = 1 };
  snprintf(draft.date, sizeof(draft.date), "2027-01-01");
  ASSERT_FALSE(send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &draft));
  ASSERT_TRUE(db_schema_xml(g_ledger->ib, dbDelete, TABLE_PERIOD_LOCKS, (void *)(intptr_t)1));
  lock.id = 2;
  snprintf(lock.closed_through, sizeof(lock.closed_through), "2026-03-31");
  ASSERT_TRUE(db_schema_xml(g_ledger->ib, dbInsert, TABLE_PERIOD_LOCKS, &lock));
  ASSERT_TRUE(ledger_period_closed(g_ledger->ib, "2027-01-01"));
  ASSERT_FALSE(ledger_close_through(g_ledger->ib, "2027-01-01"));
  ASSERT_TRUE(db_schema_xml(g_ledger->ib, dbDelete, TABLE_PERIOD_LOCKS, (void *)(intptr_t)2));
  ASSERT_TRUE(ledger_close_through(g_ledger->ib, "0001-01-01"));
  ASSERT_TRUE(ledger_close_through(g_ledger->ib, "0001-01-02"));
  result_node_t *closures = (void *)send_db_message(g_ledger->ib, dbFetch, TABLE_PERIOD_CLOSURES, NULL);
  int count = 0; bool found_advance = false;
  for (result_node_t *n = closures; n; n = n->next) {
    const db_period_closure_t *closure = *(db_period_closure_t **)n->data;
    count++;
    if (!strcmp(closure->previous_through, "0001-01-01") && !strcmp(closure->closed_through, "0001-01-02")) found_advance = true;
  }
  ASSERT(count == 2 && found_advance, "successive closes retain both boundaries");
  free_result_list(closures);
  restore_configuration(cfg, ib);
  PASS();
}

static void test_retired_document_ids(void) {
  TEST("retained posting history prevents document ID reuse after reopening");
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  switch_configuration("ru-2026", "retired-ids.xml");
  db_document_t high = { .id = 499, .doc_type_id = 1, .counterparty_id = 1 };
  snprintf(high.date, sizeof(high.date), "2026-04-01");
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &high));
  db_posting_revision_t retained = { .document_id = 500 };
  snprintf(retained.action, sizeof(retained.action), "post");
  ASSERT_TRUE(db_schema_xml(g_ledger->ib, dbInsert, TABLE_POSTING_REVISIONS, &retained));
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbSave, 0, NULL));
  char path[sizeof(g_ledger->ib->source_path)]; snprintf(path, sizeof(path), "%s", g_ledger->ib->source_path);
  destroy_database(g_ledger->ib);
  g_ledger->ib = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, path);
  ASSERT_NOT_NULL(g_ledger->ib); register_database("ib", g_ledger->ib);
  db_document_t reused = high; reused.id = 500;
  ASSERT_FALSE(send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &reused));
  db_document_t draft = high; draft.id = 0;
  const db_document_t *created = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &draft);
  ASSERT(created && created->id == 501, "direct insertion skips the retained ID");
  database_t *edit = db_edit_context_create(g_ledger->ib); ASSERT_NOT_NULL(edit);
  created = (void *)send_db_message(edit, dbInsert, TABLE_DOCUMENTS, &draft);
  ASSERT(created && created->id == 502, "editing context reserves a distinct ID");
  char error[256]; ASSERT_TRUE(db_edit_context_save(edit, error, sizeof(error)));
  destroy_database(edit);
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbSave, 0, NULL));
  destroy_database(g_ledger->ib);
  g_ledger->ib = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, path);
  ASSERT_NOT_NULL(g_ledger->ib); register_database("ib", g_ledger->ib);
  ASSERT_NOT_NULL((void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)501));
  ASSERT_NOT_NULL((void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)502));
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", 500), 1);
  restore_configuration(cfg, ib);
  PASS();
}

static void test_reversal(void) {
  TEST("accounting reversal uses preserved postings once and permits a later open period");
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  switch_configuration("ru-2026", "reversal.xml");
  const db_document_t *doc = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "РТ-0001");
  ASSERT_NOT_NULL(doc); int id = doc->id;
  const db_document_t *draft = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "РТ-0002");
  ASSERT_NOT_NULL(draft); db_document_t moved = *draft;
  snprintf(moved.date, sizeof(moved.date), "2026-04-01");
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbUpdate, TABLE_DOCUMENTS, &moved));
  ASSERT_TRUE(ledger_close_through(g_ledger->ib, "2026-03-31"));
  ASSERT_EQUAL(ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, id, "2026-03-31", "Correction"), 0);
  int documents_before = demo_record_count(TABLE_DOCUMENTS);
  ASSERT_EQUAL(ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, id, "2026-04-01", " \t\n"), 0);
  ASSERT_EQUAL(demo_record_count(TABLE_DOCUMENTS), documents_before);
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_REVERSAL_LINKS, "original_id", id), 0);
  char error[512];
  ASSERT_TRUE(ledger_script_run("apps/ledger/tests/fixtures/reverse-posting.lua", true, error, sizeof(error)));
  result_node_t *links = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_REVERSAL_LINKS, ledger_field(g_ledger->ib, TABLE_REVERSAL_LINKS, "original_id")), (void *)(intptr_t)id);
  ASSERT_NOT_NULL(links);
  int reversal = (*(db_reversal_link_t **)links->data)->reversal_id;
  free_result_list(links);
  ASSERT(reversal > 0, "reversal posted in open period");
  const db_document_t *created = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)reversal);
  ASSERT(created && created->posted && created->correction_of == id, "reversal refers to source");
  result_node_t *original = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)id);
  result_node_t *reversed = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)reversal);
  ASSERT_EQUAL(count_result_list(original), count_result_list(reversed));
  for (result_node_t *a = original, *b = reversed; a && b; a = a->next, b = b->next) {
    const db_entry_t *x = *(db_entry_t **)a->data, *y = *(db_entry_t **)b->data;
    ASSERT(x->debit_id == y->credit_id && x->credit_id == y->debit_id && x->amount == y->amount &&
           x->quantity == y->quantity && x->currency_amount == y->currency_amount, "amounts and sides reverse exactly");
  }
  free_result_list(original); free_result_list(reversed);
  ASSERT_EQUAL(ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, id, "2026-04-02", "Again"), 0);
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbSave, 0, NULL));
  char path[sizeof(g_ledger->ib->source_path)]; snprintf(path, sizeof(path), "%s", g_ledger->ib->source_path);
  destroy_database(g_ledger->ib);
  g_ledger->ib = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, path);
  ASSERT_NOT_NULL(g_ledger->ib); register_database("ib", g_ledger->ib);
  ASSERT_EQUAL(ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, id, "2026-04-02", "Again"), 0);
  restore_configuration(cfg, ib);
  PASS();
}

static void test_extended_entry_analytics(void) {
  TEST("entry: three analytics and tax-accounting amounts per side survive snapshot and reversal, sides swapped");
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  switch_configuration("ru-2026", "extended-entry.xml");
  const db_document_t *doc = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "РТ-0001");
  ASSERT_NOT_NULL(doc); int id = doc->id;
  int document_field = ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id");
  result_node_t *rows = (void *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_ENTRIES, document_field), (void *)(intptr_t)id);
  ASSERT_NOT_NULL(rows);
  db_entry_t entry = **(db_entry_t **)rows->data;
  free_result_list(rows);
  entry.debit_subconto2_id = 11; entry.debit_subconto3_id = 12; entry.credit_subconto2_id = 13; entry.credit_subconto3_id = 14;
  entry.debit_tax_set = true; entry.debit_tax_minor = 12345; entry.debit_permanent_minor = -200; entry.debit_temporary_minor = 300;
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbUpdate, TABLE_ENTRIES, &entry));
  doc = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "РТ-0001");
  ASSERT_TRUE(ledger_record_revision(g_ledger->ib, doc, "post"));
  int latest = 0;
  result_node_t *revisions = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_POSTING_REVISIONS, ledger_field(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id")), (void *)(intptr_t)id);
  EACH_RECORD(db_posting_revision_t, r, revisions) if (r->id > latest) latest = r->id;
  free_result_list(revisions);
  result_node_t *snapshots = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_REVISION_ENTRIES, ledger_field(g_ledger->ib, TABLE_REVISION_ENTRIES, "revision_id")), (void *)(intptr_t)latest);
  int kept = 0;
  EACH_RECORD(db_revision_entry_t, r, snapshots) if (r->debit_tax_set && r->debit_id == entry.debit_id) {
    kept += r->debit_subconto2_id == 11 && r->debit_subconto3_id == 12 && r->credit_subconto2_id == 13 && r->credit_subconto3_id == 14 &&
            r->debit_tax_minor == 12345 && r->debit_permanent_minor == -200 && r->debit_temporary_minor == 300 &&
            !r->credit_tax_set && !r->credit_tax_minor;
  }
  free_result_list(snapshots);
  ASSERT_EQUAL(kept, 1);
  int reversal = ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, id, "2026-04-01", "Correction");
  ASSERT(reversal > 0, "an entry with extended analytics reverses against its snapshot");
  rows = (void *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_ENTRIES, document_field), (void *)(intptr_t)reversal);
  int swapped = 0;
  EACH_RECORD(db_entry_t, r, rows) if (r->credit_tax_set) {
    swapped += r->credit_id == entry.debit_id && r->debit_id == entry.credit_id &&
               r->credit_subconto2_id == 11 && r->credit_subconto3_id == 12 && r->debit_subconto2_id == 13 && r->debit_subconto3_id == 14 &&
               r->credit_tax_minor == 12345 && r->credit_permanent_minor == -200 && r->credit_temporary_minor == 300 &&
               !r->debit_tax_set && !r->debit_tax_minor && !r->debit_permanent_minor && !r->debit_temporary_minor;
  }
  free_result_list(rows);
  ASSERT_EQUAL(swapped, 1);
  restore_configuration(cfg, ib);
  PASS();
}

static void test_contract_bank_warehouse_catalogs(void) {
  TEST("catalogs: contracts, bank accounts and warehouses store records and documents refer to them with deny");
  database_t *ib = g_ledger->ib;
  db_contract_t contract = { .counterparty_id = 1, .currency_id = 1, .valid_until = "2027-12-31" };
  snprintf(contract.number, sizeof(contract.number), "Д-17"); snprintf(contract.date, sizeof(contract.date), "2026-01-15");
  snprintf(contract.name, sizeof(contract.name), "Поставка"); snprintf(contract.kind, sizeof(contract.kind), "supplier");
  const db_contract_t *c = (void *)send_db_message(ib, dbInsert, TABLE_CONTRACTS, &contract);
  ASSERT_NOT_NULL(c); int contract_id = c->id;
  ASSERT(!strcmp(c->number, "Д-17") && !strcmp(c->kind, "supplier") && c->counterparty_id == 1 && !strcmp(c->valid_until, "2027-12-31"), "contract fields");
  db_bank_account_t account = { .counterparty_id = 1, .currency_id = 1 };
  snprintf(account.name, sizeof(account.name), "Расчетный"); snprintf(account.number, sizeof(account.number), "40702810900000000001");
  snprintf(account.bank, sizeof(account.bank), "Банк"); snprintf(account.bik, sizeof(account.bik), "044525225");
  snprintf(account.swift, sizeof(account.swift), "SABRRUMM"); snprintf(account.corr_account, sizeof(account.corr_account), "30101810400000000225");
  const db_bank_account_t *a = (void *)send_db_message(ib, dbInsert, TABLE_BANK_ACCOUNTS, &account);
  ASSERT_NOT_NULL(a); int account_id = a->id;
  ASSERT(!strcmp(a->bik, "044525225") && !strcmp(a->swift, "SABRRUMM") && a->counterparty_id == 1 && !a->organization_id, "bank account fields");
  db_bank_account_t own = { .organization_id = 1 };
  snprintf(own.name, sizeof(own.name), "Own");
  ASSERT_NOT_NULL((void *)send_db_message(ib, dbInsert, TABLE_BANK_ACCOUNTS, &own));
  db_warehouse_t warehouse = {0};
  snprintf(warehouse.name, sizeof(warehouse.name), "Main"); snprintf(warehouse.kind, sizeof(warehouse.kind), "wholesale");
  snprintf(warehouse.address, sizeof(warehouse.address), "Moscow"); snprintf(warehouse.keeper, sizeof(warehouse.keeper), "Petrov");
  const db_warehouse_t *w = (void *)send_db_message(ib, dbInsert, TABLE_WAREHOUSES, &warehouse);
  ASSERT_NOT_NULL(w); int warehouse_id = w->id;
  ASSERT(!strcmp(w->keeper, "Petrov") && !strcmp(w->kind, "wholesale"), "warehouse fields");
  char text[64];
  ASSERT_TRUE(db_get_field_text(ib, TABLE_CONTRACTS, c, "counterparty.name", text, sizeof(text)));
  ASSERT(text[0], "a contract names its counterparty through the relation");
  db_document_t blank;
  ASSERT_TRUE(send_db_message(ib, dbInitRecord, TABLE_DOCUMENTS, &blank));
  ASSERT_TRUE(send_db_message(ib, dbBeginChanges, 0, NULL));
  blank.doc_type_id = 1; blank.counterparty_id = 1;
  blank.contract_id = contract_id; blank.bank_account_id = account_id; blank.warehouse_id = warehouse_id;
  snprintf(blank.date, sizeof(blank.date), "2026-03-25");
  const db_document_t *doc = (void *)send_db_message(ib, dbInsert, TABLE_DOCUMENTS, &blank);
  ASSERT(doc && doc->contract_id == contract_id && doc->bank_account_id == account_id && doc->warehouse_id == warehouse_id, "document refers to its catalogs");
  ASSERT_FALSE(send_db_message(ib, dbDelete, TABLE_CONTRACTS, (void *)(intptr_t)contract_id));
  ASSERT_FALSE(send_db_message(ib, dbDelete, TABLE_BANK_ACCOUNTS, (void *)(intptr_t)account_id));
  ASSERT_FALSE(send_db_message(ib, dbDelete, TABLE_WAREHOUSES, (void *)(intptr_t)warehouse_id));
  ASSERT_NOT_NULL((void *)send_db_message(ib, dbFind, MAKEDWORD(TABLE_CONTRACTS, 0), (void *)(intptr_t)contract_id));
  ASSERT_TRUE(send_db_message(ib, dbRevertChanges, 0, NULL));
  ASSERT_FALSE(send_db_message(ib, dbDelete, TABLE_COUNTERPARTIES, (void *)(intptr_t)1));  // contracts and bank accounts refer to it
  ASSERT_TRUE(send_db_message(ib, dbDelete, TABLE_CONTRACTS, (void *)(intptr_t)contract_id));
  ASSERT_TRUE(send_db_message(ib, dbDelete, TABLE_BANK_ACCOUNTS, (void *)(intptr_t)account_id));
  ASSERT_TRUE(send_db_message(ib, dbDelete, TABLE_WAREHOUSES, (void *)(intptr_t)warehouse_id));
  PASS();
}

static void test_legacy_configuration_analytics(void) {
  TEST("configuration: accounts without second and third analytics kinds load with kinds 0");
  const char *path = TMP_DIR "/legacy-cfg.xml";
  FILE *f = fopen(path, "wb"); ASSERT_NOT_NULL(f);
  fputs("<cfg><subconto_kinds><subconto_kind id=\"1\" code=\"counterparty\" name=\"C\" table=\"counterparties\"/></subconto_kinds>"
        "<accounts><account id=\"1\" subconto_kind_id=\"1\" code=\"60\" name=\"Settlements\" kind=\"AP\" section=\"S\" currency=\"0\"/></accounts></cfg>", f);
  ASSERT_EQUAL(fclose(f), 0);
  database_t *legacy = create_database_with_schema_readonly("cfg_legacy", "db_schema_xml", &ledger_cfg_schema, path);
  ASSERT_NOT_NULL(legacy);
  const db_account_t *a = (void *)send_db_message(legacy, dbFind, TABLE_ACCOUNTS, (void *)(intptr_t)1);
  ASSERT(a && a->subconto_kind_id == 1 && a->subconto2_kind_id == 0 && a->subconto3_kind_id == 0, "missing attributes read as 0");
  ASSERT_STR_EQUAL(ledger_subconto_slot_table(legacy, 1, 1), "counterparties");
  ASSERT_STR_EQUAL(ledger_subconto_slot_table(legacy, 1, 2), "");
  ASSERT_STR_EQUAL(ledger_subconto_slot_table(legacy, 1, 3), "");
  destroy_database(legacy);
  remove(path);
  PASS();
}

static void test_ru_2026_second_analytics(void) {
  TEST("ru-2026: settlements carry contracts and stock carries warehouses as second analytics");
  database_t *c = ledger_open_configuration("cfg_second", SHARE "/ru-2026/configuration.lua");
  ASSERT_NOT_NULL(c);
  int settlement = 0, stock = 0;
  result_node_t *accounts = (void *)send_db_message(c, dbFetch, MAKEDWORD(TABLE_ACCOUNTS, 0), NULL);
  EACH_RECORD(db_account_t, a, accounts) {
    const char *table2 = ledger_subconto_slot_table(c, a->id, 2);
    if (!strcmp(ledger_subconto_slot_table(c, a->id, 1), "counterparties") && !strncmp(a->code, "60", 2)) settlement += !strcmp(table2, "contracts");
    if (!strcmp(ledger_subconto_slot_table(c, a->id, 1), "items") && !strncmp(a->code, "41", 2)) stock += !strcmp(table2, "warehouses");
    ASSERT_EQUAL(a->subconto3_kind_id, 0);
  }
  free_result_list(accounts);
  ASSERT(settlement > 0 && stock > 0, "second analytics configured");
  destroy_database(c);
  PASS();
}

static dbproc_t guard_test_proc;
static int guard_fault_table;
static lresult_t guard_fetch_fault(database_t *db, uint32_t msg, uint32_t wp, void *lp) {
  if (msg == dbFetch && LOWORD(wp) == guard_fault_table) {
    snprintf(db->error, sizeof(db->error), "Injected fetch allocation failure"); return 0;
  }
  return guard_test_proc(db, msg, wp, lp);
}

static void test_reversal_protection(void) {
  TEST("linked legacy postings reject edits, unposting and reposting in an open period");
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  switch_configuration("ru-2026", "reversal-protection.xml");
  const db_document_t *source = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "РТ-0001");
  ASSERT_NOT_NULL(source);
  int ids[] = { source->id, ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, source->id, "2026-04-01", "Correction") };
  ASSERT(ids[1] > 0, "reversal created");
  guard_test_proc = g_ledger->ib->proc; g_ledger->ib->proc = guard_fetch_fault;
  guard_fault_table = TABLE_REVERSAL_LINKS;
  ASSERT_TRUE(ledger_reversal_linked(g_ledger->ib, ids[0]));
  const db_document_t *protected = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)ids[0]);
  ASSERT_NOT_NULL(protected); db_document_t changed = *protected;
  snprintf(changed.comment, sizeof(changed.comment), "Must not save");
  ASSERT_FALSE(send_db_message(g_ledger->ib, dbUpdate, TABLE_DOCUMENTS, &changed));
  ASSERT_FALSE(ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, ids[0], "2026-04-02", "Again"));
  guard_fault_table = TABLE_POSTING_REVISIONS;
  ASSERT_TRUE(ledger_exact_posted(g_ledger->ib, ids[0]));
  db_document_t candidate = { .id = 900, .doc_type_id = 1, .counterparty_id = 1 };
  snprintf(candidate.date, sizeof(candidate.date), "2026-05-01");
  ASSERT_FALSE(send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &candidate));
  candidate.id = 0;
  ASSERT_FALSE(send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &candidate));
  g_ledger->ib->proc = guard_test_proc;
  ASSERT_FALSE(send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)900));
  for (int pass = 0; pass < 2; pass++) {
    for (int i = 0; i < 2; i++) {
      const db_document_t *doc = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)ids[i]);
      ASSERT(doc && doc->posted, "linked document remains posted");
      db_document_t changed = *doc;
      snprintf(changed.comment, sizeof(changed.comment), "Changed");
      ASSERT_FALSE(send_db_message(g_ledger->ib, dbUpdate, TABLE_DOCUMENTS, &changed));
      ASSERT_FALSE(send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)ids[i]));
      result_node_t *entries = (void *)send_db_message(g_ledger->ib, dbFetch,
        MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)ids[i]);
      ASSERT_NOT_NULL(entries);
      db_entry_t entry = **(db_entry_t **)entries->data;
      free_result_list(entries);
      entry.amount += 1;
      ASSERT_FALSE(send_db_message(g_ledger->ib, dbUpdate, TABLE_ENTRIES, &entry));
      ASSERT_FALSE(send_db_message(g_ledger->ib, dbDelete, TABLE_ENTRIES, (void *)(intptr_t)entry.id));
      entry.id = 0;
      ASSERT_FALSE(send_db_message(g_ledger->ib, dbInsert, TABLE_ENTRIES, &entry));
      ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, ids[i]));
      ledger_unpost(g_ledger->ib, g_ledger->cfg, ids[i]);
      doc = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)ids[i]);
      ASSERT(doc && doc->posted, "unposting was rejected");
    }
    ASSERT_TRUE(ledger_repost_all(g_ledger->ib, g_ledger->cfg));
    for (int i = 0; i < 2; i++) {
      const db_document_t *doc = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)ids[i]);
      ASSERT(doc && doc->posted, "bulk repost preserves linked posting");
    }
    if (!pass) {
      ASSERT_TRUE(send_db_message(g_ledger->ib, dbSave, 0, NULL));
      char path[sizeof(g_ledger->ib->source_path)]; snprintf(path, sizeof(path), "%s", g_ledger->ib->source_path);
      destroy_database(g_ledger->ib);
      g_ledger->ib = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, path);
      ASSERT_NOT_NULL(g_ledger->ib); register_database("ib", g_ledger->ib);
    }
  }
  restore_configuration(cfg, ib);
  PASS();
}

static void test_posted_recalc_boundary(void) {
  TEST("direct recalculation cannot change a posted legacy document; bulk repost remains available");
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  switch_configuration("ru-2026", "posted-recalc-boundary.xml");
  const db_document_t *source = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "РТ-0001");
  ASSERT_NOT_NULL(source);
  ASSERT(source->posted && !source->exact_money && !ledger_document_imported(source), "fixture is a posted legacy document");
  const db_document_t *unchanged = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "ПТ-0001");
  ASSERT_NOT_NULL(unchanged);
  double unchanged_total = unchanged->total, unchanged_rate = unchanged->rate;
  int id = source->id;
  double total = source->total;
  int revisions = ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", id);
  result_node_t *entries = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)id);
  ASSERT_NOT_NULL(entries);
  int entry_count = count_result_list(entries);
  db_entry_t first_entry = **(db_entry_t **)entries->data;
  double old_amount = 0;
  for (result_node_t *n = entries; n; n = n->next) {
    const db_entry_t *entry = *(db_entry_t **)n->data;
    old_amount += entry->amount;
  }
  free_result_list(entries);

  entries = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_DOC_LINES, ledger_field(g_ledger->ib, TABLE_DOC_LINES, "document_id")), (void *)(intptr_t)id);
  ASSERT_NOT_NULL(entries);
  db_doc_line_t changed_line = **(db_doc_line_t **)entries->data;
  free_result_list(entries);
  ASSERT(changed_line.quantity > 0 && changed_line.price > 0, "legacy source line has stored quantity and price");
  changed_line.price += 1000;
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbUpdate, TABLE_DOC_LINES, &changed_line));
  ledger_recalc_document(g_ledger->ib, g_ledger->cfg, id);
  const db_document_t *after = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT(after && after->posted && approx(after->total, total), "direct recalculation leaves posted source totals intact");
  entries = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)id);
  ASSERT(entries && count_result_list(entries) == entry_count, "direct recalculation leaves journal rows intact");
  bool same_entry = false;
  for (result_node_t *n = entries; n; n = n->next) {
    const db_entry_t *entry = *(db_entry_t **)n->data;
    if (entry->id == first_entry.id) same_entry = approx(entry->amount, first_entry.amount);
  }
  free_result_list(entries);
  ASSERT_TRUE(same_entry);
  ASSERT_TRUE(ledger_preview_entries(g_ledger->ib, g_ledger->cfg, id));
  after = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT(after && after->posted && approx(after->total, total), "posted preview leaves source totals unchanged");
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", id), revisions);
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", id), entry_count);
  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, id));
  after = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT(after && after->posted && after->total > total, "single-document post recalculates the changed legacy line");
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", id), revisions + 1);
  entries = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)id);
  ASSERT(entries && count_result_list(entries) == entry_count, "single-document post replaces the journal rows");
  double new_amount = 0;
  bool valid_accounts = true;
  for (result_node_t *n = entries; n; n = n->next) {
    const db_entry_t *entry = *(db_entry_t **)n->data;
    new_amount += entry->amount;
    valid_accounts &= entry->debit_id > 0 && entry->credit_id > 0 && entry->amount > 0;
  }
  free_result_list(entries);
  ASSERT(valid_accounts && new_amount > old_amount,
         "single-document post writes valid account pairs and the changed source amount");
  double single_post_total = after->total;
  entries = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_DOC_LINES, ledger_field(g_ledger->ib, TABLE_DOC_LINES, "document_id")), (void *)(intptr_t)id);
  ASSERT_NOT_NULL(entries);
  changed_line = **(db_doc_line_t **)entries->data;
  free_result_list(entries);
  changed_line.quantity += 1;
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbUpdate, TABLE_DOC_LINES, &changed_line));
  ledger_recalc_document(g_ledger->ib, g_ledger->cfg, id);
  after = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT(after && approx(after->total, single_post_total), "direct recalculation still leaves the single-post result intact");
  ASSERT_TRUE(ledger_repost_all(g_ledger->ib, g_ledger->cfg));
  after = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT(after && after->posted && after->total > single_post_total, "bulk repost recalculates the second legacy edit");
  unchanged = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "ПТ-0001");
  ASSERT(unchanged && approx(unchanged->total, unchanged_total) && approx(unchanged->rate, unchanged_rate),
         "bulk repost leaves an unchanged legacy document and its stored rate intact");
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", id), revisions + 2);
  double reposted_total = after->total;
  int reposted_revisions = ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", id);
  ASSERT_TRUE(ledger_close_through(g_ledger->ib, after->date));
  ledger_recalc_document(g_ledger->ib, g_ledger->cfg, id);
  after = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT(after && approx(after->total, reposted_total), "closed-period recalculation leaves posted totals unchanged");
  ASSERT_TRUE(ledger_repost_all(g_ledger->ib, g_ledger->cfg));
  after = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT(after && approx(after->total, reposted_total), "bulk repost does not cross the closed-period boundary");
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", id), reposted_revisions);
  restore_configuration(cfg, ib);
  PASS();
}

static void test_posted_payroll_preview_guard(void) {
  TEST("posted payroll preview rolls back recalculation; normal repost validates the source date");
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  switch_configuration("ru-2026", "posted-payroll-preview.xml");

  const db_document_t *draft = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "РТ-0002");
  ASSERT_NOT_NULL(draft);
  ASSERT_FALSE(draft->posted);
  ASSERT_TRUE(ledger_preview_entries(g_ledger->ib, g_ledger->cfg, draft->id));
  ASSERT(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", draft->id) > 0,
         "draft preview materializes candidate entries");

  db_document_t *doc = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "НЗ-0001");
  ASSERT_NOT_NULL(doc);
  ASSERT(doc->posted && !doc->exact_money, "fixture is a posted legacy payroll document");
  int id = doc->id;
  char old_date[sizeof(doc->date)]; snprintf(old_date, sizeof(old_date), "%s", doc->date);
  double old_total = doc->total;
  int old_revision_count = ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", id);
  int old_entry_count = ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", id);
  result_node_t *old_entries = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)id);
  ASSERT_NOT_NULL(old_entries);
  db_entry_t prior_entry = **(db_entry_t **)old_entries->data;
  double prior_amount_sum = 0;
  for (result_node_t *n = old_entries; n; n = n->next)
    prior_amount_sum += (*(db_entry_t **)n->data)->amount;
  free_result_list(old_entries);
  result_node_t *lines = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_PAYROLL_LINES, ledger_field(g_ledger->ib, TABLE_PAYROLL_LINES, "document_id")), (void *)(intptr_t)id);
  ASSERT_NOT_NULL(lines);
  db_payroll_line_t changed = **(db_payroll_line_t **)lines->data;
  free_result_list(lines);
  changed.amount += 100;
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbUpdate, TABLE_PAYROLL_LINES, &changed));

  ASSERT_TRUE(ledger_preview_entries(g_ledger->ib, g_ledger->cfg, id));
  doc = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT(doc && doc->posted && approx(doc->total, old_total), "posted payroll preview does not persist recalculated totals");
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", id), old_revision_count);
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", id), old_entry_count);
  result_node_t *preview_entries = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)id);
  ASSERT_NOT_NULL(preview_entries);
  bool prior_entry_preserved = false;
  double preview_amount_sum = 0;
  for (result_node_t *n = preview_entries; n; n = n->next) {
    const db_entry_t *entry = *(db_entry_t **)n->data;
    preview_amount_sum += entry->amount;
    if (entry->id == prior_entry.id && approx(entry->amount, prior_entry.amount)) prior_entry_preserved = true;
  }
  free_result_list(preview_entries);
  ASSERT(prior_entry_preserved && approx(preview_amount_sum, prior_amount_sum),
         "posted payroll preview preserves prior entry identity and amounts");

  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, id));
  doc = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT(doc && doc->posted && doc->total > old_total, "ordinary payroll repost recalculates changed source lines");
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", id), old_revision_count + 1);
  double reposted_total = doc->total;
  int reposted_entries = ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", id);

  snprintf(doc->date, sizeof(doc->date), "2026-02-31");
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, id));
  doc = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT(doc && doc->posted && approx(doc->total, reposted_total), "invalid source date rejects repost without changing totals");
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", id), old_revision_count + 1);
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", id), reposted_entries);
  snprintf(doc->date, sizeof(doc->date), "%s", old_date);

  restore_configuration(cfg, ib);
  PASS();
}

static void test_service(void) {
  TEST("trading service validates roles and decimal inputs, creates, posts and reverses atomically");
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  switch_configuration("ru-2026", "service.xml");
  char dir[128], path[160], response[65536];
  ASSERT_TRUE(ledger_test_directory(dir, sizeof(dir)));
  snprintf(path, sizeof(path), "%s/request.json", dir);
  FILE *f = fopen(path, "wb"); ASSERT_NOT_NULL(f);
  fputs("{\"command\":\"capabilities.list\",\"actor\":\"test\",\"role\":\"auditor\",\"args\":{}}", f); fclose(f);
  ASSERT_TRUE(ledger_script_service("apps/ledger/share/service.lua", path, false, response, sizeof(response)));
  ASSERT(strstr(response, "\"profile\":\"ledger.accounting\"") && strstr(response, "documents.history") &&
         !strstr(response, "documents.create") && !strstr(response, "period.preview_close"),
         "discovery describes the installed profile without advertising commands denied to the actor");
  f = fopen(path, "wb"); ASSERT_NOT_NULL(f);
  fputs("{\"command\":\"counterparties.save\",\"actor\":\"test\",\"role\":\"accountant\",\"args\":{\"fields\":{\"name\":\"Test Trading Partner\"}}}", f); fclose(f);
  ASSERT_TRUE(ledger_script_service("apps/ledger/share/service.lua", path, true, response, sizeof(response)));
  ASSERT(strstr(response, "\"id\":"), "counterparty setup returns an id");
  f = fopen(path, "wb"); ASSERT_NOT_NULL(f);
  fputs("{\"command\":\"items.save\",\"actor\":\"test\",\"role\":\"accountant\",\"args\":{\"fields\":{\"name\":\"Test goods\",\"sku\":\"SERVICE-ITEM\",\"unit_id\":1,\"vat_rate_id\":1}}}", f); fclose(f);
  ASSERT_TRUE(ledger_script_service("apps/ledger/share/service.lua", path, true, response, sizeof(response)));
  f = fopen(path, "wb"); ASSERT_NOT_NULL(f);
  fputs("{\"command\":\"catalogs.list\",\"actor\":\"test\",\"role\":\"auditor\",\"args\":{\"table\":\"items\"}}", f); fclose(f);
  ASSERT_TRUE(ledger_script_service("apps/ledger/share/service.lua", path, true, response, sizeof(response)));
  ASSERT(strstr(response, "SERVICE-ITEM"), "auditor can list catalog");
  const db_item_t *service_item = find_by(g_ledger->ib, TABLE_ITEMS, "sku", "SERVICE-ITEM");
  ASSERT_NOT_NULL(service_item); int service_item_id = service_item->id;
  f = fopen(path, "wb"); ASSERT_NOT_NULL(f);
  fprintf(f, "{\"command\":\"documents.create\",\"actor\":\"test\",\"role\":\"accountant\",\"args\":{\"doc_type_id\":1,\"counterparty_id\":1,\"date\":\"2026-04-01\",\"lines\":[{\"item_id\":%d,\"vat_rate_id\":1,\"quantity\":\"1.005\",\"price\":\"1.00\"}]}}", service_item_id); fclose(f);
  ASSERT_TRUE(ledger_script_service("apps/ledger/share/service.lua", path, true, response, sizeof(response)));
  char *value = strstr(response, "\"document_id\":"); ASSERT_NOT_NULL(value);
  int id = atoi(value + strlen("\"document_id\":")); ASSERT(id > 0, "service returns document id");
  const db_document_t *doc = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT(doc && doc->exact_money && doc->amount_minor == 101 && approx(doc->amount, 1.01), "quantity times price rounds and persists as minor units");
  f = fopen(path, "wb"); ASSERT_NOT_NULL(f);
  fprintf(f, "{\"command\":\"documents.replace_lines\",\"actor\":\"test\",\"role\":\"accountant\",\"args\":{\"document_id\":%d,\"lines\":[{\"item_id\":%d,\"vat_rate_id\":1,\"quantity\":\"2.000\",\"price\":\"2.00\"}]}}", id, service_item_id); fclose(f);
  ASSERT_TRUE(ledger_script_service("apps/ledger/share/service.lua", path, true, response, sizeof(response)));
  doc = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT(doc && doc->amount_minor == 400, "replacement recalculates exact totals");
  f = fopen(path, "wb"); ASSERT_NOT_NULL(f);
  fprintf(f, "{\"command\":\"documents.replace_lines\",\"actor\":\"test\",\"role\":\"accountant\",\"args\":{\"document_id\":%d,\"lines\":[{\"item_id\":1,\"vat_rate_id\":1,\"quantity\":\"2.0001\",\"price\":\"2.00\"}]}}", id); fclose(f);
  ASSERT_FALSE(ledger_script_service("apps/ledger/share/service.lua", path, true, response, sizeof(response)));
  doc = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT(doc && doc->amount_minor == 400, "invalid replacement rolls back old lines and totals");
  f = fopen(path, "wb"); ASSERT_NOT_NULL(f);
  fprintf(f, "{\"command\":\"documents.post\",\"actor\":\"test\",\"role\":\"auditor\",\"args\":{\"document_id\":%d}}", id); fclose(f);
  ASSERT_FALSE(ledger_script_service("apps/ledger/share/service.lua", path, true, response, sizeof(response)));
  doc = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT(doc && !doc->posted, "denied role cannot post");
  f = fopen(path, "wb"); ASSERT_NOT_NULL(f);
  fprintf(f, "{\"command\":\"documents.post\",\"actor\":\"test\",\"role\":\"accountant\",\"args\":{\"document_id\":%d}}", id); fclose(f);
  ASSERT_TRUE(ledger_script_service("apps/ledger/share/service.lua", path, true, response, sizeof(response)));
  result_node_t *revisions = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_POSTING_REVISIONS, ledger_field(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id")), (void *)(intptr_t)id);
  ASSERT_NOT_NULL(revisions);
  const db_posting_revision_t *revision = *(db_posting_revision_t **)revisions->data;
  ASSERT(!strcmp(revision->actor, "test"), "posting records declared service actor");
  free_result_list(revisions);
  f = fopen(path, "wb"); ASSERT_NOT_NULL(f);
  fprintf(f, "{\"command\":\"documents.replace_lines\",\"actor\":\"test\",\"role\":\"accountant\",\"args\":{\"document_id\":%d,\"lines\":[{\"item_id\":1,\"vat_rate_id\":1,\"quantity\":\"1.000\",\"price\":\"1.00\"}]}}", id); fclose(f);
  ASSERT_FALSE(ledger_script_service("apps/ledger/share/service.lua", path, true, response, sizeof(response)));
  doc = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT(doc && doc->posted && doc->amount_minor == 400, "posted exact document cannot be replaced");
  f = fopen(path, "wb"); ASSERT_NOT_NULL(f);
  fprintf(f, "{\"command\":\"documents.reverse\",\"actor\":\"test\",\"role\":\"accountant\",\"args\":{\"document_id\":%d,\"date\":\"2026-04-02\",\"reason\":\"   \"}}", id); fclose(f);
  ASSERT_FALSE(ledger_script_service("apps/ledger/share/service.lua", path, true, response, sizeof(response)));
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_REVERSAL_LINKS, "original_id", id), 0);
  f = fopen(path, "wb"); ASSERT_NOT_NULL(f);
  fprintf(f, "{\"command\":\"documents.reverse\",\"actor\":\"test\",\"role\":\"accountant\",\"args\":{\"document_id\":%d,\"date\":\"2026-04-02\",\"reason\":\"Correction\"}}", id); fclose(f);
  ASSERT_TRUE(ledger_script_service("apps/ledger/share/service.lua", path, true, response, sizeof(response)));
  ASSERT_FALSE(ledger_script_service("apps/ledger/share/service.lua", path, true, response, sizeof(response)));
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbSave, 0, NULL));
  char saved_path[sizeof(g_ledger->ib->source_path)]; snprintf(saved_path, sizeof(saved_path), "%s", g_ledger->ib->source_path);
  destroy_database(g_ledger->ib);
  g_ledger->ib = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, saved_path);
  ASSERT_NOT_NULL(g_ledger->ib); register_database("ib", g_ledger->ib);
  revisions = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_POSTING_REVISIONS, ledger_field(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id")), (void *)(intptr_t)id);
  ASSERT_NOT_NULL(revisions); revision = *(db_posting_revision_t **)revisions->data;
  ASSERT(!strcmp(revision->actor, "test"), "declared actor survives reload");
  free_result_list(revisions);
  restore_configuration(cfg, ib);
  PASS();
}

static void test_service_amount_storage_probe(void) {
  TEST("fresh German/Russian service entry representations, accounting and local recovery");
  const char *profiles[] = {"de-2026","ru-2026","ru-2026"};
  const char *types[]={"expense_invoice","services","sale_services"};
  const char *dr[]={"4210","26","62.01"}, *cr[]={"1600","60.01","90.01"};
  const char *tdr[]={"1576","19.04","90.03"}, *tcr[]={"1600","60.01","68.02"};
  database_t *old_cfg=g_ledger->cfg,*old_ib=g_ledger->ib;
  for (int n=0;n<3;n++) {
    switch_configuration(profiles[n],"service-probe.xml");
    database_t *ib=g_ledger->ib,*cfg=g_ledger->cfg;
    const db_doc_type_t *type=find_by(cfg,TABLE_DOC_TYPES,"code",types[n]);
    ASSERT_NOT_NULL(type);
    db_document_t rec={.doc_type_id=type->id,.counterparty_id=1}; snprintf(rec.date,sizeof(rec.date),"2026-04-04");
    const db_document_t *doc=(void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&rec);
    ASSERT_NOT_NULL(doc);int id=doc->id;
    db_doc_line_t line={.document_id=id,.item_id=1,.vat_rate_id=1,.quantity=1.500,.price=13.37};
    ASSERT_TRUE(send_db_message(ib,dbInsert,TABLE_DOC_LINES,&line));
    ASSERT_TRUE(ledger_post(ib,cfg,id));
    ASSERT_TRUE(send_db_message(ib,dbSave,0,NULL));
    char path[sizeof(ib->source_path)];snprintf(path,sizeof(path),"%s",ib->source_path);destroy_database(ib);
    ib=g_ledger->ib=create_database_with_schema("ib","ledger_ib",&ledger_ib_schema,path);
    ASSERT_NOT_NULL(ib);register_database("ib",ib);
    doc=(void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)id);
    ASSERT(doc && doc->posted,"newly posted service survives reload");
    long long tax=n==0?381:441,net=2006;bool main=false,vat=false;int exact_entries=0;
    result_node_t *entries=(void*)send_db_message(ib,dbFetch,MAKEDWORD(TABLE_ENTRIES,ledger_field(ib,TABLE_ENTRIES,"document_id")),(void*)(intptr_t)id);
    ASSERT_EQUAL(count_result_list(entries),2);
    EACH_RECORD(db_entry_t,e,entries) {
      exact_entries+=e->exact_money;
      if(e->debit_id==ledger_account_id(dr[n])&&e->credit_id==ledger_account_id(cr[n]))
        main=approx(e->amount,(n==2?net+tax:net)/100.0)&&(!e->exact_money||e->amount_minor==(n==2?net+tax:net));
      if(e->debit_id==ledger_account_id(tdr[n])&&e->credit_id==ledger_account_id(tcr[n]))
        vat=approx(e->amount,tax/100.0)&&(!e->exact_money||e->amount_minor==tax);
    }
    free_result_list(entries);ASSERT(main&&vat,"actual expense/gross revenue and VAT accounts match");
    ASSERT(approx(doc->total,(net+tax)/100.0),"actual local round-trip amount");
    ASSERT_EQUAL(exact_entries,doc->exact_money?2:0);
    ASSERT(!doc->exact_money || (doc->amount_minor==net && doc->vat_minor==tax && doc->total_minor==net+tax),
           "when exact is declared, all three original amounts must be present");
    // All three historically admit a reviewed header without item rows.
    // Preserve this independent pathway; blindly enabling line-only exact mode
    // erases the entered amounts in these drafts before posting even begins.
    double header_tax=n==0?19.0:22.0;
    rec=(db_document_t){.doc_type_id=type->id,.counterparty_id=1,.total=100.0+header_tax,.vat=header_tax};
    snprintf(rec.date,sizeof(rec.date),"2026-04-05");
    const db_document_t *header=(void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&rec);ASSERT_NOT_NULL(header);
    int h=header->id;
    ASSERT(approx(header->total,100+header_tax)&&approx(header->vat,header_tax),"operator-entered header must survive initial save");
    ASSERT_TRUE(ledger_post(ib,cfg,h));
    int reversal=ledger_reverse_posting(ib,cfg,h,"2026-04-08","Review correction");
    ASSERT(reversal>0,"header-only posting must have a lawful bookkeeping correction path");
    ASSERT_TRUE(send_db_message(ib,dbSave,0,NULL));
    destroy_database(ib);ib=g_ledger->ib=create_database_with_schema("ib","ledger_ib",&ledger_ib_schema,path);
    ASSERT_NOT_NULL(ib);register_database("ib",ib);
    header=(void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)h);
    ASSERT(header && header->posted && approx(header->amount,100.0) && approx(header->vat,header_tax)
           && approx(header->total,100.0+header_tax),"header retains original reviewed values after open and correction");
    ASSERT_EQUAL(ledger_count_references(ib,TABLE_DOC_LINES,"document_id",h),0);
    const db_document_t *correction=(void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)reversal);
    ASSERT(correction && correction->posted && correction->correction_of==h,"later reversal links to original header");
    restore_configuration(old_cfg,old_ib);
  }
  PASS();
}

static void test_exact_correction_countries(void) {
  TEST("RU and DE exact purchases survive close, correction and reopen");
  const char *codes[] = { "ru-2026", "de-2026" };
  const int vat[] = { 22, 19 };
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  for (int i = 0; i < 2; i++) {
    switch_configuration(codes[i], "exact-correction.xml");
    db_document_t doc = { .doc_type_id = 1, .counterparty_id = 1 };
    snprintf(doc.date, sizeof(doc.date), "2026-04-01");
    const db_document_t *saved = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &doc);
    ASSERT(saved && saved->exact_money, "purchase draft uses exact amounts");
    int id = saved->id;
    db_item_t item = { .unit_id = 1, .vat_rate_id = 1 };
    snprintf(item.name, sizeof(item.name), "Correction stock"); snprintf(item.sku, sizeof(item.sku), "CORRECTION-STOCK");
    const db_item_t *created = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_ITEMS, &item);
    ASSERT_NOT_NULL(created);
    db_doc_line_t line = { .document_id = id, .item_id = created->id, .vat_rate_id = 1, .quantity = 1.005, .price = 1.0 };
    ASSERT_TRUE(send_db_message(g_ledger->ib, dbInsert, TABLE_DOC_LINES, &line));
    saved = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
    ASSERT(saved && saved->amount_minor == 101 && saved->vat_minor == vat[i], "country rate rounds exact amount");
    ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, id));
    result_node_t *docs = (void *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_DOCUMENTS, 0), NULL);
    for (result_node_t *n = docs; n; n = n->next) {
      const db_document_t *existing = *(db_document_t **)n->data;
      if (!existing->posted && strcmp(existing->date, "2026-04-30") <= 0) {
        db_document_t moved = *existing; snprintf(moved.date, sizeof(moved.date), "2026-05-02");
        ASSERT_TRUE(send_db_message(g_ledger->ib, dbUpdate, TABLE_DOCUMENTS, &moved));
      }
    }
    free_result_list(docs);
    ASSERT_TRUE(ledger_close_through(g_ledger->ib, "2026-04-30"));
    ASSERT_EQUAL(ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, id, "2026-04-30", "Correction"), 0);
    int reversal = ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, id, "2026-05-01", "Correction");
    ASSERT(reversal > 0, "correction posts in an open period");
    ASSERT_TRUE(send_db_message(g_ledger->ib, dbSave, 0, NULL));
    char path[sizeof(g_ledger->ib->source_path)]; snprintf(path, sizeof(path), "%s", g_ledger->ib->source_path);
    destroy_database(g_ledger->ib);
    g_ledger->ib = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, path);
    ASSERT_NOT_NULL(g_ledger->ib); register_database("ib", g_ledger->ib);
    saved = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
    ASSERT(saved && saved->posted && saved->amount_minor == 101 && saved->vat_minor == vat[i], "exact source survives reopen");
    saved = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)reversal);
    ASSERT(saved && saved->posted && saved->correction_of == id, "linked correction survives reopen");
    ASSERT_EQUAL(ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, id, "2026-05-02", "Again"), 0);
    restore_configuration(cfg, ib);
  }
  PASS();
}

static void test_reversal_stock_value(void) {
  TEST("stock reversal rejects value stranded without quantity");
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  {
    switch_configuration("ru-2026", "reversal-stock-value.xml");
    db_item_t item = { .unit_id = 1, .vat_rate_id = 1 };
    snprintf(item.name, sizeof(item.name), "Mixed cost stock");
    snprintf(item.sku, sizeof(item.sku), "MIXED-COST");
    const db_item_t *created = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_ITEMS, &item);
    ASSERT_NOT_NULL(created); int item_id = created->id, first_id = 0;
    for (int n = 0; n < 3; n++) {
      db_document_t doc = { .doc_type_id = n == 2 ? 2 : 1, .counterparty_id = 1 };
      snprintf(doc.date, sizeof(doc.date), "2026-04-0%d", n + 1);
      const db_document_t *saved = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &doc);
      ASSERT_NOT_NULL(saved); int id = saved->id;
      if (!n) first_id = id;
      db_doc_line_t line = { .document_id = id, .item_id = item_id, .vat_rate_id = 1,
        .quantity = 1, .price = n == 1 ? 2 : 1 };
      ASSERT_TRUE(send_db_message(g_ledger->ib, dbInsert, TABLE_DOC_LINES, &line));
      ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, id));
    }
    ASSERT_EQUAL(ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, first_id, "2026-04-04", "Correction"), 0);
    ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_REVERSAL_LINKS, "original_id", first_id), 0);
    const db_document_t *first = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)first_id);
    ASSERT(first && first->posted && first->amount_minor == 100, "rejected correction preserves original posting");
    ASSERT_TRUE(send_db_message(g_ledger->ib, dbSave, 0, NULL));
    restore_configuration(cfg, ib);
  }
  PASS();
}

static dbproc_t snapshot_test_proc;
static int snapshot_fault_table, snapshot_fault_document;
static bool snapshot_fetch_rejected;
static lresult_t snapshot_fetch_fault(database_t *db, uint32_t msg, uint32_t wp, void *lp) {
  if (msg == dbFetch && LOWORD(wp) == snapshot_fault_table && !snapshot_fetch_rejected) {
    int field = db_schema_field_index(db_schema_table(db->schema, TABLE_POSTING_REVISIONS), "document_id");
    result_node_t *revisions = (void *)db_schema_xml(db, dbFetch, MAKEDWORD(TABLE_POSTING_REVISIONS, field), (void *)(intptr_t)snapshot_fault_document);
    bool capturing = revisions != NULL; free_result_list(revisions);
    if (capturing) {
      snapshot_fetch_rejected = true;
      snprintf(db->error, sizeof(db->error), "Injected fetch allocation failure");
      return 0;
    }
  }
  return snapshot_test_proc(db, msg, wp, lp);
}

static dbproc_t reversal_test_proc;
static bool reversal_commit_rejected;
static lresult_t reversal_commit_fault(database_t *db, uint32_t msg, uint32_t wp, void *lp) {
  if (msg == dbCommitChanges && !reversal_commit_rejected) {
    result_node_t *links = (void *)reversal_test_proc(db, dbFetch, MAKEDWORD(TABLE_REVERSAL_LINKS, 0), NULL);
    bool present = links != NULL; free_result_list(links);
    if (present) { reversal_commit_rejected = true; return 0; }
  }
  return reversal_test_proc(db, msg, wp, lp);
}

static void test_local_exact_trade(void) {
  TEST("local trading documents use minor-unit postings and reject unsupported legacy stock");
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  switch_configuration("ru-2026", "local-exact.xml");
  db_document_t receipt = { .doc_type_id = 1, .counterparty_id = 1 };
  snprintf(receipt.date, sizeof(receipt.date), "2026-04-01");
  const db_document_t *saved = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &receipt);
  ASSERT(saved && saved->exact_money, "new local trading draft is exact");
  int id = saved->id;
  db_doc_line_t line = { .document_id = id, .item_id = 1, .vat_rate_id = 1, .quantity = 1.005, .price = 1.00 };
  db_vat_rate_t *rate = (void *)send_db_message(g_ledger->cfg, dbFind, TABLE_VAT_RATES, (void *)(intptr_t)1);
  ASSERT_NOT_NULL(rate); double original_rate = rate->rate; rate->rate = NAN;
  ASSERT_FALSE(send_db_message(g_ledger->ib, dbInsert, TABLE_DOC_LINES, &line));
  rate->rate = original_rate;
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_DOC_LINES, "document_id", id), 0);
  saved = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT(saved && saved->amount_minor == 0 && isfinite(saved->total), "failed recalculation rolls back line and totals");
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbInsert, TABLE_DOC_LINES, &line));
  saved = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT(saved && saved->amount_minor == 101 && saved->vat_minor == 22 && saved->total_minor == 123, "integer rounding for local receipt");
  db_document_t *imported = (void *)saved;
  snprintf(imported->date, sizeof(imported->date), "2026-02-30");
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, id));
  ASSERT_FALSE(ledger_preview_entries(g_ledger->ib, g_ledger->cfg, id));
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", id), 0);
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", id), 0);
  snprintf(imported->date, sizeof(imported->date), "2026-04-01");
  snprintf(imported->tax_date, sizeof(imported->tax_date), "2026-02-29");
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, id));
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", id), 0);
  imported->tax_date[0] = '\0';
  rate->rate = original_rate - 1;
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, id));
  ASSERT_FALSE(ledger_preview_entries(g_ledger->ib, g_ledger->cfg, id));
  rate->rate = original_rate + 0.001;
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, id));
  rate->rate = original_rate;
  imported->total_minor++;
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, id));
  imported->total_minor--;
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", id), 0);
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", id), 0);
  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, id));
  saved = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT_NOT_NULL(saved);
  db_document_t edited = *saved; snprintf(edited.comment, sizeof(edited.comment), "Changed after posting");
  ASSERT_FALSE(send_db_message(g_ledger->ib, dbUpdate, TABLE_DOCUMENTS, &edited));
  ASSERT_FALSE(send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)id));
  ASSERT_FALSE(send_db_message(g_ledger->ib, dbInsert, TABLE_DOC_LINES, &line));
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, id));
  ledger_unpost(g_ledger->ib, g_ledger->cfg, id);
  saved = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id);
  ASSERT(saved && saved->posted, "posted exact document requires linked reversal");
  result_node_t *entries = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)id);
  ASSERT(entries, "receipt posts entries");
  for (result_node_t *n = entries; n; n = n->next) ASSERT((*(db_entry_t **)n->data)->exact_money, "entry stores minor units");
  free_result_list(entries);
  db_document_t sale = { .doc_type_id = 2, .counterparty_id = 3 };
  snprintf(sale.date, sizeof(sale.date), "2026-04-02");
  saved = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &sale);
  ASSERT(saved && saved->exact_money, "new sale is exact"); int sale_id = saved->id;
  line.document_id = sale_id; line.quantity = 1; line.price = 2;
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbInsert, TABLE_DOC_LINES, &line));
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, sale_id));
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", sale_id), 0);
  db_item_t item = { .unit_id = 1, .vat_rate_id = 1 };
  snprintf(item.name, sizeof(item.name), "Exact stock"); snprintf(item.sku, sizeof(item.sku), "EXACT-STOCK");
  const db_item_t *new_item = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_ITEMS, &item);
  ASSERT_NOT_NULL(new_item); int item_id = new_item->id;
  saved = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &receipt);
  ASSERT_NOT_NULL(saved); int purchase_id = saved->id;
  line.document_id = purchase_id; line.item_id = item_id; line.quantity = 1.005; line.price = 1;
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbInsert, TABLE_DOC_LINES, &line));
  snapshot_test_proc = g_ledger->ib->proc; snapshot_fault_document = purchase_id;
  int fault_tables[] = { TABLE_ENTRIES, TABLE_DOC_LINES };
  for (int i = 0; i < 2; i++) {
    snapshot_fault_table = fault_tables[i]; snapshot_fetch_rejected = false; g_ledger->ib->proc = snapshot_fetch_fault;
    bool posted = ledger_post(g_ledger->ib, g_ledger->cfg, purchase_id);
    g_ledger->ib->proc = snapshot_test_proc;
    ASSERT(snapshot_fetch_rejected && !posted, "snapshot fetch failure rejects posting");
    saved = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)purchase_id);
    ASSERT(saved && !saved->posted, "fetch failure restores draft");
    ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id", purchase_id), 0);
    ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", purchase_id), 0);
  }
  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, purchase_id));
  result_node_t *history = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_POSTING_REVISIONS, ledger_field(g_ledger->ib, TABLE_POSTING_REVISIONS, "document_id")), (void *)(intptr_t)purchase_id);
  const db_posting_revision_t *snapshot = history ? *(db_posting_revision_t **)history->data : NULL;
  ASSERT(snapshot && snapshot->lines_captured, "exact posting captures its source lines");
  int snapshot_id = snapshot->id; free_result_list(history);
  result_node_t *captured = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_REVISION_LINES, ledger_field(g_ledger->ib, TABLE_REVISION_LINES, "revision_id")), (void *)(intptr_t)snapshot_id);
  const db_revision_line_t *snapshot_line = captured ? *(db_revision_line_t **)captured->data : NULL;
  ASSERT(snapshot_line && snapshot_line->item_id == item_id && snapshot_line->quantity_milli == 1005 &&
    snapshot_line->price_minor == 100 && snapshot_line->total_minor == 123, "snapshot retains exact source values");
  int snapshot_line_id = snapshot_line->id;
  ASSERT_FALSE(send_db_message(g_ledger->ib, dbDelete, TABLE_REVISION_LINES, (void *)(intptr_t)snapshot_line_id));
  free_result_list(captured);
  saved = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &sale);
  ASSERT_NOT_NULL(saved); int exact_sale = saved->id;
  line.document_id = exact_sale; line.quantity = .5; line.price = 2;
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbInsert, TABLE_DOC_LINES, &line));
  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, exact_sale));
  entries = (void *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)exact_sale);
  bool cost_found = false;
  for (result_node_t *n = entries; n; n = n->next) {
    const db_entry_t *e = *(db_entry_t **)n->data;
    if (e->quantity_milli == 500 && e->amount_minor == 50) cost_found = true;
  }
  free_result_list(entries);
  ASSERT(cost_found, "average stock cost uses checked integer units");
  saved = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &receipt);
  ASSERT_NOT_NULL(saved); int backdated = saved->id;
  line.document_id = backdated; line.quantity = 1; line.price = 3;
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbInsert, TABLE_DOC_LINES, &line));
  ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, backdated));
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_ENTRIES, "document_id", backdated), 0);
  saved = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)backdated);
  ASSERT(saved && !saved->posted, "backdated receipt rolls back");
  ASSERT_EQUAL(ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, purchase_id, "2026-04-01", "Backdated correction"), 0);
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_REVERSAL_LINKS, "original_id", purchase_id), 0);
  int revisions_before = demo_record_count(TABLE_POSTING_REVISIONS), lines_before = demo_record_count(TABLE_REVISION_LINES);
  ASSERT_EQUAL(ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, purchase_id, "2026-04-03", "Insufficient stock"), 0);
  ASSERT_EQUAL(demo_record_count(TABLE_POSTING_REVISIONS), revisions_before);
  ASSERT_EQUAL(demo_record_count(TABLE_REVISION_LINES), lines_before);
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_REVERSAL_LINKS, "original_id", purchase_id), 0);
  int documents_before = demo_record_count(TABLE_DOCUMENTS), entries_before = demo_record_count(TABLE_ENTRIES);
  revisions_before = demo_record_count(TABLE_POSTING_REVISIONS); lines_before = demo_record_count(TABLE_REVISION_LINES);
  int revision_entries_before = demo_record_count(TABLE_REVISION_ENTRIES);
  reversal_test_proc = g_ledger->ib->proc; reversal_commit_rejected = false; g_ledger->ib->proc = reversal_commit_fault;
  int failed_reversal = ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, exact_sale, "2026-04-03", "Return sale");
  g_ledger->ib->proc = reversal_test_proc;
  ASSERT(reversal_commit_rejected && !failed_reversal, "injected failure occurs after reversal link is inserted");
  ASSERT_EQUAL(demo_record_count(TABLE_DOCUMENTS), documents_before);
  ASSERT_EQUAL(demo_record_count(TABLE_ENTRIES), entries_before);
  ASSERT_EQUAL(demo_record_count(TABLE_POSTING_REVISIONS), revisions_before);
  ASSERT_EQUAL(demo_record_count(TABLE_REVISION_LINES), lines_before);
  ASSERT_EQUAL(demo_record_count(TABLE_REVISION_ENTRIES), revision_entries_before);
  ASSERT_EQUAL(ledger_count_references(g_ledger->ib, TABLE_REVERSAL_LINKS, "original_id", exact_sale), 0);
  int sale_reversal = ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, exact_sale, "2026-04-03", "Return sale");
  ASSERT(sale_reversal > 0, "sale reversal restores stock");
  ASSERT(ledger_reverse_posting(g_ledger->ib, g_ledger->cfg, purchase_id, "2026-04-04", "Reverse receipt") > 0,
    "receipt reversal succeeds after stock is restored");
  db_item_t unrelated = { .unit_id = 1, .vat_rate_id = 1 };
  snprintf(unrelated.name, sizeof(unrelated.name), "Other stock"); snprintf(unrelated.sku, sizeof(unrelated.sku), "OTHER-STOCK");
  const db_item_t *other = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_ITEMS, &unrelated);
  ASSERT_NOT_NULL(other); line.item_id = other->id;
  saved = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &receipt);
  ASSERT_NOT_NULL(saved); line.document_id = saved->id;
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbInsert, TABLE_DOC_LINES, &line));
  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, line.document_id));
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbSave, 0, NULL));
  char path[sizeof(g_ledger->ib->source_path)]; snprintf(path, sizeof(path), "%s", g_ledger->ib->source_path);
  destroy_database(g_ledger->ib);
  g_ledger->ib = create_database_with_schema("ib", "ledger_ib", &ledger_ib_schema, path);
  ASSERT_NOT_NULL(g_ledger->ib); register_database("ib", g_ledger->ib);
  snapshot_line = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_REVISION_LINES, (void *)(intptr_t)snapshot_line_id);
  ASSERT(snapshot_line && snapshot_line->quantity_milli == 1005 && snapshot_line->total_minor == 123, "source snapshot survives reopen");
  saved = (void *)send_db_message(g_ledger->ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)purchase_id);
  ASSERT(saved && saved->exact_money && saved->amount_minor == 101 && saved->vat_minor == 22, "minor units survive reload");
  restore_configuration(cfg, ib);
  PASS();
}

static void test_english_configurations(void) {
  TEST("GB/IE/NZ/MT: standard service taxes, receivables, invoice totals and rejected unsupported cases");
  const char *codes[] = { "gb-2026", "ie-2026", "nz-2026", "mt-2026" };
  const double rates[] = { 20, 23, 15, 18 };
  for (int i = 0; i < 4; i++) {
    database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
    switch_configuration(codes[i], "english.xml");
    ASSERT(approx(balance("1100")->balance_dr, 100 + rates[i]), "receivable includes tax once");
    ASSERT(approx(balance("2100")->balance_cr, rates[i]), "output tax");
    ASSERT(approx(balance("1200")->balance_dr, rates[i] * 0.4), "input tax");
    db_document_t *sale = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "SAL-0001");
    ASSERT(sale && sale->posted, "service invoice posts");
    ledger_unpost(g_ledger->ib, g_ledger->cfg, sale->id);
    report_through("2025-12-31");
    char report[4096];
    ASSERT_EQUAL(ledger_print_document(sale->id, report, sizeof(report)), 1);
    char expected[128];
    snprintf(expected, sizeof(expected), "<td class=\"num\">100.00</td><td class=\"num\">%.2f</td><td class=\"num\">%.2f</td>", rates[i], 100 + rates[i]);
    ASSERT(file_contains(TMP_DIR "/print/SAL-0001-invoice.html", "Consulting services", expected), "draft invoice tax totals use its lines outside the report period");
    ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, sale->id));
    db_doc_line_t *line = (db_doc_line_t *)send_db_message(g_ledger->ib, dbFind, MAKEDWORD(TABLE_DOC_LINES, 0), (void *)(intptr_t)2);
    line->vat_rate_id = 2;
    ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, sale->id));
    line->vat_rate_id = 1;
    snprintf(sale->date, sizeof(sale->date), "2027-01-01");
    ASSERT_FALSE(ledger_post(g_ledger->ib, g_ledger->cfg, sale->id));
    char dst[256];
    snprintf(dst, sizeof(dst), TMP_DIR "/print/%s-invoice.html", codes[i]);
    ASSERT_EQUAL(rename(TMP_DIR "/print/SAL-0001-invoice.html", dst), 0);
    restore_configuration(cfg, ib);
  }
  PASS();
}

static void test_invoice_requirements(void) {
  TEST("six-country invoice validation: actual dates, identities, totals, safe output and tax-point periods");
  const char *codes[] = { "gb-2026", "ie-2026", "nz-2026", "mt-2026", "de-2026", "ru-2026" };
  for (int i = 0; i < 6; i++) {
    database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
    switch_configuration(codes[i], "invoice-validation.xml");
    db_document_t *doc = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", i<4 ? "SAL-0001" : i==4 ? "AR-0001" : "РТ-0001");
    ASSERT_NOT_NULL(doc);
    db_organization_t *org = (db_organization_t *)send_db_message(g_ledger->ib, dbFind, TABLE_ORGANIZATIONS, (void *)(intptr_t)1);
    db_document_t saved = *doc;
    char name[sizeof(org->name)], report[4096];
    snprintf(name,sizeof(name),"%s",org->name);
    int expected = i==4 ? 2 : i==5 ? 3 : 1;
    ASSERT_EQUAL(ledger_print_document(doc->id,report,sizeof(report)),expected);
    org->name[0]='\0';
    ASSERT_EQUAL(ledger_print_document(doc->id,report,sizeof(report)),0);
    ASSERT(strstr(report,"Supplier name"),"missing mandatory identity is reported");
    snprintf(org->name,sizeof(org->name),"%s",name);
    snprintf(doc->supply_date,sizeof(doc->supply_date),"2026-02-30");
    ASSERT_EQUAL(ledger_print_document(doc->id,report,sizeof(report)),0);
    *doc=saved;
    snprintf(doc->tax_scheme,sizeof(doc->tax_scheme),"reverse_charge");
    ASSERT_EQUAL(ledger_print_document(doc->id,report,sizeof(report)),0);
    *doc=saved;
    doc->total += 0.01;
    ASSERT_EQUAL(ledger_print_document(doc->id,report,sizeof(report)),0);
    *doc=saved;
    doc->currency_id=1;
    ASSERT_EQUAL(ledger_print_document(doc->id,report,sizeof(report)),0);
    *doc=saved;
    if (i==3) {
      db_counterparty_t *buyer=(db_counterparty_t *)send_db_message(g_ledger->ib,dbFind,TABLE_COUNTERPARTIES,(void *)(intptr_t)doc->counterparty_id);
      char kind[sizeof(buyer->registration_kind)];snprintf(kind,sizeof(kind),"%s",buyer->registration_kind);
      snprintf(buyer->registration_kind,sizeof(buyer->registration_kind),"article11");
      ASSERT_EQUAL(ledger_print_document(doc->id,report,sizeof(report)),0);
      ASSERT(strstr(report,"fiscal receipt"),"Malta Article 11 cannot produce a tax invoice");
      snprintf(buyer->registration_kind,sizeof(buyer->registration_kind),"%s",kind);
    }
    if (i==4) {
      doc->due_date[0]='\0';
      ASSERT_EQUAL(ledger_print_document(doc->id,report,sizeof(report)),1);
      ASSERT(strstr(report,"Payment due date"),"optional electronic output reports its missing prerequisite");
      *doc=saved;
    }
    if (i==5) {
      snprintf(doc->advance_invoice_refs,sizeof(doc->advance_invoice_refs),"АВ-0007 от 01.03.2026; АВ-0008 от 02.03.2026");
      snprintf(doc->shipment_reference,sizeof(doc->shipment_reference),"Накладная DELIVERY-123 от 09.03.2026");
      ASSERT_EQUAL(ledger_print_document(doc->id,report,sizeof(report)),expected);
      ASSERT(file_contains(TMP_DIR "/print/РТ-0001-vat-invoice.html","АВ-0007 от 01.03.2026; АВ-0008 от 02.03.2026","Накладная DELIVERY-123"),"2026 rows 5a/5b render actual references");
      *doc=saved;
      doc->shipment_reference[0]='\0';
      ASSERT_EQUAL(ledger_print_form(doc->id,1,report,sizeof(report)),0);
      ASSERT_EQUAL(ledger_print_form(doc->id,3,report,sizeof(report)),1);
      *doc=saved;
      db_organization_t saved_org=*org;
      snprintf(org->tax_id,sizeof(org->tax_id),"771512345678");org->kpp[0]='\0';org->accountant[0]='\0';
      snprintf(org->legal_details,sizeof(org->legal_details),"ОГРНИП 300000000000001 (synthetic fixture)");
      ASSERT_EQUAL(ledger_print_form(doc->id,1,report,sizeof(report)),1);
      ASSERT(file_contains(TMP_DIR "/print/РТ-0001-vat-invoice.html","ОГРНИП 300000000000001",NULL),"individual entrepreneur prints actual registration and signatory without a KPP or chief accountant");
      *org=saved_org;
      ASSERT_EQUAL(ledger_print_form(doc->id,1,report,sizeof(report)),1);
    }
    if (i<4) {
      snprintf(doc->tax_date,sizeof(doc->tax_date),"2026-09-30");
      ASSERT_TRUE(ledger_post(g_ledger->ib,g_ledger->cfg,doc->id));
      db_report_setting_t *period=ledger_report_settings(g_ledger->ib,g_ledger->cfg);
      snprintf(period->date_from,sizeof(period->date_from),"2026-09-01");
      snprintf(period->date_to,sizeof(period->date_to),"2026-09-30");
      ledger_build_reports(g_ledger->ib,g_ledger->cfg);
      result_node_t *rows=(result_node_t *)send_db_message(g_ledger->ib,dbFetch,TABLE_VAT_BOOK,NULL);
      ASSERT_EQUAL(count_result_list(rows),1);
      ASSERT_STR_EQUAL((*(db_vat_book_t **)rows->data)->date,"2026-09-30");
      free_result_list(rows);
      *doc=saved;
    }
    if (i==0) {
      // A slash in an invoice number is valid business data, never a path separator.
      snprintf(doc->number,sizeof(doc->number),"INV/2026");
      ASSERT_EQUAL(ledger_print_document(doc->id,report,sizeof(report)),1);
      ASSERT(file_contains(TMP_DIR "/print/INV%2F2026-invoice.html","INV/2026",NULL),"filename escaping preserves invoice content");
      *doc=saved;
      db_print_form_t *form=(db_print_form_t *)send_db_message(g_ledger->cfg,dbFind,TABLE_PRINT_FORMS,(void *)(intptr_t)1);
      char function[sizeof(form->validate_script)],error[512];snprintf(function,sizeof(function),"%s",form->validate_script);
      ASSERT_TRUE(ledger_script_run("apps/ledger/tests/fixtures/posting-failures.lua",false,error,sizeof(error)));
      snprintf(form->validate_script,sizeof(form->validate_script),"print_writes_entry");
      int entries=demo_record_count(TABLE_ENTRIES);
      ASSERT_EQUAL(ledger_print_document(doc->id,report,sizeof(report)),0);
      ASSERT_EQUAL(demo_record_count(TABLE_ENTRIES),entries);
      snprintf(form->validate_script,sizeof(form->validate_script),"%s",function);
      char config_dir[LEDGER_PATH_MAX];snprintf(config_dir,sizeof(config_dir),"%s",g_ledger->config_dir);
      axMkDir(TMP_DIR "/bad-template");axMkDir(TMP_DIR "/bad-template/print");
      FILE *f=fopen(TMP_DIR "/bad-template/print/invoice.html","wb");ASSERT_NOT_NULL(f);
      fputs("Incomplete {{unknown_required_field}}",f);fclose(f);
      snprintf(g_ledger->config_dir,sizeof(g_ledger->config_dir),TMP_DIR "/bad-template");
      ASSERT_EQUAL(ledger_print_document(doc->id,report,sizeof(report)),0);
      ASSERT(file_contains(TMP_DIR "/print/SAL-0001-invoice.html","Example Services",NULL),"failed rendering does not replace the previous valid invoice");
      snprintf(g_ledger->config_dir,sizeof(g_ledger->config_dir),"%s",config_dir);
      ASSERT_FALSE(file_replace(TMP_DIR "/nonexistent-completed-file",TMP_DIR "/print/SAL-0001-invoice.html"));
      ASSERT(file_contains(TMP_DIR "/print/SAL-0001-invoice.html","Example Services",NULL),"failed file replacement preserves the valid destination");
    }
    restore_configuration(cfg,ib);
  }
  PASS();
}

// Every installed configuration loads and refers only to accounts, templates
// and scales it defines: the check a compliance refresh must keep passing.
static void test_configuration_integrity(void) {
  TEST("configurations: every installed configuration resolves its accounts, templates and tax scales");
  database_t *catalog = create_database_with_schema_readonly("catalog_test", "db_schema_xml", &ledger_catalog_schema, SHARE "/index.xml");
  ASSERT_NOT_NULL(catalog);
  result_node_t *configs = (result_node_t *)send_db_message(catalog, dbFetch, MAKEDWORD(TABLE_CONFIGURATIONS, 0), NULL);
  int checked = 0, problems = 0;
  for (result_node_t *n = configs; n; n = n->next) {
    const db_configuration_t *c = *(db_configuration_t **)n->data;
    char path[512];
    snprintf(path, sizeof(path), SHARE "/%s/configuration.lua", c->code);
    database_t *cfg = ledger_open_configuration("cfg_check",path);
    if (!cfg) { problems++; fprintf(stderr, "  %s: configuration.lua missing\n", c->code); continue; }
    const int account_fields[][2] = { { TABLE_DOC_TYPES, 0 }, { TABLE_PAYROLL_TAXES, 0 }, { TABLE_CLOSING_RULES, 0 }, { TABLE_BALANCE_RULES, 0 }, { TABLE_VAT_RATES, 0 }, { TABLE_SETTINGS, 0 } };
    for (size_t t = 0; t < ARRAY_LEN(account_fields); t++) {
      const db_table_schema_t *table = db_schema_table(cfg->schema, account_fields[t][0]);
      result_node_t *rows = (result_node_t *)send_db_message(cfg, dbFetch, MAKEDWORD(table->table_id, 0), NULL);
      for (result_node_t *r = rows; r; r = r->next) {
        for (int j = 0; j < table->join_count; j++) {
          if (strcmp(table->joins[j].foreign_table, "accounts")) continue;
          int f = db_schema_field_index(table, table->joins[j].local_field);
          int id = *(const int *)((const char *)*(void **)r->data + table->meta[f].offset);
          if (id && !send_db_message(cfg, dbFind, MAKEDWORD(TABLE_ACCOUNTS, 0), (void *)(intptr_t)id)) {
            problems++; fprintf(stderr, "  %s: %s.%s = %d names no account\n", c->code, table->name, table->joins[j].local_field, id);
          }
        }
      }
      free_result_list(rows);
    }
    result_node_t *forms = (result_node_t *)send_db_message(cfg, dbFetch, MAKEDWORD(TABLE_PRINT_FORMS, 0), NULL);
    for (result_node_t *r = forms; r; r = r->next) {
      const db_print_form_t *form = *(db_print_form_t **)r->data;
      snprintf(path, sizeof(path), SHARE "/%s/print/%s", c->code, form->template);
      if (!axPathExists(path)) { problems++; fprintf(stderr, "  %s: template %s missing\n", c->code, form->template); }
      if (form->report[0] && !ledger_management_report_form(cfg,form) && !db_schema_table_named(&ledger_ib_schema, form->report)) { problems++; fprintf(stderr, "  %s: report table %s unknown\n", c->code, form->report); }
    }
    free_result_list(forms);
    snprintf(path, sizeof(path), SHARE "/%s", c->code);
    ledger_script_open(path, NULL);
    result_node_t *types = (result_node_t *)send_db_message(cfg, dbFetch, MAKEDWORD(TABLE_DOC_TYPES, 0), NULL);
    for (result_node_t *r = types; r; r = r->next) {
      const db_doc_type_t *type = *(db_doc_type_t **)r->data;
      if (type->script[0] && !ledger_script_has(type->script)) { problems++; fprintf(stderr, "  %s: doc type %s names no rules.lua function %s\n", c->code, type->code, type->script); }
    }
    free_result_list(types);
    result_node_t *taxes = (result_node_t *)send_db_message(cfg, dbFetch, MAKEDWORD(TABLE_PAYROLL_TAXES, 0), NULL);
    for (result_node_t *r = taxes; r; r = r->next) {
      const db_payroll_tax_t *tax = *(db_payroll_tax_t **)r->data;
      if (tax->script[0] && !ledger_script_has(tax->script)) { problems++; fprintf(stderr, "  %s: tax %s names no rules.lua function %s\n", c->code, tax->code, tax->script); }
      bool scaled = tax->scale[0] != '\0';
      int zones = ledger_count_references(cfg, TABLE_TAX_SCALES, "tax_id", tax->id);
      if (scaled != (zones > 0)) { problems++; fprintf(stderr, "  %s: tax %s scale='%s' has %d zones\n", c->code, tax->code, tax->scale, zones); }
      if (tax->valid_to[0] && strcmp(tax->valid_from, tax->valid_to) > 0) { problems++; fprintf(stderr, "  %s: tax %s valid_from after valid_to\n", c->code, tax->code); }
    }
    free_result_list(taxes);
    destroy_database(cfg);
    checked++;
  }
  free_result_list(configs);
  destroy_database(catalog);
  ledger_script_open(SHARE "/ru-2026", TMP_DIR);
  ASSERT(checked == 6 && problems == 0, "all six current configurations consistent");
  PASS();
}

static void test_import_enterprisedata(void) {
  TEST("1C import: EnterpriseData catalogs and opening balances, matched records, no double import");
  ledger_import_t r;
  ASSERT_FALSE(ledger_import_enterprisedata(g_ledger->ib, g_ledger->cfg, SHARE "/ru-2026/configuration.lua", &r));
  ASSERT(r.error[0], "a file in another format is refused");
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
  double bank = balance("51")->balance_dr;
  ASSERT_TRUE(ledger_import_enterprisedata(g_ledger->ib, g_ledger->cfg, "apps/ledger/tests/enterprisedata_sample.xml", &r));
  ASSERT(r.counterparties == 2 && r.items == 2 && r.employees == 1 && r.assets == 1 && r.currencies == 0, "new catalog objects added");
  ASSERT(r.matched == 2 && r.ignored == 1, "Alfa (by tax ID) and EUR matched; other documents ignored");
  ASSERT(r.entries == 6 && approx(r.debit, 66108) && approx(r.credit, 16108), "opening entries of every balance row");
  ASSERT_STR_EQUAL(r.skipped, "ОстаткиОсновныхСредств");  // no balance rule in the configuration
  ASSERT_NULL(find_by(g_ledger->ib, TABLE_CURRENCIES, "code", "RUB"));  // the national currency is no catalog entry
  db_counterparty_t *gamma = find_by(g_ledger->ib, TABLE_COUNTERPARTIES, "tax_id", "7714000001");
  ASSERT(gamma && strstr(gamma->address, "Арбат") && !strcmp(gamma->phone, "(095) 241-00-01"), "contact information read");
  db_item_t *toner = find_by(g_ledger->ib, TABLE_ITEMS, "sku", "00077");
  const db_vat_rate_t *historic_vat = toner ? (void *)send_db_message(g_ledger->cfg, dbFind, MAKEDWORD(TABLE_VAT_RATES, 0), (void *)(intptr_t)toner->vat_rate_id) : NULL;
  ASSERT(toner && toner->unit_id == 1 && historic_vat && approx(historic_vat->rate, 20) && !strcmp(historic_vat->valid_to, "2025-12-31"),
         "unit by OKEI code and historical 20 % VAT by value; no reassignment to 22 %");
  db_item_t *paper = find_by(g_ledger->ib, TABLE_ITEMS, "name", "Бумага SvetoCopy A4");
  ASSERT(paper && !paper->sku[0] && paper->unit_id == 1 && paper->vat_rate_id && paper->vat_rate_id != toner->vat_rate_id,
         "an item created from a balance row takes the row's unit and VAT rate, not its group's code");
  db_employee_t *smirnova = find_by(g_ledger->ib, TABLE_EMPLOYEES, "name", "Смирнова Ольга Петровна");
  ASSERT(smirnova && smirnova->account_id, "employee named from ФИО, with the usual expense account");
  db_document_t *opening = find_by(g_ledger->ib, TABLE_DOCUMENTS, "comment", ui_tr("Opening balances imported from 1C"));
  ASSERT(opening && opening->posted && !strcmp(opening->date, "2003-02-28"), "one posted opening operation on the 1C date");
  db_counterparty_t *delta = find_by(g_ledger->ib, TABLE_COUNTERPARTIES, "tax_id", "7714000002");
  ASSERT_NOT_NULL(delta);  // created from the reference in a balance row
  bool delta_row = false, alfa_row = false, toner_row = false, paper_row = false, eur_row = false;
  db_counterparty_t *alfa = find_by(g_ledger->ib, TABLE_COUNTERPARTIES, "tax_id", "7705123456");
  result_node_t *entries = (result_node_t *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)opening->id);
  for (result_node_t *n = entries; n; n = n->next) {
    const db_entry_t *e = *(db_entry_t **)n->data;
    delta_row |= e->debit_subconto_id == delta->id && approx(e->amount, 12000);
    alfa_row |= e->credit_subconto_id == alfa->id && approx(e->amount, 16108);
    toner_row |= e->debit_subconto_id == toner->id && approx(e->quantity, 10) && approx(e->amount, 950);
    paper_row |= e->debit_subconto_id == paper->id && approx(e->quantity, 2) && e->amount == 0;
    eur_row |= e->currency_id != 0 && approx(e->currency_amount, 100) && approx(e->amount, 3158);
  }
  free_result_list(entries);
  ASSERT(delta_row && alfa_row && toner_row && paper_row && eur_row, "side, analytics, quantity and currency amount on the entries");
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
  ASSERT(approx(balance("51")->balance_dr, bank + 50000), "the opening balance reaches the trial balance");
  ASSERT_TRUE(ledger_import_enterprisedata(g_ledger->ib, g_ledger->cfg, "apps/ledger/tests/enterprisedata_sample.xml", &r));
  ASSERT(r.counterparties + r.items + r.employees + r.assets == 0 && r.entries == 0 && r.balances_present, "a second import adds nothing");
  PASS();
}

static void test_import_1cd_catalog(void) {
  TEST("1CD extraction: import a generated catalog through the exchange importer");
  ledger_import_t r;
  ASSERT_TRUE(ledger_import_enterprisedata(g_ledger->ib, g_ledger->cfg, "apps/ledger/tests/fixtures/onecd/catalog.xml", &r));
  db_item_t *item = find_by(g_ledger->ib, TABLE_ITEMS, "sku", "ICD001");
  ASSERT(item && !strcmp(item->name, "1CD Sample Item") && r.items == 1, "extracted item was imported");
  ASSERT_TRUE(ledger_import_enterprisedata(g_ledger->ib, g_ledger->cfg, "apps/ledger/tests/fixtures/onecd/catalog.xml", &r));
  ASSERT(r.items == 0 && r.matched == 1, "reimport matches the item");
  PASS();
}

static void test_infobase_extensions(void) {
  TEST("Infobase extensions: accounts carried by the infobase join the configuration");
  db_ext_subconto_kind_t kind = { .id = LEDGER_EXT_ID_BASE + 1 };
  snprintf(kind.code, sizeof(kind.code), "XK1"); snprintf(kind.name, sizeof(kind.name), "Cost items"); snprintf(kind.table, sizeof(kind.table), "items");
  ASSERT(send_db_message(g_ledger->ib, dbInsert, TABLE_EXT_SUBCONTO_KINDS, &kind), "kind stored in the infobase");
  db_ext_account_t acc = { .id = LEDGER_EXT_ID_BASE + 1, .subconto_kind_id = kind.id };
  snprintf(acc.code, sizeof(acc.code), "99.9"); snprintf(acc.name, sizeof(acc.name), "Imported"); snprintf(acc.kind, sizeof(acc.kind), "active");
  ASSERT(send_db_message(g_ledger->ib, dbInsert, TABLE_EXT_ACCOUNTS, &acc), "account stored in the infobase");
  ASSERT_TRUE(ledger_apply_extensions(g_ledger->ib, g_ledger->cfg));
  ASSERT_TRUE(ledger_apply_extensions(g_ledger->ib, g_ledger->cfg));  // idempotent
  db_account_t *a = (db_account_t *)send_db_message(g_ledger->cfg, dbFind, MAKEDWORD(TABLE_ACCOUNTS, 0), (void *)(intptr_t)acc.id);
  ASSERT(a && !strcmp(a->code, "99.9") && a->subconto_kind_id == kind.id, "cfg sees the account");
  ASSERT(send_db_message(g_ledger->cfg, dbFind, MAKEDWORD(TABLE_SUBCONTO_KINDS, 0), (void *)(intptr_t)kind.id), "cfg sees the kind");
  send_db_message(g_ledger->cfg, dbDelete, TABLE_ACCOUNTS, (void *)(intptr_t)acc.id);
  send_db_message(g_ledger->cfg, dbDelete, TABLE_SUBCONTO_KINDS, (void *)(intptr_t)kind.id);
  database_t *shared = ledger_open_configuration("cfg_shared",SHARE "/ru-2026/configuration.lua");
  ASSERT(shared && ledger_apply_extensions(g_ledger->ib, shared), "a read-only configuration takes the extensions");
  ASSERT(send_db_message(shared, dbFind, MAKEDWORD(TABLE_ACCOUNTS, 0), (void *)(intptr_t)acc.id), "and shows the account");
  ASSERT(!send_db_message(shared, dbInsert, TABLE_ACCOUNTS, &(db_account_t){ .id = 7 }), "ordinary writes are still refused");
  destroy_database(shared);
  PASS();
}

static void test_import_stage_chart(void) {
  TEST("1CD staging import: accounts and analytics kinds, identity kept, repeat does not duplicate");
  ledger_stage_import_t r;
  const char *stage = "apps/ledger/tests/fixtures/onecd/stage_chart.xml";
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, stage, &r));
  ASSERT(r.accounts_added == 1 && r.accounts_matched == 2, "one account is new, 10 and 51 match by code");
  ASSERT(r.kinds_added == 2 && r.kinds_mapped == 2, "cost items and organizations are new kinds; items and bank accounts map onto tables");
  db_account_t *a = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "99.91");
  ASSERT(a && a->id > LEDGER_EXT_ID_BASE && !strcmp(a->kind, "АП") && a->currency, "the new account joined the configuration");
  db_account_t *mat10 = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "10");
  ASSERT(mat10 && !strcmp(mat10->kind, "А") && !mat10->currency, "matched account 10 is active without currency");
  db_subconto_kind_t *items = find_by(g_ledger->cfg, TABLE_SUBCONTO_KINDS, "table", "items");
  db_subconto_kind_t *costs = find_by(g_ledger->cfg, TABLE_SUBCONTO_KINDS, "table", "analytic_items");
  ASSERT(a && costs && items && a->subconto_kind_id == costs->id && a->subconto2_kind_id == items->id, "slots carry the mapped and the new kind");
  ASSERT(a && a->subconto3_kind_id == 0 && strstr(r.notes, "99.91"), "an unknown kind is reported, not guessed");
  db_account_t *bank51 = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "51");
  db_subconto_kind_t *banks = find_by(g_ledger->cfg, TABLE_SUBCONTO_KINDS, "table", "bank_accounts");
  db_subconto_kind_t *orgs = find_by(g_ledger->cfg, TABLE_SUBCONTO_KINDS, "table", "organizations");
  db_ext_account_t *ext51 = bank51 ? (db_ext_account_t *)send_db_message(g_ledger->ib, dbFind, MAKEDWORD(TABLE_EXT_ACCOUNTS, 0), (void *)(intptr_t)bank51->id) : NULL;
  ASSERT(bank51 && !strcmp(bank51->kind, "А") && !bank51->currency, "matched account 51 is active without currency");
  ASSERT(bank51 && banks && bank51->subconto_kind_id == banks->id, "the matched account gains the slot the configuration lacks");
  ASSERT(ext51 && ext51->subconto_kind_id == banks->id && ext51->subconto2_kind_id == orgs->id, "the extension is kept in the infobase under the account's own id");
  ASSERT(orgs && orgs->id > LEDGER_EXT_ID_BASE, "a kind over the organization becomes an extension over its own table");
  db_import_source_t *src = find_by(g_ledger->ib, TABLE_IMPORT_SOURCES, "guid", "a0000000-0000-0000-0000-000000000991");
  ASSERT(src && src->record_id == a->id && !strcmp(src->metadata, "ПланСчетов.Хозрасчетный"), "source identity is stored");
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, stage, &r));
  ASSERT(r.accounts_added == 0 && r.kinds_added == 0 && r.updated == 7, "the second import finds everything again");
  db_account_t *a2 = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "99.91");
  ASSERT(a2 && !strcmp(a2->kind, "АП") && a2->currency, "account kind and currency survive re-import");
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, "apps/ledger/tests/fixtures/onecd/stage_chart_updated.xml", &r));
  a2 = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "99.91");
  costs = find_by(g_ledger->cfg, TABLE_SUBCONTO_KINDS, "table", "analytic_items");
  db_ext_account_t *ea = a2 ? (void *)send_db_message(g_ledger->ib, dbFind, MAKEDWORD(TABLE_EXT_ACCOUNTS, 0), (void *)(intptr_t)a2->id) : NULL;
  ASSERT(a2 && ea && !strcmp(a2->name, "Обновленные расходы") && !strcmp(ea->name, a2->name) && !strcmp(a2->kind, "П") && !a2->currency && a2->subconto2_kind_id == banks->id, "re-import updates extension and configuration overlay");
  ASSERT(costs && !strcmp(costs->name, "Обновленные статьи"), "re-import updates the analytics-kind overlay");
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, stage, &r));
  a2 = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "99.91");
  ASSERT_NOT_NULL(a2);
  int account_id = a2->id;
  int prior_slot = a2->subconto2_kind_id;
  const db_document_t *own = (const db_document_t *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS,
    &(db_document_t){ .doc_type_id = 8, .date = "2015-03-01", .number = "QA-SLOT" });
  ASSERT_NOT_NULL(own);
  int owner = own->id;
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbInsert, TABLE_ENTRIES,
    &(db_entry_t){ .document_id = owner, .debit_id = account_id, .debit_subconto2_id = 1 }));
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, "apps/ledger/tests/fixtures/onecd/stage_chart_updated.xml", &r));
  a2 = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "99.91");
  ASSERT(a2 && a2->id == account_id && a2->subconto2_kind_id == prior_slot, "a populated slot cannot change its analytics kind");
  ASSERT(strstr(r.notes, "used by existing entries"), "the protected slot is in the import report");
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)owner));
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, stage, &r));
  ASSERT(!ledger_import_stage(g_ledger->ib, g_ledger->cfg, "apps/ledger/tests/enterprisedata_sample.xml", &r) && r.error[0], "other files are refused");
  PASS();
}

static void test_import_stage_assets(void) {
  TEST("1CD staging import: asset acceptance and sparse resync");
  ledger_stage_import_t r;
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, "apps/ledger/tests/fixtures/onecd/stage_assets.xml", &r));
  db_asset_t *a = find_by(g_ledger->ib, TABLE_ASSETS, "inventory", "TEST-ASSET-1");
  db_asset_t *b = find_by(g_ledger->ib, TABLE_ASSETS, "inventory", "TEST-ASSET-2");
  db_account_t *acc = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "01");
  db_account_t *dep = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "02");
  ASSERT(a && acc && dep && a->account_id == acc->id && a->depreciation_id == dep->id && a->life == 24 && approx(a->cost, 1200) && !strcmp(a->commissioned, "2024-03-01") && !strcmp(a->depreciation_method, "linear"), "acceptance details follow the asset GUID");
  db_asset_t *c = find_by(g_ledger->ib, TABLE_ASSETS, "inventory", "TEST-ASSET-3");
  ASSERT(b && approx(b->cost, 2000) && !strcmp(b->commissioned, "2024-04-01") &&
    b->account_id == acc->id && b->depreciation_id == dep->id, "per-asset cost and accounts come from the registers");
  ASSERT(c && !c->cost, "a multi-asset total is not assigned to each asset");
  ASSERT(r.entries == 0 && r.detail_fields == 2, "calculation rows are source details without extra postings");
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, "apps/ledger/tests/fixtures/onecd/stage_assets.xml", &r));
  db_document_t *doc = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "ASSET1");
  ASSERT_NOT_NULL(doc);
  int field = ledger_field(g_ledger->ib, TABLE_IMPORT_DOCUMENT_DETAILS, "document_id");
  result_node_t *details = (void *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_IMPORT_DOCUMENT_DETAILS, field), (void *)(intptr_t)doc->id);
  int matches = 0, count = count_result_list(details);
  EACH_RECORD(db_import_document_detail_t, row, details)
    if (!strcmp(row->section_name, "РасчетАмортизации") && !strcmp(row->field_name, "СуммаАмортизацииБУ") &&
        !strcmp(row->value, "50.00") && row->line_number == 1) matches++;
  free_result_list(details);
  ASSERT(matches == 1 && count == 2, "reimport retains the calculation exactly once");
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, "apps/ledger/tests/fixtures/onecd/stage_assets_sparse.xml", &r));
  a = find_by(g_ledger->ib, TABLE_ASSETS, "inventory", "TEST-ASSET-1");
  ASSERT(a && a->life == 24 && approx(a->cost, 1200) && a->account_id && a->depreciation_id && !strcmp(a->commissioned, "2024-03-01"), "sparse resync retains earlier card values");
  PASS();
}

static void test_import_stage_catalogs(void) {
  TEST("1CD staging import: catalogs, folders, owners, bank data and repeat updates");
  ledger_stage_import_t r;
  const char *stage = "apps/ledger/tests/fixtures/onecd/stage_catalogs.xml";
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, stage, &r));
  db_counterparty_t *cp = find_by(g_ledger->ib, TABLE_COUNTERPARTIES, "tax_id", "7700000001");
  ASSERT(cp && !strcmp(cp->name, "Ромашка поставщик") && !strcmp(cp->kpp, "770001001"), "counterparty imported");
  ASSERT(cp && strstr(cp->address, "Ленина") && strstr(cp->phone, "111-22-33"), "counterparty address and phone imported");
  ASSERT(!find_by(g_ledger->ib, TABLE_COUNTERPARTIES, "name", "Группа поставщиков"), "a group is not a counterparty");
  db_import_source_t *folder_src = find_by(g_ledger->ib, TABLE_IMPORT_SOURCES, "guid", "c0000000-0000-0000-0000-000000000002");
  db_import_source_t *root_src = find_by(g_ledger->ib, TABLE_IMPORT_SOURCES, "guid", "c0000000-0000-0000-0000-000000000096");
  db_import_source_t *cp_src = find_by(g_ledger->ib, TABLE_IMPORT_SOURCES, "guid", "c0000000-0000-0000-0000-000000000001");
  db_import_catalog_folder_t *folder = folder_src ? (void *)send_db_message(g_ledger->ib, dbFind, MAKEDWORD(TABLE_IMPORT_CATALOG_FOLDERS, 0), (void *)(intptr_t)folder_src->record_id) : NULL;
  ASSERT(folder && root_src && cp_src && folder->parent_id == root_src->record_id && cp_src->catalog_folder_id == folder->id && !cp_src->source_deleted, "folder hierarchy and record membership are preserved");
  int folder_id = folder ? folder->id : 0;
  db_item_t *item = find_by(g_ledger->ib, TABLE_ITEMS, "sku", "BOLT-M8");
  ASSERT(item, "item imported");
  ASSERT(item && item->vat_rate_id > 0, "item has a VAT rate from the staging file");
  ASSERT(item && item->unit_id > 0, "item unit matched by ОКЕИ code from the staging file");
  db_unit_t *new_unit = find_by(g_ledger->cfg, TABLE_UNITS, "code", "384");
  db_item_t *unit_item = find_by(g_ledger->ib, TABLE_ITEMS, "sku", "TEST-UNIT-384");
  ASSERT(new_unit && new_unit->id >= LEDGER_EXT_ID_BASE && !strcmp(new_unit->name, "1000 руб") && unit_item && unit_item->unit_id == new_unit->id, "missing unit persists as an extension and its item refers to it");
  int unit_id = new_unit ? new_unit->id : 0;
  ASSERT(item && !strcmp(item->kind, "goods"), "item kind is imported as goods from ВидНоменклатуры");
  db_warehouse_t *wh = find_by(g_ledger->ib, TABLE_WAREHOUSES, "name", "Основной склад");
  ASSERT(wh && !strcmp(wh->kind, "wholesale") && strstr(wh->address, "Складская"), "warehouse imported with kind and address");
  db_employee_t *emp = find_by(g_ledger->ib, TABLE_EMPLOYEES, "tax_id", "770100000001");
  ASSERT(emp && !strcmp(emp->name, "Сидоров П.П.") && !strcmp(emp->position, "Менеджер"), "employee imported with name and position");
  db_employee_t *emp2 = find_by(g_ledger->ib, TABLE_EMPLOYEES, "tax_id", "770512345678");
  ASSERT(emp2 && !strcmp(emp2->name, "Петров Алексей Иванович") && !strcmp(emp2->birth_date, "1980-05-15") && !strcmp(emp2->hired, "2010-03-01"), "employee imported with birth and hire dates");
  db_asset_t *asset = find_by(g_ledger->ib, TABLE_ASSETS, "inventory", "ОС-00001");
  ASSERT(asset && !strcmp(asset->name, "Компьютер офисный"), "asset imported with inventory number and name");
  db_asset_t *asset2 = find_by(g_ledger->ib, TABLE_ASSETS, "inventory", "ОС-00002");
  ASSERT(asset2 && !strcmp(asset2->name, "Принтер Canon LBP6020") && !strcmp(asset2->commissioned, "2010-01-10") && asset2->life == 60 && approx(asset2->cost, 24000) && !strcmp(asset2->depreciation_method, "linear"), "asset imported with 1C catalog fields");
  db_bank_t *bank = find_by(g_ledger->ib, TABLE_BANKS, "bik", "044525225");
  ASSERT(bank && !strcmp(bank->name, "ПАО БАНК") && !strcmp(bank->corr_account, "30101810400000000225"), "bank imported as a catalog record");
  db_bank_account_t *ba = find_by(g_ledger->ib, TABLE_BANK_ACCOUNTS, "number", "40702810000000000001");
  ASSERT(ba && cp && bank && ba->bank_id == bank->id && ba->counterparty_id == cp->id && !strcmp(ba->bik, "044525225") && !strcmp(ba->corr_account, "30101810400000000225"), "bank account carries its owner and the bank's details");
  db_contract_t *ct = find_by(g_ledger->ib, TABLE_CONTRACTS, "number", "21");
  ASSERT(ct && cp && ct->counterparty_id == cp->id && !strcmp(ct->kind, "supplier") && !strcmp(ct->date, "2014-01-15") && !ct->valid_until[0], "contract carries its counterparty");
  db_organization_t *ct_org = find_by(g_ledger->ib, TABLE_ORGANIZATIONS, "tax_id", "7701234567");
  ASSERT(ct && !strcmp(ct->subject, "Поставка болтов и метизов"), "contract subject is imported from 1C Предмет");
  ASSERT(ct && ct_org && ct->organization_id == ct_org->id, "contract organization_id is imported from 1C Организация");
  ASSERT(!find_by(g_ledger->ib, TABLE_CONTRACTS, "number", "9") && strstr(r.notes, "Справочник.ДоговорыКонтрагентов: held back"), "a contract without an owner is held back and listed");
  ASSERT(strstr(r.notes, "Справочник.Контактные: no Ledger catalog"), "an unknown catalog type is listed");
  db_organization_t *org = find_by(g_ledger->ib, TABLE_ORGANIZATIONS, "tax_id", "7701234567");
  db_department_t *dept = find_by(g_ledger->ib, TABLE_DEPARTMENTS, "code", "00-000001");
  ASSERT(dept && org && dept->organization_id == org->id && !strcmp(dept->name, "Основное подразделение"), "department follows its organization");
  ASSERT(org && !strcmp(org->name, "Ромашка из 1С"), "an organization with the infobase's tax ID is joined, not held back");
  ASSERT(org && strstr(org->address, "Тверская") && !strcmp(org->director, "Иванов И.И.") && !strcmp(org->accountant, "Петрова А.С."), "organization address, director and accountant imported");
  db_import_source_t *osrc = find_by(g_ledger->ib, TABLE_IMPORT_SOURCES, "guid", "c0000000-0000-0000-0000-000000000009");
  ASSERT(osrc && org && osrc->record_id == org->id, "the joined organization keeps its source identity");
  ASSERT(strstr(r.notes, "different tax ID"), "an organization with another tax ID is held back with a reason");
  db_bank_account_t *oba = find_by(g_ledger->ib, TABLE_BANK_ACCOUNTS, "number", "40702810401300099999");
  ASSERT(oba && org && oba->organization_id == org->id, "a bank account owned by the organization follows it");
  int id = cp->id;
  snprintf(cp->name, sizeof(cp->name), "Renamed here");
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, stage, &r));
  bank = find_by(g_ledger->ib, TABLE_BANKS, "bik", "044525225");
  ba = find_by(g_ledger->ib, TABLE_BANK_ACCOUNTS, "number", "40702810000000000001");
  ASSERT(bank && ba && ba->bank_id == bank->id, "repeat import retains the bank identity and link");
  cp = find_by(g_ledger->ib, TABLE_COUNTERPARTIES, "tax_id", "7700000001");
  ASSERT(cp && cp->id == id && !strcmp(cp->name, "Ромашка поставщик"), "a second import updates the record, not duplicates it");
  new_unit = find_by(g_ledger->cfg, TABLE_UNITS, "code", "384");
  ASSERT(new_unit && new_unit->id == unit_id, "re-import retains the unit identity");
  ASSERT(cp && strstr(cp->phone, "111-22-33"), "sparse import preserves the phone that was already there");
  for (int i = 0; i < r.count_types; i++) ASSERT(!r.counts[i].added, "nothing is added twice");
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, "apps/ledger/tests/fixtures/onecd/stage_catalogs_updated.xml", &r));
  folder_src = find_by(g_ledger->ib, TABLE_IMPORT_SOURCES, "guid", "c0000000-0000-0000-0000-000000000002");
  cp_src = find_by(g_ledger->ib, TABLE_IMPORT_SOURCES, "guid", "c0000000-0000-0000-0000-000000000001");
  folder = folder_src ? (void *)send_db_message(g_ledger->ib, dbFind, MAKEDWORD(TABLE_IMPORT_CATALOG_FOLDERS, 0), (void *)(intptr_t)folder_src->record_id) : NULL;
  cp = find_by(g_ledger->ib, TABLE_COUNTERPARTIES, "tax_id", "7700000001");
  ASSERT(folder && folder->id == folder_id && !strcmp(folder->name, "Группа обновлена") && folder_src->source_deleted && cp_src && cp_src->source_deleted && cp && cp->id == id, "re-import preserves deletion marks without removing records");
  ASSERT(strstr(r.notes, "record marked for deletion"), "source deletion is reported");
  PASS();
}

// Turnovers per account read straight from the staging file's movements.
typedef struct { char code[16]; int64_t debit, credit; } stage_turnover_t;

static stage_turnover_t *stage_turnover_of(stage_turnover_t *list, int *count, const char *code) {
  for (int i = 0; i < *count; i++) if (!strcmp(list[i].code, code)) return &list[i];
  if (*count == 1024) return NULL;
  snprintf(list[*count].code, sizeof(list[*count].code), "%s", code);
  return &list[(*count)++];
}

static const char *xml_attr(xmlNodePtr n, const char *name) {
  static char bufs[4][256];
  static int next;
  char *buf = bufs[next++ & 3];
  xmlChar *v = n ? xmlGetProp(n, (const xmlChar *)name) : NULL;
  snprintf(buf, 256, "%s", v ? (const char *)v : "");
  if (v) xmlFree(v);
  return buf;
}

static char (*g_recorders)[40];  // documents the staging file's movements belong to
static int g_recorder_count;

static bool stage_turnovers(const char *path, stage_turnover_t *list, int *count) {
  xmlDocPtr xml = xmlReadFile(path, NULL, XML_PARSE_NONET | XML_PARSE_NOBLANKS | XML_PARSE_HUGE);
  xmlNodePtr root = xml ? xmlDocGetRootElement(xml) : NULL;
  if (!root) return false;
  struct { char guid[40], code[16]; } *chart = calloc(2048, sizeof(*chart));
  int accounts = 0;
  for (xmlNodePtr sect = root->children; sect; sect = sect->next) {
    if (!sect->name) continue;
    if (!strcmp((const char *)sect->name, "chart-of-accounts"))
      for (xmlNodePtr a = sect->children; a && accounts < 2048; a = a->next) {
        snprintf(chart[accounts].guid, sizeof(chart[0].guid), "%s", xml_attr(a, "id"));
        snprintf(chart[accounts++].code, sizeof(chart[0].code), "%s", xml_attr(a, "code"));
      }
    if (strcmp((const char *)sect->name, "registers")) continue;
    for (xmlNodePtr reg = sect->children; reg; reg = reg->next)
      for (xmlNodePtr m = reg->children; m; m = m->next) {
        if (strcmp(xml_attr(m, "active"), "false") == 0) continue;
        int64_t amount = 0;
        if (g_recorder_count < 4096) snprintf(g_recorders[g_recorder_count++], 40, "%s", xml_attr(m, "recorder"));
        for (xmlNodePtr v = m->children; v; v = v->next)
          if (!strcmp((const char *)v->name, "v") && !strcmp(xml_attr(v, "n"), "Сумма")) {
            xmlChar *text = xmlNodeGetContent(v);
            money_parse_decimal((const char *)text, 2, &amount);
            xmlFree(text);
          }
        for (xmlNodePtr side = m->children; side; side = side->next) {
          bool debit = !strcmp((const char *)side->name, "debit"), credit = !strcmp((const char *)side->name, "credit");
          if (!debit && !credit) continue;
          for (int i = 0; i < accounts; i++) if (!strcmp(chart[i].guid, xml_attr(side, "account"))) {
            stage_turnover_t *t = stage_turnover_of(list, count, chart[i].code);
            if (t) { if (debit) t->debit += amount; else t->credit += amount; }
          }
        }
      }
  }
  free(chart);
  xmlFreeDoc(xml);
  return true;
}

static bool ledger_turnovers(stage_turnover_t *list, int *count) {
  result_node_t *entries = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_ENTRIES, 0), NULL);
  for (result_node_t *n = entries; n; n = n->next) {
    const db_entry_t *e = *(db_entry_t **)n->data;
    const db_document_t *d = (const db_document_t *)send_db_message(g_ledger->ib, dbFind, MAKEDWORD(TABLE_DOCUMENTS, 0), (void *)(intptr_t)e->document_id);
    bool ours = false;
    for (int i = 0; d && ledger_document_imported(d) && i < g_recorder_count && !ours; i++) ours = !strcmp(d->import_source + 4, g_recorders[i]);
    if (!ours) continue;
    if (e->source_inactive) continue;
    const db_account_t *dr = e->debit_id ? (const db_account_t *)send_db_message(g_ledger->cfg, dbFind, MAKEDWORD(TABLE_ACCOUNTS, 0), (void *)(intptr_t)e->debit_id) : NULL;
    const db_account_t *cr = e->credit_id ? (const db_account_t *)send_db_message(g_ledger->cfg, dbFind, MAKEDWORD(TABLE_ACCOUNTS, 0), (void *)(intptr_t)e->credit_id) : NULL;
    int64_t minor = e->amount_minor;
    if (dr) { stage_turnover_t *t = stage_turnover_of(list, count, dr->code); if (t) t->debit += minor; }
    if (cr) { stage_turnover_t *t = stage_turnover_of(list, count, cr->code); if (t) t->credit += minor; }
  }
  free_result_list(entries);
  return true;
}

// Turnovers per account computed from the stage equal those in Ledger after the import.
static bool turnovers_reconcile(const char *stage) {
  stage_turnover_t *from_stage = calloc(1024, sizeof(stage_turnover_t)), *in_ledger = calloc(1024, sizeof(stage_turnover_t));
  int a = 0, b = 0;
  g_recorders = calloc(4096, 40);
  g_recorder_count = 0;
  bool ok = stage_turnovers(stage, from_stage, &a) && ledger_turnovers(in_ledger, &b) && a == b && a > 0;
  for (int i = 0; ok && i < a; i++) {
    stage_turnover_t *t = stage_turnover_of(in_ledger, &b, from_stage[i].code);
    ok = t && t->debit == from_stage[i].debit && t->credit == from_stage[i].credit;
    if (!ok) printf("\n    account %s: stage %lld/%lld, ledger %lld/%lld\n", from_stage[i].code, (long long)from_stage[i].debit, (long long)from_stage[i].credit, t ? (long long)t->debit : -1, t ? (long long)t->credit : -1);
  }
  free(from_stage); free(in_ledger); free(g_recorders);
  return ok;
}

static void test_import_stage_payroll(void) {
  TEST("1CD payroll accruals and tax slices aggregate by person on reimport");
  const char *stage = "apps/ledger/tests/fixtures/onecd/stage_payroll.xml";
  ledger_stage_import_t r;
  for (int pass = 0; pass < 2; pass++) {
    ASSERT(ledger_import_stage(g_ledger->ib, g_ledger->cfg, stage, &r), r.error);
    ASSERT_EQUAL(r.detail_fields, 6);
    db_document_t *doc = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "PAYROLL-TEST");
    ASSERT(doc, "payroll document imported");
    if (!doc) return;
    int field = ledger_field(g_ledger->ib, TABLE_PAYROLL_LINES, "document_id");
    result_node_t *rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_PAYROLL_LINES, field), (void *)(intptr_t)doc->id);
    ASSERT(rows && !rows->next, "one line per person, including on reimport");
    if (rows) {
      db_payroll_line_t *line = *(db_payroll_line_t **)rows->data;
      ASSERT(fabs(line->amount - 1200.75) < .001 && fabs(line->withheld - 156) < .001, "accrual and all tax slices are summed");
      ASSERT(fabs(line->contributions - 302.10) < .001 && strstr(r.notes, "ПФРПоСуммарномуТарифу"), "supported contribution amounts retain cents; unverified fields stay in source details");
    }
    free_result_list(rows);
    doc = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "PAYOUT-TEST");
    ASSERT(doc, "payout document imported");
    if (!doc) return;
    rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_PAYROLL_LINES, field), (void *)(intptr_t)doc->id);
    ASSERT(rows && !rows->next, "payout rows aggregate by person on reimport");
    if (rows) {
      db_payroll_line_t *line = *(db_payroll_line_t **)rows->data;
      ASSERT(fabs(line->amount - 950.25) < .001 && fabs(line->net - 950.25) < .001 && fabs(line->withheld - 120) < .001, "payout and tax retain source values");
    }
    free_result_list(rows);
  }
  PASS();
}

static void test_import_stage_documents(void) {
  TEST("1CD staging import: documents keep their 1C entries, analytics resolve, imported postings are guarded");
  ledger_stage_import_t r;
  const char *stage = "apps/ledger/tests/fixtures/onecd/stage_documents.xml";
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, stage, &r));
  ASSERT(r.entries == 5 && r.lines == 3, "all five movements (including inactive and opening balance) became entries and the item rows became lines");
  ASSERT(r.detail_fields == 1, "the payment breakdown is imported as source detail");
  char report[2048];
  ledger_stage_report(&r, report, sizeof(report), false);
  ASSERT(strstr(report, "Документ.ПриходныйКассовыйОрдер: added 1") && strstr(report, "Entries written: 5") && strstr(report, "Document lines written: 3") && strstr(report, "0000-000003") == NULL, "the report lists the types and totals");
  ledger_stage_report(&r, report, sizeof(report), true);
  ASSERT(strstr(report, "Held back or not imported: 1") && !strstr(report, "Документ."), "the summary has totals only");
  ASSERT(ledger_file_is_stage(stage) && !ledger_file_is_stage("apps/ledger/tests/enterprisedata_sample.xml") && !ledger_file_is_stage("no/such/file"), "a staging file is told from an exchange file by its first line");
  db_account_t *acc991 = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "99.1");
  db_account_t *acc992 = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "99.2");
  db_account_t *acc993 = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "99.3");
  ASSERT(acc991 && !strcmp(acc991->kind, "А") && !acc991->currency, "99.1 is active, no currency");
  ASSERT(acc992 && !strcmp(acc992->kind, "П") && !acc992->currency, "99.2 is passive, no currency");
  ASSERT(acc993 && !strcmp(acc993->kind, "А"), "99.3 is active");
  db_document_t *d1 = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "0000-000001");
  db_document_t *d2 = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "0000-000002");
  db_document_t *d5 = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "ВО-000001");
  ASSERT(d1 && d1->posted && !strcmp(d1->date, "2015-01-12") && !strcmp(d1->comment, "Аренда за январь") && d1->counterparty_id, "a posted document keeps its date, comment and counterparty");
  ASSERT_STR_EQUAL(d1->source_posted_state, "posted");
  int detail_owner = d1->id;
  db_doc_type_t *cash_type = d1 ? (db_doc_type_t *)send_db_message(g_ledger->cfg, dbFind, MAKEDWORD(TABLE_DOC_TYPES, 0), (void *)(intptr_t)d1->doc_type_id) : NULL;
  ASSERT(cash_type && !strcmp(cash_type->code, "cash_in"), "the cash order uses its configured Ledger form");
  ASSERT(d1 && !strcmp(d1->payment_reference, "Оплата по договору аренды № 15"), "НазначениеПлатежа is imported into payment_reference");
  ASSERT(d2 && d2->posted && strstr(r.notes, "not posted in 1C but with register movements"), "a document with movements is posted and the report says so");
  ASSERT_STR_EQUAL(d2->source_posted_state, "unposted");
  int detail_field = ledger_field(g_ledger->ib, TABLE_IMPORT_DOCUMENT_DETAILS, "document_id");
  result_node_t *details = (result_node_t *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_IMPORT_DOCUMENT_DETAILS, detail_field), (void *)(intptr_t)detail_owner);
  ASSERT(details && !details->next, "one source detail belongs to the cash order");
  const db_import_document_detail_t *detail = *(db_import_document_detail_t **)details->data;
  ASSERT_STR_EQUAL(detail->section_name, "РасшифровкаПлатежа");
  ASSERT_EQUAL(detail->line_number, 1);
  ASSERT_STR_EQUAL(detail->field_name, "Сумма");
  ASSERT_STR_EQUAL(detail->value_type, "decimal");
  ASSERT_STR_EQUAL(detail->value, "1.00");
  free_result_list(details);
  ASSERT(find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "0000-000003") && !find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "0000-000004"), "an unposted draft is imported; a deleted document with no Ledger record is not");
  db_doc_type_t *opening_type = d5 ? (db_doc_type_t *)send_db_message(g_ledger->cfg, dbFind, MAKEDWORD(TABLE_DOC_TYPES, 0), (void *)(intptr_t)d5->doc_type_id) : NULL;
  ASSERT(d5 && d5->posted && opening_type && !strcmp(opening_type->code, "opening"), "ВводНачальныхОстатков maps to the opening doc type");
  result_node_t *ob_entries = d5 ? (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)d5->id) : NULL;
  double ob_total = 0;
  db_counterparty_t *ob_cp = find_by(g_ledger->ib, TABLE_COUNTERPARTIES, "tax_id", "7700000009");
  bool ob_cp_on_entry = false;
  for (result_node_t *n = ob_entries; n; n = n->next) {
    const db_entry_t *e = *(db_entry_t **)n->data;
    ob_total += e->amount;
    if (ob_cp && e->debit_subconto_id == ob_cp->id) ob_cp_on_entry = true;
  }
  free_result_list(ob_entries);
  ASSERT(approx(ob_total, 75000) && ob_cp_on_entry, "opening balance entry carries the counterparty analytics and the declared amount");
  db_item_t *nut = find_by(g_ledger->ib, TABLE_ITEMS, "sku", "NUT-1");
  result_node_t *lines = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_DOC_LINES, ledger_field(g_ledger->ib, TABLE_DOC_LINES, "document_id")), (void *)(intptr_t)d1->id);
  const db_doc_line_t *goods = NULL, *service = NULL, *vat18 = NULL;
  for (result_node_t *n = lines; n; n = n->next) { const db_doc_line_t *l = *(db_doc_line_t **)n->data; if (l->quantity_milli == 2000) goods = l; else if (l->price_minor == 3500) service = l; else vat18 = l; }
  ASSERT(goods && nut && goods->item_id == nut->id && goods->price_minor == 5000 && goods->amount_minor == 10000 && goods->vat_minor == 2000 && goods->total_minor == 12000 && goods->vat_rate_id, "a goods line keeps its quantity, price, amounts and VAT rate");
  ASSERT(service && service->quantity_milli == 1000 && service->price_minor == 3500 && service->amount_minor == 3500 && service->vat_rate_id, "a service row without quantity becomes one unit");
  ASSERT(vat18 && vat18->vat_rate_id > 0 && vat18->vat_minor == 1800, "a line with the historical 18%% VAT rate is matched");
  free_result_list(lines);
  db_account_t *a1 = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "99.1");
  result_node_t *rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)d1->id);
  const db_entry_t *first = NULL, *second = NULL;
  for (result_node_t *n = rows; n; n = n->next) { const db_entry_t *e = *(db_entry_t **)n->data; if (e->debit_id == a1->id) first = e; else second = e; }
  db_counterparty_t *cp = find_by(g_ledger->ib, TABLE_COUNTERPARTIES, "tax_id", "7700000009");
  if (first && cp) printf("\n    sub1=%d cp=%d sub2=%d q=%lld amt=%lld\n", first->debit_subconto_id, cp->id, first->debit_subconto2_id, (long long)first->quantity_milli, (long long)first->amount_minor);
  ASSERT(first && cp && first->debit_subconto_id == cp->id && first->debit_subconto2_id && first->quantity_milli == 2500 && first->amount_minor == 10050, "entry carries catalog and general analytics, quantity and exact amount");
  ASSERT(first && !strcmp(first->date, "2015-01-12"), "entry date matches the movement period");
  ASSERT(second && second->amount_minor == 4950 && !strcmp(second->date, "2015-01-12"), "second entry amount and date are exact");
  ASSERT(first && first->debit_tax_set && first->debit_tax_minor == 10050 && !first->debit_permanent_minor && !first->debit_temporary_minor && !first->credit_tax_set, "tax-accounting amounts keep their unset flag per side");
  ASSERT(second && second->credit_tax_set && second->credit_tax_minor == 4950 && second->credit_permanent_minor == -500 && second->credit_temporary_minor == 325, "credit-side tax amounts (НУ, ПР, ВР) round-trip through the import");
  ASSERT(first && first->credit_subconto_id && second && second->debit_subconto_id && second->credit_subconto_id == cp->id, "enum and document values became analytics records");
  ASSERT(first && first->source_line == 1 && !first->source_inactive && first->debit_quantity_set &&
         first->debit_quantity_milli == 2500 && !first->credit_quantity_set, "original active state and per-side quantity are stored");
  ASSERT(first && first->debit_currency_id == 0 && first->credit_currency_id == 0, "per-side currency IDs stored (zero when movement has none)");
  free_result_list(rows);
  db_document_t *d2_doc = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "0000-000002");
  result_node_t *d2_rows = d2_doc ? (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)d2_doc->id) : NULL;
  const db_entry_t *d2_inactive = NULL;
  for (result_node_t *n = d2_rows; n; n = n->next) {
    const db_entry_t *e = *(db_entry_t **)n->data;
    if (e->source_inactive) d2_inactive = e;
  }
  ASSERT(d2_inactive && d2_inactive->source_line == 4, "inactive movement keeps its source state and line");
  db_entry_t **posted_entries = NULL;
  int posted_count = ledger_posted_entries(g_ledger->ib, &posted_entries);
  for (int i = 0; i < posted_count; i++)
    ASSERT(!posted_entries[i]->source_inactive, "reports exclude inactive imported movements");
  free(posted_entries);
  free_result_list(d2_rows);
  db_analytic_item_t *tax = find_by(g_ledger->ib, TABLE_ANALYTIC_ITEMS, "name", "Налог");
  ASSERT(tax && first && tax->id == first->credit_subconto_id, "the enum value is an analytic item");
  db_organization_t *org = find_by(g_ledger->ib, TABLE_ORGANIZATIONS, "tax_id", "7701234567");
  db_subconto_kind_t *orgs = find_by(g_ledger->cfg, TABLE_SUBCONTO_KINDS, "table", "organizations");
  ASSERT(org && orgs && first && first->debit_subconto3_id == org->id, "an organization analytics value resolves to the organization itself");
  ASSERT(!find_by(g_ledger->ib, TABLE_ANALYTIC_ITEMS, "name", "Ромашка из 1С"), "the organization is not duplicated as an analytic item");
  db_analytic_item_t *rent = find_by(g_ledger->ib, TABLE_ANALYTIC_ITEMS, "name", "Аренда");
  ASSERT(rent && rent->code[0] && first && first->debit_subconto2_id == rent->id, "cost item analytic keeps its code and resolves to its record");
  ASSERT(d2 && !strcmp(d2->date, "2015-01-31"), "regulatory operation date is preserved on import");
  db_import_document_t *inv_map = find_by(g_ledger->cfg, TABLE_IMPORT_DOCUMENTS, "source_type", "Документ.СчетФактураВыданный");
  ASSERT(inv_map && inv_map->doc_type_id, "issued invoice type is explicitly mapped in the configuration");
  db_currency_t *usd = find_by(g_ledger->ib, TABLE_CURRENCIES, "code", "840");
  result_node_t *usd_rates = usd ? (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_RATES, ledger_field(g_ledger->ib, TABLE_RATES, "currency_id")), (void *)(intptr_t)usd->id) : NULL;
  bool rate_ok = false;
  for (result_node_t *n = usd_rates; n; n = n->next) { const db_rate_t *rv = *(db_rate_t **)n->data; if (!strcmp(rv->date, "2015-01-12") && approx(rv->rate, 65.0)) rate_ok = true; }
  free_result_list(usd_rates);
  ASSERT(usd && rate_ok, "USD exchange rate 65.00 on 2015-01-12 is imported from the stage file");
  result_node_t *d2rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_ENTRIES, ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)d2->id);
  const db_entry_t *offbal = NULL;
  for (result_node_t *n = d2rows; n; n = n->next) { const db_entry_t *e = *(db_entry_t **)n->data; if (!e->credit_id) offbal = e; }
  ASSERT(offbal && offbal->amount_minor == 1000 && offbal->debit_id == acc991->id && !offbal->credit_id && !strcmp(offbal->date, "2015-01-31"), "off-balance entry carries the exact amount, date and no credit account");
  free_result_list(d2rows);
  ASSERT(turnovers_reconcile(stage), "turnovers per account equal those of the staging file");
  ledger_unpost(g_ledger->ib, g_ledger->cfg, d1->id);
  ASSERT(((db_document_t *)find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "0000-000001"))->posted, "an imported document cannot be unposted");
  ASSERT(!ledger_post(g_ledger->ib, g_ledger->cfg, d1->id), "nor posted again");
  ASSERT(ledger_repost_all(g_ledger->ib, g_ledger->cfg) && turnovers_reconcile(stage), "repost-all leaves imported entries as they were");
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, stage, &r));
  ASSERT(r.entries == 5 && r.lines == 3 && turnovers_reconcile(stage), "a second import rewrites the document's lines and entries");
  details = (result_node_t *)send_db_message(g_ledger->ib, dbFetch,
    MAKEDWORD(TABLE_IMPORT_DOCUMENT_DETAILS, detail_field), (void *)(intptr_t)detail_owner);
  ASSERT(details && !details->next, "re-import replaces source details without duplicate rows");
  free_result_list(details);
  int updated_pk = 0;
  for (int i = 0; i < r.count_types; i++)
    if (!strcmp(r.counts[i].type, "Документ.ПриходныйКассовыйОрдер")) updated_pk = r.counts[i].updated;
  ASSERT(updated_pk == 1, "the document found again is counted as updated");
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbSave, 0, NULL));
  database_t *copy = ledger_test_writable_seed("ib_imported_copy", "db_schema_xml", &ledger_ib_schema, g_ledger->ib->source_path);
  ASSERT_NOT_NULL(copy);
  const db_document_t *again = (const db_document_t *)send_db_message(copy, dbFind, MAKEDWORD(TABLE_DOCUMENTS, ledger_field(copy, TABLE_DOCUMENTS, "number")), (void *)"0000-000001");
  const db_import_source_t *src = (const db_import_source_t *)send_db_message(copy, dbFind, MAKEDWORD(TABLE_IMPORT_SOURCES, ledger_field(copy, TABLE_IMPORT_SOURCES, "guid")), (void *)"d1000000-0000-0000-0000-000000000001");
  const db_ext_account_t *ext = (const db_ext_account_t *)send_db_message(copy, dbFind, MAKEDWORD(TABLE_EXT_ACCOUNTS, ledger_field(copy, TABLE_EXT_ACCOUNTS, "code")), (void *)"99.1");
  bool kept = again && again->posted && !strncmp(again->import_source, "1cd:", 4) && src && src->record_id == again->id && ext && ext->subconto_kind_id;
  destroy_database(copy);
  ASSERT(kept, "the saved infobase reloads with the imported document, its identity and its extension account");
  // A comment edited outside 1C comes back from the file on the next import.
  db_document_t *before = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "0000-000001");
  ASSERT_NOT_NULL(before);
  int d1_id = before->id;
  db_document_t edited = *before;
  snprintf(edited.comment, sizeof(edited.comment), "edited outside 1C");
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbUpdate, TABLE_DOCUMENTS, &edited));
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, stage, &r));
  db_document_t *restored = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "0000-000001");
  ASSERT(restored && restored->id == d1_id && restored->posted && !strcmp(restored->comment, "Аренда за январь"),
         "a re-import restores the comment and keeps the document's identity");
  ASSERT(r.entries == 5 && r.lines == 3 && turnovers_reconcile(stage), "the rewritten entries are the file's again");
  // The file marks the document deleted: it leaves with its entries and identity.
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, "apps/ledger/tests/fixtures/onecd/stage_documents_deleted.xml", &r));
  int removed_pk = 0;
  for (int i = 0; i < r.count_types; i++)
    if (!strcmp(r.counts[i].type, "Документ.ПриходныйКассовыйОрдер")) removed_pk = r.counts[i].removed;
  ASSERT(removed_pk == 1, "a document 1C marks deleted is removed and counted");
  ASSERT(!find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "0000-000001"), "the removed document is gone");
  ASSERT(!send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_IMPORT_DOCUMENT_DETAILS, detail_field),
    (void *)(intptr_t)d1_id), "the deleted document's source details are gone");
  ASSERT(find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "0000-000002"), "the other imported document stays");
  int left = 0;
  for (int t = 0; t < 2; t++) {
    int table = t ? TABLE_DOC_LINES : TABLE_ENTRIES;
    result_node_t *rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(table, ledger_field(g_ledger->ib, table, "document_id")), (void *)(intptr_t)d1_id);
    for (result_node_t *n = rows; n; n = n->next) left++;
    free_result_list(rows);
  }
  ASSERT(left == 0, "the removed document's entries and lines are gone");
  ASSERT(!find_by(g_ledger->ib, TABLE_IMPORT_SOURCES, "guid", "d1000000-0000-0000-0000-000000000001"), "its source identity is gone too");
  PASS();
}

static void test_import_stage_reports(void) {
  TEST("1CD staging import: trial balance (ОСВ) from imported data matches stage turnovers");
  ledger_stage_import_t r;
  const char *stage = "apps/ledger/tests/fixtures/onecd/stage_documents.xml";
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, stage, &r));
  ASSERT(r.entries >= 3, "movements imported");
  report_through("2015-01-31");
  const db_ext_account_t *ext = find_by(g_ledger->ib, TABLE_EXT_ACCOUNTS, "code", "99.1");
  ASSERT_NOT_NULL(ext);
  int acc_id = ext->id;
  const db_balance_t *bal = (const db_balance_t *)send_db_message(g_ledger->ib, dbFind,
    MAKEDWORD(TABLE_BALANCES, ledger_field(g_ledger->ib, TABLE_BALANCES, "account_id")),
    (void *)(intptr_t)acc_id);
  ASSERT(bal && bal->debit_turnover > 0, "imported account appears in the trial balance with debit turnover");
  ASSERT(turnovers_reconcile(stage), "trial balance per-account totals match the stage file");
  ledger_import_stage(g_ledger->ib, g_ledger->cfg, "apps/ledger/tests/fixtures/onecd/stage_documents_deleted.xml", &r);
  report_through("2026-03-31");
  PASS();
}

static void test_import_stage_snapshot(void) {
  TEST("1CD staging import: snapshot records carry source metadata and configuration identity");
  ledger_stage_header_t hdr;
  ASSERT_TRUE(ledger_stage_header("apps/ledger/tests/fixtures/onecd/stage_documents.xml", &hdr));
  ASSERT(!strcmp(hdr.config_name, "Synthetic") && !strcmp(hdr.config_version, "1"), "header carries the configuration name and version");
  ASSERT(!strcmp(hdr.source_file, "synthetic.1CD") && !strcmp(hdr.format_version, "8.3.8.0") && !strcmp(hdr.locale, "ru_RU"), "header carries the source file identity");
  ASSERT(!ledger_stage_header("no/such/file.xml", &hdr), "a missing file returns false");
  result_node_t *rows = (result_node_t *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_IMPORT_SNAPSHOTS, 0), NULL);
  int count = 0;
  const db_import_snapshot_t *snap = NULL;
  for (result_node_t *n = rows; n; n = n->next) { count++; if (!snap) snap = *(const db_import_snapshot_t **)n->data; }
  free_result_list(rows);
  ASSERT(count >= 3 && snap && !strcmp(snap->config_name, "Synthetic") && !strcmp(snap->config_version, "1"), "snapshot records exist for prior imports, each carrying the configuration identity");
  ASSERT(snap && !strcmp(snap->source_file, "synthetic.1CD") && snap->imported_date[0], "snapshot carries source file name and import date");
  PASS();
}

static void assert_import_map(database_t *cfg, const char *source_type, const char *expected_code) {
  db_import_document_t *map = find_by(cfg, TABLE_IMPORT_DOCUMENTS, "source_type", source_type);
  ASSERT_NOT_NULL(map);
  db_doc_type_t *type = (db_doc_type_t *)send_db_message(cfg, dbFind, MAKEDWORD(TABLE_DOC_TYPES, 0), (void *)(intptr_t)map->doc_type_id);
  ASSERT(type && !strcmp(type->code, expected_code), source_type);
}

static void test_import_document_types(void) {
  TEST("1CD staging import: configuration maps 1C document types to Ledger types");
  assert_import_map(g_ledger->cfg, "Документ.ПоступлениеТоваровУслуг",      "receipt");
  assert_import_map(g_ledger->cfg, "Документ.РеализацияТоваровУслуг",       "sale");
  assert_import_map(g_ledger->cfg, "Документ.ПриходныйКассовыйОрдер",       "cash_in");
  assert_import_map(g_ledger->cfg, "Документ.РасходныйКассовыйОрдер",       "cash_out");
  assert_import_map(g_ledger->cfg, "Документ.ПлатежноеПоручениеИсходящее",   "bank_out");
  assert_import_map(g_ledger->cfg, "Документ.ПоступлениеНаРасчетныйСчет",    "bank_in");
  assert_import_map(g_ledger->cfg, "Документ.СписаниеСРасчетногоСчета",      "bank_out");
  database_t *cfg = g_ledger->cfg, *ib = g_ledger->ib;
  switch_configuration("ru-2026", "infobase-ru-2026.xml");
  assert_import_map(g_ledger->cfg, "Документ.ПоступлениеТоваровУслуг",      "receipt");
  assert_import_map(g_ledger->cfg, "Документ.РеализацияТоваровУслуг",       "sale");
  assert_import_map(g_ledger->cfg, "Документ.ПоступлениеУслуг",             "services");
  assert_import_map(g_ledger->cfg, "Документ.ПриходныйКассовыйОрдер",       "cash_in");
  assert_import_map(g_ledger->cfg, "Документ.РасходныйКассовыйОрдер",       "cash_out");
  assert_import_map(g_ledger->cfg, "Документ.ПлатежноеПоручениеИсходящее",   "bank_out");
  assert_import_map(g_ledger->cfg, "Документ.ПоступлениеНаРасчетныйСчет",    "bank_in");
  assert_import_map(g_ledger->cfg, "Документ.СписаниеСРасчетногоСчета",      "bank_out");
  ASSERT(!find_by(g_ledger->cfg, TABLE_IMPORT_DOCUMENTS, "source_type", "Документ.Unknown"), "an unmapped type has no entry");
  restore_configuration(cfg, ib);
  PASS();
}

static void test_import_external_stage(void) {
  const char *path = getenv("LEDGER_TEST_1CD_STAGE");
  if (!path || !*path) return;
  TEST("1CD staging import: an exported base's chart of accounts");
  ledger_stage_import_t r;
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
  double native_drafts = home_amount(1, "draft", 0);
  ASSERT(ledger_import_stage(g_ledger->ib, g_ledger->cfg, path, &r), r.error);
  printf("\n    accounts +%d =%d, kinds +%d mapped %d\n", r.accounts_added, r.accounts_matched, r.kinds_added, r.kinds_mapped);
  for (int i = 0; i < r.count_types; i++) printf("    %-48s +%d ~%d held %d\n", r.counts[i].type, r.counts[i].added, r.counts[i].updated, r.counts[i].held);
  printf("%s", r.notes);
  printf("    entries %d\n", r.entries);
  ASSERT(turnovers_reconcile(path), "turnovers per account equal those of the staging file");
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
  ASSERT(approx(home_amount(1, "draft", 0), native_drafts), "historical 1C drafts do not ask the user to post them");
  const char *save_to = getenv("LEDGER_TEST_1CD_SAVE_TO");  // an infobase to open in the app: Ledger --config ru-2026 --data DIR
  if (save_to && *save_to) {
    char target[1024], cmd[2200];
    snprintf(target, sizeof(target), "%s/infobase.xml", save_to);
    axMkDir(save_to);
    ASSERT_TRUE(send_db_message(g_ledger->ib, dbSave, 0, NULL));
    snprintf(cmd, sizeof(cmd), "cp '%s' '%s'", g_ledger->ib->source_path, target);
    ASSERT(system(cmd) == 0, "the imported infobase was copied");
  }
  ASSERT(ledger_import_stage(g_ledger->ib, g_ledger->cfg, path, &r) && !r.accounts_added && !r.kinds_added, "repeat adds nothing");
  for (int i = 0; i < r.count_types; i++) { if (r.counts[i].added) printf("    repeat added %d of %s\n", r.counts[i].added, r.counts[i].type); ASSERT(!r.counts[i].added, "repeat adds no catalog record"); }
  PASS();
}

// A review is an immutable, book-scoped capability, not a pathname reopened on OK.
static void test_import_review_contract(void) {
  TEST("1C source review validates format, summarizes both sources, and is bound to the reviewed book");
  const char *ed="apps/ledger/tests/enterprisedata_sample.xml";
  const char *stage="apps/ledger/tests/fixtures/onecd/stage_documents.xml";
  database_t *ib=g_ledger->ib,*cfg=g_ledger->cfg;
  ledger_import_summary_t summary;
  ASSERT(!ledger_import_review_open(ib,cfg,ed,LEDGER_IMPORT_STAGE,&summary),"exchange masquerading as staging rejected");
  ASSERT(!ledger_import_review_open(ib,cfg,stage,LEDGER_IMPORT_EXCHANGE,&summary),"staging masquerading as exchange rejected");
  ASSERT(!ledger_import_review_open(ib,cfg,ed,LEDGER_IMPORT_ODATA,&summary),"offline file cannot impersonate OData");
  ledger_import_review_t *review=ledger_import_review_open(ib,cfg,ed,LEDGER_IMPORT_EXCHANGE,&summary);
  ASSERT(review && summary.objects==13 && summary.catalogs==7 && summary.documents==6,"actual read-only exchange source totals");
  ledger_import_t exchange={0};ledger_stage_import_t report={0};
  ASSERT(!ledger_import_review_publish(cfg,ib,review,&exchange,NULL),"cannot publish review to a different book/config");
  ASSERT(!ledger_import_review_publish(ib,cfg,review,NULL,&report),"cannot exchange source types during review");
  ledger_import_review_close(review);
  review=ledger_import_review_open(ib,cfg,stage,LEDGER_IMPORT_STAGE,&summary);
  ASSERT(review && summary.stage.accounts==3 && summary.stage.records==5 && summary.stage.documents==5 && summary.stage.movements==5,"actual read-only staging source totals");
  ASSERT_STR_EQUAL(summary.stage.source_file,"synthetic.1CD");
  ledger_import_review_close(review);
  PASS();
}

static void test_import_external_1cd_catalog(void) {
  const char *path = getenv("LEDGER_TEST_1CD_XML");
  if (!path || !*path) return;
  TEST("1CD extraction: import an external catalog and reimport it");
  ledger_import_t first, again;
  ASSERT_TRUE(ledger_import_enterprisedata(g_ledger->ib, g_ledger->cfg, path, &first));
  xmlDocPtr doc = xmlReadFile(path, NULL, XML_PARSE_NONET);
  ASSERT_NOT_NULL(doc);
  xmlNodePtr body = xmlDocGetRootElement(doc)->children;
  while (body && xmlStrcmp(body->name, BAD_CAST "Body")) body = body->next;
  ASSERT_NOT_NULL(body);
  int count = 0;
  for (xmlNodePtr obj = body->children; obj; obj = obj->next) {
    if (obj->type != XML_ELEMENT_NODE) continue;
    bool item = !xmlStrcmp(obj->name, BAD_CAST "Справочник.Номенклатура");
    ASSERT(item || !xmlStrcmp(obj->name, BAD_CAST "Справочник.Контрагенты"), "unexpected record type");
    xmlNodePtr key = obj->children, name = NULL, code = NULL;
    while (key && xmlStrcmp(key->name, BAD_CAST "КлючевыеСвойства")) key = key->next;
    ASSERT_NOT_NULL(key);
    for (xmlNodePtr p = key->children; p; p = p->next) {
      if (!xmlStrcmp(p->name, BAD_CAST "Наименование")) name = p;
      if (!xmlStrcmp(p->name, BAD_CAST "КодВПрограмме")) code = p;
    }
    ASSERT_NOT_NULL(name);
    xmlChar *value = xmlNodeGetContent(name), *sku = code ? xmlNodeGetContent(code) : NULL;
    if (item) {
      db_item_t *row = find_by(g_ledger->ib, TABLE_ITEMS, sku && *sku ? "sku" : "name", (const char *)(sku && *sku ? sku : value));
      ASSERT(row && !strcmp(row->name, (const char *)value) && (!sku || !strcmp(row->sku, (const char *)sku)), "item fields match the extracted record");
    } else {
      db_counterparty_t *row = find_by(g_ledger->ib, TABLE_COUNTERPARTIES, "name", (const char *)value);
      ASSERT(row && !strcmp(row->name, (const char *)value), "counterparty name matches the extracted record");
    }
    xmlFree(value); if (sku) xmlFree(sku); count++;
  }
  xmlFreeDoc(doc);
  ASSERT(count > 0 && first.counterparties + first.items + first.matched == count, "every extracted record accounted for");
  ASSERT_TRUE(ledger_import_enterprisedata(g_ledger->ib, g_ledger->cfg, path, &again));
  ASSERT(again.counterparties + again.items == 0, "reimport creates no records");
  PASS();
}

// Inject failures at the database boundary, leaving the production API unchanged.
static dbproc_t import_db_proc;
static int import_fault, import_writes, import_entry_writes;
static lresult_t import_fault_proc(database_t *db, uint32_t msg, uint32_t wp, void *lp) {
  if (msg == dbInsert || msg == dbUpdate || msg == dbDelete) import_writes++;
  if (import_fault == 1 && msg == dbBeginChanges) return 0;
  if (import_fault == 2 && msg == dbInsert && wp == TABLE_COUNTERPARTIES) return 0;
  if (import_fault == 3 && msg == dbInsert && wp == TABLE_ENTRIES && ++import_entry_writes == 2) return 0;
  if (import_fault == 4 && msg == dbUpdate && wp == TABLE_DOCUMENTS && ((db_document_t *)lp)->posted) return 0;
  if (import_fault == 5 && msg == dbCommitChanges) return 0;
  if (import_fault == 6 && msg == dbInsert && wp == TABLE_DOCUMENTS) return 0;
  return import_db_proc(db, msg, wp, lp);
}

static char *import_snapshot(database_t *db) {
  db->dirty = true;
  if (!send_db_message(db, dbSave, 0, NULL)) return NULL;
  FILE *f = fopen(db->source_path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  rewind(f);
  char *text = calloc((size_t)size + 1, 1);
  if (text && fread(text, 1, (size_t)size, f) != (size_t)size) { free(text); text = NULL; }
  fclose(f);
  return text;
}

static void test_import_integrity(void) {
  TEST("1C import: distinct same-date exchanges, persisted identity and transaction failures");
  const char *path = TMP_DIR "/distinct.xml";
  FILE *f = fopen(path, "wb");
  ASSERT_NOT_NULL(f);
  fputs("<Message><Header><Format>EnterpriseData</Format></Header><Body>"
        "<Справочник.Контрагенты><Наименование>Atomic Vendor</Наименование><ИНН>9999999999</ИНН></Справочник.Контрагенты>"
        "<Документ.ОстаткиБезналичныхДенежныхСредств><Дата>2003-02-28T00:00:00</Дата>"
        "<ДенежныеСредства><Строка><Сумма>725</Сумма></Строка></ДенежныеСредства>"
        "</Документ.ОстаткиБезналичныхДенежныхСредств>"
        "<Документ.ОстаткиРасчетовСПоставщикамиДолги><Дата>2003-02-28T00:00:00</Дата>"
        "<Расчеты><Строка><Контрагент><Наименование>Atomic Vendor</Наименование><ИНН>9999999999</ИНН></Контрагент>"
        "<Сумма>250</Сумма></Строка></Расчеты></Документ.ОстаткиРасчетовСПоставщикамиДолги>"
        "</Body></Message>", f);
  fclose(f);
  database_t *ib = g_ledger->ib;
  char *before = import_snapshot(ib);
  ASSERT_NOT_NULL(before);
  ledger_import_t r;
  import_db_proc = ib->proc;
  for (int fault = 1; fault <= 6; fault++) {
    import_fault = fault; import_writes = import_entry_writes = 0;
    ib->proc = import_fault_proc;
    bool ok = ledger_import_enterprisedata(ib, g_ledger->cfg, path, &r);
    ib->proc = import_db_proc;
    ASSERT_FALSE(ok);
    ASSERT(r.error[0] && !r.entries && !r.counterparties && !r.debit && !r.credit, "failed import reports no committed records");
    ASSERT(fault != 1 || !import_writes, "failed begin performs no writes");
    ASSERT_FALSE(ib->dirty);
    char *after = import_snapshot(ib);
    ASSERT_NOT_NULL(after);
    ASSERT_STR_EQUAL(before, after);
    free(after);
  }
  free(before);
  ledger_build_reports(ib, g_ledger->cfg);
  double bank = balance("51")->balance_dr, suppliers = balance("60.01")->balance_cr;
  ASSERT_TRUE(ledger_import_enterprisedata(ib, g_ledger->cfg, path, &r));
  ASSERT(r.entries == 2 && r.counterparties == 1 && !r.balances_present && approx(r.debit, 725) && approx(r.credit, 250),
         "a different exchange of the same date imports both debit and credit");
  ledger_build_reports(ib, g_ledger->cfg);
  ASSERT(approx(balance("51")->balance_dr, bank + 725) && approx(balance("60.01")->balance_cr, suppliers + 250),
         "existing balances survive and new postings reach their accounts");
  db_document_t *opening = NULL;
  result_node_t *docs = (result_node_t *)send_db_message(ib, dbFetch, MAKEDWORD(TABLE_DOCUMENTS, 0), NULL);
  for (result_node_t *n = docs; n; n = n->next) {
    db_document_t *d = *(db_document_t **)n->data;
    if (d->import_source[0] && approx(d->total, 975)) opening = d;
  }
  free_result_list(docs);
  ASSERT_NOT_NULL(opening);
  ASSERT_TRUE(opening->posted);
  db_account_t *bank_account = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "51");
  db_account_t *supplier_account = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "60.01");
  db_account_t *offset_account = find_by(g_ledger->cfg, TABLE_ACCOUNTS, "code", "000");
  db_counterparty_t *vendor = find_by(ib, TABLE_COUNTERPARTIES, "tax_id", "9999999999");
  ASSERT(bank_account && supplier_account && offset_account && vendor, "posting references exist");
  result_node_t *entries = (result_node_t *)send_db_message(ib, dbFetch,
    MAKEDWORD(TABLE_ENTRIES, ledger_field(ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)opening->id);
  ASSERT_EQUAL(count_result_list(entries), 2);
  for (result_node_t *n = entries; n; n = n->next) {
    const db_entry_t *e = *(db_entry_t **)n->data;
    ASSERT_STR_EQUAL(e->date, "2003-02-28");
    ASSERT((approx(e->amount, 725) && e->debit_id == bank_account->id && e->credit_id == offset_account->id) ||
           (approx(e->amount, 250) && e->debit_id == offset_account->id && e->credit_id == supplier_account->id && e->credit_subconto_id == vendor->id),
           "balanced bank and supplier postings use the opening account and correct analytics");
  }
  free_result_list(entries);
  snprintf(opening->comment, sizeof(opening->comment), "Edited comment in another language");
  ASSERT_TRUE(send_db_message(ib, dbUpdate, TABLE_DOCUMENTS, opening));
  ASSERT_TRUE(send_db_message(ib, dbSave, 0, NULL));
  ASSERT_TRUE(send_db_message(ib, dbLoad, 0, NULL));
  ASSERT(rename(path, TMP_DIR "/renamed.xml") == 0, "rename exchange");
  before = import_snapshot(ib);
  ASSERT_NOT_NULL(before);
  ASSERT_TRUE(ledger_import_enterprisedata(ib, g_ledger->cfg, TMP_DIR "/renamed.xml", &r));
  ASSERT(!r.entries && !r.counterparties && r.balances_present, "identity survives save/reload, renamed file and edited comment");
  char *after = import_snapshot(ib);
  ASSERT_NOT_NULL(after);
  ASSERT_STR_EQUAL(before, after);
  free(before); free(after);
  // Legacy imports lack a digest: refuse ambiguity rather than skip or double it.
  docs = (result_node_t *)send_db_message(ib, dbFetch, MAKEDWORD(TABLE_DOCUMENTS, 0), NULL);
  opening = NULL;
  for (result_node_t *n = docs; n; n = n->next) {
    db_document_t *d = *(db_document_t **)n->data;
    if (d->import_source[0] && approx(d->total, 975)) opening = d;
  }
  free_result_list(docs);
  ASSERT_NOT_NULL(opening);
  ASSERT_TRUE(send_db_message(ib, dbBeginChanges, 0, NULL));
  opening->import_source[0] = 0;
  snprintf(opening->comment, sizeof(opening->comment), "%s", ui_tr("Opening balances imported from 1C"));
  ASSERT_TRUE(send_db_message(ib, dbUpdate, TABLE_DOCUMENTS, opening));
  ASSERT_FALSE(ledger_import_enterprisedata(ib, g_ledger->cfg, TMP_DIR "/renamed.xml", &r));
  ASSERT(r.error[0] && !r.entries, "legacy imports require explicit reconciliation");
  ASSERT_TRUE(send_db_message(ib, dbRevertChanges, 0, NULL));
  remove(TMP_DIR "/renamed.xml");
  PASS();
}

static void test_import_digest(void) {
  TEST("1C exchange SHA-256: standard vectors including padding and multiple blocks");
  char digest[65], text[1001];
  ledger_sha256((const unsigned char *)"", 0, digest);
  ASSERT_STR_EQUAL(digest, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  ledger_sha256((const unsigned char *)"abc", 3, digest);
  ASSERT_STR_EQUAL(digest, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  memset(text, 'a', 1000);
  ledger_sha256((const unsigned char *)text, 1000, digest);
  ASSERT_STR_EQUAL(digest, "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3");
  ledger_sha256((const unsigned char *)text, 56, digest);
  ASSERT_STR_EQUAL(digest, "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a");
  PASS();
}

static void test_subconto2_3_posting(void) {
  TEST("posting: slot-2/3 auto-derived from warehouse/contract subjects; turnover searches all three slots; Lua exposes new fields");
  database_t *cfg = ledger_test_writable_seed("sub23_cfg", "db_schema_xml", &ledger_cfg_schema, SHARE "/ru-2026/configuration.lua");
  database_t *fresh_ib = create_database_with_schema("sub23_ib", "db_schema_xml", &ledger_ib_schema, "");
  ASSERT(cfg && fresh_ib, "databases open");
  const db_account_t *stock   = find_by(cfg, TABLE_ACCOUNTS, "code", "41.01");
  const db_account_t *payable = find_by(cfg, TABLE_ACCOUNTS, "code", "60.01");
  ASSERT(stock && payable, "ru-2026 accounts found");
  ASSERT_STR_EQUAL(ledger_subconto_slot_table(cfg, stock->id, 1), "items");
  ASSERT_STR_EQUAL(ledger_subconto_slot_table(cfg, stock->id, 2), "warehouses");
  ASSERT_STR_EQUAL(ledger_subconto_slot_table(cfg, payable->id, 1), "counterparties");
  ASSERT_STR_EQUAL(ledger_subconto_slot_table(cfg, payable->id, 2), "contracts");
  bool failed = false;
  db_doc_type_t dtype = {0}; dtype.id = 1;
  snprintf(dtype.name, sizeof(dtype.name), "Purchase"); snprintf(dtype.form, sizeof(dtype.form), "document");
  db_document_t doc1 = { .id = 1, .doc_type_id = 1, .date = "2026-04-01", .posted = true };
  ASSERT_TRUE(send_db_message(fresh_ib, dbInsert, TABLE_DOCUMENTS, &doc1));
  ledger_post_t p1 = { .ib = fresh_ib, .cfg = cfg, .doc = &doc1, .type = &dtype, .rate = 1.0, .entry_failed = &failed };
  ledger_subjects_t s = { .counterparty = 10, .item = 20, .warehouse = 30, .contract = 40 };
  ledger_add_entry(&p1, stock->id, payable->id, 1000.0, &s, 5.0, 0, 0, NULL);
  ASSERT_FALSE(failed);
  int fld = ledger_field(fresh_ib, TABLE_ENTRIES, "document_id");
  result_node_t *rows = (void *)send_db_message(fresh_ib, dbFetch, MAKEDWORD(TABLE_ENTRIES, fld), (void *)(intptr_t)1);
  ASSERT_NOT_NULL(rows);
  const db_entry_t *e = *(db_entry_t **)rows->data;
  ASSERT(e->debit_subconto_id == 20 && e->debit_subconto2_id == 30, "41.01: slot1=item slot2=warehouse auto-derived");
  ASSERT(e->credit_subconto_id == 10 && e->credit_subconto2_id == 40, "60.01: slot1=counterparty slot2=contract auto-derived");
  ASSERT(!e->debit_subconto3_id && !e->credit_subconto3_id, "slot3 stays zero when unused");
  free_result_list(rows);
  db_document_t doc2 = { .id = 2, .doc_type_id = 1, .date = "2026-04-01", .posted = true };
  ASSERT_TRUE(send_db_message(fresh_ib, dbInsert, TABLE_DOCUMENTS, &doc2));
  ledger_post_t p2 = { .ib = fresh_ib, .cfg = cfg, .doc = &doc2, .type = &dtype, .rate = 1.0, .entry_failed = &failed };
  ledger_subjects_t sx = { .counterparty = 10, .item = 20, .warehouse = 30, .contract = 40,
                            .debit_subconto2 = 77, .credit_subconto3 = 99 };
  ledger_add_entry(&p2, stock->id, payable->id, 500.0, &sx, 0, 0, 0, NULL);
  rows = (void *)send_db_message(fresh_ib, dbFetch, MAKEDWORD(TABLE_ENTRIES, fld), (void *)(intptr_t)2);
  ASSERT_NOT_NULL(rows);
  e = *(db_entry_t **)rows->data;
  ASSERT(e->debit_subconto2_id == 77,  "explicit debit_subconto2 overrides warehouse auto-derive");
  ASSERT(e->credit_subconto2_id == 40, "credit_subconto2 still auto-derives when no override");
  ASSERT(e->credit_subconto3_id == 99, "explicit credit_subconto3 override");
  free_result_list(rows);
  db_document_t doc3 = { .id = 3, .doc_type_id = 1, .date = "2026-04-01", .posted = true };
  ASSERT_TRUE(send_db_message(fresh_ib, dbInsert, TABLE_DOCUMENTS, &doc3));
  ledger_post_t posting3 = { .ib = fresh_ib, .cfg = cfg, .doc = &doc3, .type = &dtype, .rate = 1.0, .entry_failed = &failed };
  ledger_subjects_t collision = { .item = 21, .warehouse = 20 };
  ledger_add_entry(&posting3, stock->id, payable->id, 250.0, &collision, 1.0, 0, 0, NULL);
  db_document_t curr = { .id = 10, .doc_type_id = 1, .date = "2026-04-02" };
  ASSERT_TRUE(send_db_message(fresh_ib, dbInsert, TABLE_DOCUMENTS, &curr));
  ledger_post_t p3 = { .ib = fresh_ib, .cfg = cfg, .doc = &curr, .type = &dtype };
  ledger_turnover_t t = ledger_turnover(&p3, stock->id, 20, -1);
  ASSERT(approx(t.dr, 1500), "slot1 item filter: both entries with item=20");
  t = ledger_turnover_slot(&p3, stock->id, 30, -1, 2);
  ASSERT(approx(t.dr, 1000), "slot2 warehouse=30: doc1 only (doc2 overridden to 77)");
  t = ledger_turnover_slot(&p3, stock->id, 77, -1, 2);
  ASSERT(approx(t.dr, 500),  "slot2 explicit override=77: doc2 only");
  t = ledger_turnover_slot(&p3, payable->id, 40, -1, 2);
  ASSERT(approx(t.cr, 1500), "slot2 contract=40: both entries");
  t = ledger_turnover_slot(&p3, payable->id, 99, -1, 3);
  ASSERT(approx(t.cr, 500),  "slot3 explicit override=99: doc2 only");
  t = ledger_turnover(&p3, stock->id, -1, -1);
  ASSERT(approx(t.dr, 1750), "wildcard matches all analytics");
  t = ledger_turnover(&p3, stock->id, 0, -1);
  ASSERT(approx(t.dr, 0),    "subconto_id=0 means no analytics, not wildcard");
  cfg->dirty = fresh_ib->dirty = false;
  destroy_database(fresh_ib); destroy_database(cfg);
  database_t *saved_cfg = g_ledger->cfg, *saved_ib = g_ledger->ib;
  switch_configuration("ru-2026", "demo.xml");
  char error[512];
  ASSERT_TRUE(ledger_script_run("apps/ledger/tests/fixtures/subconto-lua.lua", false, error, sizeof(error)));
  db_doc_type_t *ptype = find_by(g_ledger->cfg, TABLE_DOC_TYPES, "code", "writeoff");
  ASSERT_NOT_NULL(ptype);
  char old_script[sizeof(ptype->script)]; snprintf(old_script, sizeof(old_script), "%s", ptype->script);
  snprintf(ptype->script, sizeof(ptype->script), "post_subconto23_lua");
  db_document_t ldoc = { .doc_type_id = ptype->id, .counterparty_id = 1 };
  snprintf(ldoc.date, sizeof(ldoc.date), "2026-04-25");
  db_document_t *inserted = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &ldoc);
  ASSERT_NOT_NULL(inserted); int lua_doc_id = inserted->id;
  ASSERT_TRUE(ledger_post(g_ledger->ib, g_ledger->cfg, lua_doc_id));
  int ldoc_fld = ledger_field(g_ledger->ib, TABLE_ENTRIES, "document_id");
  rows = (void *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_ENTRIES, ldoc_fld), (void *)(intptr_t)lua_doc_id);
  ASSERT_NOT_NULL(rows);
  e = *(db_entry_t **)rows->data;
  ASSERT(e->debit_subconto2_id == 55 && e->credit_subconto2_id == 66, "Lua debit_subconto2/credit_subconto2 passed through to entry");
  free_result_list(rows);
  snprintf(ptype->script, sizeof(ptype->script), "%s", old_script);
  restore_configuration(saved_cfg, saved_ib);
  PASS();
}

static void test_import_stage_attachments(void) {
  TEST("1CD attachments: import, retry, reopen, export and rollback on invalid data");
  ledger_stage_import_t r;
  const char *stage = "apps/ledger/tests/fixtures/onecd/stage_attachments.xml";
  ledger_stage_header_t header;
  ASSERT_TRUE(ledger_stage_header(stage, &header));
  ASSERT_EQUAL(header.external_attachments, 1);
  char dir[128], path[192];
  ASSERT_TRUE(ledger_test_directory(dir, sizeof(dir)));
  snprintf(path, sizeof(path), "%s/attachment.bin", dir);
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, stage, &r));
  db_import_attachment_t *a = find_by(g_ledger->ib, TABLE_IMPORT_ATTACHMENTS, "guid", "a0000000-0000-0000-0000-000000000001");
  ASSERT(a && a->size == 2048 && !strcmp(a->owner_type, "Справочник.Организации"), "source identity and size are retained");
  int id = a->id;
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, stage, &r));
  a = find_by(g_ledger->ib, TABLE_IMPORT_ATTACHMENTS, "guid", "a0000000-0000-0000-0000-000000000001");
  ASSERT(a && a->id == id, "retry keeps the attachment identity");
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbSave, 0, NULL));
  database_t *reopened = create_database_with_schema_readonly("attachment_copy", "db_schema_xml", &ledger_ib_schema, g_ledger->ib->source_path);
  ASSERT_NOT_NULL(reopened);
  ASSERT_TRUE(ledger_attachment_export(reopened, id, path));
  ASSERT(!ledger_attachment_export(reopened, id, path), "export refuses to overwrite");
  destroy_database(reopened);
  FILE *f = fopen(path, "rb");
  unsigned char data[2048];
  ASSERT(f && fread(data, 1, sizeof(data), f) == sizeof(data) && fgetc(f) == EOF, "stored file size is intact");
  fclose(f);
  for (size_t i = 0; i < sizeof(data); i++) {
    ASSERT(data[i] == (unsigned char)i, "export restores exact bytes across chunks after reloading");
  }
  remove(path);
  ASSERT(!ledger_import_stage(g_ledger->ib, g_ledger->cfg, "apps/ledger/tests/fixtures/onecd/stage_attachments_invalid.xml", &r), "invalid base64 is rejected");
  ASSERT(!ledger_import_stage(g_ledger->ib, g_ledger->cfg, "apps/ledger/tests/fixtures/onecd/stage_attachments_bad_hash.xml", &r), "incorrect digest is rejected");
  ASSERT_TRUE(ledger_attachment_export(g_ledger->ib, id, path));
  remove(path);
  const char *volume_guid = "a0000000-0000-0000-0000-000000000002";
  a = find_by(g_ledger->ib, TABLE_IMPORT_ATTACHMENTS, "guid", volume_guid);
  ASSERT(a && a->unavailable[0], "external attachment metadata is imported before its file is available");
  int volume_id = a->id;
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, "apps/ledger/tests/fixtures/onecd/stage_attachment_volume.xml", &r));
  ASSERT_TRUE(ledger_import_stage(g_ledger->ib, g_ledger->cfg, stage, &r));
  a = find_by(g_ledger->ib, TABLE_IMPORT_ATTACHMENTS, "guid", volume_guid);
  ASSERT(a && a->id == volume_id && a->size == 3 && !a->unavailable[0], "resolving a volume file keeps its ID and a later partial stage keeps its bytes");
  ASSERT_TRUE(ledger_attachment_export(g_ledger->ib, volume_id, path));
  remove(path);
  PASS();
}

static void test_import_stage_vat_books(void) {
  TEST("1CD VAT books: archive and source details do not create accounting lines");
  const char *stage = "apps/ledger/tests/fixtures/onecd/stage_vat_books.xml";
  const char *guid = "a1000000-0000-0000-0000-000000000002";
  ledger_stage_import_t r;
  ASSERT(ledger_import_stage(g_ledger->ib, g_ledger->cfg, stage, &r), r.error);
  ASSERT_EQUAL(r.entries, 0);
  db_document_t *doc = find_by(g_ledger->ib, TABLE_DOCUMENTS, "number", "VAT-SAVED-TEST");
  ASSERT_NOT_NULL(doc);
  int doc_id = doc->id;
  int field = ledger_field(g_ledger->ib, TABLE_DOC_LINES, "document_id");
  ASSERT_NULL((void *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_DOC_LINES, field), (void *)(intptr_t)doc_id));
  db_import_attachment_t *a = find_by(g_ledger->ib, TABLE_IMPORT_ATTACHMENTS, "guid", guid);
  ASSERT(a && a->size > 0 && !a->unavailable[0], "verified source archive is available");
  int attachment_id = a->id;
  ASSERT(ledger_import_stage(g_ledger->ib, g_ledger->cfg, stage, &r), r.error);
  a = find_by(g_ledger->ib, TABLE_IMPORT_ATTACHMENTS, "guid", guid);
  ASSERT(a && a->id == attachment_id, "repeat import preserves the archive identity");
  field = ledger_field(g_ledger->ib, TABLE_IMPORT_DOCUMENT_DETAILS, "document_id");
  result_node_t *rows = (void *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_IMPORT_DOCUMENT_DETAILS, field), (void *)(intptr_t)doc_id);
  unsigned count = 0, matches = 0;
  EACH_RECORD(db_import_document_detail_t, d, rows) {
    count++;
    if (d->line_number == 4 && !strcmp(d->section_name, "ТабличнаяЧасть") &&
        !strcmp(d->field_name, "НДС") && !strcmp(d->value, "-19.20")) matches++;
  }
  free_result_list(rows);
  ASSERT_EQUAL(count, 2);
  ASSERT_EQUAL(matches, 1);
  char dir[128], path[192];
  ASSERT_TRUE(ledger_test_directory(dir, sizeof(dir)));
  snprintf(path, sizeof(path), "%s/vat-books.xml", dir);
  ASSERT_TRUE(send_db_message(g_ledger->ib, dbSave, 0, NULL));
  database_t *reopened = create_database_with_schema_readonly("book_archive", "db_schema_xml", &ledger_ib_schema, g_ledger->ib->source_path);
  ASSERT_NOT_NULL(reopened);
  ASSERT_TRUE(ledger_attachment_export(reopened, attachment_id, path));
  destroy_database(reopened);
  FILE *file = fopen(path, "rb");
  char content[2048];
  ASSERT_NOT_NULL(file);
  size_t count_bytes = fread(content, 1, sizeof(content) - 1, file);
  ASSERT_EQUAL(fclose(file), 0);
  content[count_bytes] = '\0';
  ASSERT(strstr(content, "orion-1cd-vat-books-v1") && strstr(content, ">-19.20<"),
         "reopened archive contains the saved evidence");
  remove(path);
  PASS();
}

// Open the actual XML file as a book; unlike ordinary dialog-created lines,
// this legacy draft is missing its precomputed totals. Posting must not infer them.
static void test_incomplete_legacy_goods(void) {
  TEST("legacy positive goods with no stored posting amount leave the original book recoverable");
  database_t *old = g_ledger->ib;
  database_t *ib = open_db("ib", &ledger_ib_schema, "apps/ledger/tests/fixtures/legacy-goods-totals.xml");
  g_ledger->ib = ib;
  int initial = demo_record_count(TABLE_ENTRIES), history = demo_record_count(TABLE_POSTING_REVISIONS);
  ASSERT_EQUAL(1, initial);
  ASSERT_FALSE(ledger_post(ib, g_ledger->cfg, 1));
  ASSERT_FALSE(ledger_preview_entries(ib, g_ledger->cfg, 1));
  ASSERT_FALSE(ledger_post(ib, g_ledger->cfg, 4));
  ASSERT_FALSE(ledger_post(ib, g_ledger->cfg, 6));
  ASSERT(!strcmp(LEDGER_MISSING_GOODS_BASIS, ib->error), "specific error available to the operator");
  ASSERT_FALSE(ledger_post(ib, g_ledger->cfg, 99999));
  ASSERT(strcmp(ib->error, LEDGER_MISSING_GOODS_BASIS), "unrelated failures do not reuse an old document's diagnosis");
  ASSERT_EQUAL(initial, demo_record_count(TABLE_ENTRIES));
  ASSERT_EQUAL(history, demo_record_count(TABLE_POSTING_REVISIONS));
  ASSERT_TRUE(send_db_message(ib, dbSave, 0, NULL)); ASSERT_TRUE(send_db_message(ib, dbLoad, 0, NULL));
  const db_document_t *bad = (void *)send_db_message(ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)1);
  const db_document_t *prior = (void *)send_db_message(ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)4);
  const db_doc_line_t *bad_line = (void *)send_db_message(ib, dbFind, TABLE_DOC_LINES, (void *)(intptr_t)1);
  const db_entry_t *original = (void *)send_db_message(ib, dbFind, TABLE_ENTRIES, (void *)(intptr_t)1);
  ASSERT(bad && !bad->posted && bad_line && bad_line->quantity == 10 && bad_line->price == 10 &&
         bad_line->amount == 0 && bad_line->vat == 0 && bad_line->total == 0, "input preserved, no guessed monetary value");
  ASSERT(prior && prior->posted && original && original->document_id == 4 && original->amount == 20 &&
         !strcmp(original->content, "Preserved original posting"), "an old posting remains untouched after failed regeneration");
  // The actual explicit offline recovery/export path preserves the original
  // evidence. Never overwrite another book or substitute a new profile.
  char dir[128], path[192];
  ASSERT_TRUE(ledger_test_directory(dir, sizeof(dir)));
  snprintf(path, sizeof(path), "%s/recovery.xml", dir);
  ASSERT_TRUE(db_schema_xml_export_copy(ib, path));
  ASSERT_FALSE(db_schema_xml_export_copy(ib, path));
  database_t *recovered = create_database_with_schema_readonly("recovered", "db_schema_xml", &ledger_ib_schema, path);
  ASSERT_NOT_NULL(recovered);
  const db_document_t *copy = (void *)send_db_message(recovered, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)1);
  const db_entry_t *archive = (void *)send_db_message(recovered, dbFind, TABLE_ENTRIES, (void *)(intptr_t)1);
  ASSERT(copy && !copy->posted && archive && archive->amount == 20 && !strcmp(archive->content, "Preserved original posting"),
         "explicit offline recovery opens as originally recorded");
  destroy_database(recovered);
  ASSERT_TRUE(ledger_post(ib, g_ledger->cfg, 2));
  ASSERT_EQUAL(2, ledger_count_references(ib, TABLE_ENTRIES, "document_id", 2));
  ASSERT_TRUE(ledger_post(ib, g_ledger->cfg, 3));
  ASSERT_TRUE(ledger_post(ib, g_ledger->cfg, 5));
  ASSERT_EQUAL(0, ledger_count_references(ib, TABLE_ENTRIES, "document_id", 3));
  ASSERT_EQUAL(0, ledger_count_references(ib, TABLE_ENTRIES, "document_id", 5));
  destroy_database(ib); g_ledger->ib = old; register_database("ib", old);
  PASS();
}

typedef struct { unsigned char *bytes; size_t length; bool reject; int writes; } archive_provider_t;
static bool archive_provider_save(void *ctx,const void *bytes,size_t n){
  archive_provider_t *store=ctx;store->writes++;
  if(store->reject)return false;
  unsigned char *data=malloc(n+1);if(!data)return false;
  memcpy(data,bytes,n);data[n]=0;free(store->bytes);store->bytes=data;store->length=n;return true;
}
static char *archive_read(const char *path,size_t *length){
  FILE *f=fopen(path,"rb");if(!f)return NULL;
  if(fseek(f,0,SEEK_END)){fclose(f);return NULL;}
  long n=ftell(f);if(n<0||fseek(f,0,SEEK_SET)){fclose(f);return NULL;}
  char *data=malloc((size_t)n+1);
  if(!data||fread(data,1,(size_t)n,f)!=(size_t)n){free(data);fclose(f);return NULL;}
  fclose(f);data[n]=0;*length=(size_t)n;return data;
}

// Build the checked-in authored QA data directly in the current native
// schema. This test-only construction is not an old cloud book migration.
static bool archive_current_seed(const char *input,const char *output){
  const db_schema_def_t *schema=ledger_cloud_book_schema();
  xmlDocPtr xml=xmlReadFile(input,NULL,XML_PARSE_NONET);if(!xml)return false;
  xmlNodePtr root=xmlDocGetRootElement(xml);if(!root){xmlFreeDoc(xml);return false;}
  xmlSetProp(root,BAD_CAST "orion-version",BAD_CAST "11");xmlUnsetProp(root,BAD_CAST "orion-history");
  for(int i=0;i<schema->table_count;i++){
    const db_table_schema_t *t=&schema->tables[i];if(t->transient)continue;
    xmlNodePtr node=root->children;for(;node;node=node->next)if(node->type==XML_ELEMENT_NODE&&!xmlStrcmp(node->name,BAD_CAST t->name))break;
    if(!node)xmlNewChild(root,NULL,BAD_CAST t->name,NULL);
  }
  int result=xmlSaveFormatFileEnc(output,xml,"UTF-8",0);xmlFreeDoc(xml);return result>0;
}
static void test_issued_originals(void){
  TEST("Immutable issued originals: actual validated bytes, current cloud native archive, fixture backup integrity, correction and no overwrite");
  database_t *old_cfg=g_ledger->cfg,*old_ib=g_ledger->ib;
  for(int mode=0;mode<2;mode++){
    const char *profile=mode?"de-2026":"ru-2026";
    switch_configuration(profile,"issued-originals.xml");
    snprintf(g_ledger->configuration,sizeof(g_ledger->configuration),"%s",profile);
    if (mode) {
      destroy_database(g_ledger->ib);
      char seed_dir[128],seed_path[512];ASSERT_TRUE(ledger_test_directory(seed_dir,sizeof(seed_dir)));
      snprintf(seed_path,sizeof(seed_path),"%s/current-v11.xml",seed_dir);
      ASSERT_TRUE(archive_current_seed(SHARE "/de-2026/demo.xml",seed_path));
      g_ledger->ib = open_db("ib", ledger_cloud_book_schema(), seed_path);
      ASSERT_NOT_NULL(g_ledger->ib);
      ASSERT_TRUE(ledger_repost_all(g_ledger->ib, g_ledger->cfg));
    }
    db_document_t *example=find_by(g_ledger->ib,TABLE_DOCUMENTS,"number",mode?"AR-0001":"РТ-0001");
    ASSERT_NOT_NULL(example);
    int doc_id=post_original_fixture(g_ledger,example,"2026-03-09","2026-03-10",NULL);
    ASSERT(doc_id>0,"new exact local invoice with own exact-stock receipt");
    db_issued_original_t a;char err[1024]="";
    ASSERT_FALSE(ledger_original_issue(doc_id,mode?9:1,&a,err,sizeof(err)));
    ASSERT_EQUAL(ledger_original_find(g_ledger->ib,doc_id,NULL),0);
    ASSERT_TRUE(ledger_post(g_ledger->ib,g_ledger->cfg,doc_id));
    ASSERT_TRUE(send_db_message(g_ledger->ib,dbSave,0,NULL));
    char book[LEDGER_PATH_MAX],dir[128],exported[512],again[512],offline[512],recovered_name[512];
    snprintf(book,sizeof(book),"%s",g_ledger->ib->source_path);
    size_t book_size=0;char *saved_book=archive_read(book,&book_size);
    ASSERT(saved_book && strstr(saved_book, mode ? "orion-version=\"11\"" : "orion-version=\"9\"") &&
      !strstr(saved_book, "<issued_original "), "current cloud is v11; native local fixture has no issued archive yet");
    free(saved_book);
    db_schema_def_t legacy = ledger_ib_schema;
    legacy.version = 9;legacy.baseline_version = 0;legacy.table_count -= 2;
    ASSERT_TRUE(ledger_test_directory(dir,sizeof(dir)));
    snprintf(exported,sizeof(exported),"%s/original",dir);
    snprintf(again,sizeof(again),"%s/re-export",dir);
    snprintf(offline,sizeof(offline),"%s/offline.xml",dir);
    snprintf(recovered_name,sizeof(recovered_name),"%s/recovered",dir);
    const db_document_t *d=(void*)send_db_message(g_ledger->ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)doc_id);
    char *expected=NULL,name[256],template_sha[65];size_t expected_size=0;
    ASSERT(ledger_render_original(d,mode?9:1,&expected,&expected_size,name,template_sha,err,sizeof(err)),err);
    ASSERT(expected_size>LEDGER_BLOB_BYTES,"multiple payload chunks");
    if(mode){
      // Provider is the exact native XML book adapter. It has no local path.
      size_t source_size;char *source=archive_read(book,&source_size);ASSERT_NOT_NULL(source);
      archive_provider_t store={.reject=true};
      database_t *local=g_ledger->ib;
      database_t *cloud=create_database_with_schema("ib","ledger_ib",ledger_cloud_book_schema(),"");
      ASSERT(cloud&&db_schema_xml_open_provider(cloud,source,source_size,archive_provider_save,&store),"open current native provider v11 snapshot");
      free(source);register_database("ib",cloud);g_ledger->ib=cloud;
      snprintf(g_ledger->archive_actor,sizeof(g_ledger->archive_actor),"appwrite:synthetic-owner");
      char preview[512];snprintf(preview,sizeof(preview),"%s/unissued-preview.xml",dir);
      ASSERT(ledger_preview_form_to(doc_id,9,preview,err,sizeof(err)),err);
      ASSERT_EQUAL(store.writes,0);ASSERT_FALSE(ledger_preview_form_to(doc_id,9,preview,err,sizeof(err)));
      size_t preview_size=0;char *preview_bytes=archive_read(preview,&preview_size);
      ASSERT(preview_bytes&&preview_size==expected_size&&!memcmp(preview_bytes,expected,expected_size),"explicit cloud preview output without a local infobase");
      free(preview_bytes);
      ASSERT_FALSE(ledger_original_issue(doc_id,9,&a,err,sizeof(err)));
      ASSERT_EQUAL(ledger_original_find(cloud,doc_id,NULL),0);
      ASSERT(!store.bytes&&!cloud->source_path[0],"failed archive did not publish or create a local book");
      store.reject=false;
      ASSERT(ledger_original_issue(doc_id,9,&a,err,sizeof(err)),err);
      ASSERT(store.bytes&&strstr((const char*)store.bytes,"orion-version=\"11\"")&&strstr((const char*)store.bytes,"issued_original_chunks"),"native mock provider committed current v11 archive (not server permission claim)");
      ASSERT_STR_EQUAL(a.actor,"appwrite:synthetic-owner");
      ASSERT_TRUE(ledger_original_export(cloud,a.id,exported));
      ASSERT_FALSE(ledger_original_export(cloud,a.id,exported));
      database_discard_on_destroy(cloud);destroy_database(cloud);
      cloud=create_database_with_schema("ib","ledger_ib",ledger_cloud_book_schema(),"");
      ASSERT(cloud&&db_schema_xml_open_provider(cloud,store.bytes,store.length,archive_provider_save,&store),"reopening provider archive");
      ASSERT_TRUE(ledger_originals_validate(cloud));register_database("ib",cloud);g_ledger->ib=cloud;
      // Optional, test-only portability fixture of the already validated
      // synthetic original and independently captured native provider snapshot.
      const char *portability_snapshot=getenv("LEDGER_TEST_PORTABILITY_ISSUED_SNAPSHOT");
      const char *portability_payload=getenv("LEDGER_TEST_PORTABILITY_ISSUED_PAYLOAD");
      if(portability_snapshot||portability_payload){
        ASSERT(portability_snapshot&&portability_payload,"both private test destinations required");
        ASSERT_TRUE(file_write_new(portability_snapshot,store.bytes,store.length));
        ASSERT_TRUE(file_write_new(portability_payload,expected,expected_size));
      }
      snprintf(g_ledger->config_dir,sizeof(g_ledger->config_dir),"%s","nonexistent-template");
      ASSERT_TRUE(ledger_original_export(cloud,a.id,again));
      ASSERT_TRUE(ledger_original_export(cloud,a.id,recovered_name));
      ASSERT(!cloud->source_path[0],"current provider has no local writable book");
      // Corruption is exercised directly in current provider bytes; no full
      // cloud book is exported or reopened as an offline copy.
      char *cloud_chunk=strstr((char*)store.bytes,"<issued_original_chunk ");ASSERT_NOT_NULL(cloud_chunk);
      char *cloud_payload=strstr(cloud_chunk,"data=\"");ASSERT_NOT_NULL(cloud_payload);cloud_payload+=6;
      *cloud_payload=*cloud_payload=='A'?'B':'A';
      database_t *bad_cloud=create_database_with_schema("ib","ledger_ib",ledger_cloud_book_schema(),"");ASSERT_NOT_NULL(bad_cloud);
      bool opened_bad=db_schema_xml_open_provider(bad_cloud,store.bytes,store.length,archive_provider_save,&store);
      ASSERT(!opened_bad||!ledger_originals_validate(bad_cloud),"corrupt current provider archive rejected");
      database_discard_on_destroy(bad_cloud);destroy_database(bad_cloud);
      free(store.bytes);database_discard_on_destroy(cloud);destroy_database(cloud);
      g_ledger->ib=local;register_database("ib",local);g_ledger->archive_actor[0]=0;
      snprintf(g_ledger->config_dir,sizeof(g_ledger->config_dir),SHARE "/%s",profile);
    }else{
      ASSERT(ledger_original_issue(doc_id,1,&a,err,sizeof(err)),err);
      saved_book=archive_read(book,&book_size);
      ASSERT(saved_book&&strstr(saved_book,"orion-version=\"10\"")&&strstr(saved_book,"issued_original_chunks"),"first issue committed v10");
      // A pre-issue backup is useful recovery evidence but cannot replace
      // the sole issued original in the primary book, even on explicit restore.
      ASSERT_FALSE(db_schema_xml_restore_backup(g_ledger->ib));
      size_t after_size;char *after_restore=archive_read(book,&after_size);
      ASSERT(after_restore&&after_size==book_size&&!memcmp(after_restore,saved_book,book_size),"refused rollback leaves the v10 book byte identical");free(after_restore);
      char separate[512],separate_backup[544],source_backup[544];
      snprintf(separate,sizeof(separate),"%s/restore.xml",dir);
      snprintf(separate_backup,sizeof(separate_backup),"%s.bak",separate);
      snprintf(source_backup,sizeof(source_backup),"%s.bak",book);
      ASSERT_TRUE(file_write_new(separate,saved_book,book_size));
      size_t previous_size;char *previous=archive_read(source_backup,&previous_size);
      ASSERT(previous&&strstr(previous,"orion-version=\"9\"")&&file_write_new(separate_backup,previous,previous_size),"actual pre-issue backup retained");free(previous);
      ASSERT_NULL(db_schema_xml_open_backup("ib","ledger_ib",ledger_local_book_schema(),separate));
      after_restore=archive_read(separate,&after_size);
      ASSERT(after_restore&&after_size==book_size&&!memcmp(after_restore,saved_book,book_size),"explicit startup restore cannot remove issued bytes");free(after_restore);
      ASSERT_EQUAL(remove(separate_backup),0);
      char *altered_chunk=strstr(saved_book,"<issued_original_chunk ");ASSERT_NOT_NULL(altered_chunk);
      char *altered_payload=strstr(altered_chunk,"data=\"");ASSERT_NOT_NULL(altered_payload);altered_payload+=6;
      char original_char=*altered_payload;*altered_payload=original_char=='A'?'B':'A';
      ASSERT_TRUE(file_write_new(separate_backup,saved_book,book_size));*altered_payload=original_char;
      ASSERT_NULL(db_schema_xml_open_backup("ib","ledger_ib",ledger_local_book_schema(),separate));
      after_restore=archive_read(separate,&after_size);
      ASSERT(after_restore&&after_size==book_size&&!memcmp(after_restore,saved_book,book_size),"a changed v10 payload backup is refused without replacing the source");free(after_restore);
      ASSERT_EQUAL(remove(separate_backup),0);
      // Preserve every archive row, but alter the invoice source that those
      // bytes attest to. Validation must run before replacing the primary.
      xmlDocPtr tampered = xmlReadMemory(saved_book, (int)book_size, separate_backup, NULL, XML_PARSE_NONET);
      ASSERT_NOT_NULL(tampered);
      bool found = false;
      for (xmlNodePtr table = xmlDocGetRootElement(tampered)->children; table; table = table->next) {
        if (table->type != XML_ELEMENT_NODE || xmlStrcmp(table->name, BAD_CAST "documents")) continue;
        for (xmlNodePtr row = table->children; row; row = row->next) {
          if (row->type != XML_ELEMENT_NODE) continue;
          xmlChar *id = xmlGetProp(row, BAD_CAST "id");
          bool selected = id && atoi((const char *)id) == doc_id;
          xmlFree(id);
          if (!selected) continue;
          ASSERT_NOT_NULL(xmlSetProp(row, BAD_CAST "posted", BAD_CAST "0"));
          found = true;
        }
      }
      ASSERT_TRUE(found);
      ASSERT_TRUE(xmlSaveFormatFileEnc(separate_backup, tampered, "UTF-8", 1) > 0);
      xmlFreeDoc(tampered);
      ASSERT_NULL(db_schema_xml_open_backup("ib","ledger_ib",ledger_local_book_schema(),separate));
      after_restore = archive_read(separate, &after_size);
      ASSERT(after_restore && after_size == book_size && !memcmp(after_restore, saved_book, book_size),
        "invalid archive source in a backup cannot replace the primary");
      free(after_restore);
      ASSERT_EQUAL(remove(separate_backup), 0);
      ASSERT_TRUE(file_write_new(separate_backup,saved_book,book_size));
      database_t *restored=db_schema_xml_open_backup("ib","ledger_ib",ledger_local_book_schema(),separate);
      ASSERT(restored&&ledger_originals_validate(restored),"a complete v10 backup preserving the original can still be recovered");destroy_database(restored);
      free(saved_book);
      ASSERT_NULL(create_database_with_schema_readonly("ib","db_schema_xml",&legacy,book));
      ASSERT_FALSE(send_db_message(g_ledger->ib,dbUpdate,TABLE_ISSUED_ORIGINALS,&a));
      ASSERT_FALSE(send_db_message(g_ledger->ib,dbDelete,TABLE_ISSUED_ORIGINALS,(void*)(intptr_t)a.id));
      ASSERT_FALSE(send_db_message(g_ledger->ib,dbDelete,TABLE_DOCUMENTS,(void*)(intptr_t)doc_id));
      ledger_unpost(g_ledger->ib,g_ledger->cfg,doc_id);
      d=(void*)send_db_message(g_ledger->ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)doc_id);
      ASSERT(d&&d->posted,"unposting is blocked");
      ASSERT_TRUE(ledger_original_export(g_ledger->ib,a.id,exported));
      db_issued_original_t repeat;
      ASSERT_TRUE(ledger_original_issue(doc_id,2,&repeat,err,sizeof(err)));
      ASSERT(repeat.id==a.id&&!strcmp(repeat.sha256,a.sha256),"retry returns the original, never a new form");
      db_counterparty_t buyer=*(db_counterparty_t*)send_db_message(g_ledger->ib,dbFind,TABLE_COUNTERPARTIES,(void*)(intptr_t)d->counterparty_id);
      snprintf(buyer.name,sizeof(buyer.name),"%s","Changed buyer after issue");
      ASSERT_TRUE(send_db_message(g_ledger->ib,dbUpdate,TABLE_COUNTERPARTIES,&buyer));
      ASSERT(ledger_reverse_posting(g_ledger->ib,g_ledger->cfg,doc_id,"2026-04-04","Original correction by reversal")>0,"new reversal retains original");
      ASSERT_TRUE(send_db_message(g_ledger->ib,dbSave,0,NULL));
      ASSERT_EQUAL(remove(separate_backup), 0);
      ASSERT_TRUE(db_schema_xml_export_copy(g_ledger->ib, separate_backup));
      restored = db_schema_xml_open_backup("ib", "ledger_ib", ledger_local_book_schema(), separate);
      ASSERT(restored && ledger_originals_validate(restored) && ledger_reversal_linked(restored, doc_id),
        "backup can add a valid separate reversal without changing the original posting");
      destroy_database(restored);
      ASSERT_TRUE(db_schema_xml_export_copy(g_ledger->ib,offline));
      ASSERT_FALSE(db_schema_xml_export_copy(g_ledger->ib,offline));
      snprintf(g_ledger->config_dir,sizeof(g_ledger->config_dir),"%s","nonexistent-template");
      ASSERT_TRUE(ledger_original_export(g_ledger->ib,a.id,again));
      snprintf(g_ledger->config_dir,sizeof(g_ledger->config_dir),SHARE "/%s",profile);
    }
    ASSERT_FALSE(ledger_original_export(g_ledger->ib,a.id,exported));
    if(!mode){
    database_t *recovered=create_database_with_schema_readonly("ib","ledger_ib",&ledger_ib_schema,offline);
    ASSERT(recovered&&ledger_originals_validate(recovered),"test-owned backup fixture contains valid archive");
    ASSERT_TRUE(ledger_original_export(recovered,a.id,recovered_name));
    char corrupt_name[512];snprintf(corrupt_name,sizeof(corrupt_name),"%s/corrupt.xml",dir);
    destroy_database(recovered);
    size_t offsize;char *corrupt=archive_read(offline,&offsize);ASSERT_NOT_NULL(corrupt);
    // Flip one encoded byte without altering the manifest metadata.
    char *chunk=strstr(corrupt,"<issued_original_chunk ");ASSERT_NOT_NULL(chunk);
    char *payload=strstr(chunk,"data=\"");ASSERT_NOT_NULL(payload);payload+=6;
    *payload=*payload=='A'?'B':'A';ASSERT_TRUE(file_write_new(corrupt_name,corrupt,offsize));free(corrupt);
    database_t *bad=create_database_with_schema_readonly("ib","ledger_ib",&ledger_ib_schema,corrupt_name);
    ASSERT(bad&&!ledger_originals_validate(bad),"corrupted source rejected before accepting edits");
    ASSERT_FALSE(ledger_original_export(bad,a.id,exported));destroy_database(bad);
    }
    const char *paths[]={exported,again,recovered_name};
    for(int q=0;q<3;q++){
      size_t actual_size;char *bytes=archive_read(paths[q],&actual_size);
      ASSERT(bytes&&actual_size==expected_size&&!memcmp(expected,bytes,expected_size),"issued/exported/recovered file exactly matches original renderer bytes");
      char hash[65];ledger_sha256((const unsigned char*)bytes,actual_size,hash);ASSERT_STR_EQUAL(hash,a.sha256);free(bytes);
    }
    free(expected);
    restore_configuration(old_cfg,old_ib);
  }
  PASS();
}


static void test_nz_issued_supply_correction(void) {
  TEST("NZ local full cancellation preserves original and archives the exact independent correction");
  database_t *old_cfg=g_ledger->cfg,*old_ib=g_ledger->ib;
  switch_configuration("nz-2026","nz-issued-correction.xml");
  snprintf(g_ledger->configuration,sizeof(g_ledger->configuration),"nz-2026");
  database_t *ib=g_ledger->ib,*cfg=g_ledger->cfg;
  db_counterparty_t buyer={0};
  snprintf(buyer.name,sizeof(buyer.name),"QA Example <Buyer>");
  snprintf(buyer.country_code,sizeof(buyer.country_code),"NZ");
  snprintf(buyer.vat_id,sizeof(buyer.vat_id),"888-888-888");
  snprintf(buyer.registration_kind,sizeof(buyer.registration_kind),"vat");
  snprintf(buyer.address,sizeof(buyer.address),"QA synthetic NZ address");
  const db_counterparty_t *party=(const void*)send_db_message(ib,dbInsert,TABLE_COUNTERPARTIES,&buyer);
  ASSERT_NOT_NULL(party);
  db_document_t draft={.doc_type_id=2,.counterparty_id=party->id};
  snprintf(draft.date,sizeof(draft.date),"2027-01-08");
  snprintf(draft.supply_date,sizeof(draft.supply_date),"%s",draft.date);
  snprintf(draft.tax_date,sizeof(draft.tax_date),"%s",draft.date);
  snprintf(draft.supply_kind,sizeof(draft.supply_kind),"nz_b2b_tsi");
  snprintf(draft.tax_scheme,sizeof(draft.tax_scheme),"ordinary");
  const db_document_t *source=(const void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&draft);
  ASSERT_NOT_NULL(source);int id=source->id;
  db_doc_line_t line={.document_id=id,.item_id=1,.vat_rate_id=1,.quantity=1,.price=1250};
  ASSERT_TRUE(send_db_message(ib,dbInsert,TABLE_DOC_LINES,&line));
  ASSERT_TRUE(ledger_post(ib,cfg,id));
  ASSERT_TRUE(send_db_message(ib,dbSave,0,NULL));
  db_issued_original_t note,prior;
  char error[1024]="";
  ASSERT_FALSE(ledger_nz_cancel_issued_supply(id,"2027-01-18","Cancellation <confirmed>",&note,error,sizeof(error)));
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",id),0);
  ASSERT(ledger_original_issue(id,3,&prior,error,sizeof(error)),error);
  int party_id=draft.counterparty_id;
  party=(const void*)send_db_message(ib,dbFind,TABLE_COUNTERPARTIES,(void*)(intptr_t)party_id);
  ASSERT_NOT_NULL(party);db_counterparty_t changed=*party;
  snprintf(changed.address,sizeof(changed.address),"Changed after issue");
  ASSERT_TRUE(send_db_message(ib,dbUpdate,TABLE_COUNTERPARTIES,&changed));
  ASSERT_FALSE(ledger_nz_cancel_issued_supply(id,"2027-01-18","Cancellation <confirmed>",&note,error,sizeof(error)));
  ASSERT(strstr(error,"source identity")!=NULL,error);
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",id),0);
  changed=buyer;changed.id=party_id;
  ASSERT_TRUE(send_db_message(ib,dbUpdate,TABLE_COUNTERPARTIES,&changed));
  ASSERT_FALSE(ledger_nz_cancel_issued_supply(id,"2026-12-31","Cancellation",&note,error,sizeof(error)));
  ASSERT_FALSE(ledger_nz_cancel_issued_supply(id,"2028-01-01","Cancellation",&note,error,sizeof(error)));
  ASSERT_FALSE(ledger_nz_cancel_issued_supply(id,"2027-01-18"," ",&note,error,sizeof(error)));
  const char *reason="Cancellation <confirmed>";
  // A persistence error may follow rename. Fence the owner until a fresh
  // open, even when the test fixture forces the known pre-rename error.
  char fence_book[sizeof(ib->source_path)];
  snprintf(fence_book,sizeof(fence_book),"%s",ib->source_path);
  ASSERT_TRUE(send_db_message(ib,dbSave,0,NULL));
  snprintf(ib->source_path,sizeof(ib->source_path),"./synthetic-nz-unlocked.xml");
  ASSERT_FALSE(ledger_nz_cancel_issued_supply(id,"2027-01-18",reason,&note,error,sizeof(error)));
  ASSERT(ib->read_only&&!ledger_nz_correction_available(),"unconfirmed save fences the owner");
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",id),0);
  ASSERT_FALSE(ledger_nz_cancel_issued_supply(id,"2027-01-18",reason,&note,error,sizeof(error)));
  destroy_database(ib);ib=g_ledger->ib=create_database_with_schema("ib","ledger_ib",ledger_local_book_schema(),fence_book);
  ASSERT_NOT_NULL(ib);register_database("ib",ib);ASSERT_TRUE(ledger_originals_validate(ib));
  ASSERT_FALSE(ib->read_only);
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",id),0);
  ASSERT(ledger_nz_cancel_issued_supply(id,"2027-01-18",reason,&note,error,sizeof(error)),error);
  ASSERT(note.document_id!=id&&note.id!=prior.id&&note.posting_revision_id!=prior.posting_revision_id,"independent correction identity");
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",id),1);
  source=(const void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)id);
  ASSERT(source&&source->posted&&source->amount_minor==125000&&source->vat_minor==18750&&source->total_minor==143750,"original accounting unchanged");
  db_issued_original_t again;
  ASSERT(ledger_nz_cancel_issued_supply(id,"2027-01-18",reason,&again,error,sizeof(error)),error);
  ASSERT_EQUAL(again.id,note.id);
  ASSERT_FALSE(ledger_nz_cancel_issued_supply(id,"2027-01-19",reason,&again,error,sizeof(error)));
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",id),1);
  char dir[128],file[256],reopened[256],book[512];
  ASSERT_TRUE(ledger_test_directory(dir,sizeof(dir)));
  snprintf(file,sizeof(file),"%s/supply-correction.html",dir);
  snprintf(reopened,sizeof(reopened),"%s/supply-correction-reopened.html",dir);
  ASSERT_TRUE(ledger_original_export(ib,note.id,file));
  ASSERT_FALSE(ledger_original_export(ib,note.id,file));
  ASSERT_TRUE(file_contains(file,"SUPPLY CORRECTION INFORMATION","2027-01-18"));
  ASSERT_TRUE(file_contains(file,source->number,"187.50"));
  ASSERT_TRUE(file_contains(file,"1250.00","1437.50"));
  ASSERT_TRUE(file_contains(file,"QA Example &lt;Buyer&gt;","Cancellation &lt;confirmed&gt;"));
  snprintf(book,sizeof(book),"%s",ib->source_path);
  destroy_database(ib);ib=g_ledger->ib=create_database_with_schema("ib","ledger_ib",ledger_local_book_schema(),book);
  ASSERT_NOT_NULL(ib);register_database("ib",ib);
  ASSERT_TRUE(ledger_originals_validate(ib));
  ASSERT_EQUAL(ledger_original_find(ib,note.document_id,&again),note.id);
  ASSERT_STR_EQUAL(again.sha256,note.sha256);
  ASSERT_TRUE(ledger_original_export(ib,note.id,reopened));
  size_t a_size=0,b_size=0;char *a=archive_read(file,&a_size),*b=archive_read(reopened,&b_size);
  ASSERT(a&&b&&a_size==b_size&&!memcmp(a,b,a_size),"correction bytes preserved across fresh open and export");
  free(a);free(b);
  ASSERT_EQUAL(ledger_original_find(ib,id,&again),prior.id);
  ASSERT_STR_EQUAL(again.sha256,prior.sha256);
  // A real partial bank receipt blocks the restricted unpaid cancellation,
  // even when an accounting reversal later clears that bank balance.
  source=(const void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&draft);
  ASSERT_NOT_NULL(source);int paid_sale=source->id;
  line.document_id=paid_sale;
  ASSERT_TRUE(send_db_message(ib,dbInsert,TABLE_DOC_LINES,&line));
  ASSERT_TRUE(ledger_post(ib,cfg,paid_sale));
  ASSERT(ledger_original_issue(paid_sale,3,&again,error,sizeof(error)),error);
  db_bank_account_t account={.organization_id=1};
  snprintf(account.number,sizeof(account.number),"QA-CANCEL-BANK");
  const db_bank_account_t *saved_account=(const void*)send_db_message(ib,dbInsert,TABLE_BANK_ACCOUNTS,&account);
  ASSERT_NOT_NULL(saved_account);
  db_document_t deposit={.doc_type_id=6,.counterparty_id=party_id,.bank_account_id=saved_account->id};
  snprintf(deposit.date,sizeof(deposit.date),"2027-01-12");
  snprintf(deposit.bank_transaction,sizeof(deposit.bank_transaction),"QA-CANCEL-RECEIPT");
  snprintf(deposit.bank_amount,sizeof(deposit.bank_amount),"25.00");
  const db_document_t *receipt=(const void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&deposit);
  ASSERT_NOT_NULL(receipt);int receipt_id=receipt->id;
  db_bank_allocation_t allocated={.document_id=receipt_id,.invoice_id=paid_sale};
  snprintf(allocated.amount,sizeof(allocated.amount),"25.00");
  ASSERT_TRUE(send_db_message(ib,dbInsert,TABLE_BANK_ALLOCATIONS,&allocated));
  ASSERT_TRUE(ledger_post(ib,cfg,receipt_id));
  ASSERT_FALSE(ledger_nz_cancel_issued_supply(paid_sale,"2027-01-18",reason,&again,error,sizeof(error)));
  ASSERT(strstr(error,"previously allocated")!=NULL,error);
  ASSERT_TRUE(ledger_reverse_posting(ib,cfg,receipt_id,"2027-01-19","QA bank correction"));
  ASSERT_FALSE(ledger_nz_cancel_issued_supply(paid_sale,"2027-01-20",reason,&again,error,sizeof(error)));
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",paid_sale),0);
  restore_configuration(old_cfg,old_ib);
  snprintf(g_ledger->configuration,sizeof(g_ledger->configuration),"ru-2026");
  PASS();
}

static void test_gb_issued_offset_credit(void) {
  TEST("GB local full unpaid offset issues a separate VAT credit note with original line and VAT amounts");
  database_t *old_cfg=g_ledger->cfg,*old_ib=g_ledger->ib;
  switch_configuration("gb-2026","gb-issued-offset-credit.xml");
  snprintf(g_ledger->configuration,sizeof(g_ledger->configuration),"gb-2026");
  database_t *ib=g_ledger->ib,*cfg=g_ledger->cfg;
  ASSERT_TRUE(ledger_gb_credit_available());
  ASSERT_FALSE(ledger_nz_correction_available());
  db_counterparty_t buyer={0};
  snprintf(buyer.name,sizeof(buyer.name),"QA Offset <Buyer>");
  snprintf(buyer.country_code,sizeof(buyer.country_code),"GB");
  snprintf(buyer.vat_id,sizeof(buyer.vat_id),"GB999999982");
  snprintf(buyer.registration_kind,sizeof(buyer.registration_kind),"vat");
  snprintf(buyer.address,sizeof(buyer.address),"QA synthetic GB address");
  const db_counterparty_t *party=(const void*)send_db_message(ib,dbInsert,TABLE_COUNTERPARTIES,&buyer);
  ASSERT_NOT_NULL(party);
  db_document_t draft={.doc_type_id=2,.counterparty_id=party->id};
  snprintf(draft.date,sizeof(draft.date),"2027-01-08");
  snprintf(draft.supply_date,sizeof(draft.supply_date),"%s",draft.date);
  snprintf(draft.tax_date,sizeof(draft.tax_date),"%s",draft.date);
  snprintf(draft.supply_kind,sizeof(draft.supply_kind),"services");
  snprintf(draft.tax_scheme,sizeof(draft.tax_scheme),"ordinary");
  const db_document_t *source=(const void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&draft);
  ASSERT_NOT_NULL(source);int id=source->id;
  db_doc_line_t line={.document_id=id,.item_id=1,.vat_rate_id=1,.quantity=10,.price=13.37};
  ASSERT_TRUE(send_db_message(ib,dbInsert,TABLE_DOC_LINES,&line));
  ASSERT_TRUE(ledger_post(ib,cfg,id));
  db_issued_original_t note,prior;
  char error[1024]="";
  const char *reason="Agreed offset <QA written reference>";
  ASSERT_FALSE(ledger_gb_issue_full_offset_credit(id,"2027-01-18",reason,&note,error,sizeof(error)));
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",id),0);
  ASSERT(ledger_original_issue(id,1,&prior,error,sizeof(error)),error);
  ASSERT_FALSE(ledger_nz_cancel_issued_supply(id,"2027-01-18",reason,&note,error,sizeof(error)));
  ASSERT_FALSE(ledger_gb_issue_full_offset_credit(id,"2026-12-31",reason,&note,error,sizeof(error)));
  ASSERT_FALSE(ledger_gb_issue_full_offset_credit(id,"2028-01-01",reason,&note,error,sizeof(error)));
  // A persistence error may follow rename. Fence the owner until a fresh
  // open, even when the test fixture forces the known pre-rename error.
  char fence_book[sizeof(ib->source_path)];
  snprintf(fence_book,sizeof(fence_book),"%s",ib->source_path);
  ASSERT_TRUE(send_db_message(ib,dbSave,0,NULL));
  snprintf(ib->source_path,sizeof(ib->source_path),"./synthetic-gb-unlocked.xml");
  ASSERT_FALSE(ledger_gb_issue_full_offset_credit(id,"2027-01-18",reason,&note,error,sizeof(error)));
  ASSERT(ib->read_only&&!ledger_gb_credit_available(),"unconfirmed save fences the owner");
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",id),0);
  ASSERT_FALSE(ledger_gb_issue_full_offset_credit(id,"2027-01-18",reason,&note,error,sizeof(error)));
  destroy_database(ib);ib=g_ledger->ib=create_database_with_schema("ib","ledger_ib",ledger_local_book_schema(),fence_book);
  ASSERT_NOT_NULL(ib);register_database("ib",ib);ASSERT_TRUE(ledger_originals_validate(ib));
  ASSERT_FALSE(ib->read_only);
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",id),0);
  ASSERT(ledger_gb_issue_full_offset_credit(id,"2027-01-18",reason,&note,error,sizeof(error)),error);
  ASSERT(note.document_id!=id&&note.id!=prior.id&&note.posting_revision_id!=prior.posting_revision_id,"independent credit-note identity");
  source=(const void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)id);
  ASSERT(source&&source->posted&&source->amount_minor==13370&&source->vat_minor==2674&&source->total_minor==16044,"original accounting unchanged");
  char source_number[64],dir[128],file[256],reopened[256],book[512];
  snprintf(source_number,sizeof(source_number),"%s",source->number);
  ASSERT_TRUE(ledger_test_directory(dir,sizeof(dir)));
  snprintf(file,sizeof(file),"%s/vat-credit-note.html",dir);
  snprintf(reopened,sizeof(reopened),"%s/vat-credit-note-reopened.html",dir);
  ASSERT_TRUE(ledger_original_export(ib,note.id,file));
  ASSERT_TRUE(file_contains(file,"VAT CREDIT NOTE",source_number));
  ASSERT_TRUE(file_contains(file,"2027-01-08","2027-01-18"));
  ASSERT_TRUE(file_contains(file,"133.70","26.74"));
  ASSERT_TRUE(file_contains(file,"VAT 20%","10.000 hour"));
  ASSERT_TRUE(file_contains(file,"QA Offset &lt;Buyer&gt;","Agreed offset &lt;QA written reference&gt;"));
  snprintf(book,sizeof(book),"%s",ib->source_path);
  destroy_database(ib);ib=g_ledger->ib=create_database_with_schema("ib","ledger_ib",ledger_local_book_schema(),book);
  ASSERT_NOT_NULL(ib);register_database("ib",ib);ASSERT_TRUE(ledger_originals_validate(ib));
  db_issued_original_t again;
  ASSERT(ledger_gb_issue_full_offset_credit(id,"2027-01-18",reason,&again,error,sizeof(error)),error);
  ASSERT_EQUAL(again.id,note.id);
  ASSERT_FALSE(ledger_gb_issue_full_offset_credit(id,"2027-01-19",reason,&again,error,sizeof(error)));
  ASSERT_TRUE(ledger_original_export(ib,note.id,reopened));
  size_t a_size=0,b_size=0;char *a=archive_read(file,&a_size),*b=archive_read(reopened,&b_size);
  ASSERT(a&&b&&a_size==b_size&&!memcmp(a,b,a_size),"byte-identical fresh reopen and reexport");
  free(a);free(b);
  ASSERT_EQUAL(ledger_original_find(ib,id,&again),prior.id);
  ASSERT_STR_EQUAL(again.sha256,prior.sha256);
  restore_configuration(old_cfg,old_ib);
  snprintf(g_ledger->configuration,sizeof(g_ledger->configuration),"ru-2026");
  PASS();
}

static void test_ie_issued_consultancy_credit(void) {
  TEST("IE local full management consultancy credit qualifies through the Revenue deadline and retains exact EUR/VAT");
  database_t *old_cfg=g_ledger->cfg,*old_ib=g_ledger->ib;
  switch_configuration("ie-2026","ie-issued-consultancy-credit.xml");
  snprintf(g_ledger->configuration,sizeof(g_ledger->configuration),"ie-2026");
  database_t *ib=g_ledger->ib,*cfg=g_ledger->cfg;
  ASSERT_TRUE(ledger_ie_credit_available());
  ASSERT_FALSE(ledger_nz_correction_available());
  db_counterparty_t buyer={0};
  snprintf(buyer.name,sizeof(buyer.name),"QA Consultancy <Buyer>");
  snprintf(buyer.country_code,sizeof(buyer.country_code),"IE");
  snprintf(buyer.vat_id,sizeof(buyer.vat_id),"IE9999998Y");
  snprintf(buyer.registration_kind,sizeof(buyer.registration_kind),"vat");
  snprintf(buyer.address,sizeof(buyer.address),"QA synthetic IE address");
  const db_counterparty_t *party=(const void*)send_db_message(ib,dbInsert,TABLE_COUNTERPARTIES,&buyer);
  ASSERT_NOT_NULL(party);
  db_document_t draft={.doc_type_id=2,.counterparty_id=party->id};
  snprintf(draft.date,sizeof(draft.date),"2027-01-08");
  snprintf(draft.supply_date,sizeof(draft.supply_date),"%s",draft.date);
  snprintf(draft.tax_date,sizeof(draft.tax_date),"%s",draft.date);
  snprintf(draft.supply_kind,sizeof(draft.supply_kind),"ie_mgmt");
  snprintf(draft.tax_scheme,sizeof(draft.tax_scheme),"ordinary");
  const db_document_t *source=(const void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&draft);
  ASSERT_NOT_NULL(source);int id=source->id;
  db_doc_line_t line={.document_id=id,.item_id=1,.vat_rate_id=1,.quantity=10,.price=13.37};
  ASSERT_TRUE(send_db_message(ib,dbInsert,TABLE_DOC_LINES,&line));
  ASSERT_TRUE(ledger_post(ib,cfg,id));
  db_issued_original_t note,prior;
  char error[1024]="";
  const char *reason="Agreed reduction <QA written reference>";
  ASSERT_FALSE(ledger_ie_issue_full_service_credit(id,"2027-02-15",reason,&note,error,sizeof(error)));
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",id),0);
  ASSERT(ledger_original_issue(id,1,&prior,error,sizeof(error)),error);
  ASSERT_FALSE(ledger_nz_cancel_issued_supply(id,"2027-02-15",reason,&note,error,sizeof(error)));
  ASSERT_FALSE(ledger_ie_issue_full_service_credit(id,"2026-12-31",reason,&note,error,sizeof(error)));
  ASSERT_FALSE(ledger_ie_issue_full_service_credit(id,"2028-01-01",reason,&note,error,sizeof(error)));
  ASSERT_FALSE(ledger_ie_issue_full_service_credit(id,"2027-02-16",reason,&note,error,sizeof(error)));
  ASSERT(strstr(error,"issue deadline")!=NULL,error);
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",id),0);
  ASSERT_TRUE(ledger_close_through(ib,"2027-01-31"));
  ASSERT_FALSE(ledger_ie_issue_full_service_credit(id,"2027-01-31",reason,&note,error,sizeof(error)));
  // A persistence error may follow rename. Fence the owner until a fresh
  // open, even when the test fixture forces the known pre-rename error.
  char fence_book[sizeof(ib->source_path)];
  snprintf(fence_book,sizeof(fence_book),"%s",ib->source_path);
  ASSERT_TRUE(send_db_message(ib,dbSave,0,NULL));
  snprintf(ib->source_path,sizeof(ib->source_path),"./synthetic-ie-unlocked.xml");
  ASSERT_FALSE(ledger_ie_issue_full_service_credit(id,"2027-02-15",reason,&note,error,sizeof(error)));
  ASSERT(ib->read_only&&!ledger_ie_credit_available(),"unconfirmed save fences the owner");
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",id),0);
  ASSERT_FALSE(ledger_ie_issue_full_service_credit(id,"2027-02-15",reason,&note,error,sizeof(error)));
  destroy_database(ib);ib=g_ledger->ib=create_database_with_schema("ib","ledger_ib",ledger_local_book_schema(),fence_book);
  ASSERT_NOT_NULL(ib);register_database("ib",ib);ASSERT_TRUE(ledger_originals_validate(ib));
  ASSERT_FALSE(ib->read_only);
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",id),0);
  ASSERT(ledger_ie_issue_full_service_credit(id,"2027-02-15",reason,&note,error,sizeof(error)),error);
  ASSERT(note.document_id!=id&&note.id!=prior.id&&note.posting_revision_id!=prior.posting_revision_id,"independent credit-note identity");
  source=(const void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)id);
  ASSERT(source&&source->posted&&source->amount_minor==13370&&source->vat_minor==3075&&source->total_minor==16445,"original accounting unchanged");
  char source_number[64],dir[128],file[256],reopened[256],book[512];
  snprintf(source_number,sizeof(source_number),"%s",source->number);
  ASSERT_TRUE(ledger_test_directory(dir,sizeof(dir)));
  snprintf(file,sizeof(file),"%s/vat-credit-note.html",dir);
  snprintf(reopened,sizeof(reopened),"%s/vat-credit-note-reopened.html",dir);
  ASSERT_TRUE(ledger_original_export(ib,note.id,file));
  ASSERT_TRUE(file_contains(file,"VAT CREDIT NOTE",source_number));
  ASSERT_TRUE(file_contains(file,"2027-01-08","2027-02-15"));
  ASSERT_TRUE(file_contains(file,"133.70","30.75"));
  ASSERT_TRUE(file_contains(file,"VAT 23%","10.000 hour"));
  ASSERT_TRUE(file_contains(file,"IE9999998Y","Amended consideration excluding VAT: 0.00 EUR"));
  ASSERT_TRUE(file_contains(file,"QA Consultancy &lt;Buyer&gt;","Agreed reduction &lt;QA written reference&gt;"));
  snprintf(book,sizeof(book),"%s",ib->source_path);
  destroy_database(ib);ib=g_ledger->ib=create_database_with_schema("ib","ledger_ib",ledger_local_book_schema(),book);
  ASSERT_NOT_NULL(ib);register_database("ib",ib);ASSERT_TRUE(ledger_originals_validate(ib));
  db_issued_original_t again;
  ASSERT(ledger_ie_issue_full_service_credit(id,"2027-02-15",reason,&again,error,sizeof(error)),error);
  ASSERT_EQUAL(again.id,note.id);
  ASSERT_FALSE(ledger_ie_issue_full_service_credit(id,"2027-02-16",reason,&again,error,sizeof(error)));
  ASSERT_TRUE(ledger_original_export(ib,note.id,reopened));
  size_t a_size=0,b_size=0;char *a=archive_read(file,&a_size),*b=archive_read(reopened,&b_size);
  ASSERT(a&&b&&a_size==b_size&&!memcmp(a,b,a_size),"byte-identical fresh reopen and reexport");
  free(a);free(b);
  ASSERT_EQUAL(ledger_original_find(ib,id,&again),prior.id);
  ASSERT_STR_EQUAL(again.sha256,prior.sha256);
  restore_configuration(old_cfg,old_ib);
  snprintf(g_ledger->configuration,sizeof(g_ledger->configuration),"ru-2026");
  PASS();
}


static void test_mt_issued_sequential_credit(void) {
  TEST("MT local credits preserve originals and journal numbers while reserving a separate durable sequence");
  database_t *old_cfg=g_ledger->cfg,*old_ib=g_ledger->ib;
  switch_configuration("mt-2026","mt-issued-sequential-credit.xml");
  snprintf(g_ledger->configuration,sizeof(g_ledger->configuration),"mt-2026");
  database_t *ib=g_ledger->ib,*cfg=g_ledger->cfg;
  ASSERT_TRUE(ledger_mt_credit_available());
  db_organization_t org=*(const db_organization_t*)send_db_message(ib,dbFind,TABLE_ORGANIZATIONS,(void*)(intptr_t)1);
  snprintf(org.vat_verified_on,sizeof(org.vat_verified_on),"2026-10-01");
  snprintf(org.vat_verification_reference,sizeof(org.vat_verification_reference),"Synthetic local evidence");
  ASSERT_TRUE(send_db_message(ib,dbUpdate,TABLE_ORGANIZATIONS,&org));
  db_counterparty_t buyer=*(const db_counterparty_t*)send_db_message(ib,dbFind,TABLE_COUNTERPARTIES,(void*)(intptr_t)1);
  snprintf(buyer.vat_id,sizeof(buyer.vat_id),"MT88888888");
  ASSERT_TRUE(send_db_message(ib,dbUpdate,TABLE_COUNTERPARTIES,&buyer));
  db_item_t service=*(const db_item_t*)send_db_message(ib,dbFind,TABLE_ITEMS,(void*)(intptr_t)1);
  snprintf(service.name,sizeof(service.name),"Hourly on-site software support");
  ASSERT_TRUE(send_db_message(ib,dbUpdate,TABLE_ITEMS,&service));

  char error[1024]="",book[512],dir[128],file[256],reopened[256];
  snprintf(book,sizeof(book),"%s",ib->source_path);
  const char *reason="Agreed reduction <QA contract evidence>";
  int ids[3];
  db_issued_original_t originals[3],notes[3],again;
  for(int i=0;i<3;i++){
    db_document_t draft={.doc_type_id=2,.counterparty_id=buyer.id};
    snprintf(draft.date,sizeof(draft.date),"2027-01-08");
    snprintf(draft.supply_date,sizeof(draft.supply_date),"%s",draft.date);
    snprintf(draft.tax_date,sizeof(draft.tax_date),"%s",draft.date);
    snprintf(draft.supply_kind,sizeof(draft.supply_kind),"mt_it_support");
    snprintf(draft.tax_scheme,sizeof(draft.tax_scheme),"ordinary");
    const db_document_t *source=(const void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&draft);
    ASSERT_NOT_NULL(source); ids[i]=source->id;
    db_doc_line_t line={.document_id=ids[i],.item_id=1,.vat_rate_id=1,.quantity=10,.price=13.37};
    ASSERT_TRUE(send_db_message(ib,dbInsert,TABLE_DOC_LINES,&line));
    ASSERT_TRUE(ledger_post(ib,cfg,ids[i]));
    ASSERT_FALSE(ledger_mt_issue_full_service_credit(ids[i],"2027-01-19",reason,&again,error,sizeof(error)));
    ASSERT(ledger_original_issue(ids[i],1,&originals[i],error,sizeof(error)),error);
  }
  database_t *other=create_database_with_schema("mt-second-writer","ledger_ib",ledger_local_book_schema(),book);
  ASSERT(!other||other->open_failed,"second application writer cannot allocate this series");
  if(other)destroy_database(other);
  register_database("ib",ib);

  db_document_t operation={.doc_type_id=5};
  snprintf(operation.date,sizeof(operation.date),"2027-01-09");
  const db_document_t *normal=(const void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&operation);
  ASSERT_NOT_NULL(normal);int normal_id=normal->id;
  ASSERT_TRUE(ledger_number_document(ib,cfg,normal_id));
  normal=(const void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)normal_id);
  ASSERT_STR_EQUAL(normal->number,"JRN-0001");

  ASSERT(ledger_mt_issue_full_service_credit(ids[0],"2027-01-19",reason,&notes[0],error,sizeof(error)),error);
  ASSERT_STR_EQUAL(notes[0].document_number,"MT-CN-000001");
  // The actual correction has the correct operation type and exact evidence,
  // but generic rendering must never recreate it outside explicit issuance.
  const db_document_t *correction=(const void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)notes[0].document_id);
  ASSERT_NOT_NULL(correction);
  char *generic=NULL,generic_name[256],generic_sha[65];size_t generic_size=0;
  ASSERT_FALSE(ledger_render_original(correction,3,&generic,&generic_size,generic_name,generic_sha,error,sizeof(error)));
  ASSERT(!generic&&!generic_size&&strstr(error,"Use the explicit local credit-note workflow"),"explicit MT refusal, no generic rendered bytes");

  ASSERT(ledger_mt_issue_full_service_credit(ids[0],"2027-01-19",reason,&again,error,sizeof(error)),error);
  ASSERT_EQUAL(again.id,notes[0].id);
  ASSERT_FALSE(ledger_mt_issue_full_service_credit(ids[0],"2027-01-20",reason,&again,error,sizeof(error)));
  ASSERT_FALSE(ledger_mt_issue_full_service_credit(ids[1],"2027-01-18",reason,&again,error,sizeof(error)));
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",ids[1]),0);
  snprintf(operation.number,sizeof(operation.number),"MT-CN-000002");
  const db_document_t *collision=(const void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&operation);
  ASSERT_NOT_NULL(collision); int collision_id=collision->id;
  ASSERT_FALSE(ledger_mt_issue_full_service_credit(ids[1],"2027-01-20",reason,&again,error,sizeof(error)));
  ASSERT_TRUE(send_db_message(ib,dbDelete,TABLE_DOCUMENTS,(void*)(intptr_t)collision_id));
  operation.number[0]=0;
  normal=(const void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&operation);
  ASSERT_NOT_NULL(normal);normal_id=normal->id;
  ASSERT_TRUE(ledger_number_document(ib,cfg,normal_id));
  normal=(const void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)normal_id);
  ASSERT_STR_EQUAL(normal->number,"JRN-0002");
  ASSERT(ledger_mt_issue_full_service_credit(ids[1],"2027-01-20",reason,&notes[1],error,sizeof(error)),error);
  ASSERT_STR_EQUAL(notes[1].document_number,"MT-CN-000002");

  // Unconfirmed persistence is not an issued document and must force a fresh
  // open before any other save could overwrite the unknown disk generation.
  snprintf(ib->source_path,sizeof(ib->source_path),"./synthetic-unlocked-destination.xml");
  ASSERT_FALSE(ledger_mt_issue_full_service_credit(ids[2],"2027-01-21",reason,&again,error,sizeof(error)));
  ASSERT(ib->read_only&&!ledger_mt_credit_available(),"no further writes until a fresh owner open");
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",ids[2]),0);
  destroy_database(ib);ib=g_ledger->ib=create_database_with_schema("ib","ledger_ib",ledger_local_book_schema(),book);
  ASSERT_NOT_NULL(ib);register_database("ib",ib);ASSERT_TRUE(ledger_originals_validate(ib));
  ASSERT(ledger_mt_issue_full_service_credit(ids[2],"2027-01-21",reason,&notes[2],error,sizeof(error)),error);
  ASSERT_STR_EQUAL(notes[2].document_number,"MT-CN-000003");
  ASSERT_TRUE(ledger_test_directory(dir,sizeof(dir)));
  snprintf(file,sizeof(file),"%s/credit-note.html",dir);
  snprintf(reopened,sizeof(reopened),"%s/credit-note-reopened.html",dir);
  ASSERT_TRUE(ledger_original_export(ib,notes[2].id,file));
  ASSERT_FALSE(ledger_original_export(ib,notes[2].id,file));
  ASSERT_TRUE(file_contains(file,"MT-CN-000003",originals[2].document_number));
  ASSERT_TRUE(file_contains(file,"VAT 18%","10.000 hour"));
  ASSERT_TRUE(file_contains(file,"133.70","24.07"));
  ASSERT_TRUE(file_contains(file,"157.77","2027-01-21"));
  ASSERT_TRUE(file_contains(file,"MT88888888","Agreed reduction &lt;QA contract evidence&gt;"));
  destroy_database(ib);ib=g_ledger->ib=create_database_with_schema("ib","ledger_ib",ledger_local_book_schema(),book);
  ASSERT_NOT_NULL(ib);register_database("ib",ib);ASSERT_TRUE(ledger_originals_validate(ib));
  ASSERT_TRUE(ledger_original_export(ib,notes[2].id,reopened));
  size_t a_size=0,b_size=0;char *a=archive_read(file,&a_size),*b=archive_read(reopened,&b_size);
  ASSERT(a&&b&&a_size==b_size&&!memcmp(a,b,a_size),"byte-identical fresh reopen and reexport");
  free(a);free(b);
  for(int i=0;i<3;i++){
    ASSERT_EQUAL(ledger_original_find(ib,ids[i],&again),originals[i].id);
    ASSERT_STR_EQUAL(again.sha256,originals[i].sha256);
    ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",ids[i]),1);
    result_node_t *entries=(void*)send_db_message(ib,dbFetch,MAKEDWORD(TABLE_ENTRIES,ledger_field(ib,TABLE_ENTRIES,"document_id")),(void*)(intptr_t)notes[i].document_id);
    int exact=0;
    for(result_node_t *n=entries;n;n=n->next){
      const db_entry_t *e=*(db_entry_t**)n->data;
      if(e->exact_money&&e->credit_id==2&&((e->debit_id==7&&e->amount_minor==13370)||(e->debit_id==5&&e->amount_minor==2407)))exact++;
    }
    free_result_list(entries);
    ASSERT_EQUAL(exact,2);
  }
  restore_configuration(old_cfg,old_ib);
  snprintf(g_ledger->configuration,sizeof(g_ledger->configuration),"ru-2026");
  PASS();
}

static void test_de_preview_structured_credit(void) {
  TEST("DE CreditNote: read-only candidate first; actual 381 issue, exact saved inverse, distinct number and fresh reopen");
  database_t *old_cfg=g_ledger->cfg,*old_ib=g_ledger->ib;
  switch_configuration("de-2026","de-structured-credit-preview.xml");
  snprintf(g_ledger->configuration,sizeof(g_ledger->configuration),"de-2026");
  database_t *ib=g_ledger->ib,*cfg=g_ledger->cfg;
  db_document_t draft={.doc_type_id=2,.counterparty_id=1};
  snprintf(draft.date,sizeof(draft.date),"2027-01-08");
  snprintf(draft.supply_date,sizeof(draft.supply_date),"%s",draft.date);
  snprintf(draft.tax_date,sizeof(draft.tax_date),"%s",draft.date);
  snprintf(draft.due_date,sizeof(draft.due_date),"2027-01-22");
  snprintf(draft.supply_kind,sizeof(draft.supply_kind),"services");
  snprintf(draft.tax_scheme,sizeof(draft.tax_scheme),"ordinary");
  const db_document_t *source=(const void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&draft);
  ASSERT_NOT_NULL(source);int id=source->id;
  db_item_t service={.unit_id=4,.vat_rate_id=1};
  snprintf(service.name,sizeof(service.name),"SYNTHETIC hourly consultancy");
  snprintf(service.kind,sizeof(service.kind),"service");
  const db_item_t *item=(const void*)send_db_message(ib,dbInsert,TABLE_ITEMS,&service);
  ASSERT_NOT_NULL(item);
  db_doc_line_t line={.document_id=id,.item_id=item->id,.vat_rate_id=1,.quantity=20,.price=13.37};
  ASSERT_TRUE(send_db_message(ib,dbInsert,TABLE_DOC_LINES,&line));
  ASSERT_TRUE(ledger_post(ib,cfg,id));
  char error[1024]="",*bytes=NULL,number[64],book[512];
  size_t len=0,before_size=0,after_size=0;
  const char *reason="Aufhebung <Vertrag> & Vereinbarung";
  ASSERT_FALSE(ledger_de_credit_candidate(id,"SYNTHETIC-DE-381-01","2027-01-18",reason,&bytes,&len,error,sizeof(error)));
  ASSERT(bytes==NULL&&len==0,"missing original cannot output");
  db_issued_original_t saved,again;
  ASSERT(ledger_original_issue(id,9,&saved,error,sizeof(error)),error);
  snprintf(number,sizeof(number),"%s",saved.document_number);
  snprintf(book,sizeof(book),"%s",ib->source_path);
  char *before=archive_read(book,&before_size);
  ASSERT_NOT_NULL(before);
  ASSERT_FALSE(ledger_de_credit_candidate(id,number,"2027-01-18",reason,&bytes,&len,error,sizeof(error)));
  ASSERT_FALSE(ledger_de_credit_candidate(id,"SYNTHETIC-DE-381-01","2028-01-01",reason,&bytes,&len,error,sizeof(error)));
  ASSERT_FALSE(ledger_de_credit_candidate(id,"SYNTHETIC-DE-381-01","2027-01-07",reason,&bytes,&len,error,sizeof(error)));
  ASSERT(ledger_de_credit_candidate(id,"SYNTHETIC-DE-381-01","2027-01-18",reason,&bytes,&len,error,sizeof(error)),error);
  ASSERT(bytes&&len==strlen(bytes),"UTF-8 candidate bytes");
  ASSERT(strstr(bytes,"CreditNote-2")&&strstr(bytes,"<cbc:CreditNoteTypeCode>381")&&strstr(bytes,"<cac:BillingReference>"),"structured credit profile");
  ASSERT(strstr(bytes,number)&&strstr(bytes,"2027-01-08")&&strstr(bytes,"2027-01-18"),"original invoice and independent issue date");
  ASSERT(strstr(bytes,"267.40")&&strstr(bytes,"50.81")&&strstr(bytes,"318.21"),"exact amount from immutable source");
  ASSERT(strstr(bytes,"Aufhebung &lt;Vertrag&gt; &amp; Vereinbarung")&&!strstr(bytes,"DueDate"),"XML-escaped reason; invoice-only DueDate omitted");
  ASSERT_EQUAL(ledger_original_find(ib,id,&again),saved.id);
  ASSERT_STR_EQUAL(again.sha256,saved.sha256);
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",id),0);
  char *after=archive_read(book,&after_size);
  ASSERT(after&&before_size==after_size&&!memcmp(before,after,after_size),"read-only candidate leaves persisted book unchanged");
  free(before);free(after);
  free(bytes);
  const char *reduction_date="2027-01-18";
  db_issued_original_t note;
  ASSERT_TRUE(ledger_de_credit_available());

  db_document_t conflict={.doc_type_id=7};
  snprintf(conflict.date,sizeof(conflict.date),"2027-01-18");
  snprintf(conflict.number,sizeof(conflict.number),"DE-CN-000001");
  const db_document_t *taken=(const void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&conflict);
  ASSERT_NOT_NULL(taken);
  int taken_id=taken->id;
  ASSERT_FALSE(ledger_de_issue_full_service_credit(id,reduction_date,reason,&note,error,sizeof(error)));
  ASSERT_TRUE(send_db_message(ib,dbDelete,TABLE_DOCUMENTS,(void*)(intptr_t)taken_id));
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",id),0);

  // The number and accounting inverse are staged but not consumed if save
  // is unconfirmed. Reopen is mandatory to reconcile an unknown disk outcome.
  snprintf(ib->source_path,sizeof(ib->source_path),"./synthetic-de-unlocked.xml");
  ASSERT_FALSE(ledger_de_issue_full_service_credit(id,reduction_date,reason,&note,error,sizeof(error)));
  ASSERT_TRUE(ib->read_only);
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",id),0);
  destroy_database(ib);ib=g_ledger->ib=create_database_with_schema("ib","ledger_ib",ledger_local_book_schema(),book);
  ASSERT_NOT_NULL(ib);register_database("ib",ib);ASSERT_TRUE(ledger_originals_validate(ib));
  ASSERT(ledger_de_issue_full_service_credit(id,reduction_date,reason,&note,error,sizeof(error)),error);
  ASSERT_STR_EQUAL(note.document_number,"DE-CN-000001");
  ASSERT_STR_EQUAL(note.filename,"DE-CN-000001-credit-note-ubl.xml");
  ASSERT(ledger_de_issue_full_service_credit(id,reduction_date,reason,&again,error,sizeof(error)),error);
  ASSERT_EQUAL(note.id,again.id);
  ASSERT_FALSE(ledger_de_issue_full_service_credit(id,"2027-01-19",reason,&again,error,sizeof(error)));
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",id),1);
  result_node_t *entries=(void*)send_db_message(ib,dbFetch,MAKEDWORD(TABLE_ENTRIES,ledger_field(ib,TABLE_ENTRIES,"document_id")),(void*)(intptr_t)note.document_id);
  int exact=0;
  for(result_node_t *n=entries;n;n=n->next){
    const db_entry_t *e=*(db_entry_t**)n->data;
    if(e->exact_money&&e->credit_id==9&&((e->debit_id==32&&e->amount_minor==26740)||(e->debit_id==17&&e->amount_minor==5081)))exact++;
  }
  free_result_list(entries);ASSERT_EQUAL(exact,2);
  destroy_database(ib);ib=g_ledger->ib=create_database_with_schema("ib","ledger_ib",ledger_local_book_schema(),book);
  ASSERT_NOT_NULL(ib);register_database("ib",ib);ASSERT_TRUE(ledger_originals_validate(ib));
  ASSERT_EQUAL(ledger_original_find(ib,id,&again),saved.id);
  ASSERT_STR_EQUAL(again.sha256,saved.sha256);
  ASSERT_EQUAL(ledger_original_find(ib,note.document_id,&again),note.id);
  ASSERT_STR_EQUAL(again.sha256,note.sha256);

  // A second independent invoice must use the next legal number after reopen.
  source=(const void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&draft);
  ASSERT_NOT_NULL(source);int second=source->id;
  line.document_id=second;
  ASSERT_TRUE(send_db_message(ib,dbInsert,TABLE_DOC_LINES,&line));
  ASSERT_TRUE(ledger_post(ib,cfg,second));
  ASSERT(ledger_original_issue(second,9,&again,error,sizeof(error)),error);
  ASSERT_FALSE(ledger_de_issue_full_service_credit(second,"2027-01-17",reason,&again,error,sizeof(error)));
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",second),0);
  ASSERT(ledger_de_issue_full_service_credit(second,"2027-01-22",reason,&again,error,sizeof(error)),error);
  ASSERT_STR_EQUAL(again.document_number,"DE-CN-000002");
  ASSERT(again.id!=note.id,"distinct credit-note archive identities");

  // A true historical allocation remains a stop even after its accounting
  // reversal returns outstanding cash to zero.
  source=(const void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&draft);
  ASSERT_NOT_NULL(source);int paid_invoice=source->id;
  line.document_id=paid_invoice;
  ASSERT_TRUE(send_db_message(ib,dbInsert,TABLE_DOC_LINES,&line));
  ASSERT_TRUE(ledger_post(ib,cfg,paid_invoice));
  ASSERT(ledger_original_issue(paid_invoice,9,&again,error,sizeof(error)),error);
  db_bank_account_t bank={.organization_id=1};
  snprintf(bank.number,sizeof(bank.number),"SYNTHETIC-CREDIT-ACCOUNT");
  const db_bank_account_t *account=(const void*)send_db_message(ib,dbInsert,TABLE_BANK_ACCOUNTS,&bank);
  ASSERT_NOT_NULL(account);
  db_document_t receipt={.doc_type_id=15,.counterparty_id=1,.bank_account_id=account->id};
  snprintf(receipt.date,sizeof(receipt.date),"2027-01-23");
  snprintf(receipt.bank_transaction,sizeof(receipt.bank_transaction),"QA-CREDIT-ALLOCATED");
  snprintf(receipt.bank_amount,sizeof(receipt.bank_amount),"10.00");
  const db_document_t *bank_doc=(const void*)send_db_message(ib,dbInsert,TABLE_DOCUMENTS,&receipt);
  ASSERT_NOT_NULL(bank_doc);int bank_id=bank_doc->id;
  db_bank_allocation_t allocated={.document_id=bank_id,.invoice_id=paid_invoice};
  snprintf(allocated.amount,sizeof(allocated.amount),"10.00");
  ASSERT_TRUE(send_db_message(ib,dbInsert,TABLE_BANK_ALLOCATIONS,&allocated));
  ASSERT_TRUE(ledger_post(ib,cfg,bank_id));
  ASSERT_FALSE(ledger_de_issue_full_service_credit(paid_invoice,"2027-01-24",reason,&again,error,sizeof(error)));
  ASSERT(strstr(error,"payment history")!=NULL,error);
  ASSERT_TRUE(ledger_reverse_posting(ib,cfg,bank_id,"2027-01-25","Synthetic bank correction"));
  double due=0,paid=0;
  ASSERT_TRUE(ledger_document_settlement(ib,cfg,paid_invoice,&due,&paid));
  ASSERT(due==318.21&&paid==0,"actual linked bank reversal restores the full outstanding invoice");
  ASSERT_FALSE(ledger_de_issue_full_service_credit(paid_invoice,"2027-01-26",reason,&again,error,sizeof(error)));
  ASSERT(strstr(error,"payment history")!=NULL,error);
  ASSERT_EQUAL(ledger_count_references(ib,TABLE_REVERSAL_LINKS,"original_id",paid_invoice),0);

  // Independent validators receive actual archive bytes after a fresh open.
  const char *export_source=getenv("LEDGER_QA_DE_CREDIT_SOURCE_XML");
  if(export_source)ASSERT_TRUE(ledger_original_export(ib,saved.id,export_source));
  const char *export=getenv("LEDGER_QA_DE_CREDIT_XML");
  if(export){
    ASSERT_TRUE(ledger_original_export(ib,note.id,export));
    ASSERT_FALSE(ledger_original_export(ib,note.id,export));
  }
  restore_configuration(old_cfg,old_ib);
  snprintf(g_ledger->configuration,sizeof(g_ledger->configuration),"ru-2026");
  PASS();
}

int main(int argc, char **argv) {
  (void)argc; (void)argv;
  TEST_START("Ledger");
  setup();
  test_april_demo("ru-2026");
  test_april_demo("de-2026");
  test_configuration_loads();
  test_joins_cross_databases();
  test_posting_rules();
  test_cost_of_sales();
  test_turnover_filters();
  test_settlement();
  test_payroll();
  test_polymorphic_analytics();
  test_fixed_assets();
  test_currency();
  test_month_closing();
  test_cash_book();
  test_unpost_and_trial_balance();
  test_period_reports();
  test_manual_operation();
  test_transient_tables();
  test_numbering_and_delete();
  test_record_lifecycle();
  test_save_and_reload();
  test_vat_half_cent();
  test_print_forms();
  test_generated_bindings();
  test_russian_catalogs();
  test_import_review_contract();
  test_import_enterprisedata();
  test_import_1cd_catalog();
  test_import_external_1cd_catalog();
  test_infobase_extensions();
  test_import_stage_chart();
  test_import_stage_catalogs();
  test_import_stage_documents();
  test_import_stage_reports();
  test_import_stage_snapshot();
  test_import_document_types();
  test_import_external_stage();
  test_import_digest();
  test_import_integrity();
  test_german_configuration();
  test_ru_2026();
  test_de_2026();
  test_scripted_rules();
  test_posting_rollback();
  test_closed_period();
  test_corrupt_period_lock();
  test_infobase_migration();
  test_retired_document_ids();
  test_reversal();
  test_extended_entry_analytics();
  test_contract_bank_warehouse_catalogs();
  test_legacy_configuration_analytics();
  test_ru_2026_second_analytics();
  test_subconto2_3_posting();
  test_posted_recalc_boundary();
  test_posted_payroll_preview_guard();
  test_reversal_protection();
  test_service();
  test_service_amount_storage_probe();
  test_exact_correction_countries();
  test_reversal_stock_value();
  test_local_exact_trade();
  test_english_configurations();
  test_invoice_requirements();
  test_configuration_integrity();
  test_import_stage_payroll();
  test_import_stage_assets();
  test_import_stage_attachments();
  test_import_stage_vat_books();
  test_incomplete_legacy_goods();
  test_issued_originals();
  test_de_preview_structured_credit();
  test_nz_issued_supply_correction();
  test_gb_issued_offset_credit();
  test_ie_issued_consultancy_credit();
  test_mt_issued_sequential_credit();
  destroy_database(g_ledger->ib);
  destroy_database(g_ledger->cfg);
  ledger_script_close();
  TEST_END();
}
