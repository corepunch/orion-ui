// ledger_script — the configuration's Lua rules and plugins, so that a change
// in the law is a change to <configuration>/rules.lua, not to C.
//
// Loaded in order into one Lua state per configuration:
//   <config_dir>/rules.lua         the configuration's own rules
//   <share>/stdplugs/*.lua       standard Lua features
//   <config_dir>/plugins/*.lua     plugins shipped with the configuration
//   <data_dir>/plugins/*.lua       the organization's own plugins
//
// What a script can define (each is optional):
//   function <name>(ctx)            posting of a document type whose doc_types
//                                   row has script="<name>" (1C: ОбработкаПроведения);
//                                   ctx.document, ctx.type; entries via ledger.entry
//   function <name>(ctx)            a payroll tax whose payroll_taxes row has
//                                   script="<name>": returns the amount; ctx.tax,
//                                   ctx.line, ctx.employee, ctx.document, ctx.ytd,
//                                   ctx.accruals, ctx.withheld, ctx.taxes[code]
//   function <name>(ctx)            a closing step: closing_rules kind="script" script="<name>"
//   ledger.on("post", fn)           fn(ctx) after any document posts (plugins)
//
// The ledger module:
//   ledger.find(db, table, id)              -> record table or nil      ("ib", "documents", 5)
//   ledger.fetch(db, table [, field, value]) -> array of record tables
//   ledger.field(db, table, id, path)        -> text of a field or join path ("counterparty.name")
//   ledger.account(code)                     -> cfg.accounts record or nil
//   ledger.entry{debit=, credit=, amount=, quantity=, content=, counterparty=, item=,
//                employee=, asset=, currency=, currency_amount=}   accounts by code or id
//   ledger.turnover(account [, subconto [, currency]]) -> {dr, cr, dr_qty, cr_qty, dr_cur, cr_cur}
//   ledger.rate(currency_id, date)           -> units of national currency, 0 when unknown
//   ledger.round2(x), ledger.log(text)
//
// Scripts read the databases and write entries; records are copies, so a
// script cannot corrupt the infobase. Errors are logged and the hook fails.

#include "ledger.h"
#include <platform/platform.h>
#include <math.h>
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
#include <limits.h>
#include <float.h>
#include <orion/user/money.h>

static lua_State *g_lua;
static const ledger_post_t *g_post;  // the posting a hook runs for
static int g_handlers;               // registry ref: event name -> array of functions
static bool g_script_writable;
static bool g_script_running;
static int g_script_transactions;
static int g_executors;
static bool g_executor_active;
static bool g_readonly_hook;
static bool g_service_active;
static bool g_service_scope;
static char g_hook_error[512];
int ledger_open_executor(lua_State *L);

static database_t *db_named(lua_State *L, int arg) {
  const char *name = luaL_checkstring(L, arg);
  database_t *db = get_database_by_name(name);
  if (!db) luaL_error(L, "unknown database '%s'", name);
  return db;
}

static const db_table_schema_t *table_named(lua_State *L, database_t *db, int arg) {
  const char *name = luaL_checkstring(L, arg);
  const db_table_schema_t *t = db_schema_table_named(db->schema, name);
  if (!t) luaL_error(L, "unknown table %s.%s", db->name, name);
  return t;
}

// A record as a Lua table of its fields, by the schema's reflection metadata.
static void push_record(lua_State *L, const db_table_schema_t *t, const void *record) {
  if (!record) { lua_pushnil(L); return; }
  lua_createtable(L, 0, t->meta_count);
  for (int i = 0; i < t->meta_count; i++) {
    const db_field_meta_t *f = &t->meta[i];
    const char *p = (const char *)record + f->offset;
    switch (f->type) {
      case DB_TYPE_INT:    lua_pushinteger(L, *(const int *)p); break;
      case DB_TYPE_INT64: {
        int64_t value = *(const int64_t *)p;
        if (value < (int64_t)LUA_MININTEGER || value > (int64_t)LUA_MAXINTEGER) luaL_error(L, "int64 field '%s' exceeds Lua integer range", f->name);
        lua_pushinteger(L, (lua_Integer)value); break;
      }
      case DB_TYPE_BOOL:   lua_pushboolean(L, *(const bool *)p); break;
      case DB_TYPE_FLOAT:  lua_pushnumber(L, *(const float *)p); break;
      case DB_TYPE_DOUBLE: lua_pushnumber(L, *(const double *)p); break;
      default:             lua_pushstring(L, p); break;
    }
    lua_setfield(L, -2, f->name);
  }
}

static int l_find(lua_State *L) {
  database_t *db = db_named(L, 1);
  const db_table_schema_t *t = table_named(L, db, 2);
  const void *record = (const void *)send_db_message(db, dbFind, MAKEDWORD(t->table_id, 0), (void *)(intptr_t)luaL_checkinteger(L, 3));
  push_record(L, t, record);
  return 1;
}

static int l_fetch(lua_State *L) {
  database_t *db = db_named(L, 1);
  const db_table_schema_t *t = table_named(L, db, 2);
  int field = 0;
  void *value = NULL;
  if (!lua_isnoneornil(L, 3)) {
    field = db_schema_field_index(t, luaL_checkstring(L, 3));
    if (field < 0) return luaL_error(L, "unknown field %s.%s", t->name, lua_tostring(L, 3));
    if (t->meta[field].type == DB_TYPE_INT || (t->meta[field].type == DB_TYPE_INT64 && sizeof(intptr_t) >= sizeof(int64_t))) {
      luaL_argcheck(L, lua_isinteger(L, 4), 4, "integer filter expected");
      value = (void *)(intptr_t)lua_tointeger(L, 4);
    } else if (t->meta[field].type == DB_TYPE_STRING || t->meta[field].type == DB_TYPE_DATE) {
      luaL_checktype(L, 4, LUA_TSTRING);
      value = (void *)lua_tostring(L, 4);
    } else return luaL_error(L, "filter supports integer, string and date fields only");
  } else if (!lua_isnoneornil(L, 4)) {
    return luaL_error(L, "filter value requires a field");
  }
  db->error[0] = '\0';
  result_node_t *rows = (result_node_t *)send_db_message(db, dbFetch, MAKEDWORD(t->table_id, field), value);
  if (!rows && db->error[0]) return luaL_error(L, "%s", db->error);
  lua_newtable(L);
  int n = 0;
  for (result_node_t *r = rows; r; r = r->next) { push_record(L, t, *(void **)r->data); lua_rawseti(L, -2, ++n); }
  free_result_list(rows);
  return 1;
}

static int l_field(lua_State *L) {
  database_t *db = db_named(L, 1);
  const db_table_schema_t *t = table_named(L, db, 2);
  const void *record = (const void *)send_db_message(db, dbFind, MAKEDWORD(t->table_id, 0), (void *)(intptr_t)luaL_checkinteger(L, 3));
  char text[512] = "";
  if (record) db_get_field_text(db, t->table_id, record, luaL_checkstring(L, 4), text, sizeof(text));
  lua_pushstring(L, text);
  return 1;
}

static int account_id(lua_State *L, int arg) {
  if (lua_isnoneornil(L, arg)) return 0;
  if (lua_isinteger(L, arg)) return (int)lua_tointeger(L, arg);
  database_t *cfg = g_post ? g_post->cfg : get_database_by_name("cfg");
  const db_account_t *a = (const db_account_t *)send_db_message(cfg, dbFind,
    MAKEDWORD(TABLE_ACCOUNTS, ledger_field(cfg, TABLE_ACCOUNTS, "code")), (void *)luaL_checkstring(L, arg));
  if (!a) luaL_error(L, "unknown account '%s'", lua_tostring(L, arg));
  return a->id;
}

static int l_account(lua_State *L) {
  database_t *cfg = g_post ? g_post->cfg : get_database_by_name("cfg");
  const db_account_t *a = (const db_account_t *)send_db_message(cfg, dbFind,
    MAKEDWORD(TABLE_ACCOUNTS, ledger_field(cfg, TABLE_ACCOUNTS, "code")), (void *)luaL_checkstring(L, 1));
  push_record(L, db_schema_table(cfg->schema, TABLE_ACCOUNTS), a);
  return 1;
}

static double opt_number(lua_State *L, int t, const char *key, double dflt) {
  lua_getfield(L, t, key);
  double v = lua_isnumber(L, -1) ? lua_tonumber(L, -1) : dflt;
  lua_pop(L, 1);
  return v;
}

// ledger.entry{...}: an entry of the document being posted.
static int l_entry(lua_State *L) {
  if (!g_post || g_executor_active || g_readonly_hook) return luaL_error(L, "ledger.entry outside a posting");
  luaL_checktype(L, 1, LUA_TTABLE);
  lua_getfield(L, 1, "debit");  int debit = account_id(L, -1);  lua_pop(L, 1);
  lua_getfield(L, 1, "credit"); int credit = account_id(L, -1); lua_pop(L, 1);
  ledger_subjects_t s = {
    .counterparty    = (int)opt_number(L, 1, "counterparty",    g_post->doc->counterparty_id),
    .item            = (int)opt_number(L, 1, "item",            0),
    .employee        = (int)opt_number(L, 1, "employee",        0),
    .asset           = (int)opt_number(L, 1, "asset",           0),
    .warehouse       = (int)opt_number(L, 1, "warehouse",       0),
    .contract        = (int)opt_number(L, 1, "contract",        0),
    .debit_subconto2 = (int)opt_number(L, 1, "debit_subconto2", 0),
    .debit_subconto3 = (int)opt_number(L, 1, "debit_subconto3", 0),
    .credit_subconto2= (int)opt_number(L, 1, "credit_subconto2",0),
    .credit_subconto3= (int)opt_number(L, 1, "credit_subconto3",0),
  };
  lua_getfield(L, 1, "content");
  const char *content = lua_isstring(L, -1) ? lua_tostring(L, -1) : NULL;
  ledger_add_entry(g_post, debit, credit, opt_number(L, 1, "amount", 0), &s, opt_number(L, 1, "quantity", 0),
                   (int)opt_number(L, 1, "currency", 0), opt_number(L, 1, "currency_amount", 0), content);
  lua_pop(L, 1);
  return 0;
}

static int l_turnover(lua_State *L) {
  if (!g_post) return luaL_error(L, "ledger.turnover outside a posting");
  int slot = (int)luaL_optinteger(L, 4, 1);
  if (slot < 1 || slot > 3) return luaL_argerror(L, 4, "analytics slot must be 1, 2 or 3");
  ledger_turnover_t t = ledger_turnover_slot(g_post, account_id(L, 1), (int)luaL_optinteger(L, 2, -1),
                                             (int)luaL_optinteger(L, 3, -1), slot);
  lua_createtable(L, 0, 6);
  lua_pushnumber(L, t.dr); lua_setfield(L, -2, "dr");         lua_pushnumber(L, t.cr); lua_setfield(L, -2, "cr");
  lua_pushnumber(L, t.dr_qty); lua_setfield(L, -2, "dr_qty"); lua_pushnumber(L, t.cr_qty); lua_setfield(L, -2, "cr_qty");
  lua_pushnumber(L, t.dr_cur); lua_setfield(L, -2, "dr_cur"); lua_pushnumber(L, t.cr_cur); lua_setfield(L, -2, "cr_cur");
  return 1;
}

static int l_rate(lua_State *L) {
  database_t *ib = g_post ? g_post->ib : get_database_by_name("ib");
  lua_pushnumber(L, ledger_rate_on(ib, (int)luaL_checkinteger(L, 1), luaL_checkstring(L, 2)));
  return 1;
}

static int l_round2(lua_State *L) {
  double v = luaL_checknumber(L, 1);
  lua_pushnumber(L, v < 0 ? -floor(-v * 100.0 + 0.5) / 100.0 : floor(v * 100.0 + 0.5) / 100.0);
  return 1;
}

static int l_log(lua_State *L) {
  fprintf(stderr, "[ledger] script: %s\n", luaL_checkstring(L, 1));
  return 0;
}

// ledger.on(event, fn): plugins subscribe to "post".
static int l_on(lua_State *L) {
  const char *event = luaL_checkstring(L, 1);
  luaL_checktype(L, 2, LUA_TFUNCTION);
  lua_rawgeti(L, LUA_REGISTRYINDEX, g_handlers);
  lua_getfield(L, -1, event);
  if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_newtable(L); lua_pushvalue(L, -1); lua_setfield(L, -3, event); }
  lua_pushvalue(L, 2);
  lua_rawseti(L, -2, (lua_Integer)lua_rawlen(L, -2) + 1);
  lua_pop(L, 2);
  return 0;
}

static bool automation_table(const char *name) {
  return !strcmp(name, "items") || !strcmp(name, "counterparties") || !strcmp(name, "rates");
}

static const char *lua_field_type(db_field_type_t type) {
  switch (type) {
    case DB_TYPE_INT: case DB_TYPE_INT64: return "integer";
    case DB_TYPE_BOOL: return "boolean";
    case DB_TYPE_FLOAT: case DB_TYPE_DOUBLE: return "number";
    default: return "string";
  }
}

static int l_schema(lua_State *L) {
  database_t *db = db_named(L, 1);
  const db_table_schema_t *t = table_named(L, db, 2);
  lua_newtable(L);
  lua_pushstring(L, t->name); lua_setfield(L, -2, "name");
  lua_pushboolean(L, !strcmp(db->name, "ib") && automation_table(t->name)); lua_setfield(L, -2, "writable");
  lua_newtable(L);
  for (int i = 0; i < t->meta_count; i++) {
    const db_field_meta_t *f = &t->meta[i];
    lua_newtable(L);
    lua_pushstring(L, f->name); lua_setfield(L, -2, "name");
    lua_pushstring(L, lua_field_type(f->type)); lua_setfield(L, -2, "type");
    lua_pushinteger(L, f->length); lua_setfield(L, -2, "length");
    if (i < t->field_count && t->fields[i].relation_table) {
      lua_pushstring(L, t->fields[i].relation_table); lua_setfield(L, -2, "relation");
    }
    lua_rawseti(L, -2, i + 1);
  }
  lua_setfield(L, -2, "fields");
  return 1;
}

static bool script_iso_date(const char *s) {
  if (!s[0]) return true;
  int y, m, d, used = 0;
  if (strlen(s) != 10 || s[4] != '-' || s[7] != '-' || sscanf(s, "%4d-%2d-%2d%n", &y, &m, &d, &used) != 3 || used != 10) return false;
  for (int i = 0; i < 10; i++) if (i != 4 && i != 7 && (s[i] < '0' || s[i] > '9')) return false;
  static const int days[] = {0,31,28,31,30,31,30,31,31,30,31,30,31};
  return y > 0 && m > 0 && m <= 12 && d > 0 && d <= days[m] + (m == 2 && y % 4 == 0 && (y % 100 != 0 || y % 400 == 0));
}

static int service_int(lua_State *L, int index, const char *field) {
  lua_getfield(L, index, field);
  lua_Integer value = luaL_checkinteger(L, -1);
  if (value <= 0 || value > INT_MAX) luaL_error(L, "invalid %s", field);
  lua_pop(L, 1);
  return (int)value;
}

static int l_service_access(lua_State *L) {
  if (!g_service_active || g_service_scope) return luaL_error(L, "service session unavailable");
  const char *actor = luaL_checkstring(L, 1), *role = luaL_checkstring(L, 2);
  bool admin = !strcmp(role, "admin"), accountant = !strcmp(role, "accountant"), auditor = !strcmp(role, "auditor");
  if (!admin && !accountant && !auditor) return luaL_error(L, "invalid role");
  database_t *ib = get_database_by_name("ib"), *cfg = get_database_by_name("cfg");
  uint32_t caps = DB_ACCESS_READ | ((admin || accountant) && g_script_writable ? DB_ACCESS_WRITE : 0) | (admin ? DB_ACCESS_ADMIN : 0);
  if (!database_set_access(ib, actor, caps, NULL, NULL, NULL) ||
      !database_set_access(cfg, actor, DB_ACCESS_READ, NULL, NULL, NULL)) return luaL_error(L, "cannot set service access");
  if (caps & DB_ACCESS_WRITE) {
    if (!send_db_message(ib, dbBeginChanges, 0, NULL)) return luaL_error(L, "cannot begin service transaction");
    g_service_scope = true;
  }
  return 0;
}

// These additional shared-company profiles allow only explicitly reviewed
// outgoing services, not every local document type with a similar name.
static bool service_review_required(void) {
  // Fail closed for a later configuration added to the transport allowlist.
  // Only the two pre-existing trade profiles have the legacy contract.
  database_t *cfg=get_database_by_name("cfg");
  const db_setting_t *settings=cfg?(const void*)send_db_message(cfg,dbFind,TABLE_SETTINGS,(void*)(intptr_t)1):NULL;
  return !settings || (strcmp(settings->code,"ru-2026") && strcmp(settings->code,"de-2026"));
}
static void service_validate_terms(lua_State *L,database_t *ib,database_t *cfg,int id);
static bool service_trading_type(database_t *cfg, int id) {
  const db_doc_type_t *type = cfg ? (const void *)send_db_message(cfg, dbFind, TABLE_DOC_TYPES, (void *)(intptr_t)id) : NULL;
  if (service_review_required()) return type && !strcmp(type->form,"document") && !strcmp(type->code,"sale") && type->vat_book==1 && type->exact_money;
  return type && !strcmp(type->form, "document") && (!strcmp(type->code, "receipt") || !strcmp(type->code, "sale") ||
    !strcmp(type->code, "incoming_invoice") || !strcmp(type->code, "outgoing_invoice"));
}

static bool executor_field_allowed(const char *allowed, const char *field) {
  for (const char *p = allowed; p && *p; ) {
    size_t n = strcspn(p, ",");
    if (strlen(field) == n && !strncmp(p, field, n)) return true;
    p += n;
    if (*p) p++;
  }
  return false;
}

// Reject fields this action cannot represent. In particular a source's
// price basis, tax applicability or foreign currency must never disappear.
static void checked_action_keys(lua_State *L, int table, const char *allowed, const char *message) {
  table = lua_absindex(L, table);
  luaL_checktype(L, table, LUA_TTABLE);
  lua_pushnil(L);
  while (lua_next(L, table)) {
    size_t size=0;
    const char *name=lua_type(L,-2)==LUA_TSTRING ? lua_tolstring(L,-2,&size) : NULL;
    if (!name || strlen(name)!=size || !executor_field_allowed(allowed,name)) luaL_error(L,"%s",message);
    lua_pop(L, 1);
  }
}

// Copy exact operator facts only. No fallback classification, scheme, rate
// or reference. These are source facts, not signatures or receipts.
static void service_fact_string(lua_State *L, int t, const char *key, char *out, size_t cap) {
  lua_getfield(L,t,key);size_t n=0;
  const char *v=lua_type(L,-1)==LUA_TSTRING?lua_tolstring(L,-1,&n):NULL;
  if (!v || !n || n>=cap || strlen(v)!=n) luaL_error(L,"invalid source fact %s",key);
  bool nonspace=false;
  for(size_t i=0;i<n;i++) {
    unsigned char c=(unsigned char)v[i];
    if(c<32 || c==127) luaL_error(L,"invalid source fact %s",key);
    if(c!=' ') nonspace=true;
  }
  if(!nonspace)luaL_error(L,"blank source fact %s",key);
  memcpy(out,v,n+1);lua_pop(L,1);
}
static void service_draft_facts(lua_State *L,db_document_t *doc,bool creating) {
  lua_getfield(L,1,"supply_facts");
  if(lua_isnil(L,-1)) {
    lua_pop(L,1);
    if(creating && service_review_required())luaL_error(L,"explicit reviewed supply facts required");
    return;
  }
  if(!service_review_required())luaL_error(L,"this configuration has no reviewed company supply-facts contract");
  int t=lua_absindex(L,-1);
  checked_action_keys(L,t,"kind,scheme,reference","unsupported reviewed supply fact");
  char ref[sizeof(doc->comment)];
  service_fact_string(L,t,"kind",doc->supply_kind,sizeof(doc->supply_kind));
  service_fact_string(L,t,"scheme",doc->tax_scheme,sizeof(doc->tax_scheme));
  service_fact_string(L,t,"reference",ref,sizeof(ref));
  if(!creating && doc->comment[0] && strcmp(doc->comment,ref))
    luaL_error(L,"existing source reference cannot be silently replaced");
  memcpy(doc->comment,ref,strlen(ref)+1);lua_pop(L,1);
}

static void service_insert_lines(lua_State *L, int index, database_t *ib, database_t *cfg, int document_id) {
  index = lua_absindex(L, index);
  luaL_checktype(L, index, LUA_TTABLE);
  size_t count = lua_rawlen(L, index);
  if (!count || count > 100) luaL_error(L, "document requires 1 to 100 lines");
  lua_pushnil(L);
  while(lua_next(L,index)) {
    if(!lua_isinteger(L,-2) || lua_tointeger(L,-2)<1 || (size_t)lua_tointeger(L,-2)>count)
      luaL_error(L,"document lines must be a dense array");
    lua_pop(L,1);
  }
  for (size_t i = 1; i <= count; i++) {
    lua_rawgeti(L, index, (lua_Integer)i); luaL_checktype(L, -1, LUA_TTABLE);
    checked_action_keys(L, -1, "item_id,vat_rate_id,quantity,price", "unsupported draft line field");
    int item = service_int(L, -1, "item_id"), vat = service_int(L, -1, "vat_rate_id");
    const db_vat_rate_t *tax = (const void *)send_db_message(cfg, dbFind, TABLE_VAT_RATES, (void *)(intptr_t)vat);
    if (!send_db_message(ib, dbFind, TABLE_ITEMS, (void *)(intptr_t)item) || !tax || !isfinite(tax->rate) || tax->rate <= 0 || tax->rate > 100)
      luaL_error(L, "unknown item or unsupported tax rate");
    int64_t q=0, p=0, cents;
    lua_getfield(L, -1, "quantity");
    if (lua_type(L, -1) != LUA_TSTRING) luaL_error(L, "quantity must be a decimal string");
    size_t n=0; const char *quantity = lua_tolstring(L, -1,&n);
    if (strlen(quantity)!=n || !money_parse_decimal(quantity, 3, &q) || q <= 0 || q > 10000000) luaL_error(L, "invalid quantity");
    lua_pop(L, 1);
    lua_getfield(L, -1, "price");
    if (lua_type(L, -1) != LUA_TSTRING) luaL_error(L, "price must be a decimal string");
    const char *price = lua_tolstring(L, -1,&n);
    if (strlen(price)!=n || !money_parse_decimal(price, 2, &p) || p <= 0 || p > 10000000 || !money_mul_div(q, p, 1000, &cents) || cents <= 0)
      luaL_error(L, "invalid price or line amount");
    lua_pop(L, 1);
    db_doc_line_t line = { .document_id = document_id, .item_id = item, .vat_rate_id = vat,
      .quantity = (double)q / 1000.0, .price = (double)p / 100.0, .quantity_milli = q, .price_minor = p };
    if (!send_db_message(ib, dbInsert, TABLE_DOC_LINES, &line)) luaL_error(L, "cannot create document line");
    lua_pop(L, 1);
  }
}

static int l_service_close_preview(lua_State *L) {
  if (!g_service_active) return luaL_error(L, "service unavailable");
  const char *date = luaL_checkstring(L, 1);
  database_t *ib = get_database_by_name("ib");
  if (!ib || !ledger_valid_date(date)) return luaL_error(L, "invalid close date");
  char boundary[11];
  if (!ledger_period_boundary(ib, boundary, sizeof(boundary)) || (boundary[0] && strcmp(date, boundary) <= 0))
    return luaL_error(L, "invalid or already closed period");
  result_node_t *docs = (void *)send_db_message(ib, dbFetch, MAKEDWORD(TABLE_DOCUMENTS, 0), NULL);
  if (!docs && ib->error[0]) return luaL_error(L, "%s", ib->error);
  int count = 0, first = 0;
  for (result_node_t *n = docs; n; n = n->next) {
    const db_document_t *doc = *(db_document_t **)n->data;
    if (ledger_close_document_blocks(doc, date)) { count++; if (!first || doc->id < first) first = doc->id; }
  }
  free_result_list(docs);
  lua_createtable(L, 0, 3);
  lua_pushinteger(L, count); lua_setfield(L, -2, "blockers");
  lua_pushinteger(L, first); lua_setfield(L, -2, "first_document_id");
  lua_pushstring(L, boundary); lua_setfield(L, -2, "closed_through");
  return 1;
}

// Only the documented service draft fields are written. Omission on update
// preserves the old fact; explicit input is a complete Gregorian ISO date,
// never truncated, coerced, guessed from issue date, or silently cleared.
static void service_draft_date(lua_State *L, int index, const char *key,
                               char *dst, size_t capacity, bool required) {
  lua_getfield(L, index, key);
  if (!required && lua_isnil(L, -1)) { lua_pop(L, 1); return; }
  size_t len = 0;
  const char *value = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, &len) : NULL;
  if (!value || len != 10 || capacity <= len || !ledger_valid_date(value))
    luaL_error(L, "invalid calendar date: %s", key);
  memcpy(dst, value, len + 1);
  lua_pop(L, 1);
}

static bool service_fiscal_window_open(database_t *ib, const db_document_t *doc) {
  return !ledger_period_closed(ib, doc->date) &&
    (!doc->tax_date[0] || !ledger_period_closed(ib, doc->tax_date));
}

static void service_draft_dates(lua_State *L, database_t *ib, db_document_t *doc) {
  service_draft_date(L, 1, "date", doc->date, sizeof(doc->date), true);
  service_draft_date(L, 1, "supply_date", doc->supply_date, sizeof(doc->supply_date), false);
  service_draft_date(L, 1, "tax_date", doc->tax_date, sizeof(doc->tax_date), false);
  service_draft_date(L, 1, "due_date", doc->due_date, sizeof(doc->due_date), false);
  if (!service_fiscal_window_open(ib, doc))
    luaL_error(L, "issue or tax point is in a closed accounting window; review required");
}

static int l_service_create(lua_State *L) {
  if (!g_service_active || !g_script_writable || g_post || g_executor_active) return luaL_error(L, "service write unavailable");
  checked_action_keys(L, 1, "doc_type_id,counterparty_id,date,supply_date,tax_date,due_date,supply_facts,lines", "unsupported draft create field");
  database_t *ib = get_database_by_name("ib"), *cfg = get_database_by_name("cfg");
  if (!ib || !cfg) return luaL_error(L, "database unavailable");
  int type_id = service_int(L, 1, "doc_type_id"), party_id = service_int(L, 1, "counterparty_id");
  if (!service_trading_type(cfg, type_id) ||
      !send_db_message(ib, dbFind, TABLE_COUNTERPARTIES, (void *)(intptr_t)party_id))
    return luaL_error(L, "unsupported document type or counterparty");
  db_document_t doc = { .doc_type_id = type_id, .counterparty_id = party_id };
  service_draft_dates(L, ib, &doc);
  service_draft_facts(L,&doc,true);
  lua_getfield(L, 1, "lines"); luaL_checktype(L, -1, LUA_TTABLE);
  size_t count = lua_rawlen(L, -1);
  if (!count || count > 100) return luaL_error(L, "document requires 1 to 100 lines");
  const db_document_t *inserted = (const void *)send_db_message(ib, dbInsert, TABLE_DOCUMENTS, &doc);
  if (!inserted) return luaL_error(L, "cannot create document");
  int document_id = inserted->id;
  service_insert_lines(L, -1, ib, cfg, document_id);
  lua_pop(L, 1);
  service_validate_terms(L,ib,cfg,document_id);
  lua_pushinteger(L, document_id);
  return 1;
}

static int l_service_replace_lines(lua_State *L) {
  if (!g_service_active || !g_script_writable || g_post || g_executor_active) return luaL_error(L, "service write unavailable");
  checked_action_keys(L,1,"document_id,lines","unsupported draft line replacement field");
  int id = service_int(L, 1, "document_id");
  database_t *ib = get_database_by_name("ib"), *cfg = get_database_by_name("cfg");
  const db_document_t *doc = ib ? (const void *)send_db_message(ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id) : NULL;
  if (!doc || doc->posted || doc->correction_of || !doc->exact_money || ledger_exact_posted(ib, id) ||
      !service_fiscal_window_open(ib, doc) || !service_trading_type(cfg, doc->doc_type_id))
    return luaL_error(L, "document is not an editable exact draft");
  lua_getfield(L, 1, "lines"); luaL_checktype(L, -1, LUA_TTABLE);
  size_t count = lua_rawlen(L, -1);
  if (!count || count > 100) return luaL_error(L, "document requires 1 to 100 lines");
  int parent = db_schema_field_index(db_schema_table(ib->schema, TABLE_DOC_LINES), "document_id");
  result_node_t *old = (result_node_t *)send_db_message(ib, dbFetch, MAKEDWORD(TABLE_DOC_LINES, parent), (void *)(intptr_t)id);
  bool ok = true;
  for (result_node_t *n = old; n; n = n->next) {
    const db_doc_line_t *line = *(db_doc_line_t **)n->data;
    if (!send_db_message(ib, dbDelete, TABLE_DOC_LINES, (void *)(intptr_t)line->id)) { ok = false; break; }
  }
  free_result_list(old);
  if (!ok) return luaL_error(L, "cannot replace document lines");
  service_insert_lines(L, -1, ib, cfg, id);
  lua_pop(L, 1); service_validate_terms(L,ib,cfg,id); lua_pushinteger(L, id); return 1;
}

static int l_service_delete(lua_State *L) {
  if (!g_service_active || !g_script_writable || g_post || g_executor_active) return luaL_error(L, "service write unavailable");
  lua_Integer id = luaL_checkinteger(L, 1);
  database_t *ib = get_database_by_name("ib"), *cfg = get_database_by_name("cfg");
  const db_document_t *doc = ib && id > 0 && id <= INT_MAX ? (const void *)send_db_message(ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id) : NULL;
  if (!doc || doc->posted || doc->correction_of || !doc->exact_money || ledger_exact_posted(ib, (int)id) ||
      ledger_period_closed(ib, doc->date) || !service_trading_type(cfg, doc->doc_type_id))
    return luaL_error(L, "document is not an editable exact draft");
  if (!send_db_message(ib, dbDelete, TABLE_DOCUMENTS, (void *)(intptr_t)id)) return luaL_error(L, "cannot delete draft");
  lua_pushinteger(L, id); return 1;
}

static int l_service_post(lua_State *L) {
  if (!g_service_active || !g_script_writable || g_post || g_executor_active) return luaL_error(L, "service write unavailable");
  lua_Integer id = luaL_checkinteger(L, 1);
  database_t *ib = get_database_by_name("ib"), *cfg = get_database_by_name("cfg");
  const db_document_t *doc = ib && id > 0 && id <= INT_MAX ? (const void *)send_db_message(ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id) : NULL;
  if(doc && !doc->posted)service_validate_terms(L,ib,cfg,(int)id);
  if (!doc || doc->posted || !service_trading_type(cfg, doc->doc_type_id) ||
      !service_fiscal_window_open(ib, doc) || !ledger_post(ib, cfg, (int)id)) return luaL_error(L, "cannot post document");
  lua_pushinteger(L, id); return 1;
}

static int l_service_update(lua_State *L) {
  if (!g_service_active || !g_script_writable || g_post || g_executor_active) return luaL_error(L, "service write unavailable");
  checked_action_keys(L, 1, "document_id,counterparty_id,date,supply_date,tax_date,due_date,supply_facts", "unsupported draft update field");
  int id = service_int(L, 1, "document_id"), party = service_int(L, 1, "counterparty_id");
  database_t *ib = get_database_by_name("ib");
  const db_document_t *doc = ib ? (const void *)send_db_message(ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id) : NULL;
  if (!doc || doc->posted || doc->correction_of || !service_trading_type(get_database_by_name("cfg"), doc->doc_type_id) ||
      !send_db_message(ib, dbFind, TABLE_COUNTERPARTIES, (void *)(intptr_t)party))
    return luaL_error(L, "document is not an editable draft or counterparty is unknown");
  if (!service_fiscal_window_open(ib, doc))
    return luaL_error(L, "original issue or tax point is in a closed accounting window; review required");
  db_document_t changed = *doc;
  changed.counterparty_id = party;
  service_draft_dates(L, ib, &changed);
  service_draft_facts(L,&changed,false);
  if (!send_db_message(ib, dbUpdate, TABLE_DOCUMENTS, &changed)) return luaL_error(L, "cannot update document");
  service_validate_terms(L,ib,get_database_by_name("cfg"),id);
  lua_pushinteger(L, id); return 1;
}

static int l_service_reverse(lua_State *L) {
  if (!g_service_active || !g_script_writable || g_post || g_executor_active) return luaL_error(L, "service write unavailable");
  lua_Integer id = luaL_checkinteger(L, 1);
  const char *date = luaL_checkstring(L, 2), *reason = luaL_checkstring(L, 3);
  if (id <= 0 || id > INT_MAX || !date[0] || !script_iso_date(date) || !reason[0] || strlen(reason) >= 256)
    return luaL_error(L, "invalid reversal arguments");
  database_t *ib = get_database_by_name("ib"), *cfg = get_database_by_name("cfg");
  const db_document_t *doc = ib ? (const void *)send_db_message(ib, dbFind, TABLE_DOCUMENTS, (void *)(intptr_t)id) : NULL;
  if (!doc || !service_trading_type(cfg, doc->doc_type_id)) return luaL_error(L, "unsupported reversal source");
  if(service_review_required())return luaL_error(L,"this reviewed company route does not authorize corrections");
  int result = ledger_reverse_posting(ib, cfg, (int)id, date, reason);
  if (!result) return luaL_error(L, "cannot reverse posting");
  lua_pushinteger(L, result); return 1;
}

static void script_relation(lua_State *L, database_t *db, const db_table_schema_t *t, int field, int id) {
  if (!id || field >= t->field_count || !t->fields[field].relation_table) return;
  const char *relation = t->fields[field].relation_table, *dot = strchr(relation, '.');
  database_t *foreign_db = db;
  const char *table = relation;
  if (dot) {
    char name[64];
    snprintf(name, sizeof(name), "%.*s", (int)(dot - relation), relation);
    foreign_db = get_database_by_name(name);
    table = dot + 1;
  }
  const db_table_schema_t *foreign = foreign_db ? db_schema_table_named(foreign_db->schema, table) : NULL;
  if (!foreign || !send_db_message(foreign_db, dbFind, MAKEDWORD(foreign->table_id, 0), (void *)(intptr_t)id))
    luaL_error(L, "missing reference %s.%s=%d", t->name, t->meta[field].name, id);
}

static int script_read_fields(lua_State *L, database_t *db, const db_table_schema_t *t,
                               int fields, void *record, const char *allowed) {
  const char *name = t->name;
  fields = lua_absindex(L, fields);
  luaL_checktype(L, fields, LUA_TTABLE);
  lua_pushnil(L);
  while (lua_next(L, fields)) {
    if (lua_type(L, -2) != LUA_TSTRING) return luaL_error(L, "field names must be strings");
    const char *key = lua_tostring(L, -2);
    int index = db_schema_field_index(t, key);
    if (index < 0 || !strcmp(key, "id") || (allowed && !executor_field_allowed(allowed, key))) return luaL_error(L, "unknown or protected field %s.%s", name, key);
    const db_field_meta_t *f = &t->meta[index];
    char *p = (char *)record + f->offset;
    switch (f->type) {
      case DB_TYPE_INT: {
        if (!lua_isinteger(L, -1)) return luaL_error(L, "%s requires an integer", key);
        lua_Integer v = lua_tointeger(L, -1);
        if (v < 0 || v > INT_MAX) return luaL_error(L, "%s integer out of range", key);
        script_relation(L, db, t, index, (int)v);
        *(int *)p = (int)v;
        break;
      }
      case DB_TYPE_INT64:
        if (!lua_isinteger(L, -1)) return luaL_error(L, "%s requires a 64-bit integer", key);
        *(int64_t *)p = (int64_t)lua_tointeger(L, -1); break;
      case DB_TYPE_BOOL:
        if (!lua_isboolean(L, -1)) return luaL_error(L, "%s requires a boolean", key);
        *(bool *)p = lua_toboolean(L, -1); break;
      case DB_TYPE_FLOAT: case DB_TYPE_DOUBLE: {
        if (lua_type(L, -1) != LUA_TNUMBER) return luaL_error(L, "%s requires a number", key);
        double v = lua_tonumber(L, -1);
        if (!isfinite(v) || fabs(v) > (f->type == DB_TYPE_FLOAT ? FLT_MAX : DBL_MAX)) return luaL_error(L, "%s number out of range", key);
        if (f->type == DB_TYPE_FLOAT) *(float *)p = (float)v; else *(double *)p = v;
        break;
      }
      default: {
        if (lua_type(L, -1) != LUA_TSTRING) return luaL_error(L, "%s requires a string", key);
        size_t len;
        const char *s = lua_tolstring(L, -1, &len);
        if (f->length <= 0 || len >= (size_t)f->length || strlen(s) != len) return luaL_error(L, "%s string too long or contains NUL", key);
        if (f->type == DB_TYPE_DATE && !script_iso_date(s)) return luaL_error(L, "%s requires an ISO date", key);
        memcpy(p, s, len + 1);
      }
    }
    lua_pop(L, 1);
  }
  return 0;
}

static int script_write(lua_State *L, bool insert, bool validate) {
  if (!validate && (!g_script_writable || !g_script_transactions || g_post))
    return luaL_error(L, "catalog writes require a writable script and ledger.transaction, outside posting");
  const char *name = luaL_checkstring(L, 1);
  if (!automation_table(name)) return luaL_error(L, "table '%s' is not an automation write target", name);
  database_t *db = get_database_by_name("ib");
  if (!db) return luaL_error(L, "infobase unavailable");
  const db_table_schema_t *t = db_schema_table_named(db->schema, name);
  if (!t) return luaL_error(L, "unknown table '%s'", name);
  int fields = validate || insert ? 2 : 3;
  luaL_checktype(L, fields, LUA_TTABLE);
  lua_Integer requested_id = insert ? 0 : luaL_checkinteger(L, validate ? 3 : 2);
  if (requested_id < 0 || requested_id > INT_MAX) return luaL_error(L, "record ID out of range");
  int id = (int)requested_id;
  const void *existing = insert ? NULL : (const void *)send_db_message(db, dbFind, MAKEDWORD(t->table_id, 0), (void *)(intptr_t)id);
  if (!insert && !existing) return luaL_error(L, "missing record %s:%d", name, id);
  void *record = lua_newuserdatauv(L, t->record_size, 0);
  memset(record, 0, t->record_size);
  if (existing) memcpy(record, existing, t->record_size);
  else send_db_message(db, dbInitRecord, t->table_id, record);
  script_read_fields(L, db, t, fields, record, NULL);
  if (!strcmp(name, "items") && ((db_item_t *)record)->price < 0) return luaL_error(L, "price must be nonnegative");
  if (!strcmp(name, "rates")) {
    const db_rate_t *r = record;
    if (r->rate <= 0 || !r->date[0] || r->currency_id <= 0) return luaL_error(L, "rate requires a currency, date and positive rate");
  }
  if (validate) { push_record(L, t, record); return 1; }
  lresult_t result = send_db_message(db, insert ? dbInsert : dbUpdate, t->table_id, record);
  if (!result) return luaL_error(L, "cannot write %s", name);
  push_record(L, t, insert ? (const void *)result : record);
  return 1;
}

static int l_insert(lua_State *L) { return script_write(L, true, false); }
static int l_update(lua_State *L) { return script_write(L, false, false); }

static int l_validate(lua_State *L) { return script_write(L, lua_isnoneornil(L, 3), true); }

static int l_close_through(lua_State *L) {
  if (!g_script_writable || !g_script_transactions || g_post)
    return luaL_error(L, "close_through requires a writable script and ledger.transaction, outside posting");
  const char *date = luaL_checkstring(L, 1);
  database_t *db = get_database_by_name("ib");
  if (!db || !ledger_close_through(db, date)) return luaL_error(L, "cannot close accounting period through %s", date);
  return 0;
}

static int l_reverse(lua_State *L) {
  if (!g_script_writable || !g_script_transactions || g_post)
    return luaL_error(L, "reverse requires a writable script and ledger.transaction, outside posting");
  lua_Integer id = luaL_checkinteger(L, 1);
  const char *date = luaL_checkstring(L, 2), *reason = luaL_checkstring(L, 3);
  if (id <= 0 || id > INT_MAX || !ledger_valid_date(date) || !reason[0] || strlen(reason) >= 256)
    return luaL_error(L, "invalid reversal arguments");
  int result = ledger_reverse_posting(get_database_by_name("ib"), get_database_by_name("cfg"), (int)id, date, reason);
  if (!result) return luaL_error(L, "cannot reverse posting");
  lua_pushinteger(L, result); return 1;
}

static int l_transaction(lua_State *L) {
  if (!g_script_writable || g_post) return luaL_error(L, "transaction requires a writable script outside posting");
  database_t *db = get_database_by_name("ib");
  if (!db || !send_db_message(db, dbBeginChanges, 0, NULL)) return luaL_error(L, "cannot begin transaction");
  g_script_transactions++;
  lua_pushvalue(L, 1);
  int status = lua_pcall(L, 0, LUA_MULTRET, 0);
  g_script_transactions--;
  if (status != LUA_OK) {
    send_db_message(db, dbRevertChanges, 0, NULL);
    return lua_error(L);
  }
  if (!send_db_message(db, dbCommitChanges, 0, NULL)) {
    send_db_message(db, dbRevertChanges, 0, NULL);
    return luaL_error(L, "cannot commit transaction");
  }
  return lua_gettop(L) - 1;
}

static int stock_int(lua_State *L, int arg, bool allow_zero) {
  lua_Integer value = luaL_checkinteger(L, arg);
  if (value < (allow_zero ? 0 : 1) || value > INT_MAX) luaL_argerror(L, arg, "invalid stock record ID");
  return (int)value;
}

static const char *stock_key(lua_State *L) {
  if (!g_script_writable || !g_script_transactions || g_post)
    luaL_error(L, "stock writes require a writable script and ledger.transaction, outside posting");
  size_t size;
  const char *key = luaL_checklstring(L, 1, &size);
  if (size != strlen(key)) luaL_argerror(L, 1, "source key contains NUL");
  return key;
}

static int stock_result(lua_State *L, int id) {
  if (!id) return luaL_error(L, "stock operation rejected: invalid arguments, insufficient stock, or conflicting request");
  lua_pushinteger(L, id);
  return 1;
}

static int l_stock_balance(lua_State *L) {
  ledger_stock_t stock;
  if (!ledger_stock_balance(get_database_by_name("ib"), get_database_by_name("cfg"),
      stock_int(L, 1, false), stock_int(L, 2, true), &stock))
    return luaL_error(L, "cannot read stock balance");
  lua_createtable(L, 0, 3);
  lua_pushinteger(L, stock.on_hand); lua_setfield(L, -2, "on_hand_milli");
  lua_pushinteger(L, stock.reserved); lua_setfield(L, -2, "reserved_milli");
  lua_pushinteger(L, stock.available); lua_setfield(L, -2, "available_milli");
  return 1;
}

static int l_stock_reservation(lua_State *L) {
  size_t n; const char *key=luaL_checklstring(L,1,&n);
  int id=0; int64_t original=0,remaining=0;
  if (lua_gettop(L)!=3 || n!=strlen(key) || !lua_isinteger(L,2) || !lua_isinteger(L,3) ||
      !ledger_stock_hold(get_database_by_name("ib"),key,stock_int(L,2,false),stock_int(L,3,false),&id,&original,&remaining))
    return luaL_error(L,"reservation does not match the specified item and warehouse or is unreadable");
  if (!id) {lua_pushnil(L);return 1;}
  lua_createtable(L,0,3);
  lua_pushinteger(L,id);lua_setfield(L,-2,"id");
  lua_pushinteger(L,original);lua_setfield(L,-2,"original_milli");
  lua_pushinteger(L,remaining);lua_setfield(L,-2,"remaining_milli");
  return 1;
}

static int l_stock_reserve(lua_State *L) {
  const char *key = stock_key(L);
  return stock_result(L, ledger_stock_reserve(get_database_by_name("ib"), get_database_by_name("cfg"),
    key, stock_int(L, 2, false), stock_int(L, 3, false), luaL_checkinteger(L, 4)));
}

static int l_stock_release(lua_State *L) {
  if(lua_gettop(L)!=2)return luaL_error(L,"stock_release cancels the entire remainder; use the explicit quantity amendment action");
  const char *key = stock_key(L);
  return stock_result(L, ledger_stock_release(get_database_by_name("ib"), get_database_by_name("cfg"),
    key, stock_int(L, 2, false)));
}

static int l_stock_release_quantity(lua_State *L) {
  const char *key=stock_key(L);
  if(lua_gettop(L)!=4 || !lua_isinteger(L,3) || !lua_isinteger(L,4))return luaL_error(L,"supply the reviewed remaining and release quantities as exact thousandths");
  return stock_result(L,ledger_stock_release_quantity(get_database_by_name("ib"),get_database_by_name("cfg"),
    key,stock_int(L,2,false),lua_tointeger(L,3),lua_tointeger(L,4)));
}

static int l_stock_transfer(lua_State *L) {
  const char *key = stock_key(L);
  return stock_result(L, ledger_stock_transfer(get_database_by_name("ib"), get_database_by_name("cfg"),
    key, stock_int(L, 2, false), stock_int(L, 3, false), stock_int(L, 4, false), luaL_checkinteger(L, 5)));
}

static int l_stock_reverse_transfer(lua_State *L) {
  const char *key = stock_key(L);
  return stock_result(L, ledger_stock_reverse_transfer(get_database_by_name("ib"), get_database_by_name("cfg"),
    key, stock_int(L, 2, false)));
}

static int l_stock_fulfill(lua_State *L) {
  const char *key = stock_key(L);
  return stock_result(L, ledger_stock_fulfill(get_database_by_name("ib"), get_database_by_name("cfg"),
    key, stock_int(L, 2, false), stock_int(L, 3, false)));
}

static int l_stock_fulfill_batch(lua_State *L) {
  const char *key=stock_key(L);int document=stock_int(L,2,false);
  luaL_checktype(L,3,LUA_TTABLE);
  if(lua_getmetatable(L,3))return luaL_error(L,"stock allocations must be plain data");
  size_t count=lua_rawlen(L,3),seen=0;
  if(!count || count>LEDGER_MAX_STOCK_ALLOCATIONS)return luaL_error(L,"invalid allocation count");
  ledger_stock_allocation_t parts[LEDGER_MAX_STOCK_ALLOCATIONS]={0};
  lua_pushnil(L);
  while(lua_next(L,3)) {
    if(!lua_isinteger(L,-2))return luaL_error(L,"stock allocations must be a dense array");
    lua_Integer index=lua_tointeger(L,-2);
    if(index<1 || (size_t)index>count || !lua_istable(L,-1) || lua_getmetatable(L,-1))
      return luaL_error(L,"invalid stock allocation");
    int row=lua_gettop(L);lua_pushnil(L);
    while(lua_next(L,row)) {
      if(lua_type(L,-2)!=LUA_TSTRING || !lua_isinteger(L,-1))return luaL_error(L,"invalid allocation fields");
      size_t n;const char *field=lua_tolstring(L,-2,&n);lua_Integer value=lua_tointeger(L,-1);
      if(value<=0)return luaL_error(L,"stock allocation values must be positive exact integers");
      if(n==14 && !memcmp(field,"reservation_id",14) && value<=INT_MAX)parts[index-1].reservation_id=(int)value;
      else if(n==14 && !memcmp(field,"quantity_milli",14))parts[index-1].quantity_milli=(int64_t)value;
      else return luaL_error(L,"unknown allocation field or out-of-range record ID");
      lua_pop(L,1);
    }
    if(!parts[index-1].reservation_id || !parts[index-1].quantity_milli)return luaL_error(L,"incomplete stock allocation");
    seen++;lua_pop(L,1);
  }
  if(seen!=count)return luaL_error(L,"stock allocations must be a dense array");
  return stock_result(L,ledger_stock_fulfill_batch(get_database_by_name("ib"),get_database_by_name("cfg"),key,document,parts,count));
}
#include "build/generated/apps/ledger/ledger_api.h"

static bool run_file(const char *path) {
  if (luaL_dofile(g_lua, path) != LUA_OK) {
    fprintf(stderr, "[ledger] script %s: %s\n", path, lua_tostring(g_lua, -1));
    lua_pop(g_lua, 1);
    return false;
  }
  return true;
}

typedef struct { char (*names)[256]; int count, cap; } plugin_list_t;

static bool_t collect_lua(AXdirent const *entry, void *userdata) {
  plugin_list_t *list = userdata;
  const char *ext = strrchr(entry->name, '.');
  if (entry->is_directory || !ext || strcmp(ext, ".lua")) return TRUE;
  if (list->count == list->cap) {
    int cap = list->cap ? list->cap * 2 : 16;
    void *grown = realloc(list->names, (size_t)cap * sizeof(*list->names));
    if (!grown) return FALSE;
    list->names = grown; list->cap = cap;
  }
  snprintf(list->names[list->count++], sizeof(*list->names), "%s", entry->name);
  return TRUE;
}

static int by_name(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

// Plugins load in name order, so a configuration can number them.
static bool run_plugins(const char *dir) {
  plugin_list_t list = {0};
  bool ok = axListDir(dir, collect_lua, &list);
  if (list.count) qsort(list.names, (size_t)list.count, sizeof(*list.names), by_name);
  for (int i = 0; i < list.count; i++) {
    char path[LEDGER_PATH_MAX * 2];
    snprintf(path, sizeof(path), "%s/%s", dir, list.names[i]);
    if (!run_file(path)) ok = false;
  }
  free(list.names);
  return ok;
}

bool ledger_script_open(const char *config_dir, const char *data_dir) {
  ledger_script_close();
  g_lua = luaL_newstate();
  if (!g_lua) { fprintf(stderr, "[ledger] script: cannot create the Lua state\n"); return false; }
  luaL_openlibs(g_lua);
  luaL_newlib(g_lua, kLedgerApi);
  luaL_requiref(g_lua, "ledger.executor", ledger_open_executor, 0);
  lua_setfield(g_lua, -2, "executor");
  lua_setglobal(g_lua, "ledger");
  lua_newtable(g_lua);
  g_executors = luaL_ref(g_lua, LUA_REGISTRYINDEX);
  lua_newtable(g_lua);
  g_handlers = luaL_ref(g_lua, LUA_REGISTRYINDEX);
  char path[LEDGER_PATH_MAX * 2];
  snprintf(path, sizeof(path), "%s/rules.lua", config_dir);
  bool trusted = g_ledger && g_ledger->trusted_transient_intent;
  bool loaded = axPathExists(path) ? run_file(path) : !trusted;
  // Standard and custom plugins use the same deterministic Lua loader.
  snprintf(path, sizeof(path), "%s/../../stdplugs", config_dir);
  if (axPathExists(path)) { if (!run_plugins(path)) loaded = false; }
  else if (trusted) loaded = false;
  snprintf(path, sizeof(path), "%s/plugins", config_dir);
  if (axPathExists(path) && !run_plugins(path)) loaded = false;
  if (data_dir && data_dir[0]) {
    snprintf(path, sizeof(path), "%s/plugins", data_dir);
    // Trusted computation starts in a sealed fresh data directory. No book
    // provided executable plugins are ever part of an accounting intent.
    if (axPathExists(path) && (trusted || !run_plugins(path))) loaded = false;
  }
  if (trusted && !loaded) { ledger_script_close(); return false; }
  return true;
}

bool ledger_script_run(const char *path, bool writable, char *error, size_t error_sz) {
  if (error && error_sz) error[0] = '\0';
  if (!g_lua || g_post || g_script_running || g_script_transactions) {
    if (error && error_sz) snprintf(error, error_sz, "script runtime unavailable or busy");
    return false;
  }
  database_t *db = get_database_by_name("ib");
  if (!db || !send_db_message(db, dbBeginChanges, 0, NULL)) return false;
  int top = lua_gettop(g_lua);
  g_script_writable = writable;
  g_script_running = true;
  bool ok = luaL_dofile(g_lua, path) == LUA_OK;
  g_script_writable = false;
  g_script_running = false;
  if (!ok) {
    if (error && error_sz) snprintf(error, error_sz, "%s", lua_tostring(g_lua, -1));
    send_db_message(db, dbRevertChanges, 0, NULL);
  } else if (!send_db_message(db, writable ? dbCommitChanges : dbRevertChanges, 0, NULL)) {
    if (error && error_sz) snprintf(error, error_sz, "cannot finish script transaction");
    ok = false;
  }
  lua_settop(g_lua, top);
  return ok;
}

int ledger_script_recipe_preview(lua_State *target, const char *id, const char *payload) {
  if (!g_lua || g_lua == target || g_script_running || g_script_writable || g_script_transactions ||
      g_post || !get_database_by_name("ib") || strlen(id) > 120 || strlen(payload) > 1048576) {
    lua_pushnil(target);
    lua_pushliteral(target, "The recipe preview is unavailable.");
    return 2;
  }
  const int top = lua_gettop(g_lua);
  lua_getglobal(g_lua, "ledger");
  if (lua_istable(g_lua, -1)) lua_getfield(g_lua, -1, "automation");
  if (lua_istable(g_lua, -1)) lua_getfield(g_lua, -1, "browser_preview");
  if (lua_isfunction(g_lua, -1)) {
    lua_pushstring(g_lua, id);
    lua_pushstring(g_lua, payload);
    g_script_running = true;
    int status = lua_pcall(g_lua, 2, 2, 0);
    g_script_running = false;
    if (status == LUA_OK && lua_isstring(g_lua, -2) && lua_isboolean(g_lua, -1)) {
      size_t length;
      const char *result = lua_tolstring(g_lua, -2, &length);
      if (length <= 8 * 1024 * 1024) {
        lua_pushlstring(target, result, length);
        lua_pushboolean(target, lua_toboolean(g_lua, -1));
        lua_settop(g_lua, top);
        return 2;
      }
    } else if (status != LUA_OK && lua_isstring(g_lua, -1)) {
      lua_pushnil(target);
      lua_pushstring(target, lua_tostring(g_lua, -1));
      lua_settop(g_lua, top);
      return 2;
    }
  }
  lua_settop(g_lua, top);
  lua_pushnil(target);
  lua_pushliteral(target, "The recipe did not produce a valid preview.");
  return 2;
}

#include "build/generated/apps/ledger/business_bundle.h"

static const ledger_builtin_t *service_bundle_record(const ledger_builtin_t *list,const char *name) {
  for(;list->name;list++) if(!strcmp(list->name,name)) return list;
  return NULL;
}
static const char *service_bundle_lookup(const ledger_builtin_t *list,const char *name) {
  const ledger_builtin_t *r=service_bundle_record(list,name);
  return r?r->text:NULL;
}
// The caller's local host argument, never a request field. Match exact
// bytes against compiled reviewed closures; paths inside the file never run.
static const ledger_builtin_t *service_profile_from_file(const char *path) {
  if(!path) return service_bundle_record(ledger_builtin_profiles,"ledger.accounting");
  FILE *fp=fopen(path,"rb");if(!fp)return NULL;
  unsigned char data[8192];size_t n=fread(data,1,sizeof data,fp);
  bool ok=!ferror(fp)&&feof(fp);fclose(fp);
  if(!ok||!n||n==sizeof data)return NULL;
  for(const ledger_builtin_t *r=ledger_builtin_profiles;r->name;r++)
    if(n==strlen(r->text)&&!memcmp(data,r->text,n))return r;
  return NULL;
}
static int l_service_profile(lua_State *L) {
  lua_pushvalue(L,lua_upvalueindex(1));return 1;
}
static int l_service_builtin(lua_State *L) {
  size_t n;const char *name=luaL_checklstring(L,1,&n);
  const char *body=n==strlen(name)?service_bundle_lookup(ledger_builtin_sources,name):NULL;
  if(!body)return luaL_error(L,"Unknown built-in module");
  lua_pushstring(L,body);return 1;
}
static bool ledger_script_service_with_profile(const char *profile,const char *request,bool writable,char *response,size_t response_sz) {
  if (!g_lua || g_script_running || g_post || !response || !response_sz) return false;
  database_t *db = get_database_by_name("ib");
  if (!db) return false;
  int top = lua_gettop(g_lua);
  lua_newtable(g_lua);
  lua_pushstring(g_lua,profile);lua_pushcclosure(g_lua,l_service_profile,1);lua_setfield(g_lua,-2,"profile");
  lua_pushcfunction(g_lua,l_service_builtin);lua_setfield(g_lua,-2,"builtin");
  lua_pushcfunction(g_lua, l_service_access); lua_setfield(g_lua, -2, "access");
  lua_pushcfunction(g_lua, l_service_close_preview); lua_setfield(g_lua, -2, "close_preview");
  lua_pushcfunction(g_lua, l_service_create); lua_setfield(g_lua, -2, "create");
  lua_pushcfunction(g_lua, l_service_post); lua_setfield(g_lua, -2, "post");
  lua_pushcfunction(g_lua, l_service_delete); lua_setfield(g_lua, -2, "delete");
  lua_pushcfunction(g_lua, l_service_update); lua_setfield(g_lua, -2, "update");
  lua_pushcfunction(g_lua, l_service_replace_lines); lua_setfield(g_lua, -2, "replace_lines");
  lua_pushcfunction(g_lua, l_service_reverse); lua_setfield(g_lua, -2, "reverse");
  lua_setglobal(g_lua, "ledger_service_native");
  lua_getglobal(g_lua, "package"); lua_getfield(g_lua, -1, "path");
  const char *old_path = lua_tostring(g_lua, -1);
  const char *exe = ui_get_exe_dir();
  lua_pushfstring(g_lua, "%s;%s/../share/orion/lua/?.lua;%s/../../share/lua/?.lua", old_path ? old_path : "", exe, exe);
  lua_setfield(g_lua, -3, "path"); lua_pop(g_lua, 2);
  g_script_writable = writable; g_script_running = true; g_service_active = true; g_service_scope = false;
  const char *bootstrap=service_bundle_lookup(ledger_builtin_sources,"service");
  bool ok = bootstrap && luaL_loadbufferx(g_lua,bootstrap,strlen(bootstrap),"@builtin/service.lua","t") == LUA_OK;
  if (ok) { lua_pushstring(g_lua, request); ok = lua_pcall(g_lua, 1, 2, 0) == LUA_OK; }
  if (ok) {
    const char *json = lua_tostring(g_lua, -2);
    if (!json || strlen(json) >= response_sz) ok = false;
    else { snprintf(response, response_sz, "%s", json); ok = lua_toboolean(g_lua, -1); }
  } else {
    fprintf(stderr, "[ledger] service failed: %s\n", lua_tostring(g_lua, -1)); fflush(stderr);
  }
  g_service_active = false; g_script_running = false; g_script_writable = false;
  lua_settop(g_lua, top);
  if (ok && (!g_service_scope || send_db_message(db, dbCommitChanges, 0, NULL))) { g_service_scope = false; return true; }
  if (ok) response[0] = '\0';
  if (g_service_scope) send_db_message(db, dbRevertChanges, 0, NULL);
  g_service_scope = false;
  return false;
}

// Compatibility for the established in-process native service callers. The
// previous path identified the built-in service; it is no longer executable.
bool ledger_script_service(const char *path,const char *request,bool writable,char *response,size_t response_sz) {
  (void)path;
  return ledger_script_service_with_profile(service_bundle_lookup(ledger_builtin_profiles,"ledger.accounting"),request,writable,response,response_sz);
}

void ledger_script_close(void) {
  if (g_lua) lua_close(g_lua);
  g_lua = NULL;
  g_post = NULL;
  g_executor_active = false;
}

bool ledger_script_has(const char *function) {
  if (!g_lua || !function || !function[0]) return false;
  lua_getglobal(g_lua, function);
  bool has = lua_isfunction(g_lua, -1);
  lua_pop(g_lua, 1);
  return has;
}

// Pushes the common context: the document being posted and its type.
static void push_context(const ledger_post_t *p) {
  lua_State *L = g_lua;
  lua_newtable(L);
  push_record(L, db_schema_table(p->ib->schema, TABLE_DOCUMENTS), p->doc);   lua_setfield(L, -2, "document");
  push_record(L, db_schema_table(p->cfg->schema, TABLE_DOC_TYPES), p->type); lua_setfield(L, -2, "type");
  lua_pushnumber(L, p->rate); lua_setfield(L, -2, "rate");
}

// Calls function(ctx) with the context on top of the stack; nresults results stay.
static bool call(const ledger_post_t *p, const char *function, int nresults) {
  lua_State *L = g_lua;
  lua_getglobal(L, function);
  if (!lua_isfunction(L, -1)) {
    lua_pop(L, 2);
    snprintf(g_hook_error, sizeof(g_hook_error), "Validation function '%s' was not found.", function);
    fprintf(stderr, "[ledger] script: no function '%s' in the configuration's rules\n", function);
    return false;
  }
  lua_insert(L, -2);  // function below the context
  const ledger_post_t *outer = g_post;
  g_post = p;
  bool ok = lua_pcall(L, 1, nresults, 0) == LUA_OK;
  g_post = outer;
  if (!ok) {
    snprintf(g_hook_error, sizeof(g_hook_error), "%s", lua_tostring(L, -1));
    fprintf(stderr, "[ledger] script %s: %s\n", function, g_hook_error);
    lua_pop(L, 1);
  }
  return ok;
}

// Uses the same country rules as ordinary posting while the staged draft
// and its lines are visible. Never preview/post entries in order to validate.
static void service_validate_terms(lua_State *L,database_t *ib,database_t *cfg,int id) {
  if(!service_review_required())return;
  db_document_t *doc=(void*)send_db_message(ib,dbFind,TABLE_DOCUMENTS,(void*)(intptr_t)id);
  const db_doc_type_t *type=doc?(void*)send_db_message(cfg,dbFind,TABLE_DOC_TYPES,(void*)(intptr_t)doc->doc_type_id):NULL;
  if(!doc||!doc->exact_money||!service_trading_type(cfg,doc->doc_type_id)||!type)luaL_error(L,"unsupported company draft");
  ledger_post_t ctx={ib,cfg,doc,type,doc->currency_id?doc->rate:1};
  push_context(&ctx);
  bool outer=g_readonly_hook;g_readonly_hook=true;
  bool ok=call(&ctx,"validate_company_service_facts",0);g_readonly_hook=outer;
  if(!ok)luaL_error(L,"reviewed supply facts refused: %s",g_hook_error);
}

bool ledger_script_post(const ledger_post_t *p, const char *function) {
  if (!g_lua) { fprintf(stderr, "[ledger] script: document type '%s' needs rules.lua, none loaded\n", p->type->code); return false; }
  push_context(p);
  return call(p, function, 0);
}

bool ledger_script_validate(const ledger_post_t *p, const char *function) {
  if (!function || !function[0]) return true;
  if (!g_lua) {
    fprintf(stderr, "[ledger] validation: document type '%s' needs rules.lua, none loaded\n", p->type->code);
    return false;
  }
  push_context(p);
  bool outer = g_readonly_hook;
  g_readonly_hook = true;
  bool ok = call(p, function, 0);
  g_readonly_hook = outer;
  return ok;
}

bool ledger_script_print(const ledger_post_t *p, const db_print_form_t *form, char *error, size_t error_sz) {
  if (!form->validate_script[0]) return true;
  if (!g_lua) {
    snprintf(error, error_sz, "%s", ui_tr("Print validation requires the configuration's script runtime."));
    return false;
  }
  push_context(p);
  push_record(g_lua, db_schema_table(p->cfg->schema, TABLE_PRINT_FORMS), form);
  lua_setfield(g_lua, -2, "print_form");
  bool outer = g_readonly_hook;
  g_readonly_hook = true;
  bool ok = call(p, form->validate_script, 0);
  g_readonly_hook = outer;
  if (!ok) snprintf(error, error_sz, "%s", g_hook_error);
  return ok;
}

bool ledger_script_closing(const ledger_post_t *p, const db_closing_rule_t *rule) {
  if (!g_lua || !rule->script[0]) { fprintf(stderr, "[ledger] closing rule %d: kind=script needs script= and rules.lua\n", rule->id); return false; }
  push_context(p);
  push_record(g_lua, db_schema_table(p->cfg->schema, TABLE_CLOSING_RULES), rule);
  lua_setfield(g_lua, -2, "rule");
  return call(p, rule->script, 0);
}

bool ledger_script_tax(const ledger_post_t *p, const db_payroll_tax_t *tax, const db_payroll_line_t *line, double ytd, int accruals,
                       double withheld, const ledger_tax_amount_t *so_far, int so_far_count, double *amount) {
  *amount = 0;
  if (!g_lua) { fprintf(stderr, "[ledger] payroll tax '%s' needs rules.lua, none loaded\n", tax->code); return false; }
  lua_State *L = g_lua;
  push_context(p);
  push_record(L, db_schema_table(p->cfg->schema, TABLE_PAYROLL_TAXES), tax);  lua_setfield(L, -2, "tax");
  push_record(L, db_schema_table(p->ib->schema, TABLE_PAYROLL_LINES), line);  lua_setfield(L, -2, "line");
  const void *emp = (const void *)send_db_message(p->ib, dbFind, MAKEDWORD(TABLE_EMPLOYEES, 0), (void *)(intptr_t)line->employee_id);
  push_record(L, db_schema_table(p->ib->schema, TABLE_EMPLOYEES), emp);       lua_setfield(L, -2, "employee");
  lua_pushnumber(L, ytd);       lua_setfield(L, -2, "ytd");
  lua_pushinteger(L, accruals); lua_setfield(L, -2, "accruals");
  lua_pushnumber(L, withheld);  lua_setfield(L, -2, "withheld");
  lua_newtable(L);  // the taxes computed before this one, by code
  for (int i = 0; i < so_far_count; i++) { lua_pushnumber(L, so_far[i].amount); lua_setfield(L, -2, so_far[i].tax->code); }
  lua_setfield(L, -2, "taxes");
  if (!call(p, tax->script, 1)) return false;
  bool valid = lua_type(L, -1) == LUA_TNUMBER && isfinite(lua_tonumber(L, -1));
  if (valid) *amount = lua_tonumber(L, -1);
  else fprintf(stderr, "[ledger] payroll tax '%s' must return a finite number\n", tax->code);
  lua_pop(L, 1);
  return valid;
}

bool ledger_script_event(const char *event, const ledger_post_t *p) {
  if (!g_lua) return true;
  lua_State *L = g_lua;
  lua_rawgeti(L, LUA_REGISTRYINDEX, g_handlers);
  lua_getfield(L, -1, event);
  if (!lua_istable(L, -1)) { lua_pop(L, 2); return true; }
  int n = (int)lua_rawlen(L, -1);
  for (int i = 1; i <= n; i++) {
    lua_rawgeti(L, -1, i);
    push_context(p);
    const ledger_post_t *outer = g_post;
    g_post = p;
    bool ok = lua_pcall(L, 1, 0, 0) == LUA_OK;
    g_post = outer;
    if (!ok) {
      fprintf(stderr, "[ledger] script on %s: %s\n", event, lua_tostring(L, -1));
      lua_pop(L, 3);
      return false;
    }
  }
  lua_pop(L, 2);
  return true;
}

// The host applies capability-limited plans; workflow policy is a standard plugin.
typedef struct {
  const char *name, *document_fields, *replace_table, *parent_field, *line_fields;
  bool recalculate;
} ledger_executor_spec_t;
#include "build/generated/apps/ledger/executor_contract.h"

static const ledger_executor_spec_t *g_executor_spec;
static bool g_executor_scope;

static const ledger_executor_spec_t *executor_spec(const char *name) {
  for (size_t i = 0; i < ARRAY_LEN(kExecutorSpecs); i++)
    if (!strcmp(kExecutorSpecs[i].name, name)) return &kExecutorSpecs[i];
  return NULL;
}

bool ledger_script_in_executor(void) { return g_executor_active; }

int ledger_exec_register(lua_State *L, const char *operation, int handler) {
  if (!executor_spec(operation)) return luaL_error(L, "unknown executor '%s'", operation);
  if (g_executor_active || g_post || g_script_running) return luaL_error(L, "executor registration is only available during startup");
  lua_rawgeti(L, LUA_REGISTRYINDEX, g_executors);
  lua_getfield(L, -1, operation);
  if (!lua_isnil(L, -1)) return luaL_error(L, "duplicate executor '%s'", operation);
  lua_pop(L, 1);
  lua_pushvalue(L, handler);
  lua_setfield(L, -2, operation);
  lua_pop(L, 1);
  return 0;
}

static void executor_read_record(lua_State *L, const db_table_schema_t *table, int fields, void *record,
                                 const char *allowed, bool required) {
  script_read_fields(L, g_post->ib, table, fields, record, allowed);
  if (!required) return;
  for (const char *p = allowed; p && *p; ) {
    size_t n = strcspn(p, ",");
    char name[128];
    snprintf(name, sizeof(name), "%.*s", (int)n, p);
    lua_getfield(L, fields, name);
    if (lua_isnil(L, -1)) luaL_error(L, "executor result requires '%s'", name);
    lua_pop(L, 1);
    int i = db_schema_field_index(table, name);
    if (i >= 0 && table->fields[i].relation_table && *(const int *)((const char *)record + table->meta[i].offset) <= 0)
      luaL_error(L, "executor result requires a nonempty reference '%s'", name);
    p += n;
    if (*p) p++;
  }
}

static int executor_plan(lua_State *L) {
  const ledger_executor_spec_t *spec = g_executor_spec;
  database_t *ib = g_post->ib;
  lua_rawgeti(L, LUA_REGISTRYINDEX, g_executors);
  lua_getfield(L, -1, spec->name);
  lua_remove(L, -2);
  if (!lua_isfunction(L, -1)) return luaL_error(L, "executor '%s' is not registered", spec->name);
  push_context(g_post);
  lua_call(L, 1, 1);
  checked_action_keys(L, 1, "document,replace", "unsupported executor plan field");
  bool changed = false;
  lua_getfield(L, 1, "document");
  if (!lua_isnil(L, -1)) {
    const db_table_schema_t *table = db_schema_table(ib->schema, TABLE_DOCUMENTS);
    void *record = lua_newuserdatauv(L, table->record_size, 0);
    memcpy(record, g_post->doc, table->record_size);
    executor_read_record(L, table, 2, record, spec->document_fields, false);
    lua_pop(L, 1);
    lua_pushnil(L);
    if (lua_next(L, 2)) { changed = true; lua_pop(L, 2); }
  }
  lua_pop(L, 1);
  lua_getfield(L, 1, "replace");
  if (!lua_isnil(L, -1)) checked_action_keys(L, 2, spec->replace_table, "unsupported executor plan field");
  const db_table_schema_t *child = spec->replace_table[0] ? db_schema_table_named(ib->schema, spec->replace_table) : NULL;
  int parent = child ? db_schema_field_index(child, spec->parent_field) : -1;
  if (child && !lua_isnil(L, 2)) lua_getfield(L, 2, spec->replace_table); else lua_pushnil(L);
  if (!lua_isnil(L, 3)) {
    luaL_checktype(L, 3, LUA_TTABLE);
    changed = true;
    size_t count = lua_rawlen(L, 3);
    lua_pushnil(L);
    while (lua_next(L, 3)) {
      if (!lua_isinteger(L, -2) || lua_tointeger(L, -2) < 1 || (lua_Unsigned)lua_tointeger(L, -2) > count)
        return luaL_error(L, "executor rows must be a dense array");
      lua_pop(L, 1);
    }
    for (size_t i = 1; i <= count; i++) {
      lua_rawgeti(L, 3, i);
      luaL_checktype(L, 4, LUA_TTABLE);
      void *record = lua_newuserdatauv(L, child->record_size, 0);
      send_db_message(ib, dbInitRecord, child->table_id, record);
      executor_read_record(L, child, 4, record, spec->line_fields, true);
      lua_pop(L, 2);
    }
  }
  lua_settop(L, 1);
  if (!changed) return 1;
  if (!send_db_message(ib, dbBeginChanges, 0, NULL)) return luaL_error(L, "cannot begin executor transaction");
  g_executor_scope = true;
  lua_getfield(L, 1, "document");
  if (!lua_isnil(L, 2)) {
    const db_table_schema_t *table = db_schema_table(ib->schema, TABLE_DOCUMENTS);
    void *record = lua_newuserdatauv(L, table->record_size, 0);
    memcpy(record, g_post->doc, table->record_size);
    executor_read_record(L, table, 2, record, spec->document_fields, false);
    if (!send_db_message(ib, dbUpdate, TABLE_DOCUMENTS, record)) return luaL_error(L, "cannot update executor document");
  }
  lua_settop(L, 1);
  lua_getfield(L, 1, "replace");
  if (child && !lua_isnil(L, 2)) lua_getfield(L, 2, spec->replace_table); else lua_pushnil(L);
  if (!lua_isnil(L, 3)) {
    result_node_t *old = (result_node_t *)send_db_message(ib, dbFetch, MAKEDWORD(child->table_id, parent), (void *)(intptr_t)g_post->doc->id);
    bool ok = true;
    for (result_node_t *n = old; n; n = n->next) {
      const void *row = *(void **)n->data;
      int key_field = db_schema_field_index(child, "id");
      int key = *(const int *)((const char *)row + child->meta[key_field].offset);
      if (!send_db_message(ib, dbDelete, child->table_id, (void *)(intptr_t)key)) { ok = false; break; }
    }
    free_result_list(old);
    if (!ok) return luaL_error(L, "cannot replace executor rows");
    for (size_t i = 1; i <= lua_rawlen(L, 3); i++) {
      lua_rawgeti(L, 3, i);
      void *record = lua_newuserdatauv(L, child->record_size, 0);
      send_db_message(ib, dbInitRecord, child->table_id, record);
      executor_read_record(L, child, 4, record, spec->line_fields, true);
      *(int *)((char *)record + child->meta[parent].offset) = g_post->doc->id;
      if (!send_db_message(ib, dbInsert, child->table_id, record)) return luaL_error(L, "cannot insert executor row");
      lua_pop(L, 2);
    }
  }
  if (spec->recalculate) ledger_recalc_document(ib, g_post->cfg, g_post->doc->id);
  lua_settop(L, 1);
  return 1;
}

static bool executor_call(lua_State *L, const ledger_post_t *p, const char *operation) {
  if (g_executor_active || g_post) { lua_pushliteral(L, "nested executor/posting execution is not allowed"); return false; }
  const ledger_executor_spec_t *spec = executor_spec(operation);
  if (!spec) { lua_pushfstring(L, "unknown executor '%s'", operation); return false; }
  g_executor_spec = spec;
  g_executor_active = true;
  g_executor_scope = false;
  g_post = p;
  lua_pushcfunction(L, executor_plan);
  bool ok = lua_pcall(L, 0, 1, 0) == LUA_OK;
  g_post = NULL;
  g_executor_active = false;
  if (g_executor_scope) {
    if (!send_db_message(p->ib, ok ? dbCommitChanges : dbRevertChanges, 0, NULL)) {
      if (ok) {
        send_db_message(p->ib, dbRevertChanges, 0, NULL);
        lua_pop(L, 1); lua_pushliteral(L, "cannot commit executor transaction");
      }
      ok = false;
    }
  }
  g_executor_scope = false;
  return ok;
}

int ledger_exec_execute(lua_State *L, const char *operation, int document_id) {
  if (!g_script_writable) return luaL_error(L, "executor requires a writable script");
  if (document_id <= 0 || lua_tointeger(L, 2) != document_id) return luaL_error(L, "executor document ID out of range");
  database_t *ib = get_database_by_name("ib"), *cfg = get_database_by_name("cfg");
  db_document_t *doc = ib ? (db_document_t *)send_db_message(ib, dbFind, MAKEDWORD(TABLE_DOCUMENTS, 0), (void *)(intptr_t)document_id) : NULL;
  if (!doc || !cfg) return luaL_error(L, "executor document not found");
  const db_doc_type_t *type = (const db_doc_type_t *)send_db_message(cfg, dbFind, MAKEDWORD(TABLE_DOC_TYPES, 0), (void *)(intptr_t)doc->doc_type_id);
  ledger_post_t p = {ib, cfg, doc, type, doc->rate};
  if (!executor_call(L, &p, operation)) return lua_error(L);
  return 1;
}

bool ledger_execute_document(database_t *ib, database_t *cfg, const char *operation, int document_id) {
  const db_document_t *doc = (const db_document_t *)send_db_message(ib, dbFind, MAKEDWORD(TABLE_DOCUMENTS, 0), (void *)(intptr_t)document_id);
  if (!doc) return false;
  if (!g_lua) { fprintf(stderr, "[ledger] executor '%s': script runtime is not open\n", operation); return false; }
  const db_doc_type_t *type = (const db_doc_type_t *)send_db_message(cfg, dbFind, MAKEDWORD(TABLE_DOC_TYPES, 0), (void *)(intptr_t)doc->doc_type_id);
  ledger_post_t p = {ib, cfg, (db_document_t *)doc, type, doc->rate};
  int top = lua_gettop(g_lua);
  bool ok = executor_call(g_lua, &p, operation);
  if (!ok) { fprintf(stderr, "[ledger] executor '%s': %s\n", operation, lua_tostring(g_lua, -1)); fflush(stderr); }
  lua_settop(g_lua, top);
  return ok;
}

#include "build/generated/apps/ledger/executor_lua.h"
