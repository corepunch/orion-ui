# Statutory readiness audit

Reviewed 2026-10-28 against the implementation, not an independent legal
certification. No shipped configuration currently has complete statutory
coverage. A passing demo or configuration-integrity test is not evidence of
legal completeness. Existing Russian/German 2003 books retain recovery-only support; they are not current configurations or examples.

For the current implementation, see the [generated country-by-country matrix](country-workflow-matrix.md): it separates authored features, named native regressions, dated limited workflows and unimplemented areas.

The exact-trade, reversal and service limitations below were updated on
2026-11-12; that update is not a new statutory audit.

## Correctness changes in this revision

- Document posting, previews and complete repost runs use nested database
  change scopes. Hook failures restore previous entries rather than leaving
  partial postings. Tax, closing and post-event errors propagate to callers.
- Direct recalculation leaves exact posted documents and any posted document
  with stored journal entries or posting history unchanged, including payroll,
  asset, operation and closing forms. Single-document posting and bulk repost
  recalculate an eligible local, non-exact posted document inside the posting
  transaction, then replace entries and append a revision. Preview runs the
  same validation and recalculation path for an eligible posted document in a
  rollback-only transaction; stored entries, totals and revision history stay
  unchanged. Closed-period, imported, exact and reversal-linked documents do
  not enter this recalculation path. Posted records without materialized
  entries or history can still receive their initial calculation and posting.
  Native regressions cover a changed legacy source line, payroll preview and
  repost rollback boundaries, and a malformed source date.
- Scripted payroll taxes must return finite numbers; invalid/missing results
  reject posting instead of silently removing a tax.
- The offline configuration checker validates RU/DE authored payroll tax
  families at the selected year boundary, including overlaps, internal gaps
  and partial refreshes in [`check_configuration.py`](../tools/check_configuration.py);
  dated regression cases are in [`country_data_test.py`](../tests/country_data_test.py).
- Exact trade posting and preview verify line and document totals against the
  current representable tax rate, rejecting stale or inconsistent amounts.
- Posting and preview reject invalid document or non-empty tax dates, including
  malformed historical values, before entries or revisions are written.
- Missing foreign-exchange rates and expired referenced tax rates reject
  posting. Tax codes carry treatment and effective dates; legacy empty dates
  remain unrestricted for compatibility, not because they are verified.
- Invoice tax totals come from the invoice's own lines in document currency,
  independent of report periods and posted/draft status.
- Country document types can declare `validate_script`; validation runs inside
  the posting transaction before entry replacement and also applies to previews.

## Work still required before production use

An initial close boundary can be advanced with `ledger.close_through(date)` in
a writable `ledger.transaction`, then saved. Closing rejects unposted documents
in the requested period and documents with invalid dates so they do not become
trapped behind the boundary. The boundary persists and the
Ledger datasource rejects ordinary document, line and entry writes dated on or
before it; posting and unposting are rejected, and bulk repost skips that
period. New exact trading postings also reject ordinary datasource edits,
deletion, reposting and unposting; use a linked reversal. Once a reversal is linked, ordinary datasource edits, deletion, reposting and unposting of both the original and reversal are rejected, including legacy postings; bulk repost skips both. There is no reopening API. Successful posts and unposts now append
transactional snapshots of the document identity, totals and entries, with a
UTC clock timestamp and the declared access-context actor when present; older
postings acquire snapshots only when next posted
or unposted. Ordinary datasource writes to those snapshots are rejected.
These are not a complete immutable audit system: native code can mutate exposed
record pointers, the clock is untrusted. Newly recorded exact-document snapshots preserve source lines, but older snapshots and non-exact documents do not. The shared host supplies
its authenticated actor; direct service callers can declare any actor, and local
operations without an access context have no actor. The snapshot alone does not
prove the identity source. An accounting reversal can copy a verified latest posting snapshot
into a linked manual operation in an open period; it does not issue a corrected
invoice or adjust tax returns, and cannot reverse historical postings that
have no snapshot. Closing does not
certify the balances. Do not treat the boundary as a security or statutory
control.

| Priority | Gap | Completion evidence |
|---|---|---|
| P0 | German payroll approximates the tariff and Vorsorgepauschale; employee circumstances and insurance rates are incomplete | Official BMF PAP implementation with exact decimal/rounding semantics; official expected results across all supported employee profiles and dates |
| P0 | Russian cumulative NDFL applies the recorded allowance once per calendar month and carries prior actual withholding for supported 2025–2026 payroll documents. Remaining gaps: residency/income categories, changes to recorded allowance during the year, and refunds/corrections | Native evidence for split and single monthly accruals, same-day order, threshold boundaries, separate employees and atomic refusal of duplicate same-employee lines in one document; independently validate remaining employee/tax categories and corrections |
| P0 | Legacy posted documents remain editable through supported amend/repost flows; exact posting protection, close boundary and snapshots have native-pointer and audit gaps | Immutable posting revisions, reversals, closed-period controls and attributable audit history, with persistence and failure-recovery tests; direct recalculation of a posted document is guarded and covered separately |
| P0 | Legacy amounts, non-trading operations, foreign currency and reports still use binary floating point | Complete decimal/minor-unit representation and currency-specific rounding with migration and independent boundary fixtures |
| P0 | National tax eligibility is not captured fully | Organization registrations, tax/accounting regimes, counterparty jurisdictions, supply/tax/payment dates and recoverability captured and validated |
| P1 | RU printable forms are not FNS electronic formats; DE now has a separately validated core UBL subset; complete electronic workflows remain outstanding | Versioned schema-valid output, mandatory fields, official validation artefacts, correction workflows and acceptance tests |
| P1 | DE UStVA and RU VAT summaries cover only selected cases; zero rates do not identify legal reporting categories | Explicit treatment-to-return-box mappings and official expected returns for the supported regimes; no guessed box assignment |
| P1 | DATEV automatic-account exports can duplicate tax on import | A single documented tax strategy verified through an actual compatible importer with reconciliation |
| P1 | Four new countries have development bookkeeping profiles only | Country-specific accounting/recognition coverage, statutory returns, corrections, independent accountant review and production integration approvals |
| P1 | Annual financial statements, income/corporate tax and payroll filings are incomplete | Define legal entity/regime scope, implement each obligation and verify independently |
| P1 | Updates are documented but not a verified release pipeline | Source snapshots, publication/effective dates, schema versions, boundary fixtures, migrations, signed releases and rollback tests |

These gaps are not resolved by relabelling a configuration. Do not promote a
profile to production or describe it as compliant until its supported scope
has the evidence above. Existing RU/DE payroll remains demonstrative; this
revision does not replace it with an official payroll calculation engine.

The specifically configured new domestic trading documents created locally or through the service store
quantities in thousandths and money in signed integer minor units. Goods net
and tax amounts round halves away from zero using checked integer operations;
the existing doubles remain compatibility and display fields. Exact stock-cost
posting rejects insufficient stock and any matching legacy stock movement. Exact
postings and reversals reject insertion before a later posted movement of the
same item and stock account, preserving earlier calculated costs. Reversals also
reject a negative or incompatible exact stock balance, including a nonzero value
with zero quantity. This can prevent reversal of a receipt after mixed-cost sales;
there is no automatic revaluation or correction of subsequent cost postings. The
supplied DE configuration does not post stock cost in this workflow. There is no automatic
conversion of historic balances. Inputs are bounded to
10,000 units per line and 100,000 currency units per unit price. Exact mode applies only to declared document types: domestic receipt and sale types in
`ru-2026` and `de-2026`, and the two ordinary domestic service types (`purchase` and `sale`)
in each of `gb-2026`, `ie-2026`, `nz-2026`, and `mt-2026`. The [evidence](exact-service-records.md)
separates eight local purchase/sale cases from four outgoing live cloud round trips. RU service
purchase/sale and DE service purchase remain legacy. The exact path rejects foreign currency. Existing foreign-currency records and
records from earlier configurations retain the legacy representation. This does not make reports, payroll, foreign exchange,
statutory tax calculations or older records exact, and it does not establish
that a reduced VAT rate is legally appropriate.

The three distinct service types `de-2026:expense_invoice`,
`ru-2026:services` and `ru-2026:sale_services` also accept *header-only*
source amounts (independently entered total and VAT). They do not currently
declare integer storage for new records. A successful itemized post or
correct printed value is not proof of durable integer journal rows. Simply
enabling the itemized-only exact mode made the line-based amounts exact but
cleared a positive header's entered total and VAT before refusing the post.
Do not enable it for these three types without a separately validated exact
header path. Do not infer missing taxes or retrofit historical records.
`test_service_amount_storage_probe` proves both real paths, their different
GL mappings, independent historical values after reopening, and a linked
reversal; these tests are not tax or invoice eligibility rules.

The native regression suite exercises decimal boundary rounding, local and
service-created integer amounts, exact stock costing and refusal of legacy
stock, save/reload, rejected posted-document edits, rollback on invalid
recalculation, reversal and duplicate-reversal rejection, close boundaries,
and schema migration and backup recovery. These are implementation tests with
synthetic data, not independent verification of a trading period, filings,
currency conventions or legal compliance.

For the initial trading service, Russia's tax authority distinguishes an
invoice correction for an original error from an adjustment invoice for an
agreed change of price or quantity; see [FNS guidance](https://www.nalog.gov.ru/rn77/service/complaint_decision/10536840/).
German [UStDV § 31(5)](https://www.gesetze-im-internet.de/ustdv_1980/__31.html)
sets requirements for invoice corrections. Ledger's linked accounting reversal
does not implement either jurisdiction's electronic correction workflow or
establish the applicable tax treatment.

## Invoice form work

See [the six-country form audit](invoice-forms-audit.md) for implemented
metadata, printable forms, separate tax-point periods, mandatory-field checks,
DE core UBL generation and official validation evidence. This closes selected
form gaps, not the remaining production blockers above.

## New jurisdiction packages

`gb-2026`, `ie-2026`, `nz-2026`, `mt-2026` have separate development infobases,
English terminology, currency, tax rate catalogs, sources, service invoices,
synthetic examples and internal tax working papers. Each `COVERAGE.md` lists
restrictions and omissions. The standard-rated domestic service cases and one explicitly classified **outgoing Irish food-only table service** are exercised. Outside reviewed windows and classes, published reduced/zero rates are not permission to post. See [Irish scope and exclusions](../share/configurations/ie-2026/COVERAGE.md). Payroll and statutory filing are not
implemented. No working paper is labelled a statutory return.

## Official sources for implementation and refresh

- German payroll PAP and machine-checking interface:
  https://www.bmf-steuerrechner.de/interface/programmablauf.xhtml
- HMRC VAT API, sandbox and production requirements:
  https://developer.service.hmrc.gov.uk/api-documentation/docs/api/service/vat-api/1.0
- Ireland rates (including the 2026 farmer compensation change):
  https://www.revenue.ie/en/vat/vat-rates/search-vat-rates/current-vat-rates.aspx
- Ireland return schemas, rules and version notes:
  https://revenue-ie.github.io/business-taxes-documentation/
- NZ taxable supply information requirements (changed from 1 April 2023):
  https://www.ird.govt.nz/gst/tax-invoices-for-gst
- NZ developer services: https://www.ird.govt.nz/digital-service-providers
- Malta rates (including the 12% category):
  https://mtca.gov.mt/business-tax/vat1/vat-compliance/vat-rates/vat-rates
- Malta legislation: https://legislation.mt/
- Russia/Germany legal source inventory and known omissions: ../COMPLIANCE.md

Track law, form and API versions separately. Publication date, effective date,
retrieval date and verified supported transaction scope are distinct facts.
Preserve historical IDs and never replace historical values in place.
