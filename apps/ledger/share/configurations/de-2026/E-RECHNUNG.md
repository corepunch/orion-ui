# German domestic B2B invoice output in 2027

**Product scope, checked 25 December 2026.** This is an outgoing EN 16931 core
UBL XML file, not delivery, tax filing, certified archiving, XRechnung or
Peppol. The existing book identity and chart remain `de-2026`.

| Supply and issue date | Output in Ledger |
| --- | --- |
| 2026 | Existing HTML Rechnung and, for supported positive-rate cases, optional UBL continue to work. |
| 2027, ordinary domestic B2B | For supported posted EUR sales, Ledger selects the structured UBL and does not substitute HTML or PDF if any required field is missing. Both 19% and operator-classified qualifying 7% lines are supported. |
| Outside the review window | No future issue format is inferred. Existing 2026 documents retain their available form IDs. |

Supply, tax point and issue must coincide in this tested slice. The seller and
customer must be domestic businesses, with addresses and tax identity entered;
the operator confirms establishment and actual business use, not merely a
German correspondence address. Input tax codes do not automatically classify a
good or service. Discounts, special schemes, zero rates, reverse charge, advance
payments, cross-border supplies, B2G rules, transmission and receipt processing
are outside this route. A sale posting is **not** proof that a lawful invoice was
issued or delivered; structured export is a separate validated action.

## Why this isn't a blanket mandate

[UStG §14](https://www.gesetze-im-internet.de/ustg_1980/__14.html) distinguishes
a machine-readable structured invoice from a generic electronic document. In
the domestic B2B cases covered by the rule, an HTML page or ordinary PDF is
not itself the structured original. [UStG §27(38)](https://www.gesetze-im-internet.de/ustg_1980/__27.html)
and the [BMF FAQ](https://www.bundesfinanzministerium.de/Content/DE/FAQ/e-rechnung.html)
set out the transition. In 2027 an issuer with preceding-calendar-year
turnover of **no more than €800,000** may still use the statutory transitional
alternative for eligible transactions within the statutory dates. Paper and
other electronic formats are different: recipient agreement is needed for the
latter. A distinct transitional EDI provision has different conditions.
Ledger does not estimate turnover, presume consent or offer those alternative
channels. A qualifying smaller issuer may voluntarily produce a structured
invoice: the same output does not imply the same legal obligation.

There are other exceptions, including qualifying
[small-amount invoices up to €250](https://www.gesetze-im-internet.de/ustdv_1980/__33.html),
[transport tickets](https://www.gesetze-im-internet.de/ustdv_1980/__34.html)
and [Kleinunternehmer invoices](https://www.gesetze-im-internet.de/ustdv_1980/__34a.html).
This implementation does not choose those exceptions or purport to calculate
tax under their regimes. The synthetic small-amount test intentionally elects
the ordinary structured format. For applicable standard/reduced rates see
[UStG §12](https://www.gesetze-im-internet.de/ustg_1980/__12.html).

## What was independently checked

The native synthetic January invoice contains €522.90 at 19% (€99.35 VAT) and
€119.70 at 7% (€8.38 VAT): net €642.60, VAT €107.73, gross €750.33. The
emitted bytes pass the official OASIS UBL 2.1 XSD and current CEN core
`validation-1.3.17` (9 October 2026); increasing only the payable total by €1
fails BR-CO-16. These tests are not certification; German public-sector CIUS and
trading-partner rules are not checked. Reproduce in a new empty directory:

```sh
python3 -B apps/ledger/tests/de_structured_invoice_test.py \
  --checker build/bin/ledger-fixture-check --emit-synthetic /path/to/new/issued.xml
python3 -B apps/ledger/tools/validate_einvoice.py /path/to/new/issued.xml \
  --xsd /path/to/UBL-2.1/xsd/maindoc/UBL-Invoice-2.1.xsd \
  --rules /path/to/official/EN16931-UBL-validation.xslt
```

[Official validation artifact links and exact pin](../../../docs/invoice-forms-audit.md#reproduce-the-independent-ubl-checks).
This change does not add an immutable archival store. Keep the actual issued
XML under your retention procedure. Regenerating a document from mutable
master data is not a byte-preserving historical original or proof of dispatch.
