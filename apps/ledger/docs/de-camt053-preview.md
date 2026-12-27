# Read-only camt.053 preview for DE, GB, IE and MT

Reviewed 2026-12-27. The Deutsche Kreditwirtschaft's [electronic account information format lifecycle](https://www.ebics.de/de/datenformate/format-lifecycle) identifies ISO V08 camt.052/053 as the remaining DK standard after the November 2025 retirement of MT940/942 and V02. The ISO [AccountStatement9](https://www.iso20022.org/standardsrepository/type/AccountStatement9) and [BankToCustomerStatementV08 message definition report](https://www.iso20022.org/sites/default/files/documents/messages/mdr_part_2/ISO20022_MDRPart2_BankToCustomerCashManagement_2018_2019_v1_0.pdf) describe the balance/entry/summary fields. This is a conservative **camt.053.001.08 preview subset**, not full schema or bank interoperability certification, not a statement import that creates accounting data, and not a claim that every German bank produces this subset.

## Country evidence and boundary

- **GB / GBP**: [Goldman Sachs Transaction Banking V8 details](https://developer.gs.com/docs/services/transaction-banking/camt-v8-details) specifies the GB branch IBAN and GB clearing-code conventions in its V08 reporting format; [SWIFT CGI WG2 V08 best practices, p.16](https://www.swift.com/swift-resource/252088/download#page=16) illustrates a UK-serviced camt.053.001.08 with a source civil period. The [SWIFT IBAN Registry, GB](https://www.swift.com/swift-resource/9606/download#page=35) defines the four-letter bank code, six-digit branch and eight-digit account after the two checksum digits; GB IBAN also covers certain territories, so a valid GB prefix is not proof of geography. The [Goldman Sachs sample index](https://developer.gs.com/docs/services/transaction-banking/camt53-sample/) still lists UK sample files as V02, not V08, and the [Bank of England CHAPS/RTGS annex D](https://www.bankofengland.co.uk/payment-and-settlement/rtgs-renewal-programme/change-management-framework) identifies V08 in a separate interbank/RTGS context, not a corporate download. Qualification here is a **synthetic narrow standard profile** with exact GBP/GB IBAN, not a real export from any named bank; no claim that any specific bank's real files are compatible.
- **IE / EUR** and **MT / EUR** use the standard V08 subset with synthetic source files. The [SWIFT IBAN Registry](https://www.swift.com/sites/default/files/files/iban-registry_1.pdf) defines the national layouts on pages 43 and 64. After the prefix and check digits, IE has four letters and fourteen digits. MT has four letters, five digits and an eighteen-character alphanumeric account number. See the [Central Bank of Malta breakdown](https://www.centralbankmalta.org/en/iban).
- Revolut Business documents XML camt.053 downloads in [Ireland](https://help.revolut.com/en-IE/business/help/managing-my-business/viewing-my-account-statements/how-to-get-a-monthly-statement/) and [Malta](https://help.revolut.com/en-MT/business/help/managing-my-business/viewing-my-account-statements/how-to-get-a-monthly-statement/). These instructions do not identify the revision or detail layout. Actual exports from individual banks remain unqualified. A file must independently pass every V08 check below. NZ and RU remain disabled.

## User workflow

In a private DE, GB, IE or MT book, choose **File → Preview Bank Statement
(camt.053)**. Press Ctrl+Shift+B or Command+Shift+B on macOS. Select one
synthetic XML statement. Cancel returns to the book without reading the file.

In a private R1 book, choose **Catalogs → New Bank Account**. Check the
company, country and base currency, enter a synthetic domestic IBAN and
optionally a name, then choose **Add account**. The account belongs to the
company regardless of the counterparty selected. A failed save rolls back
the local change. Reopen the book to check whether the server accepted it
before retrying. The same command shows the existing account once saved.
The account is retained in the private book and covered by the account
deletion inventory. R1 refuses replacement, individual deletion, additional
accounts and payment postings. The statement file stays on the device.
The guest demo does not support bank setup.

## What the result means

- **Statement totals** appear when the references have no overlap with
  recorded movements. The check covers only XML structure, account identity
  and statement arithmetic. This is the available result in ordinary R1 books.
- **Bank Ledger match** requires native bank postings with captured revisions.
  A matching account-servicer reference triggers a full comparison. Every
  statement line must map to a distinct posted document and retained revision.
  Ledger checks the exact booking date, sign, minor units, original account
  number, counterparty and domestic GL role. It rebuilds the opening balance
  from earlier entries and compares both turnover totals and the closing
  balance. It uses the statement dates independently of the report selector.
  The dialog shows the document and posting revision IDs.
- The narrow comparison requires full civil days and one identifiable account
  across the relevant bank history. A partial overlap, conflicting secondary
  reference, draft, duplicate, reversal link, unsupported posting or difference
  of one cent or penny stops the comparison and clears the result. A later
  reversal also prevents a current match. German fixtures cover allocated
  receipts only. GB, IE and MT also cover supplier payments.

## Narrow acceptance and refusal

- XML namespace exactly camt.053.001.08; one message, one statement, one own DE, IE or MT IBAN account in EUR or GB IBAN account in GBP according to the selected configuration and company country. Duplicate account identity, counterparty account, incorrect IBAN or foreign currency cannot produce a reconciled preview. Account ID and existing bank transaction reference comparison are read-only.
- Explicit civil from/to period with identical timezone suffix (DST-crossing periods outside this narrow subset), date-only booked entries inside that period, positive unsigned base-currency amounts with max two decimals and explicit CRDT/DBIT. Opening OPBD (period start or previous civil day), closing CLBD (period end), both unique. Opening + signed entries = closing; if the optional transaction summary exists it must contain total, credit and debit counts/sums and any net total must also agree.
- Every entry must have unique non-placeholder account-servicer reference and exactly one explicit transaction detail, no batch or ambiguous missing detail, with matching account-servicer reference and exact transaction amount in the statement base currency. Optional supported references and a bounded unstructured memo are displayed. Unreviewed entry types/fields, amounts from other currencies, charges, reversal indicators, aggregation, ambiguous or duplicate references, ambiguous existing evidence, pending/unbooked status, inconsistent balances or summary, malformed XML/unsupported revision all fail closed. No totals are presented as verified if any entry fails.
- Input is UTF-8 XML of no more than 1 MiB, 1000 entries and 20,000 XML nodes at maximum depth 32. NUL/DTD/entity declarations refused before bounded non-network libxml parsing. No schema URL dereference, no entity expansion, no following a selected symlink on POSIX, no copy of file retained, no automatic duplicate history for repeated *read-only* previews.
- Neither result establishes bank authenticity or validates an export with
  a bank. The check creates no posting, payment allocation or reconciliation
  marker. It retains no file and makes no network request.

## Witness

Nine native test groups cover the four enabled countries, exact totals, the actual preview dialog, malformed and ambiguous statements, and all six profile gates. The synthetic v11 provider receives zero save requests. On macOS each profile also passes a separate offscreen run with the native menu and file picker. It cancels once, selects the synthetic XML, checks the dialog and closes it. The source and disposable book remain byte-identical.

Synthetic movement oracle in each profile: opening debit 20.01 EUR or GBP means −20.01; credit 123.45, debit −40.10, credit 0.01 = net +83.36; credit total 123.46, debit total 40.10, absolute sum 163.56; closing +63.35. Missing or altered booked balances, summary totals or entry evidence are rejected.

Repeat:
- `make build/bin/test_ledger_camt053_test && build/bin/test_ledger_camt053_test`
- macOS only, using the built QA binary, not a distribution app: `python3 -B apps/ledger/tests/review_camt053_desktop.py --app build/bin/ledger-qa --header build/generated/apps/ledger/ledger.h --test-binary build/bin/test_ledger_camt053_test --proof /tmp/ledger-camt053-proof --profile de-2026` (repeat with separate proof directories for `gb-2026`, `ie-2026` and `mt-2026`)


### Reproduce a comparison with retained postings

Build `build/bin/test_ledger_management_report_test` and `build/bin/ledger-qa`.
Run the macOS command above with `--posted` and replace the test binary with
`build/bin/test_ledger_management_report_test`. The test generates a synthetic
posted book and statement, reopens the saved book and checks the native
dialog. Use a fresh proof directory per country.

| Profile | Opening | Receipt | Payment | Closing |
| --- | ---: | ---: | ---: | ---: |
| DE / EUR | 40.01 | 20.03 | 0.00 | 60.04 |
| GB / GBP | 40.01 | 20.03 | 10.07 | 49.97 |
| IE / EUR | 40.01 | 20.03 | 10.07 | 49.97 |
| MT / EUR | 40.01 | 20.03 | 10.07 | 49.97 |
