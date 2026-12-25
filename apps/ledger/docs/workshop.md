# Workshop operations pilot

The Workshop module runs service-work orders without creating a new executable
or writing Ledger accounts. It is an opt-in local command-line pilot, not a
production multi-user repair shop. It covers a first slice of #356, #357, #358
and #361. It can export an explicitly reviewed, source-audited Workshop handoff for #360. This never issues an invoice or posts to Ledger.

## Local operator workflow

Use Lua 5.4 from the Orion UI repository root. First create an empty journal in
a private directory with access permissions restricted to the operator. The
journal carries customer references and work history, so back it up and handle
it like other customer data.

```sh
umask 077
lua5.4 apps/ledger/tools/workshop.lua init > workshop.json
```

Write a command to a separate JSON file. For every new command set
`expected_revision` to the revision from `show` or the preceding receipt.
Use a new request ID for a change, and resend the same request unchanged after
an uncertain result. `at_min` is a nondecreasing UTC epoch minute. The value
below is an example, not a runtime clock.

```json
{
  "request_id": "intake-0001",
  "expected_revision": 0,
  "actor": "operator-1",
  "at_min": 29937600,
  "command": "vehicle.register",
  "args": {
    "id": "car-1", "owner_ref": "customer-1",
    "plate": "B XR 100", "jurisdiction": "DE-BE",
    "vin": "WVWZZZ1JZ3W386752", "make": "Volkswagen", "model": "Golf",
    "year": 2003, "odometer_km": 153492
  }
}
```

Run with a **single writer**. Write to a separate file or a temporary file in
the same directory, then replace the journal on success. Never redirect output
directly into the input journal. Keep the previous copy behind ordinary
backup policy.

```sh
next=$(mktemp ./workshop.next.XXXXXX)
if lua5.4 apps/ledger/tools/workshop.lua apply workshop.json command.json > "$next"; then
  mv "$next" workshop.json
else
  rm -f "$next"
fi
lua5.4 apps/ledger/tools/workshop.lua show workshop.json
lua5.4 apps/ledger/tools/workshop.lua history workshop.json car-1
lua5.4 apps/ledger/tools/workshop.lua report workshop.json 29937600 29939040
lua5.4 apps/ledger/tools/workshop.lua report-csv workshop.json 29937600 29939040 > activity.csv
# After a repair-1 work order exists:
lua5.4 apps/ledger/tools/workshop.lua print workshop.json repair-1 > repair-1.html
```

The CLI writes receipts to stderr and the successor JSON journal to stdout.
An unchanged retry returns the original receipt and an unchanged journal.
Stale revisions and same-ID changes fail without modifying the input.
The app replays and validates the journal on every open. It caps journals at
1,000 accepted commands or 1 MiB including the trailing newline. The revision
check is against the journal read by the process; it is **not** a file-locking
or cross-process compare-and-swap protocol.

`find JOURNAL QUERY` accepts `owner_ref`, `vin`, or the pair `plate` and
`jurisdiction`, with all specified filters combined. An owner can have
several vehicles. VIN is optional and unique after uppercasing. Plate lookup
ignores ASCII case, spaces and hyphens; other bytes are matched exactly.
Duplicate plate matches are returned for review, not merged. Re-registration
and odometer corrections retain history.

## Command and data model

| Command | Arguments |
| --- | --- |
| `vehicle.register` | `id`, `owner_ref`, `make`, `model`, `year`; optional `vin`, `plate` + `jurisdiction`, `odometer_km` |
| `vehicle.registration` | `id`, `reason`, optional `plate` + `jurisdiction`; omit both to clear |
| `vehicle.odometer` | `id`, `km`; `reason` required if a reading decreases |
| `resource.register` | `id`, `name`, `kind` (`bay`, `worker` or `equipment`) |
| `resource.block` | `id`, `resource`, `start_min`, `end_min`, `reason` |
| `resource.unblock` | original block `id`, `reason` |
| `order.open` | `id`, `vehicle`, `complaint` |
| `order.quote` | `id`, `currency`, `lines`: `kind` (`part` or `labor`), `reference`, `description`, integer `quantity`, integer `unit_minor`. To permit a later invoice handoff, specify `price_basis` (`net` or `gross`) and an explicit `billing_unit` per line (`piece`, `job` or `hour`). |
| `order.approve` | `id`, current `estimate_version` |
| `order.schedule` | `id`, `start_min`, `end_min`, `resources`; repeat to reschedule before start |
| `order.start` | `id` |
| `parts.record` | `id`, approved part `reference`, actual integer `quantity`, `reason` |
| `time.log` | order `id`, `entry`, assigned `worker`, `start_min`, `end_min`, `billable_min` |
| `time.correct` | order `id`, original `entry`, new `replacement`, `worker`, `start_min`, `end_min`, `billable_min`, `reason` |
| `order.cancel` | `id`, `reason`; releases its appointment |
| `order.complete` | `id`, `inspection`; produces an order-local **review requirement**, not authorization to issue or export an invoice |
| `accounting.bind` | Once per source journal: `source_uuid` (a new UUIDv4 per independent workshop), `configuration` (`de-2026`/`ru-2026`), `book` (the precise intended destination) |
| `order.approve_handoff` | Separate operator review: repeat the bound identity, order/estimate, destination counterparty, explicit date/currency/price basis and each matched line. See below. |

Bookings are half-open intervals in UTC with exclusive capacity per resource.
Adjacent reservations are permitted. A booking also cannot span a manual
block, and a stale or failed reschedule leaves the prior booking unchanged.
The journal stores UTC minutes. For local times and conflict checks use the
[read-only calendar](workshop-calendar.md): it requires an explicit IANA zone,
rejects skipped hours and disambiguates repeated local minutes. All booking
writes still go through the ordinary Workshop state machine; the calendar is
not a reservation, company-service client or availability policy.

Time rows distinguish recorded from billable minutes. Corrections before
completion replace the active entry without deleting the original. Reports
clip intervals to the requested UTC period and distinguish appointments,
manual blocks, and recorded worker time. `open_orders_now` is a point-in-time
count at the current revision, not a historical count. The operational module
has no wage, payroll or statutory reporting fields.

The printable page shows the order, current vehicle identifiers, approved or
unapproved estimate and reported material usage. It is not a statutory
document. CSV exports activity by resource; missing worker time for a
non-worker resource is left blank.

The invoice intent keeps approved prices, currency and observed parts separately.
It needs accountant review even when there is no discrepancy. Part quantities
do not reserve, consume or return Ledger stock. Missing actual usage does not
mean zero. Do not import estimates as stock or post intents automatically.

## Review and export an approved handoff

1. Bind the journal to the intended destination company book. Generate a new
   UUIDv4 (for example `uuidgen -r`) for each independent workshop. A backup
   or restored copy keeps the **same** UUID and must not become an independent
   writer. A second shop can also have `repair-1` without sharing its handoff
   identity. Do not fork two writable journals from the same bound source.
2. Quote the price basis and billing units explicitly, and perform the ordinary
   quote approval, physical parts recording, work completion and inspection.
   Older estimates with unspecified net/gross basis or labor units remain
   readable as originally approved **but cannot become billable by inference**.
3. An operator checks the original quote and actuals against the intended
   destination book, party, item IDs, tax code and dates, then runs the separate
   `order.approve_handoff` command. Example `args` (the enclosing request also
   carries a new idempotency key and the reviewing actor/revision/UTC minute):

```json
{
  "id":"repair-1", "source_uuid":"336e5868-9dd4-4eb6-84ef-68710ea447a9",
  "book":"Synthetic Workshop books", "configuration":"de-2026", "counterparty_id":9,
  "estimate_version":1, "currency":"EUR", "price_basis":"net", "issue_date":"2026-12-22",
  "supply_date":"2026-12-21", "tax_date":"2026-12-21", "due_date":"2027-01-21",
  "lines":[
    {"kind":"part","reference":"pads","item_id":83,"quantity_milli":2000,"tax_code":"standard","reason":"One approved part not needed"},
    {"kind":"labor","reference":"repair","item_id":84,"quantity_milli":1000,"tax_code":"standard","reason":"One fixed job completed"}
  ]
}
```

4. Export **after** review to a new private file, separately from the input
   journal. Use a protected directory and no-overwrite shell option:

```sh
(umask 077; set -C; lua5.4 apps/ledger/tools/workshop.lua handoff workshop.json repair-1 > approved-handoff.json)
```

Every quoted line must be accounted for once. A missing parts observation is
not zero. Billed pieces must equal the recorded quantity; a change from the
quote requires a reason. Fixed jobs are whole units. Hourly labor only works
when the order has one identifiable labor line, recorded time, and billable
minutes exactly representable in thousandths of an hour. It does not silently
split minutes between tasks or round one minute into a different charge. An
operator may never approve above the authorized quote. Zero quantities remain
visible. A partial minor currency unit in an extended line amount rounds
half-up; `reviewed_minor` is always labelled with the quoted **net or gross**
basis. There is no inferred tax, rate lookup, invoice number or payment.

The version-1 JSON preserves the UUID/order ID, original source customer
reference, destination/company and IDs, quote version, price basis and exact
minor units, recorded approver/UTC minute, request identity, source revision,
reviewed dates and line decisions. It excludes VIN, registration, technician
notes and the customer complaint. Repeat an identical approval after a restart
to get the original receipt; changed/repeated approval is rejected. Exporting
again is read-only and byte-identical. Use a corrected, reviewed work order if
new facts arrive; do not silently edit or reuse the same approval identity.

The local actor is **recorded**, not authenticated by this CLI. A future
receiving Ledger service must authenticate its own approver, verify the exact
company, mappings, applicable currency and taxes, then atomically persist a
protected `(source UUID, order ID, approval payload, document, revision)`
receipt with any posting. This handoff is not such a receiver: **no fiscal
invoice, journal entry, inventory debit, remote write or email is produced**.
Only the RU/RUB and DE/EUR destination pairs are recognized; this does not
establish statutory compliance or extend any supported dates in Ledger.

## Scope still open

This pilot does not authenticate an actor, expose a Ledger/Lodge menu or write
to remote services, manage multi-user persistence or payroll permissions,
compute margin from native costs, generate statutory invoices, or publish
event/outbox messages. Role enforcement, live inventory reservation, calendar
UI, payroll access tests and validation with an
independent workshop remain open. The journal and tested state machine are
intended as an adapter boundary for those later host integrations.

Tests:

```sh
lua5.4 apps/ledger/tests/workshop_test.lua
sh apps/ledger/tests/workshop_cli_test.sh lua5.4
```
