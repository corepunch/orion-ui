// A VAT register is not a classification of who owes whom. In particular a
// supplier return can appear in the sales book but remains a supplier movement.
#include "test_framework.h"
#include "apps/ledger/ledger.h"
#include "apps/ledger/tests/test_databases.h"
#include <math.h>

#define SETTLEMENT_CFG "apps/ledger/share/configurations/ru-2026"
static ledger_t settlement_ledger;

static double settlement_card(const char *kind) {
  double amount = 0;
  result_node_t *rows = (void *)send_db_message(g_ledger->ib, dbFetch, MAKEDWORD(TABLE_HOME_ROWS, 0), NULL);
  for (result_node_t *row = rows; row; row = row->next) {
    const db_home_row_t *entry = *(db_home_row_t **)row->data;
    if (entry->card == 3 && !strcmp(entry->kind, kind)) amount += entry->amount;
  }
  free_result_list(rows);
  return amount;
}

static bool settlement_amount(const char *kind, double expected) {
  return fabs(settlement_card(kind) - expected) < .005;
}

static int settlement_post(const char *code, int party, double total, int item, double price, int vat, const char *date) {
  int field = ledger_field(g_ledger->cfg, TABLE_DOC_TYPES, "code");
  const db_doc_type_t *type = (void *)send_db_message(g_ledger->cfg, dbFind, MAKEDWORD(TABLE_DOC_TYPES, field), (void *)code);
  if (!type) return 0;
  db_document_t blank = { .doc_type_id = type->id, .counterparty_id = party, .total = total };
  snprintf(blank.date, sizeof(blank.date), "%s", date);
  const db_document_t *doc = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_DOCUMENTS, &blank);
  if (!doc) return 0;
  int id = doc->id;
  if (item) {
    db_doc_line_t line = { .document_id = id, .item_id = item, .quantity = 1, .price = price, .vat_rate_id = vat };
    if (!send_db_message(g_ledger->ib, dbInsert, TABLE_DOC_LINES, &line)) return 0;
  }
  return ledger_post(g_ledger->ib, g_ledger->cfg, id) ? id : 0;
}

static void settlement_refresh(void) {
  db_report_setting_t *rs = ledger_report_settings(g_ledger->ib, g_ledger->cfg);
  snprintf(rs->date_to, sizeof(rs->date_to), "2026-04-30");
  ledger_build_reports(g_ledger->ib, g_ledger->cfg);
}

static void test_home_settlement_classification(void) {
  TEST("Home: ordinary receivables and payables, both return directions, customer and supplier advances");
  DB_CLASS(db_schema_xml); DB_CLASS(ledger_ib);
  g_ledger = &settlement_ledger;
  g_ledger->cfg = ledger_test_writable_seed("cfg", "db_schema_xml", &ledger_cfg_schema, SETTLEMENT_CFG "/configuration.lua");
  g_ledger->ib = ledger_test_infobase(SETTLEMENT_CFG "/demo.xml");
  register_database("cfg", g_ledger->cfg); register_database("ib", g_ledger->ib);
  ledger_script_open(SETTLEMENT_CFG, "build");
  ledger_repost_all(g_ledger->ib, g_ledger->cfg);
  settlement_refresh();
  // Paid sale and receipt cancel their original settlement balances. Equipment
  // and services remain payable, while an unrelated customer prepaid 600,000.
  ASSERT(settlement_amount("payable", 73200 + 73200) && settlement_amount("advance", 600000) &&
         settlement_amount("receivable", 0) && settlement_amount("advance_paid", 0), "supplier debt must not appear as a customer prepayment");
  // A supplier return is recorded in the SALES book, despite reducing debt
  // to the supplier. Use the actual configured return type and its VAT side.
  ASSERT_TRUE(settlement_post("return_to_supplier", 1, 0, 1, 450, 1, "2026-04-02"));
  settlement_refresh();
  ASSERT(settlement_amount("payable", 73200 + 73200 - 450 * 1.22) && settlement_amount("advance", 600000),
         "supplier return reduces that payable, not customer advances");
  // Return a fully-paid item from the original buyer. Its return document
  // recognizes the refund liability; the separate VAT adjustment is not posted here.
  ASSERT_TRUE(settlement_post("return_from_customer", 3, 0, 4, 1900, 4, "2026-04-03"));
  settlement_refresh();
  ASSERT(settlement_amount("advance", 600000 + 1900) && settlement_amount("payable", 73200 + 73200 - 549),
         "customer return creates a customer credit without changing the supplier side");
  // Overpay one supplier by 1,000 after netting the returned goods. The other
  // supplier's debt remains a payable; report the credit as an advance paid.
  ASSERT_TRUE(settlement_post("bank_out", 1, 73200 - 549 + 1000, 0, 0, 0, "2026-04-04"));
  settlement_refresh();
  ASSERT(settlement_amount("advance_paid", 1000) && settlement_amount("payable", 73200) &&
         settlement_amount("advance", 601900), "supplier prepayment and supplier debt are separate from customer credits");
  // An ordinary unpaid exact-money invoice is a receivable, even when the
  // same counterparty already has a credit from a return. Use isolated stock.
  db_item_t product = { .unit_id = 1, .vat_rate_id = 1, .price = 2000, .name = "Settlement test item" };
  const db_item_t *item = (void *)send_db_message(g_ledger->ib, dbInsert, TABLE_ITEMS, &product);
  ASSERT_NOT_NULL(item); int item_id = item->id;
  ASSERT_TRUE(settlement_post("receipt", 1, 0, item_id, 100, 1, "2026-04-05"));
  ASSERT_TRUE(settlement_post("sale", 3, 0, item_id, 2000, 1, "2026-04-06"));
  settlement_refresh();
  ASSERT(settlement_amount("receivable", 2440 - 1900) && settlement_amount("advance", 600000) &&
         settlement_amount("advance_paid", 1000 - 122) && settlement_amount("payable", 73200),
         "ordinary sale offsets that buyer's credit and purchase offsets a supplier prepayment");
  destroy_database(g_ledger->ib); destroy_database(g_ledger->cfg); ledger_script_close();
  PASS();
}

int main(void) {
  TEST_START("Ledger Home settlements");
  test_home_settlement_classification();
  TEST_END();
}
