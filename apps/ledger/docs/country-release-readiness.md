# Ledger five-country release matrix (evidence snapshot)

**Snapshot:** 26 December 2026  
**Code reviewed:** `main` at [`9b669af0c43db9e4fed1909e1de02a83b731edf1`](https://github.com/corepunch/orion-ui/commit/9b669af0c43db9e4fed1909e1de02a83b731edf1)  
**Purpose:** keep a clear boundary between a workflow the product actually tests and a country's broader accounting/tax obligations. A green synthetic case is not legal advice, provider certification or commercial release approval. Rates and statutory facts must be rechecked for each release.

## Product scope that has evidence

| Jurisdiction | Bounded tested workflow | Evidence and authorities | Explicitly not supported by this evidence |
|---|---|---|---|
| Germany (DE) | Synthetic domestic service invoice in an exact-money native book; issue/reopen/recovery and identical export on signed macOS/Linux desktop witness. Read-only exact recorded VAT working paper, not a VAT return. | [#414](https://github.com/corepunch/orion-ui/pull/414) (114 signed-Mac native checks; 3,479-byte export SHA-256 `1907ee7835ff1a17bde103c02125e219e2a91bddd368613795e45ccf7ecbcd48`); [#404/#405](https://github.com/corepunch/orion-ui/pull/405). Sources on #371: BMF e-invoice FAQ and GoBD amendment. | Reconciled SKR03/DATEV round-trip, EN16931 e-invoice generation/receipt and corrections, GoBD sign-off, UStVA/ELSTER submission, payroll PAP or blanket VAT classifications. |
| United Kingdom (GB) | Narrow, operator-attested ordinary domestic B2B service sale. Includes a 2027 completed-service invoice with verified actual invoice-delivery date/tax-point boundaries; no earlier payment/advance or invoice, special scheme, election or extension. Exact recorded VAT working paper is read-only. | [#396](https://github.com/corepunch/orion-ui/pull/396): 35 native timing cases, 66/66 accounting tests and 35/35 direct timing cases on exact rebased head; official VAT Act §6 and HMRC Notice 700 links in PR. [#404/#405](https://github.com/corepunch/orion-ui/pull/405). | MTD connection/filing or approved bridging, returns, credit/advance/correction workflows, purchases, all tax-point circumstances, Income Tax MTD, payroll or external registration verification. |
| Ireland (IE) | Two separate narrow outgoing examples: ordinary management consultancy across the 2027 boundary; and eligible hot food, table-served meals with date-dependent VAT treatment. Fresh native issue, posting, print and historical reprint tests. Exact VAT working paper is read-only. | [#381](https://github.com/corepunch/orion-ui/pull/381): native boundary and negative cases; Revenue classification/invoice sources in PR. [#397](https://github.com/corepunch/orion-ui/pull/397): €24.99 × 2, €6.75 VAT at 13.5% on 30 June 2026 vs €4.50 at 9% on 1 July, independently reprinted. [#404/#405](https://github.com/corepunch/orion-ui/pull/405). | General restaurant menu/takeaway/alcohol treatment, arbitrary reduced-rate selection, supplier-side deductions/credit corrections, VAT3/RTD filing, ROS authorization, payroll or every Irish profession. |
| New Zealand (NZ) | Narrow domestic, registered private-B2B service in NZD; operator-attested ordinary invoice-basis supply; supplier-issued taxable supply information for the reviewed workflow, with tested inclusive-consideration evidence thresholds. | [#382](https://github.com/corepunch/orion-ui/pull/382): 30 native issue/post/print runs around NZ$200 and $1,000 thresholds plus negative controls; current IRD / GST Act sources in PR. [#404/#405](https://github.com/corepunch/orion-ui/pull/405). | Universal mandatory tax invoice, buyer-created evidence, undisclosed/unregistered-recipient routes, special GST treatments, GST return filing, IRD integration or proof of a 28-day request/delivery timer. |
| Malta (MT) | Narrow ordinary domestic EUR hourly on-site software-support supply to separately identified Article 10 businesses, with dated operator-recorded registration evidence. A bounded incoming supplier invoice test is not general purchasing support. | [#384](https://github.com/corepunch/orion-ui/pull/384): 30 native draft/post/print/reprint cases, 24 rejection controls; Cap. 406 / MTCA source links and precise coverage limits in PR. [#404/#405](https://github.com/corepunch/orion-ui/pull/405). | Article 11/11A/12, consumer fiscal receipts, construction/reverse charge, special/reduced/zero rates, advances, credit notes, foreign/cross-border currency, e-delivery or VAT filing. |

### Cross-country read-only features (not statutory filings)

- [#403](https://github.com/corepunch/orion-ui/pull/403): exact-money debt aging from posted GL evidence for DE/GB/IE/NZ/MT. Ambiguous settlements produce bounded or unknown amounts; it does not invent FIFO invoice allocations or claim certified AR.
- [#404/#405](https://github.com/corepunch/orion-ui/pull/405): exact recorded VAT/GST reconciliation for DE/GB/IE/NZ/MT, against captured posted invoice and GL evidence; not return preparation, eligibility advice, reclassification or filing.
- [#406](https://github.com/corepunch/orion-ui/pull/406): unsupported exact bank-payment posting now fails with a specific explanation instead of implying a successful payment. This is intentionally a guard, not a bank workflow.
- [#412](https://github.com/corepunch/orion-ui/pull/412), [#407](https://github.com/corepunch/orion-ui/pull/407) and [#408](https://github.com/corepunch/orion-ui/pull/408): synthetic ClientBank parser/reconciliation evidence covers declared totals, variances, missing totals, malformed declarations and duplicate/rejected rows. It is read-only and does not post payments or contact a bank. Do not equate this Russian-format ClientBank evidence with five-country bank integration.
- [#414](https://github.com/corepunch/orion-ui/pull/414): local immutable issued-original/recovery evidence (v10 local format); ordinary Appwrite v2 projection remains distinct from the opt-in v3 archive manifest.

## Release blockers, separated by what can close them

### Code / product acceptance still open

1. **Workflow/form map and explicit limitations:** this matrix is evidence-linked, not full parity. Complete the matrix in #371 only as each workflow has a named country profile, source/effective date, native test and rendered form proof. No umbrella “country supported” flag.
2. **Everyday accounting paths:** broad incoming purchases and supplier credits/corrections, sales credit notes/returns, receipts and exact payment allocation/reversal, cash/bank ledgers, opening/journal adjustments and period-close/locks remain incomplete or intentionally refused outside the narrow workflows above. #406 expressly demonstrates refusal for exact bank posting in GB/IE/NZ/MT.
3. **Documents and reports:** complete local invoice, payment, credit-note, receipt, journal/trial balance and cash/bank print/reopen evidence for each scoped country. A read-only working paper or aging report is not a VAT return or legal substitute.
4. **Other business registers:** comprehensive inventory/movement/valuation, fixed assets/depreciation, FX, payroll and local tax-settlement flows have no evidence in this five-country snapshot. Keep each explicitly unsupported until separately implemented and tested.
5. **Current accounting data parity:** the extant test evidence is synthetic/local. The matrix still needs end-to-end import/export/backup/recovery and local-vs-Appwrite parity for each supported workflow, including failed/interrupted/retry behavior, on the release build.
6. **Current large-workload proof:** do not call the 10,000-document stress run passed until the run actually exits successfully and result/runtime, peak memory, data digest and cleanup are recorded on the exact current commit. Earlier #406 describes a runner timing out after ten minutes; that is not a pass.
7. **Distribution surface:** the issue’s Mac sandbox/signature/clean-install and iPad cloud-parity gates remain open unless separately evidenced. Check actual file-picker permissions, outbound HTTPS, failure/offline behavior, account deletion, data export/deletion and privacy text using a release-signed install. Don't mark App Store ready solely from unit tests or an ad-hoc signed CI binary.

### External gates (not closable by code-only synthetic fixtures)

- Obtain independent accountant/legal review of the exact first-release workflows per country, including local forms, account mappings, rounding/tax-date interpretation and records retention.
- Obtain provider-specific live credentials/approval only if a filing, bank, e-invoicing or cloud integration is to be advertised. No filing approval is established by the current integrations.
- #415 documents that isolated Appwrite v3 qualification stopped on HTTP 403 `additional_resource_not_allowed` before a temporary database or test identity was created. Do not provision production or change billing to work around it. Appwrite v3 archival parity is not qualified; existing ordinary v2 support is a different contract.
- Validate a real independent small-business pilot only after a clearly bounded commercial scope and privacy/data-handling review. Synthetic tests are not customers or market validation.

## Recommended sequence

1. Finish reproducible 10,000-document stress test and report its exact current-head outcome.
2. Close high-impact shared code gaps with narrow PRs: exact, auditable purchase/credit and payment/settlement paths or visible refusal; then country-specific rendered documents and correction behavior.
3. Complete per-country release forms, portability/backup and clean signed install checks; publish sources/effective windows and a verified-support list.
4. Seek accountant review and, only if needed, third-party approvals/live isolated test capacity. Start Germany and GB with their genuinely tested domestic workflows; do not imply the remaining country profiles are broadly complete.

## Evidence update discipline

Add a workflow to the supported column only with (a) exact country/profile and customer/supply direction, (b) dates/effective window, scheme/rate/eligibility conditions, (c) authoritative source and last reviewed date, (d) independently expected amounts, (e) actual native UI + post/print/reopen test and negative controls, and (f) exact merged commit/test run. Otherwise record it as unsupported, held or externally blocked. Preserve prior snapshots and existing books; never rewrite history or backfill facts silently.
