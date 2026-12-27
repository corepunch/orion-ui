# Malta 2026 — development profile

Reviewed: 2026-10-28. Status: **development, not production compliance**.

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
Foreign currency, negative lines/credit notes and dates outside 2026 are rejected.
No payroll document types or guessed payroll rates are installed.

Not implemented: special schemes, cash/payment basis, partial exemption,
imports/exports, reverse charge, cross-border supplies, automatic time-of-supply determination,
credit notes, payroll, asset tax depreciation, annual accounts, income/corporate
tax, statutory return generation, electronic submission and receipts.
Manual journals are not a statutory filing workflow.

## Official update sources

- Tax rates and guidance: https://mtca.gov.mt/business-tax/vat1/vat-compliance/vat-rates/vat-rates
- Filing integration: https://mtca.gov.mt/1/top-level-menu-bar/eservices/vat

Monitor legislation and authority guidance as well as schema/API releases.
Preserve old rate IDs, add effective-dated revisions, verify boundary dates,
and validate official return mappings before claiming filing support.

## 2027 review: full Article 10 tax invoice, not a fiscal receipt

The 2026 description above records the original profile. For 2027 the one
new route is human-delivered, hourly, on-site software support (`mt_it_support`)
in Malta, between two distinct private Article 10 businesses, in EUR on the
ordinary invoice basis. Both VAT IDs, registration categories, verification
dates and references are operator-provided evidence: Ledger does not query
VIES or prove status; [the Maltese tax authority’s identifier-format guide](https://cfr.gov.mt/en/vat/general_information/Documents/01.%20Exporters%20and%20Intra-Community%20Suppliers.pdf) confirms the MT prefix and eight digits. The operator must establish full input entitlement before
posting a received invoice. Supply, tax point and issue are the same day. No
hardware, construction, digital goods, education, advance, discount, partial
recovery, reverse charge, credit, exemption, Article 11/11A/12, public-sector
delivery, fiscal receipt or e-submission is supported here.

[MTCA VAT rates](https://mtca.gov.mt/business-tax/vat1/vat-compliance/vat-rates)
gives the 18% default only where no listed exception applies. [Cap. 406,
Art. 50 and Twelfth Schedule](https://legislation.mt/eli/cap/406/20260327/eng/pdf)
requires a supplier-issued tax invoice on the identified circumstances;
Schedule items 2–3 specify timing and full particulars (sequence, parties and
IDs, description/extent and supply date, net/unit price, rates and tax).
This narrower product workflow always generates a full invoice, even if a
simplified invoice could be allowed. Same-day issuance is stricter than the
general fifteenth-day-of-the-following-month deadline and does not model all
tax points. The existing EUR form renders rates/amounts per line and grouped
by rate. Purchases record the actual supplier's invoice, not a new tax invoice
from its buyer. Receipt workflows are separate. [MTCA registration
guidance](https://mtca.gov.mt/docs/default-source/documents/registrations-and-de-registrations-faqs.pdf)
explains why Article 11 suppliers must not be sent through this route. Requiring
Article 10 on *both* parties is a product limit, not a universal legal rule.

The [2027 Budget Speech](https://finance.gov.mt/wp-content/uploads/2026/11/Budget-Speech-2027.pdf)
announces no VAT-rate increase and a *construction-specific* reverse-charge
mechanism. This is a policy announcement, not commencement law. Construction
is explicitly out of scope. Effective legislation, scope and each primary
source must be reviewed before expanding the window. 2027-12-31 is the
product's review boundary, not a statutory expiry. The last official consolidation
verified for this slice is dated 27 March 2026. A rendered copy is neither
proof of electronic delivery/recipient consent nor an immutable issued archive.
No VAT return, MTCA certification or full commercial readiness is claimed.

### Local credit note: 2027 restricted Article 10 service

The original and reduction must be in the reviewed local EUR domestic Article 10 on-site IT-support route. Issue and record the actual agreed full reduction on the same day. The native synthetic tests cover sequence and date restrictions. For eventual cloud use, require an authoritative issuer sequence and actual local issue date; no cloud issue action is enabled. A previously allocated payment (even reversed), a partial reduction, bad debt, refund, foreign currency, missing original, or a changed invoice identity is excluded. No filing or external dispatch is performed.

The standalone archived note uses the separate sequential `MT-CN-` series and identifies the original invoice, parties, dates, reason, and exact original net and VAT. The native local writer lock protects concurrent allocation; the linked accounting reversal and verified bytes save in the same scope. Existing JRN journals are unchanged. Reopen after an unconfirmed save before any further writes.

Sources: [MTCA Fiscal Receipts, Invoices and Credit Notes](https://mtca.gov.mt/business-tax/vat1/vat-compliance/fiscal-receipts--invoices-and--credit-notes/fiscal-receipts--invoices-and--credit-notes), [specimen, Annex 3](https://mtca.gov.mt/docs/default-source/documents/business-tax/vat/faqs/tax-invoice-and-fiscal-receipts---faqs.pdf#page=13), and [VAT Act, Cap. 406](https://legislation.mt/eli/cap/406/20261001/eng/portalpdf). This is not a general VAT-credit or certification claim.

**Online release boundary:** this country correction evidence is an internal native-engine regression only. The public cloud cannot yet issue the original/correction archive or publish its inverse. No local desktop correction route or fallback is part of the commercial app.

### Read-only bank statement preview

A synthetic camt.053.001.08 file with a recorded MT IBAN in EUR can be
reviewed locally. The preview checks booked balances and signed movements.
A full-period comparison requires exact local bank postings and retained revisions. R1 supports one domestic IBAN and statement arithmetic only. Individual bank exports remain unverified.
The preview creates no postings and uploads no file.

### Internal management exports

Forms 5 and 6 export an exact current-evidence Trial Balance and General Journal, respectively. They use the profile currency, booking period and exact minor units, retain posted entry and revision identifiers, identify accounting reversals and exclude drafts. The closing boundary is shown; a closed period remains readable. Native Report Settings are session-only: no typed report-settings row, dirty flag or cloud request is needed to choose a period. Export uses a user-selected new destination and does not change the cloud book. Legacy/non-exact, unsupported currency or incomplete posting evidence is refused. This is verified against native current v11 fixtures and the isolated typed TablesDB mock, not live service, statutory financial statements, tax returns or filing.
