---
layout: default
title: Ledger Lua API
nav_exclude: true
---

# ledger Lua API

<!-- Generated from apps/ledger/ledger-api.xml; do not edit. -->

Ledger's local, trusted Lua API. Function signatures, argument guards, registration, editor annotations and this reference are generated from ledger-api.xml. Record fields come from ledger.orion. All reads return copies. User automation writes only items, counterparties and rates, inside a transaction during an explicitly writable script run. Configuration, posted documents and derived entries are never generic write targets. Existing posting hooks keep their dedicated entry API. No arbitrary downloaded code sandbox is claimed.

## `ledger.find(db, table, id)`

Read one record by its integer ID. Returns nil if it does not exist.

| Argument | Type | Description |
|---|---|---|
| `db` | `string` | Registered database name, normally ib or cfg. |
| `table` | `string` | Schema table name. |
| `id` | `integer` | Record ID. |

**Returns:** `table|nil` — A copy of all stored fields.

```lua
local item = ledger.find("ib", "items", 1)
```

## `ledger.fetch(db, table, field?, value?)`

Read records, optionally filtered by one field's exact value. The filter value is required when field is supplied; integer and string filters are supported.

| Argument | Type | Description |
|---|---|---|
| `db` | `string` | Registered database. |
| `table` | `string` | Schema table. |
| `field` | `string?` | Exact-match field. |
| `value` | `string\|integer?` | Exact-match value. |

**Returns:** `table` — Array of record copies.

## `ledger.field(db, table, id, path)`

Read formatted text of a stored field or a join path. Returns an empty string for a missing record.

| Argument | Type | Description |
|---|---|---|
| `db` | `string` | Database. |
| `table` | `string` | Table. |
| `id` | `integer` | Record ID. |
| `path` | `string` | Field or path such as counterparty.name. |

**Returns:** `string` — Field text.

## `ledger.account(code)`

Find an account in the active configuration by its code.

| Argument | Type | Description |
|---|---|---|
| `code` | `string` | Country-specific account code. |

**Returns:** `table|nil` — Account copy.

## `ledger.entry(entry)`

Add an entry to the document currently being posted. Only available inside posting, closing and post-event hooks. Subject fields (auto-derive analytics from the account's kind): counterparty, item, employee, asset, warehouse, contract. Per-side slot-2/3 explicit overrides (bypass auto-derive when non-zero): debit_subconto2, debit_subconto3, credit_subconto2, credit_subconto3. Other fields: debit, credit (code or ID), amount, quantity, content, currency, currency_amount.

| Argument | Type | Description |
|---|---|---|
| `entry` | `table` | Entry fields. |

**Returns:** `nil` — No values.

## `ledger.turnover(account, subconto?, currency?, slot?)`

Read cumulative turnovers before the current document plus its entries so far. Only available inside posting context.

| Argument | Type | Description |
|---|---|---|
| `account` | `string\|integer` |  |
| `subconto` | `integer?` | Analytics ID; omitted means all. |
| `currency` | `integer?` | Currency ID; omitted means all. |
| `slot` | `integer?` | Analytics slot 1–3. Defaults to 1. |

**Returns:** `table` — dr, cr, dr_qty, cr_qty, dr_cur, cr_cur.

## `ledger.rate(currency_id, date)`

Read the exchange rate on a date. Zero means no rate was found.

| Argument | Type | Description |
|---|---|---|
| `currency_id` | `integer` |  |
| `date` | `string` | ISO date YYYY-MM-DD. |

**Returns:** `number` — National units per foreign unit.

## `ledger.round2(value)`

Round to two decimal places, halves away from zero.

| Argument | Type | Description |
|---|---|---|
| `value` | `number` |  |

**Returns:** `number` — Rounded value.

## `ledger.log(text)`

Write a diagnostic to stderr with the Ledger script prefix.

| Argument | Type | Description |
|---|---|---|
| `text` | `string` |  |

**Returns:** `nil` — No values.

## `ledger.on(event, callback)`

Register an event subscription in the active configuration's Lua state. Currently the platform emits post; callbacks receive a posting context.

| Argument | Type | Description |
|---|---|---|
| `event` | `string` |  |
| `callback` | `function` |  |

**Returns:** `nil` — No values.

## `ledger.schema(db, table)`

Inspect a table's fields, types, lengths, relations and whether it is an automation write target.

| Argument | Type | Description |
|---|---|---|
| `db` | `string` |  |
| `table` | `string` |  |

**Returns:** `table` — name, writable, fields array (name, type, length, relation).

## `ledger.insert(table, fields)`

Create a catalog record through the Ledger datasource lifecycle. Requires a writable script and an active ledger.transaction. Unknown fields, explicit IDs, invalid types, overlong strings, invalid dates and missing foreign references are rejected.

| Argument | Type | Description |
|---|---|---|
| `table` | `string` | items, counterparties or rates. |
| `fields` | `table` | Typed stored field values, excluding id. |

**Returns:** `table` — Inserted record copy with ID.

## `ledger.update(table, id, fields)`

Patch an existing catalog record through its datasource. Same write restrictions and field validation as insert. An ID cannot be changed. Does not repost historical documents.

| Argument | Type | Description |
|---|---|---|
| `table` | `string` | items, counterparties or rates. |
| `id` | `integer` |  |
| `fields` | `table` | Changed field values. |

**Returns:** `table` — Updated record copy.

## `ledger.transaction(callback)`

Run a callback atomically in the infobase editing context. A thrown Lua error reverts every change in the scope and is rethrown. Returning false is an ordinary successful return, not a rollback request. Nested transactions are supported. Requires an explicitly writable script run; unavailable during posting hooks.

| Argument | Type | Description |
|---|---|---|
| `callback` | `function` |  |

**Returns:** `any` — The callback's return values.

```lua
ledger.transaction(function()
  return ledger.update("items", 1, {price = 150})
end)
```

## `ledger.close_through(date)`

Advance the inclusive accounting close date. Requires a writable script inside ledger.transaction; invalid dates and dates that do not advance the boundary are rejected. Closing also rejects any unposted document on or before the requested date and any document with an invalid date; resolve these before closing. A malformed or unexpected stored period lock blocks document changes and further closing until the infobase is recovered. Each successful close records the previous and new boundaries, UTC time, and authenticated actor when available, in the same transaction. Earlier closes have no reconstructed history. The caller must save the infobase after the transaction. There is no reopening API. This history is not tamper-proof and native code can mutate exposed record pointers.

| Argument | Type | Description |
|---|---|---|
| `date` | `string` | Inclusive ISO date YYYY-MM-DD. |

**Returns:** `nil` — No values.

```lua
ledger.transaction(function() ledger.close_through("2026-12-31") end)
```

## `ledger.reverse(document_id, date, reason)`

Create and post one linked manual accounting reversal from the latest matching posting snapshot, in an open period. Requires a writable script inside ledger.transaction. The reason must contain a non-whitespace character. The source remains posted; duplicate reversals, changed entries and missing snapshots are rejected. This is not a corrected invoice or a statutory tax-return correction.

| Argument | Type | Description |
|---|---|---|
| `document_id` | `integer` | Posted source document ID. |
| `date` | `string` | Reversal date in YYYY-MM-DD, no earlier than the source. |
| `reason` | `string` | Nonempty reason, at most 255 bytes. |

**Returns:** `integer` — Created reversal document ID.

```lua
local id = ledger.transaction(function() return ledger.reverse(7, "2026-04-01", "Correction") end)
```

## `ledger.validate(table, fields, id?)`

Validate a catalog insert or patch without writing. Applies the same schema, value, reference and table restrictions as insert/update, and fills datasource defaults. Supplying id validates an update; omitting it validates an insert. Available in read-only runs.

| Argument | Type | Description |
|---|---|---|
| `table` | `string` | Writable catalog table. |
| `fields` | `table` | Typed values excluding id. |
| `id` | `integer?` | Existing record ID for an update. |

**Returns:** `table` — Validated record copy; a new record has id=0 until insertion.

## `ledger.stock_balance(item_id, warehouse_id)`

Read physical on-hand, active reserved and available quantities as exact thousandths. Warehouse zero reads unassigned historical stock. The balance is current over posted entries; marketplace inventory is not a source.

| Argument | Type | Description |
|---|---|---|
| `item_id` | `integer` |  |
| `warehouse_id` | `integer` |  |

**Returns:** `table` — on_hand_milli, reserved_milli, available_milli

## `ledger.stock_reservation(source_key, item_id, warehouse_id)`

Read one reservation by its exact protected source key, item and named warehouse. A missing key returns nil; a conflicting item/location or unreadable history is an error. Read-only, no allocation.

| Argument | Type | Description |
|---|---|---|
| `source_key` | `string` |  |
| `item_id` | `integer` |  |
| `warehouse_id` | `integer` |  |

**Returns:** `table|nil` — id, original_milli, remaining_milli when the matching hold exists.

## `ledger.stock_reserve(source_key, item_id, warehouse_id, quantity_milli)`

Reserve available quantity for a source order or work order. Requires a writable ledger.transaction. All stock mutation keys are unique per infobase and accept a byte-for-byte identical retry; conflicting requests fail.

| Argument | Type | Description |
|---|---|---|
| `source_key` | `string` |  |
| `item_id` | `integer` |  |
| `warehouse_id` | `integer` |  |
| `quantity_milli` | `integer` |  |

**Returns:** `integer` — Reservation operation ID.

## `ledger.stock_release(source_key, reservation_id)`

Release the entire remaining reservation once, without adjusting physical inventory. Requires a writable ledger.transaction.

| Argument | Type | Description |
|---|---|---|
| `source_key` | `string` |  |
| `reservation_id` | `integer` |  |

**Returns:** `integer` — Release operation ID.

## `ledger.stock_release_quantity(amendment_key, reservation_id, expected_remaining_milli, release_milli)`

Amend one existing hold without posting or moving physical stock. Release a positive quantity strictly smaller than the reviewed remaining quantity. Use a unique versioned key beginning with "amend/1 " (including the space) followed by the order amendment reference; legacy stock commands reject this key. An identical retry returns the original receipt even after shipment; different source data or stale remaining quantity fails. A writable ledger.transaction is required.

| Argument | Type | Description |
|---|---|---|
| `amendment_key` | `string` |  |
| `reservation_id` | `integer` |  |
| `expected_remaining_milli` | `integer` |  |
| `release_milli` | `integer` |  |

**Returns:** `integer` — Immutable partial-release operation ID.

## `ledger.stock_transfer(source_key, item_id, warehouse_id, destination_id, quantity_milli)`

Move available physical goods between two named warehouses of the infobase. This does not change pooled monetary inventory valuation. Requires a writable ledger.transaction.

| Argument | Type | Description |
|---|---|---|
| `source_key` | `string` |  |
| `item_id` | `integer` |  |
| `warehouse_id` | `integer` |  |
| `destination_id` | `integer` |  |
| `quantity_milli` | `integer` |  |

**Returns:** `integer` — Transfer operation ID.

## `ledger.stock_reverse_transfer(source_key, transfer_id)`

Reverse one transfer if its destination still has sufficient available stock. Requires a writable ledger.transaction.

| Argument | Type | Description |
|---|---|---|
| `source_key` | `string` |  |
| `transfer_id` | `integer` |  |

**Returns:** `integer` — Transfer reversal operation ID.

## `ledger.stock_fulfill(source_key, reservation_id, document_id)`

Consume one reservation by posting a matching draft goods sale in the same transaction. It must use the same item, complete reserved quantity and warehouse. The reserved quantity is not restored when the accounting sale is separately reversed. Requires a writable ledger.transaction.

| Argument | Type | Description |
|---|---|---|
| `source_key` | `string` |  |
| `reservation_id` | `integer` |  |
| `document_id` | `integer` |  |

**Returns:** `integer` — Fulfillment operation ID.

## `ledger.stock_fulfill_batch(source_key, document_id, allocations)`

Ship exactly one draft goods sale from one named warehouse against one to 128 distinct reservation allocations. A partial quantity leaves the rest held. The entire invoice must match the allocated items and quantities. A retry in any allocation order returns the same receipt without posting again; changing the payload fails. Requires a writable ledger.transaction. No marketplace writes.

| Argument | Type | Description |
|---|---|---|
| `source_key` | `string` |  |
| `document_id` | `integer` |  |
| `allocations` | `table` | Dense array of {reservation_id, quantity_milli} records with integer values. |

**Returns:** `integer` — First append-only stock-operation ID of the shipment.

# Record fields

Generated from `apps/ledger/ledger.orion`. Read methods return these fields as Lua tables.

## `cfg.settings`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `cash_account_id` | `integer` | accounts.id |
| `bank_account_id` | `integer` | accounts.id |
| `payroll_account_id` | `integer` | accounts.id |
| `opening_account_id` | `integer` | accounts.id |
| `code` | `string` |  |
| `name` | `string` |  |
| `country` | `string` |  |
| `currency` | `string` |  |
| `currency_code` | `string` |  |
| `currency_units` | `string` |  |
| `currency_gender` | `string` |  |
| `cents_units` | `string` |  |
| `cents_gender` | `string` |  |
| `language` | `string` |  |
| `tax_name` | `string` |  |
| `tax_id_name` | `string` |  |
| `version` | `string` |  |
| `basis` | `string` |  |

## `cfg.import_options`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `enterprise_data_xml` | `boolean` |  |
| `onecd_file` | `boolean` |  |
| `onecd_stage_xml` | `boolean` |  |
| `unf_odata_catalogs` | `boolean` |  |
| `camt053_v08_preview` | `boolean` |  |

## `cfg.subconto_kinds`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `code` | `string` |  |
| `name` | `string` |  |
| `table` | `string` |  |

## `cfg.accounts`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `subconto_kind_id` | `integer` | subconto_kinds.id |
| `subconto2_kind_id` | `integer` | subconto_kinds.id |
| `subconto3_kind_id` | `integer` | subconto_kinds.id |
| `code` | `string` |  |
| `name` | `string` |  |
| `kind` | `string` |  |
| `section` | `string` |  |
| `currency` | `boolean` |  |

## `cfg.units`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `code` | `string` |  |
| `name` | `string` |  |

## `cfg.vat_rates`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `code` | `string` |  |
| `treatment` | `string` |  |
| `valid_from` | `date` |  |
| `valid_to` | `date` |  |
| `revenue_id` | `integer` | accounts.id |
| `expense_id` | `integer` | accounts.id |
| `output_tax_id` | `integer` | accounts.id |
| `input_tax_id` | `integer` | accounts.id |
| `name` | `string` |  |
| `rate` | `double` |  |

## `cfg.doc_types`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `validate_script` | `string` |  |
| `debit_id` | `integer` | accounts.id |
| `credit_id` | `integer` | accounts.id |
| `vat_debit_id` | `integer` | accounts.id |
| `vat_credit_id` | `integer` | accounts.id |
| `cost_debit_id` | `integer` | accounts.id |
| `cost_credit_id` | `integer` | accounts.id |
| `code` | `string` |  |
| `name` | `string` |  |
| `prefix` | `string` |  |
| `form` | `string` |  |
| `base` | `string` |  |
| `vat_book` | `integer` |  |
| `auto_accounts` | `boolean` |  |
| `script` | `string` |  |
| `description` | `string` |  |
| `exact_money` | `integer` |  |
| `settlement_reversal` | `boolean` |  |

## `cfg.payroll_taxes`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `debit_id` | `integer` | accounts.id |
| `credit_id` | `integer` | accounts.id |
| `code` | `string` |  |
| `name` | `string` |  |
| `rate` | `double` |  |
| `rate_above` | `double` |  |
| `cap_month` | `double` |  |
| `cap_year` | `double` |  |
| `allowance_limit` | `double` |  |
| `withheld` | `boolean` |  |
| `allowance` | `boolean` |  |
| `after_withheld` | `boolean` |  |
| `scale` | `string` |  |
| `rounding` | `string` |  |
| `script` | `string` |  |
| `valid_from` | `date` |  |
| `valid_to` | `date` |  |

## `cfg.tax_scales`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `tax_id` | `integer` | payroll_taxes.id |
| `base_from` | `double` |  |
| `rate` | `double` |  |
| `fixed` | `double` |  |
| `curve` | `double` |  |

## `cfg.closing_rules`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `account_id` | `integer` | accounts.id |
| `target_id` | `integer` | accounts.id |
| `via_id` | `integer` | accounts.id |
| `gain_id` | `integer` | accounts.id |
| `loss_id` | `integer` | accounts.id |
| `kind` | `string` |  |
| `start` | `string` |  |
| `script` | `string` |  |
| `name` | `string` |  |

## `cfg.import_documents`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `doc_type_id` | `integer` | doc_types.id |
| `source_type` | `string` |  |

## `cfg.balance_rules`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `account_id` | `integer` | accounts.id |
| `currency_account_id` | `integer` | accounts.id |
| `document` | `string` |  |
| `credit` | `boolean` |  |

## `cfg.print_forms`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `optional` | `boolean` |  |
| `validate_script` | `string` |  |
| `valid_from` | `date` |  |
| `valid_to` | `date` |  |
| `doc_type_id` | `integer` | doc_types.id |
| `report` | `string` |  |
| `name` | `string` |  |
| `template` | `string` |  |
| `basis` | `string` |  |

## `cfg.regulations`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `area` | `string` |  |
| `title` | `string` |  |
| `reference` | `string` |  |
| `valid_from` | `date` |  |
| `evidence_only` | `boolean` |  |
| `checked_on` | `date` |  |
| `url` | `string` |  |

## `cfg.vat_class_windows`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `activity` | `string` |  |
| `scope` | `string` |  |
| `valid_from` | `date` |  |
| `reviewed_through` | `date` |  |
| `reviewed_on` | `date` |  |
| `vat_rate_id` | `integer` | vat_rates.id |
| `source_id` | `integer` | regulations.id |

## `cfg.supply_evidence_reviews`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `workflow_id` | `integer` | workflow_reviews.id |
| `currency` | `string` |  |
| `seller_registration_above_minor` | `int64` |  |
| `buyer_identification_above_minor` | `int64` |  |
| `source_id` | `integer` | regulations.id |

## `cfg.workflow_reviews`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `code` | `string` |  |
| `family` | `string` |  |
| `scope` | `string` |  |
| `valid_from` | `date` |  |
| `reviewed_through` | `date` |  |
| `reviewed_on` | `date` |  |
| `exclusive_form_id` | `integer` | print_forms.id |
| `rate_source_id` | `integer` | regulations.id |
| `form_source_id` | `integer` | regulations.id |
| `period_source_id` | `integer` | regulations.id |

## `catalog.configurations`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `code` | `string` |  |
| `name` | `string` |  |
| `country` | `string` |  |
| `cloud_example` | `boolean` |  |

## `catalog.languages`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `code` | `string` |  |
| `name` | `string` |  |

## `catalog.choices`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `configuration_id` | `integer` | configurations.id |
| `language_id` | `integer` | languages.id |

## `ib.organizations`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `legal_details` | `string` |  |
| `country_code` | `string` |  |
| `vat_id` | `string` |  |
| `registration_kind` | `string` |  |
| `vat_verified_on` | `date` |  |
| `vat_verification_reference` | `string` |  |
| `name` | `string` |  |
| `tax_id` | `string` |  |
| `kpp` | `string` |  |
| `address` | `string` |  |
| `bank` | `string` |  |
| `bank_account` | `string` |  |
| `bik` | `string` |  |
| `corr_account` | `string` |  |
| `director` | `string` |  |
| `accountant` | `string` |  |
| `cashier` | `string` |  |

## `ib.counterparties`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `country_code` | `string` |  |
| `vat_id` | `string` |  |
| `registration_kind` | `string` |  |
| `vat_verified_on` | `date` |  |
| `vat_verification_reference` | `string` |  |
| `name` | `string` |  |
| `full_name` | `string` |  |
| `tax_id` | `string` |  |
| `kpp` | `string` |  |
| `address` | `string` |  |
| `bank` | `string` |  |
| `bank_account` | `string` |  |
| `bik` | `string` |  |
| `phone` | `string` |  |

## `ib.items`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `unit_id` | `integer` | cfg.units.id |
| `vat_rate_id` | `integer` | cfg.vat_rates.id |
| `sku` | `string` |  |
| `kind` | `string` |  |
| `name` | `string` |  |
| `price` | `double` |  |

## `ib.employees`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `account_id` | `integer` | cfg.accounts.id |
| `name` | `string` |  |
| `position` | `string` |  |
| `tax_id` | `string` |  |
| `birth_date` | `date` |  |
| `hired` | `date` |  |
| `department` | `string` |  |
| `salary` | `double` |  |
| `allowance` | `double` |  |

## `ib.assets`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `account_id` | `integer` | cfg.accounts.id |
| `depreciation_id` | `integer` | cfg.accounts.id |
| `expense_id` | `integer` | cfg.accounts.id |
| `inventory` | `string` |  |
| `name` | `string` |  |
| `cost` | `double` |  |
| `life` | `integer` |  |
| `commissioned` | `date` |  |
| `depreciation_method` | `string` |  |

## `ib.currencies`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `code` | `string` |  |
| `name` | `string` |  |

## `ib.rates`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `currency_id` | `integer` | currencies.id |
| `date` | `date` |  |
| `rate` | `double` |  |

## `ib.contracts`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `counterparty_id` | `integer` | counterparties.id |
| `organization_id` | `integer` | organizations.id |
| `currency_id` | `integer` | currencies.id |
| `number` | `string` |  |
| `date` | `date` |  |
| `name` | `string` |  |
| `kind` | `string` |  |
| `valid_until` | `date` |  |
| `subject` | `string` |  |
| `comment` | `string` |  |

## `ib.bank_accounts`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `organization_id` | `integer` | organizations.id |
| `counterparty_id` | `integer` | counterparties.id |
| `currency_id` | `integer` | currencies.id |
| `name` | `string` |  |
| `number` | `string` |  |
| `bank` | `string` |  |
| `bik` | `string` |  |
| `swift` | `string` |  |
| `corr_account` | `string` |  |
| `bank_id` | `integer` | banks.id |

## `ib.warehouses`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `name` | `string` |  |
| `kind` | `string` |  |
| `address` | `string` |  |
| `keeper` | `string` |  |

## `ib.ext_subconto_kinds`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `code` | `string` |  |
| `name` | `string` |  |
| `table` | `string` |  |

## `ib.ext_accounts`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `subconto_kind_id` | `integer` |  |
| `subconto2_kind_id` | `integer` |  |
| `subconto3_kind_id` | `integer` |  |
| `code` | `string` |  |
| `name` | `string` |  |
| `kind` | `string` |  |
| `section` | `string` |  |
| `currency` | `boolean` |  |

## `ib.analytic_items`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `kind_id` | `integer` |  |
| `code` | `string` |  |
| `name` | `string` |  |

## `ib.import_sources`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `metadata` | `string` |  |
| `guid` | `string` |  |
| `table_name` | `string` |  |
| `record_id` | `integer` |  |
| `catalog_folder_id` | `integer` | import_catalog_folders.id |
| `source_deleted` | `boolean` |  |

## `ib.documents`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `shipper` | `string` |  |
| `consignee` | `string` |  |
| `supply_date` | `date` |  |
| `tax_date` | `date` |  |
| `due_date` | `date` |  |
| `supply_kind` | `string` |  |
| `tax_scheme` | `string` |  |
| `shipment_reference` | `string` |  |
| `payment_reference` | `string` |  |
| `advance_invoice_refs` | `string` |  |
| `contract_reference` | `string` |  |
| `discount_terms` | `string` |  |
| `legal_note` | `string` |  |
| `doc_type_id` | `integer` | cfg.doc_types.id |
| `counterparty_id` | `integer` | counterparties.id |
| `currency_id` | `integer` | currencies.id |
| `contract_id` | `integer` | contracts.id |
| `warehouse_id` | `integer` | warehouses.id |
| `bank_account_id` | `integer` | bank_accounts.id |
| `number` | `string` |  |
| `date` | `date` |  |
| `time` | `string` |  |
| `comment` | `string` |  |
| `import_source` | `string` |  |
| `correction_of` | `integer` | documents.id |
| `rate` | `double` |  |
| `amount` | `double` |  |
| `vat` | `double` |  |
| `total` | `double` |  |
| `exact_money` | `boolean` |  |
| `amount_minor` | `int64` |  |
| `vat_minor` | `int64` |  |
| `total_minor` | `int64` |  |
| `posted` | `boolean` |  |
| `source_posted_state` | `string` |  |
| `bank_transaction` | `string` |  |
| `bank_amount` | `string` |  |

## `ib.doc_lines`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `commodity_code` | `string` |  |
| `origin_code` | `string` |  |
| `origin_name` | `string` |  |
| `customs_reference` | `string` |  |
| `tracking_unit_code` | `string` |  |
| `tracking_unit_name` | `string` |  |
| `tracking_quantity` | `double` |  |
| `tracking_value` | `double` |  |
| `is_traceable` | `boolean` |  |
| `document_id` | `integer` | documents.id |
| `item_id` | `integer` | items.id |
| `vat_rate_id` | `integer` | cfg.vat_rates.id |
| `quantity` | `double` |  |
| `price` | `double` |  |
| `amount` | `double` |  |
| `vat` | `double` |  |
| `total` | `double` |  |
| `quantity_milli` | `int64` |  |
| `price_minor` | `int64` |  |
| `amount_minor` | `int64` |  |
| `vat_minor` | `int64` |  |
| `total_minor` | `int64` |  |

## `ib.payroll_lines`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `document_id` | `integer` | documents.id |
| `employee_id` | `integer` | employees.id |
| `amount` | `double` |  |
| `withheld` | `double` |  |
| `contributions` | `double` |  |
| `net` | `double` |  |

## `ib.asset_lines`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `document_id` | `integer` | documents.id |
| `asset_id` | `integer` | assets.id |
| `amount` | `double` |  |

## `ib.entries`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `document_id` | `integer` | documents.id |
| `debit_id` | `integer` | cfg.accounts.id |
| `credit_id` | `integer` | cfg.accounts.id |
| `debit_subconto_id` | `integer` | ib.{debit.subconto_kind.table}.id |
| `credit_subconto_id` | `integer` | ib.{credit.subconto_kind.table}.id |
| `debit_subconto2_id` | `integer` | ib.{debit.subconto2_kind.table}.id |
| `debit_subconto3_id` | `integer` | ib.{debit.subconto3_kind.table}.id |
| `credit_subconto2_id` | `integer` | ib.{credit.subconto2_kind.table}.id |
| `credit_subconto3_id` | `integer` | ib.{credit.subconto3_kind.table}.id |
| `currency_id` | `integer` | currencies.id |
| `date` | `date` |  |
| `quantity` | `double` |  |
| `currency_amount` | `double` |  |
| `amount` | `double` |  |
| `content` | `string` |  |
| `exact_money` | `boolean` |  |
| `amount_minor` | `int64` |  |
| `quantity_milli` | `int64` |  |
| `debit_tax_set` | `boolean` |  |
| `debit_tax_minor` | `int64` |  |
| `debit_permanent_minor` | `int64` |  |
| `debit_temporary_minor` | `int64` |  |
| `credit_tax_set` | `boolean` |  |
| `credit_tax_minor` | `int64` |  |
| `credit_permanent_minor` | `int64` |  |
| `credit_temporary_minor` | `int64` |  |
| `source_line` | `integer` |  |
| `source_inactive` | `boolean` |  |
| `source_period` | `string` |  |
| `source_amount_exact` | `boolean` |  |
| `debit_quantity_set` | `boolean` |  |
| `credit_quantity_set` | `boolean` |  |
| `debit_quantity_milli` | `int64` |  |
| `credit_quantity_milli` | `int64` |  |
| `source_currencies_set` | `boolean` |  |
| `debit_currency_id` | `integer` | currencies.id |
| `credit_currency_id` | `integer` | currencies.id |
| `debit_currency_amount` | `double` |  |
| `credit_currency_amount` | `double` |  |

## `ib.period_locks`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `closed_through` | `date` |  |

## `ib.posting_revisions`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `document_id` | `integer` | documents.id |
| `doc_type_id` | `integer` |  |
| `action` | `string` |  |
| `recorded_utc` | `string` |  |
| `actor` | `string` |  |
| `number` | `string` |  |
| `date` | `date` |  |
| `amount` | `double` |  |
| `vat` | `double` |  |
| `total` | `double` |  |
| `exact_money` | `boolean` |  |
| `amount_minor` | `int64` |  |
| `vat_minor` | `int64` |  |
| `total_minor` | `int64` |  |
| `lines_captured` | `boolean` |  |
| `bank_transaction` | `string` |  |
| `bank_account_number` | `string` |  |
| `bank_account_id` | `integer` |  |
| `counterparty_id` | `integer` |  |

## `ib.revision_entries`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `revision_id` | `integer` | posting_revisions.id |
| `debit_id` | `integer` |  |
| `credit_id` | `integer` |  |
| `debit_subconto_id` | `integer` |  |
| `credit_subconto_id` | `integer` |  |
| `debit_subconto2_id` | `integer` |  |
| `debit_subconto3_id` | `integer` |  |
| `credit_subconto2_id` | `integer` |  |
| `credit_subconto3_id` | `integer` |  |
| `currency_id` | `integer` |  |
| `date` | `date` |  |
| `quantity` | `double` |  |
| `currency_amount` | `double` |  |
| `amount` | `double` |  |
| `content` | `string` |  |
| `exact_money` | `boolean` |  |
| `amount_minor` | `int64` |  |
| `quantity_milli` | `int64` |  |
| `debit_tax_set` | `boolean` |  |
| `debit_tax_minor` | `int64` |  |
| `debit_permanent_minor` | `int64` |  |
| `debit_temporary_minor` | `int64` |  |
| `credit_tax_set` | `boolean` |  |
| `credit_tax_minor` | `int64` |  |
| `credit_permanent_minor` | `int64` |  |
| `credit_temporary_minor` | `int64` |  |

## `ib.reversal_links`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `original_id` | `integer` |  |
| `reversal_id` | `integer` |  |
| `revision_id` | `integer` |  |

## `ib.report_settings`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `account_id` | `integer` | cfg.accounts.id |
| `subconto_slot` | `integer` |  |
| `date_from` | `date` |  |
| `date_to` | `date` |  |

## `ib.balances`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `account_id` | `integer` | cfg.accounts.id |
| `subaccount` | `boolean` |  |
| `opening_dr` | `double` |  |
| `opening_cr` | `double` |  |
| `debit_turnover` | `double` |  |
| `credit_turnover` | `double` |  |
| `balance_dr` | `double` |  |
| `balance_cr` | `double` |  |

## `ib.card`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `document_id` | `integer` | documents.id |
| `account_id` | `integer` | cfg.accounts.id |
| `subconto_kind_id` | `integer` | cfg.subconto_kinds.id |
| `subconto_id` | `integer` | ib.{subconto_kind.table}.id |
| `corr_id` | `integer` | cfg.accounts.id |
| `date` | `date` |  |
| `debit` | `double` |  |
| `credit` | `double` |  |
| `balance` | `double` |  |
| `content` | `string` |  |

## `ib.analysis_rows`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `account_id` | `integer` | cfg.accounts.id |
| `subconto_kind_id` | `integer` | cfg.subconto_kinds.id |
| `subconto_id` | `integer` | ib.{subconto_kind.table}.id |
| `opening_dr` | `double` |  |
| `opening_cr` | `double` |  |
| `debit_turnover` | `double` |  |
| `credit_turnover` | `double` |  |
| `balance_dr` | `double` |  |
| `balance_cr` | `double` |  |

## `ib.vat_book`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `document_id` | `integer` | documents.id |
| `counterparty_id` | `integer` | counterparties.id |
| `vat_rate_id` | `integer` | cfg.vat_rates.id |
| `book` | `integer` |  |
| `date` | `date` |  |
| `total` | `double` |  |
| `amount` | `double` |  |
| `vat` | `double` |  |

## `ib.vat_summary`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `vat_rate_id` | `integer` | cfg.vat_rates.id |
| `book` | `integer` |  |
| `documents` | `integer` |  |
| `total` | `double` |  |
| `amount` | `double` |  |
| `vat` | `double` |  |

## `ib.journal_rows`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `document_id` | `integer` | documents.id |
| `debit_id` | `integer` | cfg.accounts.id |
| `credit_id` | `integer` | cfg.accounts.id |
| `debit_subconto_id` | `integer` | ib.{debit.subconto_kind.table}.id |
| `credit_subconto_id` | `integer` | ib.{credit.subconto_kind.table}.id |
| `debit_subconto2_id` | `integer` | ib.{debit.subconto2_kind.table}.id |
| `debit_subconto3_id` | `integer` | ib.{debit.subconto3_kind.table}.id |
| `credit_subconto2_id` | `integer` | ib.{credit.subconto2_kind.table}.id |
| `credit_subconto3_id` | `integer` | ib.{credit.subconto3_kind.table}.id |
| `currency_id` | `integer` | currencies.id |
| `date` | `date` |  |
| `quantity` | `double` |  |
| `currency_amount` | `double` |  |
| `amount` | `double` |  |
| `content` | `string` |  |
| `debit_tax_set` | `boolean` |  |
| `debit_tax_minor` | `int64` |  |
| `debit_permanent_minor` | `int64` |  |
| `debit_temporary_minor` | `int64` |  |
| `credit_tax_set` | `boolean` |  |
| `credit_tax_minor` | `int64` |  |
| `credit_permanent_minor` | `int64` |  |
| `credit_temporary_minor` | `int64` |  |

## `ib.cash_book`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `document_id` | `integer` | documents.id |
| `corr_id` | `integer` | cfg.accounts.id |
| `subconto_id` | `integer` | ib.{corr.subconto_kind.table}.id |
| `date` | `date` |  |
| `content` | `string` |  |
| `receipt` | `double` |  |
| `expense` | `double` |  |
| `balance` | `double` |  |
| `summary` | `boolean` |  |

## `ib.asset_rows`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `asset_id` | `integer` | assets.id |
| `cost` | `double` |  |
| `monthly` | `double` |  |
| `depreciation` | `double` |  |
| `residual` | `double` |  |

## `ib.payroll_rows`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `employee_id` | `integer` | employees.id |
| `opening` | `double` |  |
| `accrued` | `double` |  |
| `deducted` | `double` |  |
| `closing` | `double` |  |

## `ib.home_rows`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `document_id` | `integer` | documents.id |
| `doc_type_id` | `integer` | cfg.doc_types.id |
| `account_id` | `integer` | cfg.accounts.id |
| `counterparty_id` | `integer` | counterparties.id |
| `card` | `integer` |  |
| `date` | `date` |  |
| `kind` | `string` |  |
| `title` | `string` |  |
| `detail` | `string` |  |
| `amount` | `double` |  |
| `action` | `string` |  |
| `command` | `string` |  |

## `ib.recent_documents`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `document_id` | `integer` | documents.id |
| `posted` | `boolean` |  |

## `ib.period_closures`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `previous_through` | `date` |  |
| `closed_through` | `date` |  |
| `recorded_utc` | `string` |  |
| `actor` | `string` |  |

## `ib.revision_lines`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `revision_id` | `integer` | posting_revisions.id |
| `source_line_id` | `integer` |  |
| `commodity_code` | `string` |  |
| `origin_code` | `string` |  |
| `origin_name` | `string` |  |
| `customs_reference` | `string` |  |
| `tracking_unit_code` | `string` |  |
| `tracking_unit_name` | `string` |  |
| `tracking_quantity` | `double` |  |
| `tracking_value` | `double` |  |
| `is_traceable` | `boolean` |  |
| `item_id` | `integer` |  |
| `vat_rate_id` | `integer` |  |
| `quantity` | `double` |  |
| `price` | `double` |  |
| `amount` | `double` |  |
| `vat` | `double` |  |
| `total` | `double` |  |
| `quantity_milli` | `int64` |  |
| `price_minor` | `int64` |  |
| `amount_minor` | `int64` |  |
| `vat_minor` | `int64` |  |
| `total_minor` | `int64` |  |

## `ib.import_attachments`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `guid` | `string` |  |
| `metadata` | `string` |  |
| `owner_guid` | `string` |  |
| `owner_type` | `string` |  |
| `name` | `string` |  |
| `extension` | `string` |  |
| `size` | `int64` |  |
| `sha256` | `string` |  |
| `unavailable` | `string` |  |
| `volume_guid` | `string` |  |

## `ib.import_attachment_chunks`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `attachment_id` | `integer` | import_attachments.id |
| `ordinal` | `integer` |  |
| `data` | `string` |  |

## `ib.import_snapshots`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `source_file` | `string` |  |
| `source_size` | `string` |  |
| `source_sha256` | `string` |  |
| `format_version` | `string` |  |
| `locale` | `string` |  |
| `config_name` | `string` |  |
| `config_version` | `string` |  |
| `imported_date` | `date` |  |

## `ib.banks`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `name` | `string` |  |
| `bik` | `string` |  |
| `swift` | `string` |  |
| `corr_account` | `string` |  |
| `city` | `string` |  |

## `ib.departments`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `name` | `string` |  |
| `code` | `string` |  |
| `organization_id` | `integer` | organizations.id |

## `ib.import_document_details`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `document_id` | `integer` | documents.id |
| `section_name` | `string` |  |
| `line_number` | `integer` |  |
| `field_name` | `string` |  |
| `value_type` | `string` |  |
| `value` | `string` |  |
| `reference_type` | `string` |  |
| `reference_guid` | `string` |  |
| `is_empty` | `boolean` |  |
| `is_dangling` | `boolean` |  |

## `ib.ext_units`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `code` | `string` |  |
| `name` | `string` |  |

## `ib.import_catalog_folders`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `metadata` | `string` |  |
| `name` | `string` |  |
| `code` | `string` |  |
| `parent_id` | `integer` | import_catalog_folders.id |

## `ib.stock_operations`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `action` | `integer` |  |
| `source_key` | `string` |  |
| `item_id` | `integer` | items.id |
| `warehouse_id` | `integer` | warehouses.id |
| `destination_id` | `integer` | warehouses.id |
| `quantity_milli` | `int64` |  |
| `original_id` | `integer` | stock_operations.id |
| `document_id` | `integer` | documents.id |

## `ib.bank_allocations`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `document_id` | `integer` | documents.id |
| `invoice_id` | `integer` | documents.id |
| `amount` | `string` |  |

## `ib.revision_bank_allocations`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `revision_id` | `integer` | posting_revisions.id |
| `invoice_id` | `integer` |  |
| `invoice_revision_id` | `integer` |  |
| `amount_minor` | `int64` |  |

## `ib.issued_originals`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `document_id` | `integer` | documents.id |
| `posting_revision_id` | `integer` | posting_revisions.id |
| `form_id` | `integer` |  |
| `configuration` | `string` |  |
| `form_name` | `string` |  |
| `filename` | `string` |  |
| `document_number` | `string` |  |
| `document_date` | `date` |  |
| `issued_utc` | `string` |  |
| `actor` | `string` |  |
| `size` | `int64` |  |
| `sha256` | `string` |  |
| `template_sha256` | `string` |  |

## `ib.issued_original_chunks`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `original_id` | `integer` | issued_originals.id |
| `ordinal` | `integer` |  |
| `data` | `string` |  |

## `ib.supplier_originals`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `document_id` | `integer` | documents.id |
| `posting_revision_id` | `integer` | posting_revisions.id |
| `counterparty_id` | `integer` | counterparties.id |
| `source_number` | `string` |  |
| `supplier_vat` | `string` |  |
| `buyer_vat` | `string` |  |
| `supplier_name` | `string` |  |
| `buyer_name` | `string` |  |
| `item_name` | `string` |  |
| `issue_date` | `date` |  |
| `due_date` | `date` |  |
| `recorded_utc` | `string` |  |
| `size` | `int64` |  |
| `sha256` | `string` |  |

## `ib.supplier_original_chunks`

| Field | XML type | Relation |
|---|---|---|
| `id` | `integer` |  |
| `original_id` | `integer` | supplier_originals.id |
| `ordinal` | `integer` |  |
| `data` | `string` |  |
