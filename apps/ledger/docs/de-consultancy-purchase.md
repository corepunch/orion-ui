# Record a German domestic consultancy supplier invoice

Use **Eingangsrechnung Beratung (19 %)** in the German configuration, not the
existing generic expense-invoice type. This is entry of an invoice received
from a supplier; Ledger does not issue or authenticate the supplier's document
and does not decide whether input VAT is deductible.

1. Check the original and retain it outside this workflow. Confirm ordinary
   domestic VAT treatment for an hourly consultancy service. Use two distinct
   German businesses with explicitly recorded `vat` status and domestic VAT IDs.
2. In **Items**, set the consultancy item's kind to `service`, unit to **Std**
   (hours), and tax rate to 19%. Add positive billed hours and net unit prices
   from the original invoice.
3. Enter the supplier, booking date, supplier invoice reference in **Comment**,
   and **Invoice Details** fields: `de_consultancy`, `ordinary`, supply and tax
   dates matching the booking and original invoice date, and the original due
   date. The new `EBR-` number is Ledger's internal number, not the supplier's.
4. Save/post and check the exact journal entries. The tax working paper and debt
   aging show the new incoming posting after a fresh open. Review the original
   supplier evidence before settling or claiming input VAT.

The native entry uses debit **4950** for net and **1576** for input tax; both
credit supplier account **1600**. At 1.500 hours × €13.37/h, the exact recorded
amounts are €20.06 net, €3.81 tax and €23.87 payable. The saved posting and
revision preserve original amounts in integer minor units. Existing purchase
of goods and legacy expense/header-only workflows are not converted.

This product slice was reviewed for 2026–2027. Its dates and positive
attestations are intentionally stricter than the legal possibilities.
No advances, credit notes, discounts, foreign currency, special VAT regimes,
supplier-original import/storage, duplicate-supplier-invoice matching,
automatic deduction claim, or filing are included. Keep the original in the
appropriate external records. Use the existing separately reviewed processes
for workflows outside this scope.

Sources checked December 26, 2026: [UStG § 12](https://www.gesetze-im-internet.de/ustg_1980/__12.html)
(ordinary rate), [§ 14](https://www.gesetze-im-internet.de/ustg_1980/__14.html)
(original invoice particulars), and [§ 15](https://www.gesetze-im-internet.de/ustg_1980/__15.html)
(input VAT eligibility and original invoice requirement). The external
conditions are not verified by entering the fields.

Native synthetic regression (also in `make ledger-large-test`):

```sh
python3 -IB apps/ledger/tests/exact_tax_reconciliation_test.py \
  --checker build/bin/ledger-fixture-check --runner build/bin/ledger-run
```

The test exercises the real posting hook, captures original exact line/GL
evidence, opens it in fresh read-only report processes, and checks unsupported
cases leave no entries or issued output. No live cloud or GUI qualification
is implied by the portable/native fixture.
