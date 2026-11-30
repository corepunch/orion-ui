# Ledger refactoring analysis

Reviewed 2026-11-30 against the source as it stands. This is a code-quality and
architecture audit, not a statutory or compliance review; see
`compliance-readiness.md` for the latter.

---

## Top 10 refactoring items, ranked by impact

### 1. `posting.c` — `subconto_for()` / `subjects_of()` only cover 4 analytics tables
**Files:** `posting.c:70–88`
**What to change:** Both functions dispatch on the analytics table name via a chain
of `!strcmp` comparisons: "counterparties", "items", "employees", "assets". Any
subconto kind with a different table name silently returns 0 — the entry records no
analytics on that side. This breaks industry add-ons (warehouses, projects,
cost centres) without touching C.

Replace the two functions with a lookup driven by the `subconto_kinds` table itself:
iterate the account's three slots, compare the kind's `table` field to a small
registered dispatch table, and return the matching object ID. The dispatch table
(table name → offset in `subjects_t`) can be populated once at startup from the
configuration.

**Why it matters:** This is the ceiling on analytics depth for every add-on.
Every entry written today that involves a custom subconto kind silently drops the
analytics dimension. Reports, the account card and settlements are all wrong for
those kinds.

**Effort:** 1–2 days. No schema changes; existing entries are unaffected.

---

### 2. `posting.c` — `ledger_add_entry()` never populates subconto slots 2 and 3
**Files:** `posting.c:147–185`, `posting.c:70–78`
**What to change:** `subjects_t` carries one field per analytics category.
`subconto_for()` only resolves slot 1 (the account's `subconto_kind_id`). Even
though entries have `debit_subconto2_id` / `credit_subconto2_id` /
`debit_subconto3_id` / `credit_subconto3_id`, `ledger_add_entry` always writes 0
into them. The `ledger_subconto_kind` function already handles slots 1–3 correctly
but `subjects_t` and `subconto_for` are not wired to it.

Generalise `subjects_t` to carry three object IDs (or a small array), extend
`subconto_for` to accept a slot index, and populate all three slots in
`ledger_add_entry` and `ledger_turnover`. The report's `build_analysis` already
uses a single subconto_id — it needs to be extended in the same pass.

**Why it matters:** Accounts that the configuration assigns two or three analytics
dimensions (e.g. 10 by warehouse and item, 60 by employee and cost centre) produce
entries with silent zeroes in slots 2 and 3. The account card and analysis reports
show no breakdown.

**Effort:** 2–3 days, including updating the report builders. Requires fixture
comparison against configurations that use multi-slot accounts.

---

### 3. `ledger_ib.c` — `exact_trade_type()` hardcodes configuration codes
**Files:** `ledger_ib.c:23–29`
**What to change:** The function returns `true` only when `settings->code` is
`"ru-2026"` or `"de-2026"`. Any new configuration that wants exact-money
(integer minor-unit) tracking for trade documents requires a C edit and a rebuild.

The right owner for this flag is the document type, not the configuration code.
Add an `exact_money` boolean to `db_doc_type_t` (one column in the schema's
`doc_types` table) and read it there. The check in `ledger_ib` becomes:

```c
static bool exact_trade_type(int id) {
  const db_doc_type_t *type = cfg() ?
    send_db_message(cfg(), dbFind, TABLE_DOC_TYPES, (void*)(intptr_t)id) : NULL;
  return type && type->exact_money;
}
```

The two existing configurations set the flag in their XML; nothing else changes.

**Why it matters:** This is a gate that blocks all future configurations from using
the exact-arithmetic path without a C recompile. It is also a maintenance hazard
because the codes are version-stamped strings — "ru-2027" would silently fall
through to floating-point.

**Effort:** Half a day for the C change plus XML updates for the two configurations.

---

### 4. `posting.c` — `ledger_turnover()` and `ledger_build_reports()` are O(n) over all entries on every call
**Files:** `posting.c:121–145`, `posting.c:1382–1400`
**What to change:** `ledger_turnover` fetches all entries from the database and
scans them linearly every time it is called. During a repost run, `post_goods`
calls it once per document line for cost-of-sales; `build_trial_balance` calls it
once per account; `build_cash_book` and `build_payroll_rows` scan the same sorted
array again. `ledger_posted_entries` mallocs and qsorts a fresh copy of all entries
on each `ledger_build_reports` call.

For an infobase with 10 000 entries and 200 accounts the trial balance alone does
2 000 000 `ledger_account_within` calls, each of which may walk the account tree.

The correct fix depends on which bottleneck dominates in practice (run the existing
`large_infobase_test.py` to measure first):

- **Short path:** pass the already-sorted `r->entries` array into every sub-builder
  instead of re-fetching it, and add a simple hash/array index from account_id to
  entry indices. This is enough for infobases up to ~50 000 entries.
- **Long path:** persist the trial-balance rows incrementally on each post/unpost,
  invalidating only the affected accounts. This is the approach 1C uses with its
  register totals.

**Why it matters:** Report rebuild is on the critical path of every document save.
Slow reports mean slow saves. This becomes the dominant performance issue as
infobase size grows.

**Effort:** 1 day for the short path; 1–2 weeks for incremental registers.

---

### 5. `controller.c` — `payroll_hook` and `preview_entries` copy document fields by hand
**Files:** `controller.c:170–198`, `controller.c:213–241`
**What to change:** Both functions synchronise the in-dialog document record to the
database by manually copying ~15 string and integer fields via `snprintf`. When any
new field is added to `db_document_t` (there have been several recently:
`advance_invoice_refs`, `contract_reference`, `discount_terms`, `legal_note`,
`shipment_reference`, `payment_reference`), every such function must be updated or
it will use stale field values during preview or payroll fill.

The two copy blocks are already identical. Extract a single:

```c
static void sync_doc_fields(db_document_t *dst, const db_document_t *src);
```

function (or use `memcpy` for the string fields in a struct copy, then patch the
pointer fields back). Better still, have `dialog_pull` write directly into the
stored record so no post-pull copy is needed.

**Why it matters:** This is the most likely source of "preview shows wrong entries"
bugs. The pattern will recur every time a new document field is added.

**Effort:** Half a day.

---

### 6. `posting.c` — `ledger_repost_all()` uses a global sort key
**Files:** `posting.c:963–992`
**What to change:** `g_sort_cfg` is a file-scope global set immediately before
`qsort` and read by the comparator `by_posting_order`. The app is currently
single-threaded but this pattern will silently break under any future concurrency
(background repost, CLI mode, test parallelism).

Replace with `qsort_r` and pass `cfg` as the context:

```c
static int by_posting_order(const void *a, const void *b, void *ctx) {
  return doc_order((database_t *)ctx,
    *(db_document_t * const *)a, *(db_document_t * const *)b);
}
// ...
qsort_r(order, (size_t)count, sizeof(*order), by_posting_order, cfg);
```

`qsort_r` is available on all supported platforms (macOS / Linux / Windows via
the POSIX extension). The same pattern should be applied to `by_date` in
`ledger_posted_entries`.

**Effort:** 30 minutes.

---

### 7. `home.c` — helper functions duplicated from `posting.c` and `ledger_ib.c`
**Files:** `home.c:49`, `home.c:70–78`, `posting.c:11`, `posting.c:1339–1347`
**What to change:**
- `home_round2` is identical to `round2` in `posting.c`.
- `home_group` is identical to `account_group` in `posting.c`.
- The leap-year calculation in `check_closing` is a third copy of the formula also
  in `home.c:409` and `ledger_ib.c:50`.

Move `round2` and `account_group` to `ledger.h` as `static inline` or into a
shared `ledger_util.c`, and use them in both files. Use a single leap-year macro:

```c
#define IS_LEAP(y) ((y)%4==0 && ((y)%100!=0 || (y)%400==0))
```

**Why it matters:** Drift between copies causes subtle arithmetic differences that
are hard to track down. The leap-year formula has already diverged: `home.c:409`
uses `y % 4 == 0 && ...` while `ledger_ib.c:50` uses the same but wrapped in
`ledger_valid_date`. A future fix to one will miss the others.

**Effort:** Half a day.

---

### 8. `controller.c` — `kDocumentForms` hardcodes all document form types
**Files:** `controller.c:360–366`
**What to change:** The array maps the string `type->form` to a `form_def_t *` and
a C `winproc_t` hook. Adding a new document form (e.g. a service-order form for an
industry add-on) requires editing this array and recompiling. The form name is a
plain string but the resolution is in C.

The `script-first-architecture.md` migration plan already names this as a target.
The concrete step: replace the array with a registry that accepts entries at
startup from both native code and future Lua contributions. Store a form-name →
`{ form_def_t*, winproc_t }` map populated during `ledger_ui_open`. Existing
entries register themselves; add-ons register theirs via a published API.

**Why it matters:** This is the structural gating issue for custom document
workflows. Until it moves to a registry, every new document kind requires a C
change regardless of how much logic is in Lua.

**Effort:** 2–3 days to build the registry and migrate the five existing entries.

---

### 9. `posting.c` — `PAYROLL_TAX_MAX = 32` stack limit
**Files:** `posting.c:248`, `posting.c:302–309`, `posting.c:519–528`
**What to change:** `line_taxes` returns into a stack-allocated `tax_line_t[32]`.
When the configuration defines more than 32 taxes, it silently returns -1, which
causes posting to fail with no explanation. The German PAP produces many intermediate
calculation steps; a configuration that layers social insurance, solidarity surcharge,
Kirchensteuer and employer contributions can approach this limit.

Replace with a dynamically grown array using the same `realloc` pattern as
`key_set_t` already does. Alternatively, since `line_taxes` is only called twice
and always immediately consumed, pre-count the in-force taxes and allocate exactly
that many.

**Why it matters:** A silent posting failure on payroll documents is a serious bug
that the user will only notice when the posting result is wrong. The 32-entry limit
is an invisible wall.

**Effort:** 2 hours.

---

### 10. `30-invoices.lua` — date and leap-year validation duplicates `ledger_ib.c`
**Files:** `share/stdplugs/30-invoices.lua:9–16`, `ledger_ib.c:44–51`
**What to change:** `M.date()` in the invoice Lua module re-implements ISO date
parsing and leap-year arithmetic that is already enforced by `ledger_valid_date` in
C. The Lua version is slightly different — it allows year 1900+, while the C
version allows year 1+ — and uses `assert` with an English message, while the C
function returns a boolean.

Expose `ledger_valid_date` to Lua as `ledger.valid_date(str)` and call it from
`M.date`. This eliminates the duplicate logic and ensures the same acceptance
criteria at the Lua and C layers.

The same module's `M.required` / `M.check` pattern is clean and should become the
basis for a reusable `ledger.invoice` validation library as more country forms
share it.

**Effort:** 2 hours.

---

## 1C alignment gaps

These are concepts present in 1C:Бухгалтерия that have no equivalent (or only a
partial approximation) in the current Ledger architecture.

### Accumulation registers (регистры накопления)
Ledger uses double-entry journal entries for everything, including stock and payroll
liabilities. 1C separates the general ledger from accumulation registers that track
resource balances (stock quantities, employee leave, VAT to deduct) with their own
dimension sets and turnover/balance views. The closest Ledger has is the
`ledger_turnover()` function, which is a filtered scan of journal entries — not a
dedicated register with its own period-end balance snapshots.

Practical impact: without registers, adding a new tracked dimension (e.g. warehouse,
batch, project) means adding a new analytics slot to accounts and to `subjects_t`
in C. With registers, it would be a new dimension on the register.

### Information registers with period slicing (регистры сведений)
Currency rates in Ledger are plain records in a table. `ledger_rate_on` does a
linear scan to find the most-recent rate on or before a date. 1C stores this as a
periodic information register with an indexed "slice of latest" query. The same
pattern applies to tax rates, exchange rates, and employee salaries. Performance
degrades as historical data grows; period-accuracy is harder to guarantee.

### Posting sequence (последовательность проведения)
1C tracks the last date through which all documents are posted in correct order and
marks later documents as requiring a re-sequence check. Ledger approximates this
only in `check_stale_closing` on the home page (closing documents whose month is no
longer zero). There is no general mechanism to flag that a sale posted before its
receipt has an inconsistent stock cost.

The `exact_stock_order_valid` guard in `posting.c` does prevent the worst case for
exact-money documents, but it only blocks the new posting — it does not flag
existing affected documents for repost.

### Generic subconto resolution beyond 4 tables
1C treats every analytics kind uniformly: the subconto can be from any catalog, and
the entry records its object ID and kind. Ledger hardcodes four analytics tables
(counterparties, items, employees, assets) in `subconto_for`. Extending to a fifth
kind without C changes is not currently possible (see item 1 above).

### Separate tax accounting (налоговый учет)
1C:Бухгалтерия maintains two parallel registers: accounting (БУ) and tax (НУ).
Ledger has fields `debit_tax_minor`, `credit_tax_minor`, `debit_permanent_minor`,
`debit_temporary_minor` on entries, which suggests intent, but:
- These fields are not populated by any existing posting rule (they are only copied
  in reversals and revision snapshots).
- There is no tax accounting report.
- There is no mechanism for a document type to specify different tax and accounting
  amounts.

### Corrective documents (корректировочные документы)
Ledger has a reversal mechanism (linked manual operation with swapped entries) that
covers accounting corrections. It does not have the separate concept of a
corrective invoice: a document that changes the original's amounts and updates the
tax point without creating a new invoice number series. 1C distinguishes
"корректировочный счёт-фактура" (agreed change) from "исправленный счёт-фактура"
(original error). This distinction matters for VAT book entries and filing.

### Period close as a certified milestone
Ledger's close boundary (`TABLE_PERIOD_LOCKS`) rejects writes in the closed period
but does not capture a balance snapshot or certify the balances. 1C's period close
involves confirming the trial balance and can produce regulatory reports. The
`compliance-readiness.md` notes this explicitly: "Closing does not certify the
balances."

---

## Extension architecture improvements

These are structural changes needed before industry add-ons can be built without
touching C.

### Document form registry
`kDocumentForms` in `controller.c` must become a runtime registry (item 8 above).
Until it does, any add-on that contributes a new document form must patch C code.
The registry should accept `{ form_name, form_def, hook, title, new_title }` tuples
and be queryable from Lua via `ledger.form_for_type(type_id)`.

### Catalog and view registry
`ledger_ui_catalog` hardcodes 9 catalog/table name → window ID mappings.
`is_home_table` hardcodes 5 home-page table IDs. Add-ons that contribute new
catalog pages (e.g. a "projects" catalog for a project-accounting add-on) cannot
register their view IDs. Publish a `ledger.register_catalog(name, view_id)` API
and populate it at startup instead of maintaining the C switch.

### Home page row contributions
`ledger_build_home` in `home.c` assembles all home page rows in C with hardcoded
check logic. The `script-first-architecture.md` proposes moving this to Lua. As an
intermediate step, expose a `ledger.home.add_check(fn)` registration API so that
add-ons can contribute attention checks without forking `home.c`. Each registered
function receives the entry array and home context and returns zero or more
`db_home_row_t` rows.

### Record open dispatch
`ledger_open_record` in `controller.c` supports only three table names:
"documents", "counterparties", "items". An add-on with a custom catalog cannot use
the same navigate-to-record pattern. Add a `ledger.register_open_handler(table,
fn)` API for Lua to register additional handlers, and have `ledger_open_record`
fall through to them.

### Two Lua environments
The `script-first-architecture.md` audit notes: "There are currently two Lua
environments: Ledger's shared trusted hook state and Orion's isolated page states."
Recipes use `debug`/`loadfile` and a global `ledger` table. Standard plugins and
add-ons should use the same module-scoped environment. Unify before adding more
APIs: new APIs registered in one environment are invisible to callers in the other.

### Subconto kind registration
When add-ons contribute new analytics dimensions (e.g. a "projects" subconto kind
pointing to a "projects" catalog table), `subconto_for` must resolve them. This
requires the dispatch table from item 1 to be populated from a registration call,
not from a hardcoded list. Publish `ledger.register_subconto_kind(table_name,
subjects_slot)` so that add-on-defined kinds route analytics correctly.

---

*This document was produced from a source audit. Every item names the specific file
and function. No item is a vague recommendation; each has a proposed code change
or API.*
