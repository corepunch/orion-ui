# New Zealand 2026 — development profile

2026 profile reviewed 2026-10-28; the scoped 2027 workflow reviewed 2026-12-25. Status: **development, not production compliance**.

The working subset is domestic standard-rated service purchases and sales,
invoice-basis recognition, amounts excluding tax, full input-tax recovery,
bank receipts/payments, manual journals, and invoice-local tax totals.
Supply and tax-point dates are entered explicitly; the tax point drives tax-book
periods and rate validity. Supplier/customer country and VAT/GST registration
are stored separately. These records do not independently prove eligibility or
full input recovery. The caller must establish the actual tax point and regime.
The national invoice validates required fields and reconciled amounts; see
[the form audit](../../../docs/invoice-forms-audit.md) for its official-source audit.

The supplied chart is a Ledger chart, not a government-mandated chart.
All sample entities, addresses and identifiers are synthetic.

Other published rates are catalogued for future implementation, but automatic
posting rejects them until classification and reporting rules are implemented.
Foreign currency and negative lines/corrections are rejected. The original generic 2026 route is unchanged. For 2027 use the explicit workflow below.
No payroll document types or guessed payroll rates are installed.

Not implemented: special schemes, cash/payment basis, partial exemption,
imports/exports, reverse charge, cross-border supplies, automatic time-of-supply determination,
partial corrections, payroll, asset tax depreciation, annual accounts, income/corporate
tax, statutory return generation, electronic submission and receipts.
Manual journals are not a statutory filing workflow.

## Official update sources

- Tax rates and guidance: https://www.ird.govt.nz/gst
- Filing integration: https://www.ird.govt.nz/digital-service-providers

Monitor legislation and authority guidance as well as schema/API releases.
Preserve old rate IDs, add effective-dated revisions, verify boundary dates,
and validate official return mappings before claiming filing support.

## 2027: taxable supply information, not a mandatory tax invoice

Open a service purchase or sale. Set **Supply kind: `nz_b2b_tsi`** only after
confirming an ordinary domestic taxable service, supplier and buyer both GST
registered, amount in NZ dollars on invoice basis and full input recovery.
This code is the operator's attestation; Ledger does not query IRD or prove
registration/notice. The supply is assumed not prepaid, with same-day supply,
issue and tax point. Enter the actual supplier's reference on purchase: the
app does not issue a record in that supplier's name. On sale, Print produces
one itemized supplier-issued **Taxable supply information** record. Since
1 April 2023 a single document called a tax invoice is not prescribed: several
held records may satisfy the obligation. No output is a tax return, network
exchange or substitute for retention of the underlying records.

Thresholds apply to the **GST-inclusive** consideration in NZD, with strict
“greater than” boundaries. Enter the seller's name or trade name, dated
service description and complete amounts; 15% for the ordinary supported case.

| Amount including GST | Evidence for this registered B2B route |
|---|---|
| Up to and including $200 | Do not demand the seller GST number or buyer identifier for this band. Keep transaction records. |
| More than $200, up to and including $1,000 | Require the seller GST number; show net, GST and gross. |
| More than $1,000 | Also require the notified registered recipient's name and identifying detail. The app supports physical/postal address or contact phone for a counterparty. For the operator's own organization use its address. No buyer GST number is mandatory in this route. |

A registered recipient above $1,000 must tell the supplier its registration
status and provide recipient details. Other legally possible identifiers are
outside this implementation. The 28-day-on-request rule for a registered
buyer's supplies above $200 (or another agreed date) is **not** an automatic
delivery, timer or proof of service. Self-billing, undisclosed/unregistered
recipients, cash basis, earlier payments, mixed/zero/exempt supplies,
buyer/agent-issued information, grouped suppliers, exports, secondhand/imported
goods, land, discounts/partial or other corrections, filing and electronic transmission remain
outside the reviewed path. `2027-12-31` is a product review boundary, not a
legal expiry. Historical 2026 documents retain their form and rules.

### Review sources and tests

- [GST Act 1985](https://www.legislation.govt.nz/act/public/1985/141/en/latest/):
  ordinary supplies/rate (§8), general earlier-of invoice/payment rule (§9),
  taxable supply information and records (§§19E–19F), provision (§19K).
  [IRD charging GST](https://www.ird.govt.nz/charging-gst) clarifies 15% and
  excluded/zero-rated categories. No change to special schemes is assumed.
- [2026 No. 8](https://www.legislation.govt.nz/act/public/2026/8/en/latest/),
  §§158–159, amended §§19E(2)(a)(ii) and 19K(8B) on 31 March 2026:
  high-value recipient detail and recipient notification are linked to
  registration, not a new unqualified demand for every buyer's GST number.
- [IRD: taxable supply information](https://www.ird.govt.nz/gst/tax-invoices-for-gst),
  [required information by band and on request](https://www.ird.govt.nz/gst/tax-invoices-for-gst/how-tax-invoices-for-gst-work),
  and [GST workshop: record keeping](https://www.ird.govt.nz/about-us/webinars/gst-workshop/record-keeping).
- The effective workflow, source IDs, currency and **integer minor-unit** limits
  live in `configuration.lua` under `workflow_reviews` and
  `supply_evidence_reviews`. Rates are not evidence thresholds. Schema, source
  and overlapping/invalid bounds are checked before loading.
  `apps/ledger/tests/nz_supply_info_test.py` exercises both actual posting
  directions and the printed document at $199.99, $200.00, $200.01, $999.99,
  $1,000.00 and $1,000.01, with qualifying and missing fields. Only synthetic
  documents and prices are used.

## Internal native supply correction evidence since 2027

The synthetic native regression records one full cancellation of a reviewed,
unpaid supplier-issued domestic NZD service with retained taxable supply
information, using the supplied effective/provision date and reason. It posts
one exact linked inverse and retains the separate correction output in the
same save. Future cloud issuance would require actual provision to the
customer; the archive alone is not delivery. Ledger preserves the original issue bytes and does not infer a
return adjustment. A repeated identical action exports the same retained
output; a changed date or reason cannot create a second correction.

Both documents must fall within the reviewed 2027 window. A paid or previously
allocated invoice, missing or mismatched retained original, changed source
master/template, imported or already reversed source, closed correction date,
advance, discount, partial correction and cloud use are outside this slice.
No replacement invoice, refund, tax-point override, foreign currency,
filing or unseen statutory case is supported.

[IRD: supply correction information](https://www.ird.govt.nz/gst/tax-invoices-for-gst/credit-and-debit-notes)
and [GST Act 1985 §19E, §19N and §25](https://www.legislation.govt.nz/act/public/1985/141/en/latest/)
are the 2026-12-26 review sources.

**Online release boundary:** this country correction evidence is an internal native-engine regression only. The public cloud cannot yet issue the original/correction archive or publish its inverse. No local desktop correction route or fallback is part of the commercial app.

### Internal management exports

Forms 5 and 6 export an exact current-evidence Trial Balance and General Journal, respectively. They use the profile currency, booking period and exact minor units, retain posted entry and revision identifiers, identify accounting reversals and exclude drafts. The closing boundary is shown; a closed period remains readable. Native Report Settings are session-only: no typed report-settings row, dirty flag or cloud request is needed to choose a period. Export uses a user-selected new destination and does not change the cloud book. Legacy/non-exact, unsupported currency or incomplete posting evidence is refused. This is verified against native current v11 fixtures and an explicitly non-live typed TablesDB mock only; ordinary NZ cloud seed/open is denied before registry or TablesDB I/O by the unverified offshore-storage authorization gate. The fixture does not establish approval, authorize production storage, qualify statutory financial statements, tax returns or filing.
