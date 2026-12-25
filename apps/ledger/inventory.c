// Physical stock is the quantity recorded on goods accounts, by warehouse.
// Transfers allocate physical stock without changing Ledger's pooled monetary
// valuation. Reservations constrain availability, not accounting entries.
#include "ledger.h"
#include <math.h>
#include <orion/user/money.h>

enum stock_action { STOCK_RESERVE = 1, STOCK_RELEASE, STOCK_TRANSFER, STOCK_REVERSE, STOCK_FULFILL };

#define STOCK_RECORD(type, node) (*(const type **)(node)->data)
static const void *inventory_record(database_t *db, int table, int id) {
  return id > 0 ? (const void *)send_db_message(db, dbFind, table, (void *)(intptr_t)id) : NULL;
}

static result_node_t *inventory_rows(database_t *db, int table, const char *field, int id) {
  return (void *)send_db_message(db, dbFetch, MAKEDWORD(table, field ? ledger_field(db, table, field) : 0), (void *)(intptr_t)id);
}

typedef struct { int item, warehouse; bool valid; } stock_side_t;

static stock_side_t stock_side(database_t *cfg, const result_node_t *types, const db_entry_t *entry,
                               const db_document_t *doc, bool debit) {
  int account = debit ? entry->debit_id : entry->credit_id;
  bool goods = false;
  for (const result_node_t *n = types; n && !goods; n = n->next) {
    const db_doc_type_t *type = STOCK_RECORD(db_doc_type_t, n);
    if (type->cost_credit_id) goods = ledger_account_within(cfg, account, type->cost_credit_id);
  }
  if (!goods) return (stock_side_t){0};
  int ids[] = {
    debit ? entry->debit_subconto_id : entry->credit_subconto_id,
    debit ? entry->debit_subconto2_id : entry->credit_subconto2_id,
    debit ? entry->debit_subconto3_id : entry->credit_subconto3_id
  };
  stock_side_t side = { .warehouse = doc->warehouse_id };
  for (int i = 0; i < 3; i++) {
    const char *kind = ledger_subconto_slot_table(cfg, account, i + 1);
    if (kind && !strcmp(kind, "items")) side.item = ids[i];
    else if (kind && !strcmp(kind, "warehouses") && ids[i] > 0) side.warehouse = ids[i];
  }
  side.valid = side.item > 0;
  return side;
}

static bool stock_units(const db_entry_t *e, int64_t *out) {
  if (e->exact_money) {
    *out = e->quantity_milli;
    return *out != INT64_MIN;
  }
  long double raw = (long double)e->quantity * 1000;
  long double units = roundl(raw);
  if (!isfinite(raw) || fabsl(raw - units) > 0.000001L || fabsl(units) >= 0x1p63L) return false;
  *out = (int64_t)units;
  return true;
}

// 1C import preserves the quantity on each side independently; an absent
// imported quantity is not evidence of a physical movement.
static bool stock_side_units(const db_entry_t *entry, bool debit, int64_t *out) {
  if (!entry->source_period[0]) return stock_units(entry, out);
  bool set = debit ? entry->debit_quantity_set : entry->credit_quantity_set;
  *out = !set ? 0 : debit ? entry->debit_quantity_milli : entry->credit_quantity_milli;
  return *out != INT64_MIN;
}

static bool inventory_balance(database_t *ib, database_t *cfg, int item, int warehouse, const db_document_t *pending,
                    bool omit, ledger_stock_t *out) {
  if (!ib || !cfg || !out || item <= 0 || warehouse < 0) return false;
  *out = (ledger_stock_t){0};
  result_node_t *types = inventory_rows(cfg, TABLE_DOC_TYPES, NULL, 0);
  result_node_t *entries = inventory_rows(ib, TABLE_ENTRIES, NULL, 0);
  bool ok = !cfg->error[0] && !ib->error[0];
  for (const result_node_t *n = entries; ok && n; n = n->next) {
    const db_entry_t *entry = STOCK_RECORD(db_entry_t, n);
    if (entry->source_inactive || (!entry->source_period[0] &&
        ((!entry->exact_money && !entry->quantity) || (entry->exact_money && !entry->quantity_milli)))) continue;
    const db_document_t *doc = inventory_record(ib, TABLE_DOCUMENTS, entry->document_id);
    if (pending && entry->document_id == pending->id) {
      if (omit) continue;
      doc = pending;
    } else {
      if (!doc || !doc->posted) continue;
    }
    int64_t dr = 0, cr = 0, delta = 0;
    stock_side_t debit = stock_side(cfg, types, entry, doc, true);
    stock_side_t credit = stock_side(cfg, types, entry, doc, false);
    if (debit.valid && debit.item == item && debit.warehouse == warehouse) ok = stock_side_units(entry, true, &dr);
    if (ok && credit.valid && credit.item == item && credit.warehouse == warehouse) ok = stock_side_units(entry, false, &cr);
    if (ok) ok = money_add(dr, -cr, &delta) && money_add(out->on_hand, delta, &out->on_hand);
  }
  free_result_list(entries);
  free_result_list(types);
  if (!ok) return false;
  result_node_t *operations = inventory_rows(ib, TABLE_STOCK_OPERATIONS, "item_id", item);
  ok = !ib->error[0];
  for (const result_node_t *n = operations; ok && n; n = n->next) {
    const db_stock_operation_t *op = STOCK_RECORD(db_stock_operation_t, n);
    if (op->quantity_milli <= 0 || op->action < STOCK_RESERVE || op->action > STOCK_FULFILL) { ok = false; break; }
    if ((op->action == STOCK_RESERVE || op->action == STOCK_RELEASE || op->action == STOCK_FULFILL) &&
        warehouse == op->warehouse_id) {
      ok = money_add(out->reserved, op->action == STOCK_RESERVE ? op->quantity_milli : -op->quantity_milli, &out->reserved);
    } else if (op->action == STOCK_TRANSFER || op->action == STOCK_REVERSE) {
      if (op->warehouse_id == warehouse) ok = money_add(out->on_hand, -op->quantity_milli, &out->on_hand);
      if (ok && op->destination_id == warehouse) ok = money_add(out->on_hand, op->quantity_milli, &out->on_hand);
    }
  }
  free_result_list(operations);
  return ok && out->reserved >= 0 && money_add(out->on_hand, -out->reserved, &out->available);
}

bool ledger_stock_balance(database_t *ib, database_t *cfg, int item, int warehouse, ledger_stock_t *out) {
  return inventory_record(ib, TABLE_ITEMS, item) && (!warehouse || inventory_record(ib, TABLE_WAREHOUSES, warehouse)) &&
         inventory_balance(ib, cfg, item, warehouse, NULL, false, out);
}

// A named warehouse must not go below its current active holds. Preview leaves
// the operational ledger untouched. Bucket zero is legacy/unassigned stock.
// Compare physically observed stock to total on hand, not to the sellable
// subset. A named site and the exact base unit are required; never convert
// pieces to packs, count a service, or reinterpret an absent count as zero.
bool ledger_stocktake_preview(database_t *ib, database_t *cfg, int item_id, int site, int unit_id,
                              int64_t counted, ledger_stocktake_t *out) {
  if (!ib || !cfg || !out || item_id <= 0 || site <= 0 || unit_id <= 0 || counted < 0) return false;
  const db_item_t *item=(const void*)send_db_message(ib,dbFind,TABLE_ITEMS,(void*)(intptr_t)item_id);
  if (!item || strcmp(item->kind,"goods") || item->unit_id!=unit_id ||
      !send_db_message(cfg,dbFind,TABLE_UNITS,(void*)(intptr_t)unit_id) ||
      !send_db_message(ib,dbFind,TABLE_WAREHOUSES,(void*)(intptr_t)site)) return false;
  ledger_stocktake_t v={.item=item_id,.warehouse=site,.unit=unit_id,.counted=counted};
  if (!ledger_stock_balance(ib,cfg,item_id,site,&v.book) ||
      (v.book.on_hand<0 && counted>INT64_MAX+v.book.on_hand) || v.book.reserved<0) return false;
  v.variance=counted-v.book.on_hand;
  v.reserved_shortfall=v.book.reserved>counted?v.book.reserved-counted:0;
  *out=v;
  return true;
}

bool ledger_stock_validate_posting(database_t *ib, database_t *cfg, const db_document_t *doc, bool remove) {
  result_node_t *types = inventory_rows(cfg, TABLE_DOC_TYPES, NULL, 0);
  result_node_t *own = inventory_rows(ib, TABLE_ENTRIES, "document_id", doc->id);
  bool ok = !ib->error[0] && !cfg->error[0];
  for (const result_node_t *n = own; ok && n; n = n->next) {
    const db_entry_t *entry = STOCK_RECORD(db_entry_t, n);
    if (entry->source_inactive || (!entry->source_period[0] &&
        ((!entry->exact_money && !entry->quantity) || (entry->exact_money && !entry->quantity_milli)))) continue;
    for (int debit = 0; debit <= 1 && ok; debit++) {
      stock_side_t side = stock_side(cfg, types, entry, doc, debit != 0);
      if (!side.valid || side.warehouse <= 0) continue;
      ledger_stock_t current;
      ok = inventory_balance(ib, cfg, side.item, side.warehouse, doc, remove, &current) && current.available >= 0;
      if (!ok) fprintf(stderr, "[ledger] stock at warehouse %d would be insufficient: document=%d item=%d\n",
                       side.warehouse, doc->id, side.item);
    }
  }
  free_result_list(own);
  free_result_list(types);
  return ok;
}

bool ledger_stock_document_fulfilled(database_t *ib, int document) {
  if (document <= 0) return false;
  result_node_t *linked = inventory_rows(ib, TABLE_STOCK_OPERATIONS, "document_id", document);
  bool present = linked != NULL || ib->error[0];
  free_result_list(linked);
  return present;
}

static bool inventory_same_payload(const db_stock_operation_t *a, const db_stock_operation_t *b) {
  return a->action == b->action && a->item_id == b->item_id && a->warehouse_id == b->warehouse_id &&
    a->destination_id == b->destination_id && a->quantity_milli == b->quantity_milli &&
    a->original_id == b->original_id && a->document_id == b->document_id;
}

static bool stock_valid_key(const char *key) {
  if (!key || !key[0] || strlen(key)>=sizeof(((db_stock_operation_t*)0)->source_key)) return false;
  for (const unsigned char *p=(const unsigned char*)key;*p;p++) if (*p<=32 || *p>126) return false;
  return true;
}

// A distinct versioned key grammar is deliberate: old stock APIs rejected
// ALL keys containing a space. An older client can read the ordinary release
// row accurately, but can never execute this exact key as a full cancellation.
static bool stock_amend_key(const char *key) {
  static const char tag[]="amend/1 ";
  return key && !strncmp(key,tag,sizeof(tag)-1) &&
    strlen(key)<sizeof(((db_stock_operation_t*)0)->source_key) && stock_valid_key(key+sizeof(tag)-1);
}

static result_node_t *stock_receipt(database_t *ib,const char *key) {
  return (void*)send_db_message(ib,dbFetch,MAKEDWORD(TABLE_STOCK_OPERATIONS,ledger_field(ib,TABLE_STOCK_OPERATIONS,"source_key")),(void*)key);
}

// Remaining units of a particular reservation, never pooled by item or source key.
static bool stock_remaining_before(database_t *ib,const db_stock_operation_t *hold,int before_id,int64_t *remaining) {
  if (!hold || hold->action!=STOCK_RESERVE || hold->quantity_milli<=0) return false;
  int64_t total=hold->quantity_milli;*remaining=total;
  result_node_t *rows=inventory_rows(ib,TABLE_STOCK_OPERATIONS,"original_id",hold->id);
  bool ok=!ib->error[0];
  for (result_node_t *n=rows;ok && n;n=n->next) {
    const db_stock_operation_t *op=STOCK_RECORD(db_stock_operation_t,n);
    ok=(op->action==STOCK_RELEASE || op->action==STOCK_FULFILL) && op->item_id==hold->item_id &&
      op->id>hold->id && op->warehouse_id==hold->warehouse_id && op->quantity_milli>0 && op->quantity_milli<=total;
    if(ok) {total-=op->quantity_milli;if(!before_id || op->id<before_id)*remaining-=op->quantity_milli;}
  }
  free_result_list(rows);return ok;
}

static bool stock_remaining(database_t *ib,const db_stock_operation_t *hold,int64_t *remaining) {
  return stock_remaining_before(ib,hold,0,remaining);
}

bool ledger_stock_hold(database_t *ib, const char *key, int item, int warehouse,
                       int *id, int64_t *original, int64_t *remaining) {
  if (!ib || !stock_valid_key(key) || !id || !original || !remaining) return false;
  *id = 0;
  *original = *remaining = 0;
  result_node_t *rows = stock_receipt(ib, key);
  if (!rows) return !ib->error[0]; // valid lookup, no matching reference
  const db_stock_operation_t *op = STOCK_RECORD(db_stock_operation_t, rows);
  bool ok = !ib->error[0] && !rows->next && op->action == STOCK_RESERVE &&
            op->item_id == item && op->warehouse_id == warehouse && stock_remaining(ib, op, remaining);
  if (ok) { *id = op->id; *original = op->quantity_milli; }
  free_result_list(rows);
  return ok;
}

// A retry after later operations can still show the original amendment receipt.
bool ledger_stock_amendment(database_t *ib, const char *key, int reservation,
                            int *id, int64_t *quantity) {
  if (!ib || !stock_amend_key(key) || reservation<=0 || !id || !quantity) return false;
  *id=0; *quantity=0;
  result_node_t *rows=stock_receipt(ib,key);
  if (!rows) return !ib->error[0];
  const db_stock_operation_t *op=STOCK_RECORD(db_stock_operation_t,rows);
  const db_stock_operation_t *hold=inventory_record(ib,TABLE_STOCK_OPERATIONS,reservation);
  int64_t before=0;
  bool ok=!ib->error[0] && !rows->next && op->action==STOCK_RELEASE && op->original_id==reservation &&
          !op->document_id && !op->destination_id && stock_remaining_before(ib,hold,op->id,&before) &&
          op->quantity_milli<before;
  if (ok) { *id=op->id; *quantity=op->quantity_milli; }
  free_result_list(rows);
  return ok;
}

// Idempotency key scopes are set by callers. Only explicit, writable commands
// may append operations; the datasource denies ordinary insert/update/delete.
static int inventory_apply_expected(database_t *ib, database_t *cfg, const char *key,
                                    db_stock_operation_t op,int64_t expected_before) {
  const bool partial=expected_before>0;
  if (!ib || !cfg || !(partial?stock_amend_key(key):stock_valid_key(key)) || ledger_posting_active()) return 0;
  if (partial && (op.action!=STOCK_RELEASE || op.quantity_milli<=0 || op.quantity_milli>=expected_before)) return 0;
  if (!send_db_message(ib, dbBeginChanges, 0, NULL)) return 0;
  memcpy(op.source_key, key, strlen(key) + 1);
  ib->error[0] = 0;
  result_node_t *prior=stock_receipt(ib,key);
  const db_stock_operation_t *stored=prior?STOCK_RECORD(db_stock_operation_t,prior):NULL;
  int id=0;
  if (ib->error[0]) { free_result_list(prior);goto done; }
  if (stored) {
    // A non-batch request cannot replay a subset of a grouped receipt.
    if (!prior->next && inventory_same_payload(stored,&op)) {
      int64_t at_receipt=0;
      const db_stock_operation_t *hold=partial?inventory_record(ib,TABLE_STOCK_OPERATIONS,op.original_id):NULL;
      // The order of protected append-only row IDs reconstructs the exact
      // expectation on this particular hold, even after later shipments.
      if(!partial || (stock_remaining_before(ib,hold,stored->id,&at_receipt) && at_receipt==expected_before))
        id=stored->id;
    }
    free_result_list(prior);goto done;
  }
  if (!inventory_record(ib, TABLE_ITEMS, op.item_id) || !inventory_record(ib, TABLE_WAREHOUSES, op.warehouse_id) ||
      op.quantity_milli <= 0) goto done;
  if (op.destination_id && (op.destination_id == op.warehouse_id ||
      !inventory_record(ib, TABLE_WAREHOUSES, op.destination_id))) goto done;
  if (op.action==STOCK_RELEASE) {
    int64_t remaining;
    const db_stock_operation_t *hold=inventory_record(ib,TABLE_STOCK_OPERATIONS,op.original_id);
    if(!stock_remaining(ib,hold,&remaining) || remaining!=(partial?expected_before:op.quantity_milli)) goto done;
  } else if (op.original_id) {
    result_node_t *cancel = inventory_rows(ib, TABLE_STOCK_OPERATIONS, "original_id", op.original_id);
    bool consumed = cancel != NULL || ib->error[0];
    free_result_list(cancel);
    if (consumed) goto done;
  }

  ledger_stock_t old;
  if (!ledger_stock_balance(ib, cfg, op.item_id, op.warehouse_id, &old)) goto done;
  if ((op.action == STOCK_RESERVE || op.action == STOCK_TRANSFER || op.action == STOCK_REVERSE) &&
      old.available < op.quantity_milli) goto done;
  if (op.destination_id) {
    ledger_stock_t destination;
    int64_t ignored;
    if (!ledger_stock_balance(ib, cfg, op.item_id, op.destination_id, &destination) ||
        !money_add(destination.on_hand, op.quantity_milli, &ignored)) goto done;
  }
  stored=(const void*)db_schema_xml(ib,dbInsert,TABLE_STOCK_OPERATIONS,&op);
  id=stored?stored->id:0;
done:
  if (id && send_db_message(ib, dbCommitChanges, 0, NULL)) return id;
  send_db_message(ib, dbRevertChanges, 0, NULL);
  return 0;
}

static int inventory_apply(database_t *ib,database_t *cfg,const char *key,db_stock_operation_t op) {
  return inventory_apply_expected(ib,cfg,key,op,0);
}

int ledger_stock_reserve(database_t *ib, database_t *cfg, const char *key, int item, int warehouse, int64_t quantity) {
  return inventory_apply(ib, cfg, key, (db_stock_operation_t){ .action = STOCK_RESERVE, .item_id = item,
    .warehouse_id = warehouse, .quantity_milli = quantity });
}

int ledger_stock_transfer(database_t *ib, database_t *cfg, const char *key, int item, int warehouse, int destination, int64_t quantity) {
  if (destination <= 0) return 0;
  return inventory_apply(ib, cfg, key, (db_stock_operation_t){ .action = STOCK_TRANSFER, .item_id = item,
    .warehouse_id = warehouse, .destination_id = destination, .quantity_milli = quantity });
}

static int inventory_complete(database_t *ib, database_t *cfg, const char *key, int original, int document, int action) {
  if(!ib || !cfg || !stock_valid_key(key) || ledger_posting_active()) return 0;
  const db_stock_operation_t *op = inventory_record(ib, TABLE_STOCK_OPERATIONS, original);
  if (!op || op->action != (action == STOCK_REVERSE ? STOCK_TRANSFER : STOCK_RESERVE)) return 0;
  int64_t quantity=op->quantity_milli;
  if(action==STOCK_RELEASE) {
    // Recover a successful replay even once all units have been settled.
    result_node_t *prior=stock_receipt(ib,key);
    if(prior) {
      const db_stock_operation_t *r=STOCK_RECORD(db_stock_operation_t,prior);
      int previous=!prior->next && r->action==STOCK_RELEASE && r->original_id==original?r->id:0;
      free_result_list(prior);return previous;
    }
    if(ib->error[0] || !stock_remaining(ib,op,&quantity)) return 0;
  }
  return inventory_apply(ib, cfg, key, (db_stock_operation_t){ .action = action, .item_id = op->item_id,
    .warehouse_id = action == STOCK_REVERSE ? op->destination_id : op->warehouse_id,
    .destination_id = action == STOCK_REVERSE ? op->warehouse_id : 0,
    .quantity_milli = quantity, .original_id = original, .document_id = document });
}

int ledger_stock_release(database_t *ib, database_t *cfg, const char *key, int reservation) {
  return inventory_complete(ib, cfg, key, reservation, 0, STOCK_RELEASE);
}

int ledger_stock_release_quantity(database_t *ib,database_t *cfg,const char *amendment_key,
                                  int reservation,int64_t expected_remaining,int64_t quantity) {
  if(!ib || !cfg || expected_remaining<=0 || quantity<=0 || quantity>=expected_remaining || !stock_amend_key(amendment_key))
    return 0;
  const db_stock_operation_t *hold=inventory_record(ib,TABLE_STOCK_OPERATIONS,reservation);
  if(!hold || hold->action!=STOCK_RESERVE)return 0;
  return inventory_apply_expected(ib,cfg,amendment_key,(db_stock_operation_t){
    .action=STOCK_RELEASE,.item_id=hold->item_id,.warehouse_id=hold->warehouse_id,
    .quantity_milli=quantity,.original_id=reservation},expected_remaining);
}

int ledger_stock_reverse_transfer(database_t *ib, database_t *cfg, const char *key, int transfer) {
  return inventory_complete(ib, cfg, key, transfer, 0, STOCK_REVERSE);
}

// A shipment is exactly one sale, with an explicit allocation for every unit.
// All lines are matched and all reservation reductions + the ordinary posting
// commit in the same edit scope. No new journal action or private schema is needed.
typedef struct { int item; int64_t allocated, invoiced; ledger_stock_t before; } shipment_item_t;
// A batch receipt is identified by its complete set of (hold, quantity) pairs,
// not their order. A changed payload must never acknowledge a prior shipment.
static int replay_shipment(const result_node_t *rows, int document,
                           const ledger_stock_allocation_t *parts, size_t count) {
  bool found[LEDGER_MAX_STOCK_ALLOCATIONS] = {0};
  size_t matched = 0;
  int first = 0;
  for (const result_node_t *n = rows; n; n = n->next) {
    const db_stock_operation_t *op = STOCK_RECORD(db_stock_operation_t, n);
    size_t i = 0;
    while (i < count && parts[i].reservation_id != op->original_id) i++;
    if (i == count || found[i] || op->action != STOCK_FULFILL || op->document_id != document ||
        op->quantity_milli != parts[i].quantity_milli) return 0;
    found[i] = true;
    matched++;
    if (!first || op->id < first) first = op->id;
  }
  return matched == count ? first : 0;
}

int ledger_stock_fulfill_batch(database_t *ib, database_t *cfg, const char *key, int document,
                               const ledger_stock_allocation_t *parts, size_t count) {
  if (!ib || !cfg || !stock_valid_key(key) || document <= 0 || !parts || !count ||
      count > LEDGER_MAX_STOCK_ALLOCATIONS || ledger_posting_active()) return 0;
  for (size_t i = 0; i < count; i++) {
    if (parts[i].reservation_id <= 0 || parts[i].quantity_milli <= 0) return 0;
    for (size_t j = 0; j < i; j++) if (parts[i].reservation_id == parts[j].reservation_id) return 0;
  }
  if (!send_db_message(ib, dbBeginChanges, 0, NULL)) return 0;
  ib->error[0] = 0;
  int receipt = 0;
  result_node_t *prior = stock_receipt(ib, key), *lines = NULL;
  shipment_item_t items[LEDGER_MAX_STOCK_ALLOCATIONS] = {0};
  int sku[LEDGER_MAX_STOCK_ALLOCATIONS] = {0};
  size_t used = 0;
  if (ib->error[0]) goto done;
  if (prior) {
    receipt = replay_shipment(prior, document, parts, count);
    goto done;
  }
  const db_document_t *doc = inventory_record(ib, TABLE_DOCUMENTS, document);
  const db_doc_type_t *type = doc ? inventory_record(cfg, TABLE_DOC_TYPES, doc->doc_type_id) : NULL;
  if (!type || !type->cost_credit_id || doc->posted || doc->warehouse_id <= 0 ||
      ledger_stock_document_fulfilled(ib, document)) goto done;
  int warehouse = doc->warehouse_id;
  // First establish the available amount *per hold*, then total it per SKU.
  for (size_t i = 0; i < count; i++) {
    const db_stock_operation_t *hold = inventory_record(ib, TABLE_STOCK_OPERATIONS, parts[i].reservation_id);
    int64_t left;
    if (!hold || hold->warehouse_id != warehouse || !stock_remaining(ib, hold, &left) ||
        parts[i].quantity_milli > left) goto done;
    size_t j = 0;
    while (j < used && items[j].item != hold->item_id) j++;
    if (j == used) {
      if (!ledger_stock_balance(ib, cfg, hold->item_id, warehouse, &items[j].before)) goto done;
      items[j].item = hold->item_id;
      used++;
    }
    sku[i] = hold->item_id;
    if (!money_add(items[j].allocated, parts[i].quantity_milli, &items[j].allocated)) goto done;
  }
  lines = inventory_rows(ib, TABLE_DOC_LINES, "document_id", document);
  if (!lines || ib->error[0]) goto done;
  for (result_node_t *n = lines; n; n = n->next) {
    const db_doc_line_t *l = STOCK_RECORD(db_doc_line_t, n);
    size_t j = 0;
    while (j < used && items[j].item != l->item_id) j++;
    db_entry_t units = {.exact_money = doc->exact_money, .quantity_milli = l->quantity_milli, .quantity = l->quantity};
    int64_t q;
    if (j == used || !stock_units(&units, &q) || q <= 0 || !money_add(items[j].invoiced, q, &items[j].invoiced))
      goto done;
  }
  for (size_t j = 0; j < used; j++) if (items[j].invoiced != items[j].allocated) goto done;

  // Stage all hold reductions before the normal sale so it sees the released
  // availability. Nothing escapes this edit scope if cost or posting fails.
  for (size_t i = 0; i < count; i++) {
    db_stock_operation_t op = {.action = STOCK_FULFILL, .item_id = sku[i], .warehouse_id = warehouse,
      .original_id = parts[i].reservation_id, .quantity_milli = parts[i].quantity_milli, .document_id = document};
    memcpy(op.source_key, key, strlen(key) + 1);
    const db_stock_operation_t *r = (const void *)db_schema_xml(ib, dbInsert, TABLE_STOCK_OPERATIONS, &op);
    if (!r) { receipt = 0; goto done; }
    if (!receipt || r->id < receipt) receipt = r->id;
  }
  if (!ledger_post(ib, cfg, document)) { receipt = 0; goto done; }
  for (size_t j = 0; j < used; j++) {
    ledger_stock_t after;
    int64_t on_hand, reserved;
    if (!ledger_stock_balance(ib, cfg, items[j].item, warehouse, &after) ||
        !money_add(items[j].before.on_hand, -items[j].allocated, &on_hand) || after.on_hand != on_hand ||
        !money_add(items[j].before.reserved, -items[j].allocated, &reserved) || after.reserved != reserved) {
      receipt = 0;
      goto done;
    }
  }
done:
  free_result_list(lines);
  free_result_list(prior);
  if (receipt && send_db_message(ib, dbCommitChanges, 0, NULL)) return receipt;
  send_db_message(ib, dbRevertChanges, 0, NULL);
  return 0;
}

int ledger_stock_fulfill(database_t *ib, database_t *cfg, const char *key, int reservation, int document) {
  if (!ib || !cfg) return 0;
  const db_stock_operation_t *hold=inventory_record(ib,TABLE_STOCK_OPERATIONS,reservation);
  if(!hold || hold->action!=STOCK_RESERVE) return 0;
  ledger_stock_allocation_t part={reservation,hold->quantity_milli};
  return ledger_stock_fulfill_batch(ib,cfg,key,document,&part,1);
}
