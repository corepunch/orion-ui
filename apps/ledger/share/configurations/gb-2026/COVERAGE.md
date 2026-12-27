# United Kingdom: supported transactions and dates

**Development profile, not a commercial compliance claim.** The configuration ID
stays `gb-2026`: existing books keep their chart, tax-code and print-form IDs.
All examples are synthetic. The accounting chart is not a mandatory HMRC chart.

| Document date | What Ledger has verified |
| --- | --- |
| 1 Jan–31 Dec 2026 | Original ordinary domestic standard-rated services, invoice-basis purchases and sales; bank receipt/payment and internal journal workflows as previously configured. |
| 1 Jan–31 Dec 2027 | Domestic B2B **service** sale (post and print a full VAT invoice) and service purchase (post against the supplier's invoice). Positive quantities, GBP, 20% VAT, ordinary invoice basis, registered GB supplier and customer, full input-tax recovery. Supply, tax point and issue are the same date by default. An explicit outgoing completed-service record can use the separate timing route below. Neither covers advances or discounts. One outgoing sequence starting at 1 with the configured prefix. Local GBP books support exact bank receipts and supplier payments allocated to these invoices after the invoice date. |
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
  calculate tax points for deposits or continuous supplies; delayed outgoing invoices are limited to the route below.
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

## Record a full invoice already sent for a one-off service

Use **Supply kind → `gb_once_sent`** only when entering the outgoing invoice that was actually sent or given to the customer, not to predict its tax point from a draft. In **Comment**, give the operator's reference to that delivery (for example an outbound message or dispatch record). Ledger neither transmits the invoice nor verifies delivery. A regenerated HTML copy is not immutable evidence of issuance.

1. Confirm a single completed domestic standard-rated service for two distinct VAT-registered GB businesses, ordinary **invoice accounting**. Use `ordinary` for the tax scheme. Confirm there was **no earlier invoice or payment**, including a deposit, a part payment or a payment by book entry; no cash accounting, continuous supply, self-billing, agreed extension or election out of the 14-day rule. If these facts are unknown, do not choose this mode. The code records the operator’s attestation, not a tax classification at a distance.
2. Enter **Supply date** as completion, **Document date** as the actual issue/delivery date, and **Tax point** explicitly. Within 14 calendar days, including day 14, use the issue date. From day 15 the basic point is completion. Ledger validates rather than changing the supplied date. The product accepts up to 30 days after completion with both dates in the reviewed 2027 window. A refusal at day 31 is not a statement that tax is not due.
3. Keep the existing full-invoice details, positive service lines, unique outgoing number, evidence reference and two distinct GB + 9-digit VAT registrations. Incoming invoices retain their own existing same-day route. The VAT working book uses the tax-point period; the accounting journal still uses the booking date. A tax point in a closed accounting window refuses a new posting: reconcile with the accountant, do not move the tax date to fit. An already posted invoice can be reprinted after closure.

Example: service complete 20 March 2027. Delivered on 3 April (day 14), £20 output VAT on a £100 net service goes in the April tax period. Delivered instead on 4 April (day 15), it goes in March even though the £120 accounting entry is booked in April. These are supply records/working papers, not HMRC filing, proof of delivery or advice about amending a filed return.

[VAT Act 1994 §6(3)–(6)](https://www.legislation.gov.uk/ukpga/1994/23/section/6) and [HMRC VAT Notice 700 §14.2](https://www.gov.uk/guidance/vat-guide-notice-700#time-of-supply-tax-point) distinguish service completion, actual invoice delivery, earlier payment and written elections/extensions. [HMRC Notice 700/21 §4.1](https://www.gov.uk/guidance/record-keeping-for-vat-notice-70021) is the source for full-invoice particulars. Last checked 25 December 2026.

## Updating the evidence

`configuration.lua` stores dated `workflow_reviews` with scope, last-checked
date and stable source IDs into `regulations`. Keep statutory rate validity
distinct from product coverage. Preserve historic IDs and rows. A monitoring
bot should propose a reviewed change with official sources and a new boundary
test, never silently extend a year or overwrite historic treatments. The
country's executable validation is in `rules.lua`; native synthetic proof is
in `apps/ledger/tests/year_boundary_test.py`.

## Internal native VAT credit-note evidence for full unpaid offsets since 2027

The synthetic native regression covers a genuine agreed reduction to zero
offset in full against an identified, still-unpaid ordinary domestic GBP
service invoice between VAT-registered GB businesses. The covered facts
include the offset and same-day issue date, reason and underlying agreement. The original form and
posting remain immutable. The new note records the original dates, services,
quantities, original VAT rate and exact GBP amounts. The reversal and archive
save together, and an identical retry retrieves the same output.

The internal archive is not evidence that the note was provided. It does not send
it, give a future-use credit, post a bank refund, write off bad debt, change a
VAT rate, or report/submit statutory VAT. Previously allocated or uncertain
settlement, partial credits, cash schemes, changed original facts, late issue,
imported books and cross-border or cloud use remain outside this path. The
workflow does not infer a period for the statutory adjustment.

Reviewed on 2026-12-26 against [HMRC VATSC06635](https://www.gov.uk/hmrc-internal-manuals/vat-supply-and-consideration/vatsc06635)
and [VAT Notice 700 §18](https://www.gov.uk/guidance/vat-guide-notice-700#credits-and-debts).

**Online release boundary:** this country correction evidence is an internal native-engine regression only. The public cloud cannot yet issue the original/correction archive or publish its inverse. No local desktop correction route or fallback is part of the commercial app.

### Internal management exports

Forms 5 and 6 export an exact current-evidence Trial Balance and General Journal, respectively. They use the profile currency, booking period and exact minor units, retain posted entry and revision identifiers, identify accounting reversals and exclude drafts. The closing boundary is shown; a closed period remains readable. Native Report Settings are session-only: no typed report-settings row, dirty flag or cloud request is needed to choose a period. Export uses a user-selected new destination and does not change the cloud book. Legacy/non-exact, unsupported currency or incomplete posting evidence is refused. This is verified against native current v11 fixtures and the isolated typed TablesDB mock, not live service, statutory financial statements, tax returns or filing.


### Read-only bank statement preview

The separately gated camt.053.001.08 preview reviews one recorded own GB IBAN in GBP, booked entries, unique bank references, exact signed pence, opening and closing balances and optional transaction summary. A full-period comparison requires exact local bank postings and retained revisions. The preview never writes payments, retains XML or connects to a bank. R1 supports one domestic IBAN and statement arithmetic only. Unsupported, ambiguous or inconsistent evidence is refused. This is a conservative synthetic V08 profile, not a claim that any particular UK bank exports compatible files, nor full ISO/CGI certification. See [DE/GB camt.053 preview](../../../docs/de-camt053-preview.md).
