# Ireland 2026 — development profile

Historical workflow reviewed 2026-10-28. Management-consultancy workflow reviewed 2026-12-25. Status: **development, not production compliance**.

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
Foreign currency and negative lines/credit notes are rejected. The generic `services` workflow ends 2026-12-31; only the separately reviewed activity below is supported during 2027.
No payroll document types or guessed payroll rates are installed.

Not implemented: special schemes, cash/payment basis, partial exemption,
imports/exports, reverse charge, cross-border supplies, automatic time-of-supply determination,
credit notes, payroll, asset tax depreciation, annual accounts, income/corporate
tax, statutory return generation, electronic submission and receipts.
Manual journals are not a statutory filing workflow.

## Official update sources

- Tax rates and guidance: https://www.revenue.ie/en/vat/vat-rates/search-vat-rates/current-vat-rates.aspx
- Filing integration: https://revenue-ie.github.io/business-taxes-documentation/

Monitor legislation and authority guidance as well as schema/API releases.
Preserve old rate IDs, add effective-dated revisions, verify boundary dates,
and validate official return mappings before claiming filing support.

## 1 January 2027: ordinary domestic management consultancy

In the document editor use **Supply kind: `ie_mgmt`** only when every line
represents actual standard-rated management consultancy. Generic `services`,
other advisory services (including agricultural advice), goods, catering,
public procurement, export, reverse charge, exempt/special schemes and credit
notes are not covered. No classification is inferred from an item name or SKU.
For purchases the operator must establish full input VAT recovery; private B2B,
distinct Irish VAT-registered parties, EUR, an ordinary invoice-basis business,
same-day invoice/supply/tax point, no advance or discount are assumed. The
workflow neither validates registrations with Revenue nor identifies restricted
input VAT automatically. Supplier invoices use the supplier's number. Outgoing
invoices use a single sequential series per book. Date and VAT registration
fields are mandatory. The invoice shows the extent/unit, price excluding VAT,
line amounts, VAT breakdown and EUR totals. `2027-12-31` is the **support
review cutoff**, not a statutory expiry. This does not provide a filing
service, VIES, electronic transmission, immutable archive or accounting advice.

**Where to update.** `configuration.lua` keeps stable rate and form IDs. Its
`regulations` holds evidence, `workflow_reviews` enables a limited operation
by date, and `vat_class_windows` maps an explicitly selected activity to a rate
by date. A classification row **cannot enable posting** by itself. Update all
three layers only as justified; use a new version and preserve historical
classification windows. Do not update an old invoice because an accessible
guidance page changed. The 2026 teaching document remains printable.

**Sources, checked 25 December 2026.**

- [VATCA 2010 §46](https://revisedacts.lawreform.ie/eli/2010/act/31/section/46/revised/en/html)
  and [Revenue’s management-consultancy classification](https://www.revenue.ie/en/vat/vat-rates/search-vat-rates/M/management-consultancy-services.aspx)
  support the ordinary 23% route. [Required VAT invoice particulars](https://www.revenue.ie/en/vat/vat-records-invoices-credit-notes/invoices/information-required-vat-invoice.aspx)
  are separate from classifying what was supplied.
- The [President’s legislation register](https://president.ie/en/the-president/2026-legislation)
  records Finance (No. 2) Act 2026 **No. 46, signed 22 December 2026**.
  The [Oireachtas record](https://api.oireachtas.ie/v1/legislation?bill_year=2026&bill_no=98&limit=1)
  and [final print deemed passed by both Houses on 16 December (version c)](https://data.oireachtas.ie/ie/oireachtas/bill/2026/98/eng/ver_c/b98c26d.pdf)
  provide the text examined (PDF SHA-256 `5b5f9ff41e6ffb7b9f1cc57d7cae7f41662ea98f69f91b127ee48ebfdfc98f06`).
  §57 changes **flat-rate farmer compensation**, not the ordinary 23% rate;
  §61 concerns a specified category of livestock vaccines, not management
  advice. Neither is implemented. An independently fetched numbered enacted
  PDF was unavailable in this review; the final parliamentary print is not
  described as that PDF. Recheck the enacted text before expanding scope.
- [Revenue: restaurant and catering](https://www.revenue.ie/en/vat/vat-on-services/restaurant-catering-and-canteen-services/index.aspx)
  and [Finance Act 2025, amendment of §46(1)(cb)](https://www.irishstatutebook.ie/eli/2025/act/18/enacted/en/print.html):
  a qualifying food-only restaurant service changes from 13.5% to 9% on
  1 July 2026. Both percentages existed beforehand. Takeaway goods, alcohol,
  soft drinks and bottled water must not inherit that inference. These are
  **reference-only** classification rows, not restaurant accounting support.
  [Revenue's rate-change guidance](https://www.revenue.ie/en/vat/vat-rates/what-happens-when-the-vat-rate-changes/index.aspx)
  and [credit-note particulars](https://www.revenue.ie/en/vat/vat-records-invoices-credit-notes/credit-notes/information-required.aspx)
  require an issued B2B VAT adjustment to relate to its original invoice and
  rates. A July credit against a qualifying June invoice references 13.5%,
  not July's 9%. An incorrect original tax rate is a separate correction case,
  not permission to reprice old rows. No credit-note posting/issuance is enabled.
