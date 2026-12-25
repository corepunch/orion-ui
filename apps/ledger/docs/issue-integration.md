# Ledger backlog integration and acceptance

The Ledger application keeps ownership of accounting entries and balances.
Marketplace and provider data never become entries just because an operator
fetched them. Workshop is an optional local workflow, not a new application
and not a prerequisite for the RU or DE accounting configurations.

[Operator pilot protocol and local go/no-go scorecard](operator-pilot-protocol.md):
three named jobs, 2–3 independent participants per selected track, synthetic
records only. The protocol is defined; no independent pilot results exist here.

| Issue | Implemented in this change | Still required before closing |
| --- | --- | --- |
| [#335](https://github.com/corepunch/orion-ui/issues/335), [#345](https://github.com/corepunch/orion-ui/issues/345) | Includes the #347 file import, catalog/analytics and attachment work, plus auditable source VAT register and book evidence. | Platform 8.0/8.1 and server extraction, native operator walkthrough and real-user migration, deletion/security policy and broader register mapping. Historical VAT evidence is not a statutory Ledger report. |
| [#348](https://github.com/corepunch/orion-ui/issues/348) | [Independent report and volume reconciliation](1c-report-reconciliation.md), including exact cents and physical byte checks. | Independent reports from the pinned 1C snapshots and at least one actual non-empty external volume with verified provenance. |
| [#343](https://github.com/corepunch/orion-ui/issues/343), [#359](https://github.com/corepunch/orion-ui/issues/359) | [Native warehouse stock](warehouse-stock.md), reviewed operator reserve/release, atomic partial/multi-line sale allocation, transfers/reversals and guarded posting. | Operator picking/fulfillment, physical counts, historic unit/valuation audit, cross-product integrations, device-camera and carrier verification. |
| [#360](https://github.com/corepunch/orion-ui/issues/360) | [Review-only bank and EDI exchange and settlement reconciliation](provider-exchange.md), plus Workshop invoice intents for review. | Approved invoice issuance and accounting, durable reconciliation and state, provider test accounts, inbound posting policy and signed outbound EDI. |
| [#364](https://github.com/corepunch/orion-ui/issues/364) | [Desktop snapshot export to a local order workbench](marketplaces.md): scoped persistence, SKU mapping, scanning by code, picking/packing, carrier PDF association and byte-preserving reprint. | Camera and live carrier API, native reservation integration, marketplace write validation, commission/returns feeds and pilot. |
| [#350–#355](https://github.com/corepunch/orion-ui/issues/350), [#363](https://github.com/corepunch/orion-ui/issues/363) | [Trusted Ledger service composition](business-modules.md), stable role-filtered commands and discovery. | External package installation/trust, composable data migrations and forms, durable cross-store events, shared CRM writes and Lodge adapters. |
| [#356–#358](https://github.com/corepunch/orion-ui/issues/356), [#361](https://github.com/corepunch/orion-ui/issues/361) | [Workshop pilot](workshop.md): vehicle/ownership history, schedules, estimates and work orders, actual materials, recorded/billable work, print and CSV. | Desktop integration, shared persistent transactions, local timezone/DST presentation, role-scoped exports, statutory invoices, native stock adapter and pilot validation. |
| [#349](https://github.com/corepunch/orion-ui/issues/349), [#362](https://github.com/corepunch/orion-ui/issues/362), [#365](https://github.com/corepunch/orion-ui/issues/365) | Ledger-side components, no Lodge product change. | App-specific Lodge work and real operator pilots; these are not claimed by the Ledger PR. |

[Recover an older priced goods document with missing amounts](legacy-goods-recovery.md).

[Nine-sector public evidence and first three pilot priorities](research/vertical-priorities.md):
vendor offers, Orion coverage and product hypotheses are separated. Actual
customer budgets, willingness to pay, times and rollout readiness remain unknown.

Validate on disposable data before activating any integration. Compare stock
before and after a transfer, a cancelled hold and posting/reversing a sale.
Review unresolved marketplace SKUs and totals; never infer stock from an
external availability response. For bank and EDI review, use a provider test
account and do not approve posting from a match suggestion alone.


### Signed desktop 1C file review (part of #367, not commercial cutover)

An ad-hoc-signed macOS standalone executable was exercised via its own offscreen
desktop, menus, file picker, confirmation controls and journal, not a mock dialog.
The two inputs were the checked-in synthetic EnterpriseData 1.24 and
`fixtures/onecd/stage_documents.xml` examples. The stages are separate:

- Cancel at the picker and at the review leaves the book unchanged. Changing
  the file on disk after opening review does not change the confirmed contents.
- The exchange review counted 13 objects (7 catalog records, 6 documents); its
  supported opening transaction produced 1 document and 6 entries. The staged
  source displayed its declared filename and 3 accounts, 5 catalog records,
  5 documents and 5 register movements. Repeating each and reopening the book
  resulted in 5 documents, 11 entries, 19 GUID mappings, not additional posts.
- Reopening the imported cash receipt from the journal showed the original
  payment-purpose text and its **Source Details** row: payment breakdown line
  1, field `Сумма`, `1.00` decimal. See the [actual native captures](../../../docs/ledger/img/import-review/).
- Reproduce with `python3 -B apps/ledger/tests/review_1c_desktop.py --app /path/to/Ledger.app/Contents/MacOS/ledger --header build/generated/apps/ledger/ledger.h`.
  Optional `--evidence-dir NEW_DIRECTORY` saves only rendered synthetic windows.
  No API key, account, real 1C file, or desktop capture is needed.

This is the ordinary desktop Orion picker in an ad-hoc-signed build, not a Mac
App Store sandbox picker or notarization test. Real source-system reports,
licensed-1C reconciliation, backed-up customer schema upgrade, independent
proof of tax/currency/valuation at cutover and operator acceptance remain open.

### Warehouse: partial, multi-line fulfillment (part of #367)

The [warehouse stock service](warehouse-stock.md) can atomically post one
ordinary sale against explicit quantities from multiple reservations. Native
fixtures use real purchased stock, two channels, repeated SKU lines and two
different reservations for the same SKU. They verify residual holds, application
rollback after a costing error, idempotent retry after save/reopen, competing
availability, return and cancellation. The public Lua path is exercised in a
trusted transaction; a read-only script cannot mutate a book. No supplier
account, fake stock, or schema migration is necessary. A channel workflow still
needs to choose the right real order and allocations; this is not evidence of
a live marketplace, workshop deployment, or operator acceptance.
