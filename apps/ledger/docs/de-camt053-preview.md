# German camt.053 read-only statement preview

Reviewed 2026-12-27. The Deutsche Kreditwirtschaft's [electronic account information format lifecycle](https://www.ebics.de/de/datenformate/format-lifecycle) identifies ISO V08 camt.052/053 as the remaining DK standard after the November 2025 retirement of MT940/942 and V02. The ISO [AccountStatement9](https://www.iso20022.org/standardsrepository/type/AccountStatement9) and [BankToCustomerStatementV08 message definition report](https://www.iso20022.org/sites/default/files/documents/messages/mdr_part_2/ISO20022_MDRPart2_BankToCustomerCashManagement_2018_2019_v1_0.pdf) describe the balance/entry/summary fields. This is a conservative **camt.053.001.08 preview subset**, not full schema or bank interoperability certification, not a statement import that creates accounting data, and not a claim that every German bank produces this subset.

## User workflow

In a private DE book, choose **File → Preview Bank Statement (camt.053)...** (Ctrl+Shift+B, Command+Shift+B on macOS). Select one XML statement from the bank. Cancel returns to the book without reading the file. The preview identifies the one already recorded own German EUR bank account by exact IBAN (including checksum), message and statement IDs, the civil period in the source, opening and closing **booked** balances, source-order exact signed booking-date entries, credits and debits, and the balance equation. No match or post button is present. The source and book are unchanged. The feature is unavailable in other country profiles or public demo scope. The separate existing internal 1C ClientBank recipe is not changed.

## Narrow acceptance and refusal

- XML namespace exactly camt.053.001.08; one message, one statement, one own DE IBAN account in EUR. Duplicate account identity, counterparty account, incorrect IBAN or foreign currency cannot produce a reconciled preview. Account ID and existing bank transaction reference comparison are read-only.
- Explicit civil from/to period, date-only booked entries inside that period, positive unsigned EUR amounts with max two decimals and explicit CRDT/DBIT. Opening OPBD (period start or previous civil day), closing CLBD (period end), both unique. Opening + signed entries = closing; if the optional transaction summary exists it must contain total, credit and debit counts/sums and any net total must also agree.
- Every entry must have unique non-placeholder account-servicer reference and exactly one explicit transaction detail, no batch or ambiguous missing detail; optional matching transaction amount must agree exactly in EUR. Optional supported references and a bounded unstructured memo are displayed. Unreviewed entry types/fields, amounts from other currencies, charges, reversal indicators, aggregation, ambiguous or duplicate references, existing bank transaction evidence, pending/unbooked status, inconsistent balances or summary, malformed XML/unsupported revision all fail closed. No totals are presented as verified if any entry fails.
- Input is UTF-8 XML of no more than 1 MiB, 1000 entries and 20,000 XML nodes at maximum depth 32. NUL/DTD/entity declarations refused before bounded non-network libxml parsing. No schema URL dereference, no entity expansion, no copy of file retained, no automatic duplicate history for repeated *read-only* previews.
- Reconciliation refers **only to bank source arithmetic**. It does not establish bank authenticity, validate against bank systems or match Ledger GL/payment allocations. No automatic import, posting, payment, connection to bank, file upload or active local editable fallback. No new cloud/provider eligibility.

## Witness

Three native C test groups exercise fresh synthetic in-memory v11 online-provider data, exact totals, actual preview dialog, malformed/unsupported/duplicate controls, and all six profile gates; test provider save callback remains untouched and book not dirty. The separate actual macOS offscreen QA witness opens and cancels the real file picker, selects the synthetic XML, reviews the native dialog and closes it. Source and disposable test book remain byte-identical. No real bank data or user book.

Synthetic movement oracle: opening debit EUR 20.01 means −20.01; credit 123.45, debit −40.10, credit 0.01 = net +83.36; credit total 123.46, debit total 40.10, absolute sum 163.56; closing +63.35. Missing or altered booked balances, summary totals or entry evidence are rejected.

Repeat:
- `make build/bin/test_ledger_camt053_test && build/bin/test_ledger_camt053_test`
- macOS only, using the built QA binary, not a distribution app: `python3 -B apps/ledger/tests/review_camt053_desktop.py --app build/bin/ledger-qa --header build/generated/apps/ledger/ledger.h --test-binary build/bin/test_ledger_camt053_test --proof /tmp/ledger-camt053-proof`
