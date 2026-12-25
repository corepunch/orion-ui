# United Kingdom: supported transactions and dates

**Development profile, not a commercial compliance claim.** The configuration ID
stays `gb-2026`: existing books keep their chart, tax-code and print-form IDs.
All examples are synthetic. The accounting chart is not a mandatory HMRC chart.

| Document date | What Ledger has verified |
| --- | --- |
| 1 Jan–31 Dec 2026 | Original ordinary domestic standard-rated services, invoice-basis purchases and sales; bank receipt/payment and internal journal workflows as previously configured. |
| 1 Jan–31 Dec 2027 | Domestic B2B **service** sale (post and print a full VAT invoice) and service purchase (post against the supplier's invoice). Positive quantities, GBP, 20% VAT, ordinary invoice basis, registered GB supplier and customer, full input-tax recovery. Supply, tax point and issue are the same date; no advance or discounted terms. One outgoing sequence starting at 1 with the configured prefix. |
| After 31 Dec 2027 | No reviewed VAT sales/purchase workflow. Posting or issuing the supported invoice fails closed rather than guessing future rules. Prior invoices remain printable. |

The last reviewed date is a **software support boundary**, not an expiry of VAT
law. The operator must establish the place of supply, tax point, VAT status,
eligibility for input recovery and ordinary treatment. Identity fields and
codes do not independently verify them. Incoming supplier invoices are not
issued by Ledger; the 2027 slice does not issue purchase invoices.

## Why the January boundary changed

- [VAT Act 1994 s.2](https://www.legislation.gov.uk/ukpga/1994/23/section/2)
  sets the standard rate. [HMRC's rate guide](https://www.gov.uk/vat-rates)
  dates the 20% rate to January 2011. [Budget 2026 Annex A, VAT table](https://www.gov.uk/government/publications/budget-2026-overview-of-tax-legislation-and-rates-ootlar/annex-a-rates-and-allowances)
  shows the same standard rate for 2026–27 and 2027–28.
- [VAT Act s.6](https://www.legislation.gov.uk/ukpga/1994/23/section/6)
  distinguishes supply from special time-of-supply cases. Ledger does **not**
  calculate tax points for deposits, continuous supplies or invoice delays.
- [VAT Regulations 1995 reg.14](https://www.legislation.gov.uk/uksi/1995/2518/regulation/14)
  and [HMRC Notice 700/21 §4.1](https://www.gov.uk/guidance/record-keeping-for-vat-notice-70021)
  specify full invoice particulars. The form shows the number, relevant dates,
  parties and VAT numbers, description, extent, unit price, rates, net amounts,
  VAT in sterling and totals. No cash discount is assumed.

Not covered: goods, Northern Ireland special rules, cross-border supplies,
foreign currency, discounted/credit notes, reverse charge, exempt/mixed
supplies, separate numbering series, cash basis, partial exemption, payment
workflows in the 2027 slice, payroll, annual accounts, returns or MTD filing.
Manual internal journal entries are not statutory submissions.

## Updating the evidence

`configuration.lua` stores dated `workflow_reviews` with scope, last-checked
date and stable source IDs into `regulations`. Keep statutory rate validity
distinct from product coverage. Preserve historic IDs and rows. A monitoring
bot should propose a reviewed change with official sources and a new boundary
test, never silently extend a year or overwrite historic treatments. The
country's executable validation is in `rules.lua`; native synthetic proof is
in `apps/ledger/tests/year_boundary_test.py`.
