// Operator stock workspace. The inventory service owns every quantity and audit
// rule. This UI only selects a real item/location, reviews a command and saves
// it through the one already-selected financial book provider.
#include "ledger.h"
#include <orion/user/money.h>
#include <inttypes.h>

typedef struct {
  int item, warehouse, unit;
  int action, hold;
  int64_t quantity, expected;
  char reference[65], amendment[65];
  bool changed;
} stock_window_t;

static void *row(database_t *db, int table, int id) {
  return (void *)send_db_message(db, dbFind, table, (void *)(intptr_t)id);
}

static char fraction_separator(void) {
  char sample[16];
  ui_format_number(1.5, 1, sample, sizeof(sample));
  return sample[1] == ',' ? ',' : '.';
}

// Do not round quantities via a double. Display/input use the current language
// decimal separator; separators for groups of thousands are not accepted.
static void qty_text(int64_t thousandths, char out[48]) {
  uint64_t magnitude = thousandths < 0 ? (uint64_t)(-(thousandths + 1)) + 1u : (uint64_t)thousandths;
  snprintf(out, 48, "%s%" PRIu64 "%c%03" PRIu64, thousandths < 0 ? "-" : "",
           magnitude / 1000, fraction_separator(), magnitude % 1000);
  char *end = out + strlen(out);
  while (end > out && end[-1] == '0') *--end = 0;
  if (end > out && (end[-1] == '.' || end[-1] == ',')) end[-1] = 0;
}

static bool text_input(window_t *win, int control, char *out, size_t cap) {
  window_t *box = get_window_item(win, control);
  size_t len = (size_t)send_message(box, edGetText, 0, NULL);
  if (!len || len >= cap) return false;
  send_message(box, edGetText, cap, out);
  return true;
}

static bool read_quantity(window_t *win, int control, bool allow_zero, int64_t *value) {
  char text[48];
  if (!text_input(win, control, text, sizeof(text))) return false;
  char sep = fraction_separator();
  bool fractional = false;
  unsigned places = 0;
  for (char *p = text; *p; p++) {
    if (*p == sep && !fractional && p != text && p[1]) { *p = '.'; fractional = true; }
    else if (*p < '0' || *p > '9' || (fractional && ++places > 3)) return false;
  }
  return money_parse_decimal(text, 3, value) && (allow_zero ? *value >= 0 : *value > 0);
}

static bool read_ref(window_t *win, int control, char out[65]) {
  if (!text_input(win, control, out, 65)) return false;
  for (const char *p = out; *p; p++)
    if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') ||
          *p == '-' || *p == '_' || *p == '.' || *p == '/' || *p == ':')) return false;
  return true;
}

static void invalidate(window_t *win, stock_window_t *s, const char *why) {
  s->action = 0;
  s->reference[0] = 0;
  enable_window(get_window_item(win, ID_WAREHOUSE_STOCK_CONFIRM), false);
  set_window_item_text(win, ID_WAREHOUSE_STOCK_REVIEW, "%s", ui_tr(why));
}

static bool show_balance(window_t *win, stock_window_t *s) {
  ledger_stock_t stock;
  const db_item_t *item = row(g_ledger->ib, TABLE_ITEMS, s->item);
  const db_warehouse_t *wh = row(g_ledger->ib, TABLE_WAREHOUSES, s->warehouse);
  const db_unit_t *unit = item ? row(g_ledger->cfg, TABLE_UNITS, item->unit_id) : NULL;
  if (!item || !wh || !unit || (s->unit && s->unit!=unit->id) || !ledger_stock_balance(g_ledger->ib, g_ledger->cfg, s->item, s->warehouse, &stock)) {
    invalidate(win, s, "A named warehouse, item and base unit are required. No stock has changed.");
    return false;
  }
  s->unit=unit->id;
  char on[48], held[48], avail[48];
  qty_text(stock.on_hand, on); qty_text(stock.reserved, held); qty_text(stock.available, avail);
  set_window_item_text(win, ID_WAREHOUSE_STOCK_ITEM, ui_tr("Item: %s (%s)"), item->name, item->sku);
  set_window_item_text(win, ID_WAREHOUSE_STOCK_LOCATION, ui_tr("Warehouse: %s"), wh->name);
  set_window_item_text(win, ID_WAREHOUSE_STOCK_UNIT, ui_tr("Base unit: %s"), unit->name);
  set_window_item_text(win, ID_WAREHOUSE_STOCK_BALANCE, ui_tr("On hand: %s     Reserved: %s     Available: %s"), on, held, avail);
  return true;
}

static void compare_count(window_t *win, stock_window_t *s) {
  // Clear a separately pending reservation before showing a non-mutating
  // result so Confirm can never be mistaken for accepting an adjustment.
  invalidate(win,s,"");
  set_window_item_text(win,ID_WAREHOUSE_STOCK_COUNT_SHORTFALL,"%s","");
  int64_t counted;
  ledger_stocktake_t row;
  if (!read_quantity(win,ID_WAREHOUSE_STOCK_OBSERVED,true,&counted) ||
      !ledger_stocktake_preview(g_ledger->ib,g_ledger->cfg,s->item,s->warehouse,s->unit,counted,&row)) {
    set_window_item_text(win,ID_WAREHOUSE_STOCK_COUNT_RESULT,"%s",ui_tr("Enter a nonnegative count in the listed goods base unit (up to three decimals)."));
    return;
  }
  char qty[48],delta[48],shortage[48];
  qty_text(row.counted,qty);qty_text(row.variance,delta);qty_text(row.reserved_shortfall,shortage);
  set_window_item_text(win,ID_WAREHOUSE_STOCK_COUNT_RESULT,ui_tr("Counted: %s. Difference from on hand: %s."),qty,delta);
  set_window_item_text(win,ID_WAREHOUSE_STOCK_COUNT_SHORTFALL,ui_tr("Reserved quantity not covered by this count: %s. Not saved."),shortage);
}

static bool review(window_t *win, stock_window_t *s, int action, bool confirming) {
  int hold = 0;
  int64_t original = 0, remaining = 0, q = 0;
  char ref[65], amendment[65]="", key[160], amount[48];
  if (!read_ref(win, ID_WAREHOUSE_STOCK_REFERENCE, ref)) {
    invalidate(win, s, "Use a unique reference of 1–64 letters A–Z, digits, or - _ . / :");
    return false;
  }
  snprintf(key, sizeof(key), "operator/reserve/%s", ref);
  if (!ledger_stock_hold(g_ledger->ib, key, s->item, s->warehouse, &hold, &original, &remaining)) {
    invalidate(win, s, "That reference belongs to a different item or warehouse, or its history cannot be read.");
    return false;
  }
  if (action == ID_WAREHOUSE_STOCK_RESERVE) {
    if (!read_quantity(win, ID_WAREHOUSE_STOCK_QUANTITY, false, &q)) {
      invalidate(win, s, "Enter a positive quantity with at most three decimal places and no grouping.");
      return false;
    }
    if (hold) {
      if (original != q) invalidate(win, s, "That reference already has a different quantity. No change was made.");
      else {
        invalidate(win, s, "");
        qty_text(remaining, amount);
        set_window_item_text(win, ID_WAREHOUSE_STOCK_REVIEW, ui_tr("Already recorded; outstanding: %s. No change was made."), amount);
      }
      return false;
    }
    ledger_stock_t stock;
    if (!ledger_stock_balance(g_ledger->ib, g_ledger->cfg, s->item, s->warehouse, &stock) || stock.available < q) {
      invalidate(win, s, "Insufficient available stock. No change was made.");
      return false;
    }
  } else if (action == ID_WAREHOUSE_STOCK_PARTIAL) {
    if (!hold) { invalidate(win,s,"No operator reservation matches that order line."); return false; }
    if (!read_ref(win,ID_WAREHOUSE_STOCK_AMENDMENT,amendment)) {
      invalidate(win,s,"Enter the order amendment reference (1–64 letters, digits or - _ . / :)."); return false;
    }
    if (!read_quantity(win,ID_WAREHOUSE_STOCK_QUANTITY,false,&q)) {
      invalidate(win,s,"Enter a positive quantity with at most three decimal places and no grouping."); return false;
    }
    snprintf(key,sizeof(key),"amend/1 operator:%d:%s",hold,amendment);
    int prior=0; int64_t released=0;
    if (!ledger_stock_amendment(g_ledger->ib,key,hold,&prior,&released)) {
      invalidate(win,s,"Cannot verify the original amendment. No stock has changed."); return false;
    }
    if (prior) {
      if (released!=q) invalidate(win,s,"That amendment reference already released a different quantity.");
      else {
        invalidate(win,s,""); qty_text(remaining,amount);
        set_window_item_text(win,ID_WAREHOUSE_STOCK_REVIEW,ui_tr("Amendment already saved. Still reserved: %s."),amount);
      }
      return false;
    }
    if (q>=remaining) {
      invalidate(win,s,"Partial release must leave some units reserved. Full cancellation is a separate action."); return false;
    }
  } else {
    if (!hold || remaining <= 0) {
      invalidate(win, s, "No outstanding operator reservation matches that reference.");
      return false;
    }
    q = remaining;
  }
  if (confirming) {
    if (s->action != action || s->quantity != q || s->hold != hold || s->expected != remaining || strcmp(s->reference, ref) || strcmp(s->amendment,amendment)) {
      invalidate(win, s, "The reservation changed. Review it again before confirming.");
      return false;
    }
    return true;
  }
  s->action = action; s->hold = hold; s->quantity = q; s->expected=remaining;
  snprintf(s->amendment,sizeof(s->amendment),"%s",amendment);
  snprintf(s->reference, sizeof(s->reference), "%s", ref);
  qty_text(q, amount);
  if(action==ID_WAREHOUSE_STOCK_PARTIAL) {
    char before[48],after[48]; qty_text(remaining,before); qty_text(remaining-q,after);
    set_window_item_text(win,ID_WAREHOUSE_STOCK_REVIEW,ui_tr("Release %s of %s? %s will remain reserved."),amount,before,after);
  } else set_window_item_text(win, ID_WAREHOUSE_STOCK_REVIEW, action == ID_WAREHOUSE_STOCK_RESERVE ?
    ui_tr("Reserve %s for %s?") : ui_tr("Release %s remaining on %s?"), amount, ref);
  enable_window(get_window_item(win, ID_WAREHOUSE_STOCK_CONFIRM), true);
  return true;
}

static void confirm_stock(window_t *win, stock_window_t *s) {
  if (!s->action || !review(win, s, s->action, true)) return;
  int action = s->action;
  char key[160];
  if(action==ID_WAREHOUSE_STOCK_PARTIAL) snprintf(key,sizeof(key),"amend/1 operator:%d:%s",s->hold,s->amendment);
  else snprintf(key, sizeof(key), "operator/%s/%s", action == ID_WAREHOUSE_STOCK_RESERVE ? "reserve" : "release", s->reference);
  database_t *ib = g_ledger->ib;
  if (!send_db_message(ib, dbBeginChanges, 0, NULL)) { invalidate(win, s, "Could not start the stock change."); return; }
  int receipt = action == ID_WAREHOUSE_STOCK_RESERVE ?
    ledger_stock_reserve(ib, g_ledger->cfg, key, s->item, s->warehouse, s->quantity) :
    action == ID_WAREHOUSE_STOCK_PARTIAL ? ledger_stock_release_quantity(ib,g_ledger->cfg,key,s->hold,s->expected,s->quantity) :
    ledger_stock_release(ib, g_ledger->cfg, key, s->hold);
  if (!receipt) {
    send_db_message(ib, dbRevertChanges, 0, NULL);
    invalidate(win, s, "The reservation changed. Review it again before confirming.");
    show_balance(win, s);
    return;
  }
  bool ok = send_db_message(ib, dbSave, 0, NULL) && send_db_message(ib, dbCommitChanges, 0, NULL);
  if (!ok) {
    send_db_message(ib, dbRevertChanges, 0, NULL);
    invalidate(win, s, "Save was not confirmed. Reopen this book and check the same reference before retrying.");
    enable_window(get_window_item(win, ID_WAREHOUSE_STOCK_RESERVE), false);
    enable_window(get_window_item(win, ID_WAREHOUSE_STOCK_RELEASE), false);
    enable_window(get_window_item(win, ID_WAREHOUSE_STOCK_PARTIAL), false);
    return;
  }
  set_window_item_text(win,ID_WAREHOUSE_STOCK_COUNT_SHORTFALL,"%s","");
  set_window_item_text(win,ID_WAREHOUSE_STOCK_COUNT_RESULT,"%s",ui_tr("Count comparison only. No stock or accounts will change."));
  s->changed = true;
  invalidate(win, s, "Saved to this book.");
  show_balance(win, s);
}

static result_t stock_proc(window_t *win, uint32_t msg, uint32_t wp, void *arg) {
  stock_window_t *s = win->userdata;
  if (msg == evCreate) {
    win->userdata = s = arg;
    bool ok = show_balance(win, s);
    enable_window(get_window_item(win, ID_WAREHOUSE_STOCK_COMPARE), ok);
    enable_window(get_window_item(win, ID_WAREHOUSE_STOCK_RESERVE), ok);
    enable_window(get_window_item(win, ID_WAREHOUSE_STOCK_RELEASE), ok);
    enable_window(get_window_item(win, ID_WAREHOUSE_STOCK_PARTIAL), ok);
    enable_window(get_window_item(win, ID_WAREHOUSE_STOCK_CONFIRM), false);
    return true;
  }
  if (msg == evClose) { end_dialog(win, 0); return true; }
  if (msg != evCommand || !s) return false;
  int id = LOWORD(wp);
  if ((HIWORD(wp) == ednChange || HIWORD(wp) == edUpdate) && (id == ID_WAREHOUSE_STOCK_REFERENCE || id == ID_WAREHOUSE_STOCK_AMENDMENT || id == ID_WAREHOUSE_STOCK_QUANTITY)) {
    invalidate(win, s, ""); return true;
  }
  if ((HIWORD(wp)==ednChange || HIWORD(wp)==edUpdate) && id==ID_WAREHOUSE_STOCK_OBSERVED) {
    invalidate(win,s,"");
    set_window_item_text(win,ID_WAREHOUSE_STOCK_COUNT_SHORTFALL,"%s","");
    set_window_item_text(win,ID_WAREHOUSE_STOCK_COUNT_RESULT,"%s",ui_tr("Count comparison only. No stock or accounts will change."));
    return true;
  }
  if (HIWORD(wp) != btnClicked) return false;
  if (id == ID_WAREHOUSE_STOCK_CLOSE) end_dialog(win, 0);
  else if (id == ID_WAREHOUSE_STOCK_RESERVE || id == ID_WAREHOUSE_STOCK_PARTIAL || id == ID_WAREHOUSE_STOCK_RELEASE) review(win, s, id, false);
  else if (id == ID_WAREHOUSE_STOCK_COMPARE) compare_count(win,s);
  else if (id == ID_WAREHOUSE_STOCK_CONFIRM) confirm_stock(win, s);
  else return false;
  return true;
}

bool ledger_stock_workspace(window_t *parent, int item, int warehouse) {
  stock_window_t state = {.item = item, .warehouse = warehouse};
  show_dialog_from_form(&ledger_warehouse_stock_form, NULL, parent, stock_proc, &state);
  return state.changed;
}
