// Native stock operations share the same transaction and sale posting that
// the document UI and trusted Ledger automation use.
#include "test_framework.h"
#include "apps/ledger/ledger.h"
#include "apps/ledger/tests/test_databases.h"

#define STOCK_CFG "apps/ledger/share/configurations/ru-2026"
static ledger_t stock_ledger;

static void stock_setup(void) {
  DB_CLASS(db_schema_xml);
  DB_CLASS(ledger_ib);
  g_ledger = &stock_ledger;
  stock_ledger.cfg = ledger_test_writable_seed("cfg", "db_schema_xml", &ledger_cfg_schema, STOCK_CFG "/configuration.lua");
  stock_ledger.ib = ledger_test_infobase(STOCK_CFG "/demo.xml");
  register_database("cfg", stock_ledger.cfg);
  register_database("ib", stock_ledger.ib);
  ledger_script_open(STOCK_CFG, "build");
}

static int stock_trade(database_t *ib, int type, int warehouse, int item, double quantity, const char *date) {
  db_document_t doc = { .doc_type_id = type, .warehouse_id = warehouse, .counterparty_id = 1 };
  snprintf(doc.date, sizeof(doc.date), "%s", date);
  const db_document_t *inserted = (const void *)send_db_message(ib, dbInsert, TABLE_DOCUMENTS, &doc);
  if (!inserted) return 0;
  int id = inserted->id;
  db_doc_line_t line = { .document_id = id, .item_id = item, .quantity = quantity, .price = 10.0 };
  return send_db_message(ib, dbInsert, TABLE_DOC_LINES, &line) ? id : 0;
}

static bool stock_equals(database_t *ib, database_t *cfg, int item, int warehouse, int64_t on_hand, int64_t reserved) {
  ledger_stock_t value;
  return ledger_stock_balance(ib, cfg, item, warehouse, &value) && value.on_hand == on_hand &&
    value.reserved == reserved && value.available == on_hand - reserved;
}

static int stock_rows(database_t *ib, int table) {
  result_node_t *of = (void *)send_db_message(ib, dbFetch, table, NULL);
  int count = count_result_list(of);
  free_result_list(of);
  return count;
}

static void test_stock_lifecycle(void) {
  TEST("named warehouse: exact balances, competing orders, transfer/reversal, fulfillment, reopen");
  database_t *ib = stock_ledger.ib, *cfg = stock_ledger.cfg;
  db_item_t item = { .name = "Test inventory item" };
  db_warehouse_t first = { .name = "First" }, second = { .name = "Second" };
  const db_item_t *added_item = (void *)send_db_message(ib, dbInsert, TABLE_ITEMS, &item);
  const db_warehouse_t *added_first = (void *)send_db_message(ib, dbInsert, TABLE_WAREHOUSES, &first);
  const db_warehouse_t *added_second = (void *)send_db_message(ib, dbInsert, TABLE_WAREHOUSES, &second);
  ASSERT(added_item && added_first && added_second, "fixture catalog rows added");
  int sku = added_item->id, a = added_first->id, b = added_second->id;
  int receipt = stock_trade(ib, 1, a, sku, 10, "2027-01-03");
  ASSERT(receipt > 0 && ledger_post(ib, cfg, receipt), "named receipt posts");
  ASSERT_TRUE(stock_equals(ib, cfg, sku, a, 10000, 0));
  ASSERT_TRUE(stock_equals(ib, cfg, sku, b, 0, 0));
  ASSERT_TRUE(stock_equals(ib, cfg, sku, 0, 0, 0));

  int hold = ledger_stock_reserve(ib, cfg, "marketplace/order-1/item-1", sku, a, 6000);
  ASSERT(hold > 0, "marketplace order holds six");
  ASSERT_EQUAL(hold, ledger_stock_reserve(ib, cfg, "marketplace/order-1/item-1", sku, a, 6000));
  ASSERT_FALSE(ledger_stock_reserve(ib, cfg, "marketplace/order-1/item-1", sku, a, 2000));
  ASSERT_FALSE(ledger_stock_reserve(ib, cfg, "workshop/work-2/item-1", sku, a, 5000));
  ASSERT_FALSE(ledger_stock_transfer(ib, cfg, "transfer-overavailable", sku, a, b, 5000));
  ASSERT_TRUE(stock_equals(ib, cfg, sku, a, 10000, 6000));
  ASSERT_FALSE(ledger_reverse_posting(ib, cfg, receipt, "2027-01-04", "Held stock cannot be reversed"));

  int financial_entries = stock_rows(ib, TABLE_ENTRIES);
  int transfer = ledger_stock_transfer(ib, cfg, "warehouse/transfer-1", sku, a, b, 3000);
  ASSERT(transfer > 0, "moving unreserved goods succeeds");
  ASSERT_EQUAL(transfer, ledger_stock_transfer(ib, cfg, "warehouse/transfer-1", sku, a, b, 3000));
  ASSERT_TRUE(stock_equals(ib, cfg, sku, a, 7000, 6000));
  ASSERT_TRUE(stock_equals(ib, cfg, sku, b, 3000, 0));
  ASSERT_EQUAL(stock_rows(ib, TABLE_ENTRIES), financial_entries);
  int inverse = ledger_stock_reverse_transfer(ib, cfg, "warehouse/transfer-1/reverse", transfer);
  ASSERT(inverse > 0, "transfer reversal restores warehouse counts");
  ASSERT_FALSE(ledger_stock_reverse_transfer(ib, cfg, "warehouse/transfer-1/other", transfer));
  ASSERT_TRUE(stock_equals(ib, cfg, sku, a, 10000, 6000));
  ASSERT_TRUE(stock_equals(ib, cfg, sku, b, 0, 0));

  int release = ledger_stock_release(ib, cfg, "marketplace/order-1/cancel", hold);
  ASSERT(release > 0, "cancellation releases held goods");
  ASSERT_EQUAL(ledger_stock_release(ib, cfg, "marketplace/order-1/cancel", hold), release);
  ASSERT_FALSE(ledger_stock_release(ib, cfg, "marketplace/order-1/cancel-again", hold));
  int work = ledger_stock_reserve(ib, cfg, "workshop/work-2/item-1", sku, a, 5000);
  ASSERT(work > 0, "other flow can reserve just-released stock");

  int sale = stock_trade(ib, 2, a, sku, 5, "2027-01-06");
  ASSERT(sale > 0, "sale draft exists");
  int wrong = stock_trade(ib, 2, b, sku, 5, "2027-01-05");
  ASSERT(wrong > 0, "wrong warehouse draft exists");
  ASSERT_FALSE(ledger_post(ib, cfg, wrong));
  ASSERT_FALSE(ledger_stock_fulfill(ib, cfg, "workshop/work-2/finish", work, wrong));
  ASSERT_TRUE(stock_equals(ib, cfg, sku, a, 10000, 5000));
  ASSERT_TRUE(stock_equals(ib, cfg, sku, b, 0, 0));
  int fulfilled = ledger_stock_fulfill(ib, cfg, "workshop/work-2/finish", work, sale);
  ASSERT(fulfilled > 0, "fulfillment posts matched sale and consumes its hold");
  ASSERT_EQUAL(ledger_stock_fulfill(ib, cfg, "workshop/work-2/finish", work, sale), fulfilled);
  ASSERT_FALSE(ledger_stock_release(ib, cfg, "workshop/work-2/release", work));
  ASSERT_TRUE(stock_equals(ib, cfg, sku, a, 5000, 0));
  ASSERT(stock_rows(ib, TABLE_ENTRIES) > financial_entries, "sale uses existing accounting postings");

  int undo_sale = ledger_reverse_posting(ib, cfg, sale, "2027-01-07", "Returned to warehouse");
  ASSERT(undo_sale > 0, "accounting reversal restores sold goods at the original warehouse");
  ASSERT_TRUE(stock_equals(ib, cfg, sku, a, 10000, 0));
  ASSERT_FALSE(send_db_message(ib, dbDelete, TABLE_STOCK_OPERATIONS, (void *)(intptr_t)hold));
  ASSERT_TRUE(send_db_message(ib, dbSave, 0, NULL));
  ASSERT_TRUE(send_db_message(ib, dbLoad, 0, NULL));
  ASSERT_TRUE(stock_equals(ib, cfg, sku, a, 10000, 0));
  ASSERT_TRUE(stock_equals(ib, cfg, sku, b, 0, 0));
  ASSERT_EQUAL(ledger_stock_fulfill(ib, cfg, "workshop/work-2/finish", work, sale), fulfilled);
  PASS();
}

static void test_received_transfer_can_sell(void) {
  TEST("transferred goods can be sold from the receiving warehouse with pooled cost");
  database_t *ib = stock_ledger.ib, *cfg = stock_ledger.cfg;
  db_item_t item = { .name = "Transfer sale fixture" };
  db_warehouse_t first = { .name = "Receiving" }, second = { .name = "Sales" };
  const db_item_t *i = (void *)send_db_message(ib, dbInsert, TABLE_ITEMS, &item);
  const db_warehouse_t *w1 = (void *)send_db_message(ib, dbInsert, TABLE_WAREHOUSES, &first);
  const db_warehouse_t *w2 = (void *)send_db_message(ib, dbInsert, TABLE_WAREHOUSES, &second);
  ASSERT(i && w1 && w2, "transfer fixture rows created");
  int sku = i->id, a = w1->id, b = w2->id;
  int receipt = stock_trade(ib, 1, a, sku, 8, "2027-02-01");
  ASSERT(receipt > 0 && ledger_post(ib, cfg, receipt), "purchase posted at the source warehouse");
  ASSERT(ledger_stock_transfer(ib, cfg, "transfer-sale/1", sku, a, b, 3000) > 0,
         "three units allocated to the sales warehouse");
  int sale = stock_trade(ib, 2, b, sku, 2.5, "2027-02-02");
  ASSERT(sale > 0 && ledger_post(ib, cfg, sale), "sale uses two and a half transferred units");
  ASSERT_TRUE(stock_equals(ib, cfg, sku, a, 5000, 0));
  ASSERT_TRUE(stock_equals(ib, cfg, sku, b, 500, 0));
  bool cost_entry = false;
  result_node_t *entries = (void *)send_db_message(ib, dbFetch,
    MAKEDWORD(TABLE_ENTRIES, ledger_field(ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)sale);
  const db_doc_type_t *type = (void *)send_db_message(cfg, dbFind, TABLE_DOC_TYPES, (void *)(intptr_t)2);
  for (result_node_t *n = entries; n; n = n->next) {
    const db_entry_t *e = *(db_entry_t **)n->data;
    if (e->credit_id == type->cost_credit_id && e->amount_minor == 2500 && e->quantity_milli == 2500) cost_entry = true;
  }
  free_result_list(entries);
  ASSERT_TRUE(cost_entry);
  PASS();
}

static void test_imported_warehouse_quantities(void) {
  TEST("imported quantity uses explicit debit and credit measures and excludes inactive rows");
  database_t *ib = stock_ledger.ib, *cfg = stock_ledger.cfg;
  db_item_t item = { .name = "Imported quantity fixture" };
  db_warehouse_t wh = { .name = "Imported location" };
  const db_item_t *i = (void *)send_db_message(ib, dbInsert, TABLE_ITEMS, &item);
  const db_warehouse_t *w = (void *)send_db_message(ib, dbInsert, TABLE_WAREHOUSES, &wh);
  ASSERT(i && w, "side-quantity fixture rows created");
  const db_doc_type_t *type = (void *)send_db_message(cfg, dbFind, TABLE_DOC_TYPES, (void *)(intptr_t)2);
  ASSERT_NOT_NULL(type);
  db_document_t doc = { .doc_type_id = 9, .warehouse_id = w->id, .date = "2027-03-01",
    .posted = true, .import_source = "1cd:stock-quantity-test" };
  const db_document_t *d = (void *)db_schema_xml(ib, dbInsert, TABLE_DOCUMENTS, &doc);
  ASSERT_NOT_NULL(d);
  db_entry_t entry = { .document_id = d->id, .debit_id = type->cost_credit_id, .credit_id = type->cost_credit_id,
    .debit_subconto_id = i->id, .credit_subconto_id = i->id,
    .quantity = 99, .debit_quantity_set = true, .credit_quantity_set = true,
    .debit_quantity_milli = 1300, .credit_quantity_milli = 800,
    .source_period = "2027-03-01T00:00:00", .date = "2027-03-01", .amount = 2 };
  ASSERT_TRUE(db_schema_xml(ib, dbInsert, TABLE_ENTRIES, &entry));
  entry.source_inactive = true;
  entry.debit_quantity_milli = 100000;
  ASSERT_TRUE(db_schema_xml(ib, dbInsert, TABLE_ENTRIES, &entry));
  ASSERT_TRUE(stock_equals(ib, cfg, i->id, w->id, 500, 0));
  PASS();
}

static void test_manual_side_rejects_use_of_held_stock(void) {
  TEST("manual operation with no warehouse header cannot spend held stock by side analytics");
  database_t *ib = stock_ledger.ib, *cfg = stock_ledger.cfg;
  db_item_t item = { .name = "Manual named-stock fixture" };
  db_warehouse_t wh = { .name = "Manual movement location" };
  const db_item_t *i = (void *)send_db_message(ib, dbInsert, TABLE_ITEMS, &item);
  const db_warehouse_t *w = (void *)send_db_message(ib, dbInsert, TABLE_WAREHOUSES, &wh);
  ASSERT(i && w, "manual movement catalog rows exist");
  int sku = i->id, warehouse = w->id;
  int receipt = stock_trade(ib, 1, warehouse, sku, 5, "2027-04-01");
  ASSERT(receipt > 0 && ledger_post(ib, cfg, receipt), "five units received");
  ASSERT(ledger_stock_reserve(ib, cfg, "manual-guard/hold", sku, warehouse, 5000) > 0, "all five held");
  const db_doc_type_t *sale = (void *)send_db_message(cfg, dbFind, TABLE_DOC_TYPES, (void *)(intptr_t)2);
  ASSERT_NOT_NULL(sale);
  db_document_t draft = { .doc_type_id = 9, .date = "2027-04-02" };
  const db_document_t *d = (void *)send_db_message(ib, dbInsert, TABLE_DOCUMENTS, &draft);
  ASSERT_NOT_NULL(d);
  int id = d->id;
  db_entry_t entry = { .document_id = id, .debit_id = sale->cost_debit_id, .credit_id = sale->cost_credit_id,
    .credit_subconto_id = sku, .credit_subconto2_id = warehouse, .quantity = 1, .amount = 10, .date = "2027-04-02" };
  ASSERT_TRUE(send_db_message(ib, dbInsert, TABLE_ENTRIES, &entry));
  ASSERT_FALSE(ledger_post(ib, cfg, id));
  ASSERT_TRUE(stock_equals(ib, cfg, sku, warehouse, 5000, 5000));
  PASS();
}

static void test_sell_imported_stock(void) {
  TEST("1CD goods stock supports first exact native sale, with asymmetric source quantities");
  database_t *ib = stock_ledger.ib, *cfg = stock_ledger.cfg;
  ledger_stage_import_t report = {0};
  ASSERT(ledger_import_stage(ib, cfg, "apps/ledger/tests/fixtures/onecd/stage_stock_cutover.xml", &report), report.error);
  const db_item_t *item = (void *)send_db_message(ib, dbFind,
    MAKEDWORD(TABLE_ITEMS, ledger_field(ib, TABLE_ITEMS, "sku")), "CUTOVER");
  const db_warehouse_t *warehouse = (void *)send_db_message(ib, dbFind,
    MAKEDWORD(TABLE_WAREHOUSES, ledger_field(ib, TABLE_WAREHOUSES, "name")), "Migration cutover warehouse");
  ASSERT(item && warehouse, "1CD catalogs applied");
  int sku = item->id, wh = warehouse->id;
  ASSERT_TRUE(stock_equals(ib, cfg, sku, wh, 8000, 0));
  int hold = ledger_stock_reserve(ib, cfg, "cutover/hold", sku, wh, 2500);
  ASSERT(hold > 0, "reserve imported units");
  int sale = stock_trade(ib, 2, wh, sku, 2.5, "2027-05-03");
  ASSERT(sale > 0, "native draft exists");
  int done = ledger_stock_fulfill(ib, cfg, "cutover/ship", hold, sale);
  ASSERT(done > 0, "native exact fulfillment posts on imported valuation");
  ASSERT_TRUE(stock_equals(ib, cfg, sku, wh, 5500, 0));
  const db_doc_type_t *type = (void *)send_db_message(cfg, dbFind, TABLE_DOC_TYPES, (void *)(intptr_t)2);
  result_node_t *entries = (void *)send_db_message(ib, dbFetch,
    MAKEDWORD(TABLE_ENTRIES, ledger_field(ib, TABLE_ENTRIES, "document_id")), (void *)(intptr_t)sale);
  int cogs = 0;
  for (const result_node_t *n = entries; n; n = n->next) {
    const db_entry_t *e = *(db_entry_t **)n->data;
    if (e->credit_id == type->cost_credit_id && e->exact_money &&
        e->amount_minor == 3125 && e->quantity_milli == 2500) cogs++;
  }
  free_result_list(entries);
  ASSERT_EQUAL(cogs, 1);  // 100.00 / 8 × 2.5, not the debit-preferred quantity.
  ASSERT_TRUE(send_db_message(ib, dbSave, 0, NULL));
  ASSERT_TRUE(send_db_message(ib, dbLoad, 0, NULL));
  ASSERT_EQUAL(ledger_stock_fulfill(ib, cfg, "cutover/ship", hold, sale), done);
  ASSERT_TRUE(stock_equals(ib, cfg, sku, wh, 5500, 0));
  ASSERT(ledger_reverse_posting(ib, cfg, sale, "2027-05-04", "Cutover return") > 0, "reversal uses the same exact history");
  ASSERT_TRUE(stock_equals(ib, cfg, sku, wh, 8000, 0));
  const db_item_t *uncosted = (void *)send_db_message(ib, dbFind,
    MAKEDWORD(TABLE_ITEMS, ledger_field(ib, TABLE_ITEMS, "sku")), "UNVERIFIABLE");
  ASSERT_NOT_NULL(uncosted);
  int uncosted_id = uncosted->id;
  int uncosted_hold = ledger_stock_reserve(ib, cfg, "cutover/uncosted/hold", uncosted_id, wh, 500);
  ASSERT(uncosted_hold > 0, "quantity is known even though cost does not fit cents");
  int uncosted_sale = stock_trade(ib, 2, wh, uncosted_id, 0.5, "2027-05-05");
  ASSERT(uncosted_sale > 0, "uncosted draft exists");
  ASSERT_FALSE(ledger_stock_fulfill(ib, cfg, "cutover/uncosted/ship", uncosted_hold, uncosted_sale));
  ASSERT_TRUE(stock_equals(ib, cfg, uncosted_id, wh, 1000, 500));
  PASS();
}

static void test_partial_batch(void) {
  TEST("one atomic multi-item sale, partial holds, exact-cost failure, retry and reversal after reopen");
  database_t *ib=stock_ledger.ib,*cfg=stock_ledger.cfg;
  db_item_t ia={.name="Synthetic batch A"},ibx={.name="Synthetic batch B"};
  db_warehouse_t place={.name="Synthetic batch warehouse"};
  const db_item_t *pa=(void*)send_db_message(ib,dbInsert,TABLE_ITEMS,&ia);
  const db_item_t *pb=(void*)send_db_message(ib,dbInsert,TABLE_ITEMS,&ibx);
  const db_warehouse_t *pw=(void*)send_db_message(ib,dbInsert,TABLE_WAREHOUSES,&place);
  ASSERT(pa && pb && pw,"batch catalog");int a=pa->id,b=pb->id,w=pw->id;
  int ra=stock_trade(ib,1,w,a,10,"2027-06-02"), rb=stock_trade(ib,1,w,b,6,"2027-06-02");
  ASSERT(ledger_post(ib,cfg,ra) && ledger_post(ib,cfg,rb),"two genuine exact funded stock receipts");
  int ma=ledger_stock_reserve(ib,cfg,"marketplace/batch-a",a,w,7000), mb=ledger_stock_reserve(ib,cfg,"marketplace/batch-b",b,w,4000);
  int wa=ledger_stock_reserve(ib,cfg,"workshop/batch-a",a,w,3000);
  ASSERT(ma && mb && wa,"competing channel holds use the same inventory");
  int sale=stock_trade(ib,2,w,a,1.25,"2027-06-03");
  db_doc_line_t another={.document_id=sale,.item_id=a,.quantity=1.25,.price=10.0};
  db_doc_line_t lineb={.document_id=sale,.item_id=b,.quantity=1.5,.price=10.0};
  ASSERT_TRUE(send_db_message(ib,dbInsert,TABLE_DOC_LINES,&another));
  ASSERT_TRUE(send_db_message(ib,dbInsert,TABLE_DOC_LINES,&lineb));
  int bad=stock_trade(ib,2,w,a,2.5,"2027-05-01");lineb.document_id=bad;
  ASSERT_TRUE(send_db_message(ib,dbInsert,TABLE_DOC_LINES,&lineb));
  int journal=stock_rows(ib,TABLE_ENTRIES),ops=stock_rows(ib,TABLE_STOCK_OPERATIONS),revisions=stock_rows(ib,TABLE_POSTING_REVISIONS);
  ledger_stock_allocation_t both[]={{ma,2500},{mb,1500}}, reordered[]={{mb,1500},{ma,2500}}, dup[]={{ma,2500},{ma,1500}};
  ASSERT_FALSE(ledger_stock_fulfill_batch(ib,cfg,"shipment/partial",sale,both,1));
  ASSERT_FALSE(ledger_stock_fulfill_batch(ib,cfg,"shipment/partial",sale,dup,2));
  ASSERT_FALSE(ledger_stock_fulfill_batch(ib,cfg,"shipment/partial",bad,both,2)); // actual posting fails on cost at the earlier date
  ASSERT_EQUAL(ops,stock_rows(ib,TABLE_STOCK_OPERATIONS));ASSERT_EQUAL(journal,stock_rows(ib,TABLE_ENTRIES));
  ASSERT_EQUAL(revisions,stock_rows(ib,TABLE_POSTING_REVISIONS));
  ASSERT_TRUE(stock_equals(ib,cfg,a,w,10000,10000));ASSERT_TRUE(stock_equals(ib,cfg,b,w,6000,4000));
  char error[512]={0};
  ASSERT_FALSE(ledger_script_run("apps/ledger/tests/fixtures/stock-batch.lua",false,error,sizeof(error)));
  ASSERT_EQUAL(ops,stock_rows(ib,TABLE_STOCK_OPERATIONS));
  bool accepted=ledger_script_run("apps/ledger/tests/fixtures/stock-batch.lua",true,error,sizeof(error));
  if(!accepted)fprintf(stderr,"stock batch Lua: %s\n",error);
  ASSERT_TRUE(accepted);
  int receipt=ledger_stock_fulfill_batch(ib,cfg,"shipment/partial",sale,both,2);
  ASSERT(receipt>0,"two SKU shipment posted");ASSERT_EQUAL(ops+2,stock_rows(ib,TABLE_STOCK_OPERATIONS));
  ASSERT_EQUAL(revisions+1,stock_rows(ib,TABLE_POSTING_REVISIONS));
  ASSERT_TRUE(stock_equals(ib,cfg,a,w,7500,7500));ASSERT_TRUE(stock_equals(ib,cfg,b,w,4500,2500));
  ASSERT_FALSE(ledger_stock_fulfill_batch(ib,cfg,"shipment/partial",sale,both,1));
  ASSERT_FALSE(ledger_stock_fulfill_batch(ib,cfg,"shipment/different",sale,both,2));
  ASSERT_FALSE(ledger_stock_release(ib,cfg,"shipment/partial",ma));
  ASSERT_TRUE(send_db_message(ib,dbSave,0,NULL));ASSERT_TRUE(send_db_message(ib,dbLoad,0,NULL));
  ASSERT_EQUAL(receipt,ledger_stock_fulfill_batch(ib,cfg,"shipment/partial",sale,reordered,2));
  both[1].quantity_milli=1499;ASSERT_FALSE(ledger_stock_fulfill_batch(ib,cfg,"shipment/partial",sale,both,2));
  int cancel=ledger_stock_release(ib,cfg,"cancel/remaining-b",mb);
  ASSERT(cancel>0,"release just the residual 2.5, not the original four");
  ASSERT_EQUAL(cancel,ledger_stock_release(ib,cfg,"cancel/remaining-b",mb));
  ASSERT_FALSE(ledger_stock_release(ib,cfg,"cancel/again-b",mb));
  int follow=stock_trade(ib,2,w,a,4.5,"2027-06-04");ledger_stock_allocation_t residual={ma,4500};
  ASSERT(ledger_stock_fulfill_batch(ib,cfg,"shipment/finish-a",follow,&residual,1)>0,"remaining A ships once on a separate invoice");
  ASSERT_TRUE(stock_equals(ib,cfg,a,w,3000,3000));ASSERT_TRUE(stock_equals(ib,cfg,b,w,4500,0));
  ASSERT_FALSE(ledger_stock_reserve(ib,cfg,"marketplace/competing-a",a,w,1));
  ASSERT(ledger_reverse_posting(ib,cfg,sale,"2027-06-05","Returned batch")>0,"financial reversal restores the precise physical quantities");
  ASSERT_TRUE(stock_equals(ib,cfg,a,w,5500,3000));ASSERT_TRUE(stock_equals(ib,cfg,b,w,6000,0));
  ASSERT_EQUAL(receipt,ledger_stock_fulfill_batch(ib,cfg,"shipment/partial",sale,reordered,2));
  int other=ledger_stock_reserve(ib,cfg,"marketplace/after-return",a,w,2000);
  int split=stock_trade(ib,2,w,a,3.5,"2027-06-06");
  ledger_stock_allocation_t same_sku[]={{wa,3000},{other,500}}, outside[]={{wa,3001},{other,499}};
  ASSERT(other && split,"one SKU allocated from two independent remaining holds");
  ASSERT_FALSE(ledger_stock_fulfill_batch(ib,cfg,"shipment/hold-split",split,outside,2));
  outside[0].quantity_milli=INT64_MAX;
  ASSERT_FALSE(ledger_stock_fulfill_batch(ib,cfg,"shipment/hold-split",split,outside,2));
  ASSERT_FALSE(ledger_stock_fulfill_batch(ib,cfg,"shipment/hold-split",split,same_sku,LEDGER_MAX_STOCK_ALLOCATIONS+1));
  ASSERT_TRUE(stock_equals(ib,cfg,a,w,5500,5000));
  ASSERT(ledger_stock_fulfill_batch(ib,cfg,"shipment/hold-split",split,same_sku,2)>0,"only the allocated quantity from each hold is consumed");
  ASSERT_TRUE(stock_equals(ib,cfg,a,w,2000,1500));
  ASSERT_FALSE(ledger_stock_release(ib,cfg,"cancel/empty-workshop",wa));
  ASSERT(ledger_stock_release(ib,cfg,"cancel/after-split",other)>0,"1.5 units remain in the second, independent hold");
  PASS();
}

static void test_order_amendment(void) {
  TEST("amend a partially shipped order, preserve the residual hold and grant only freed stock to another channel");
  database_t *ib=stock_ledger.ib,*cfg=stock_ledger.cfg;
  db_item_t article={.name="Synthetic blue cartridges",.sku="QA-AMEND",.kind="goods",.unit_id=1};
  db_warehouse_t place={.name="Synthetic amendment location"};
  int sku=*(int*)send_db_message(ib,dbInsert,TABLE_ITEMS,&article);
  int loc=*(int*)send_db_message(ib,dbInsert,TABLE_WAREHOUSES,&place);
  int purchase=stock_trade(ib,1,loc,sku,10,"2027-07-01");
  ASSERT(purchase>0 && ledger_post(ib,cfg,purchase),"physical ten purchased with accounting cost");
  int market=ledger_stock_reserve(ib,cfg,"marketplace/approved-order-41/line-a",sku,loc,7500);
  int shop=ledger_stock_reserve(ib,cfg,"workshop/repair-20/part-1",sku,loc,1500);
  int sale=stock_trade(ib,2,loc,sku,2.0,"2027-07-02");
  ledger_stock_allocation_t ship={market,2000};
  ASSERT(market && shop && ledger_stock_fulfill_batch(ib,cfg,"marketplace/order-41/shipment-1",sale,&ship,1),"market sold two against the actual order hold");
  ASSERT_TRUE(stock_equals(ib,cfg,sku,loc,8000,7000));
  ASSERT_FALSE(ledger_stock_reserve(ib,cfg,"workshop/new-job/parts",sku,loc,2750));
  int ops=stock_rows(ib,TABLE_STOCK_OPERATIONS), entries=stock_rows(ib,TABLE_ENTRIES),hist=stock_rows(ib,TABLE_POSTING_REVISIONS);
  const char *amend="amend/1 market:order-41/rev-2/line-a";
  ASSERT_FALSE(ledger_stock_release_quantity(ib,cfg,"market:order-41/rev-2",market,5500,1750)); // no accidental unversioned action
  ASSERT_FALSE(ledger_stock_release_quantity(ib,cfg,amend,market,7500,1750)); // review predates the shipment
  ASSERT_FALSE(ledger_stock_release_quantity(ib,cfg,amend,market,5500,5500)); // distinct cancel-all action
  ASSERT_FALSE(ledger_stock_release_quantity(ib,cfg,amend,market,5500,5501));
  ASSERT_FALSE(ledger_stock_release_quantity(ib,cfg,amend,shop,5500,1750));
  ASSERT_FALSE(ledger_stock_release_quantity(ib,cfg,amend,market,5500,0));
  ASSERT_FALSE(ledger_stock_release(ib,cfg,amend,market)); // even the legacy grammar refuses this exact key
  ASSERT_EQUAL(ops,stock_rows(ib,TABLE_STOCK_OPERATIONS));
  ASSERT_TRUE(send_db_message(ib,dbBeginChanges,0,NULL));
  ASSERT(ledger_stock_release_quantity(ib,cfg,amend,market,5500,1750)>0,"staged amendment");
  ASSERT_TRUE(send_db_message(ib,dbRevertChanges,0,NULL));
  ASSERT_TRUE(stock_equals(ib,cfg,sku,loc,8000,7000));ASSERT_EQUAL(ops,stock_rows(ib,TABLE_STOCK_OPERATIONS));
  int receipt=ledger_stock_release_quantity(ib,cfg,amend,market,5500,1750);
  ASSERT(receipt>0,"releases only the reviewed 1.750, without a new reservation identity");
  ASSERT_TRUE(stock_equals(ib,cfg,sku,loc,8000,5250));ASSERT_EQUAL(ops+1,stock_rows(ib,TABLE_STOCK_OPERATIONS));
  ASSERT_EQUAL(entries,stock_rows(ib,TABLE_ENTRIES));ASSERT_EQUAL(hist,stock_rows(ib,TABLE_POSTING_REVISIONS));
  ASSERT_EQUAL(receipt,ledger_stock_release_quantity(ib,cfg,amend,market,5500,1750));
  ASSERT_FALSE(ledger_stock_release_quantity(ib,cfg,amend,market,4500,1750)); // same qty, different original expectation
  ASSERT_FALSE(ledger_stock_release_quantity(ib,cfg,amend,market,5500,1500));
  ASSERT_FALSE(ledger_stock_release_quantity(ib,cfg,"amend/1 market:stale-r3",market,5500,1250));
  ASSERT_FALSE(ledger_stock_reserve(ib,cfg,"workshop/new-job/too-many",sku,loc,2751));
  int newjob=ledger_stock_reserve(ib,cfg,"workshop/new-job/parts",sku,loc,2750);
  ASSERT(newjob && stock_equals(ib,cfg,sku,loc,8000,8000),"only freed stock, no duplicate sale or adjustment");
  int second=stock_trade(ib,2,loc,sku,1.25,"2027-07-03");ship.quantity_milli=1250;
  ASSERT(ledger_stock_fulfill_batch(ib,cfg,"marketplace/order-41/shipment-2",second,&ship,1)>0,"same amended hold serves the later real shipment");
  ASSERT_TRUE(stock_equals(ib,cfg,sku,loc,6750,6750));
  ASSERT_TRUE(send_db_message(ib,dbSave,0,NULL));ASSERT_TRUE(send_db_message(ib,dbLoad,0,NULL));
  ASSERT_EQUAL(receipt,ledger_stock_release_quantity(ib,cfg,amend,market,5500,1750));
  ASSERT_FALSE(ledger_stock_release(ib,cfg,amend,market));
  ASSERT_FALSE(ledger_stock_release_quantity(ib,cfg,amend,shop,5500,1750));
  const char *export=getenv("ORION_STOCK_AMEND_FIXTURE"); // optional operator-selected, brand-new synthetic fixture only
  if(export && export[0]) {FILE *exists=fopen(export,"rb");if(exists)fclose(exists);ASSERT(!exists && db_schema_xml_export_copy(ib,export),"fresh compatibility fixture");}
  ASSERT(ledger_stock_release(ib,cfg,"marketplace/order-41/release-rest",market)>0,"legacy cancel-all still releases only 2.500");
  ASSERT_TRUE(stock_equals(ib,cfg,sku,loc,6750,4250));
  ASSERT_EQUAL(receipt,ledger_stock_release_quantity(ib,cfg,amend,market,5500,1750));
  int undo=ledger_reverse_posting(ib,cfg,second,"2027-07-05","Returned actual second shipment");
  ASSERT(undo>0 && stock_equals(ib,cfg,sku,loc,8000,4250),"financial reversal does not recreate a cancelled hold");
  PASS();
}

static bool stock_files_match(const char *a,const char *b){
  FILE *one=fopen(a,"rb"),*two=fopen(b,"rb");bool ok=one&&two;
  if(ok){int x,y;do{x=fgetc(one);y=fgetc(two);if(x!=y){ok=false;break;}}while(x!=EOF);}
  if(one){if(ferror(one))ok=false;fclose(one);}if(two){if(ferror(two))ok=false;fclose(two);}
  return ok;
}

static void test_stocktake_preview(void){
  TEST("stocktake compares counted base units to real on-hand, not sellable; no persistence or automatic adjustments");
  database_t *ib=stock_ledger.ib,*cfg=stock_ledger.cfg;
  // Same display labels, intentionally distinct identities and base units.
  db_item_t product={.name="Counted stock",.kind="goods",.sku="COUNT-A",.unit_id=1}, weighted=product,service=product;
  strcpy(weighted.sku,"COUNT-B");weighted.unit_id=3;strcpy(service.kind,"service");strcpy(service.sku,"COUNT-S");
  db_warehouse_t wh={.name="Countroom"};
  int a=*(int*)send_db_message(ib,dbInsert,TABLE_ITEMS,&product),kg=*(int*)send_db_message(ib,dbInsert,TABLE_ITEMS,&weighted);
  int svc=*(int*)send_db_message(ib,dbInsert,TABLE_ITEMS,&service);
  int w=*(int*)send_db_message(ib,dbInsert,TABLE_WAREHOUSES,&wh),other=*(int*)send_db_message(ib,dbInsert,TABLE_WAREHOUSES,&wh);
  int ar=stock_trade(ib,1,w,a,10,"2027-05-04"),br=stock_trade(ib,1,w,kg,2.125,"2027-05-04");
  ASSERT(ar>0&&br>0&&ledger_post(ib,cfg,ar)&&ledger_post(ib,cfg,br),"actual posted receipts");
  ASSERT(ledger_stock_reserve(ib,cfg,"qa-count/held",a,w,6000)>0,"six held units");
  int moved=ledger_stock_transfer(ib,cfg,"qa-count/transfer",a,w,other,1500);ASSERT(moved>0,"real named-site transfer");
  ASSERT_TRUE(send_db_message(ib,dbSave,0,NULL));
  ledger_stocktake_t v={0};char dir[128],before[180],after[180];
  ASSERT_TRUE(ledger_test_directory(dir,sizeof(dir)));snprintf(before,sizeof(before),"%s/before.xml",dir);snprintf(after,sizeof(after),"%s/after.xml",dir);
  ASSERT_TRUE(db_schema_xml_export_copy(ib,before));
  ASSERT_TRUE(ledger_stocktake_preview(ib,cfg,a,w,1,7000,&v));
  ASSERT(v.book.on_hand==8500&&v.book.reserved==6000&&v.book.available==2500&&v.variance==-1500&&v.reserved_shortfall==0,"7 physically counted vs 8.5 on hand is -1.5, never +4.5");
  ASSERT_TRUE(ledger_stocktake_preview(ib,cfg,a,w,1,0,&v));ASSERT(v.variance==-8500&&v.reserved_shortfall==6000,"explicit zero count and reserved-shortfall are distinct");
  ASSERT_TRUE(ledger_stocktake_preview(ib,cfg,a,other,1,2000,&v));ASSERT(v.book.on_hand==1500&&v.variance==500&&v.reserved_shortfall==0,"independent overflow at other same-named location");
  ASSERT_TRUE(ledger_stocktake_preview(ib,cfg,kg,w,3,2000,&v));ASSERT(v.variance==-125&&v.book.on_hand==2125&&v.unit==3,"kilogram count is exact to .001");
  ASSERT_TRUE(ledger_stocktake_preview(ib,cfg,kg,other,3,0,&v));ASSERT_EQUAL(v.variance,0);
  ledger_stocktake_t sentinel=v;
  ASSERT_FALSE(ledger_stocktake_preview(ib,cfg,kg,w,1,2000,&v));ASSERT_FALSE(ledger_stocktake_preview(ib,cfg,a,w,2,2000,&v));
  ASSERT_FALSE(ledger_stocktake_preview(ib,cfg,svc,w,1,0,&v));ASSERT_FALSE(ledger_stocktake_preview(ib,cfg,a,0,1,1,&v));
  ASSERT_FALSE(ledger_stocktake_preview(ib,cfg,a,999999,1,1,&v));ASSERT_FALSE(ledger_stocktake_preview(ib,cfg,999999,w,1,1,&v));
  ASSERT_FALSE(ledger_stocktake_preview(ib,cfg,a,w,1,-1,&v));ASSERT(!memcmp(&sentinel,&v,sizeof(v)),"unreadable or invalid comparison never publishes a false zero");
  ASSERT_TRUE(db_schema_xml_export_copy(ib,after));ASSERT(stock_files_match(before,after)&&!ib->dirty,"all financial tables and reservations byte-identical across every comparison");
  ASSERT_TRUE(ledger_stock_reverse_transfer(ib,cfg,"qa-count/reverse-transfer",moved)>0);
  ASSERT_TRUE(ledger_stocktake_preview(ib,cfg,a,w,1,10000,&v));ASSERT(v.book.on_hand==10000&&v.variance==0&&v.book.reserved==6000,"reversed transfer updates the authoritative read");
  ASSERT_TRUE(send_db_message(ib,dbSave,0,NULL));
  database_t *read=create_database_with_schema_readonly("stocktake_reopen","ledger_ib",&ledger_ib_schema,ib->source_path);
  ASSERT_NOT_NULL(read);ASSERT_TRUE(ledger_stocktake_preview(read,cfg,a,w,1,5000,&v));ASSERT(v.variance==-5000&&v.reserved_shortfall==1000,"same compare works on a real read-only reopen");destroy_database(read);
  PASS();
}

int main(void) {
  TEST_START("Ledger warehouse stock");
  stock_setup();
  test_stock_lifecycle();
  test_received_transfer_can_sell();
  test_imported_warehouse_quantities();
  test_manual_side_rejects_use_of_held_stock();
  test_sell_imported_stock();
  test_partial_batch();
  test_order_amendment();
  test_stocktake_preview();
  ledger_script_close();
  TEST_END();
}
