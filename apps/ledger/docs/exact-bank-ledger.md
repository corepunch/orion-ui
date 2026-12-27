# Internal exact bank ledger

Reports → Print Forms → **Bank Ledger (internal, exact)** (German configuration: **Bankbuch (intern, exakt)**). It uses the current session's report booking-date interval; the selected Account Card account does not change the report's own configured bank role. Export asks for a filename and never overwrites an existing destination or modifies the book.

The country data pins a single domestic GL bank account: DE SKR03 1200 (native account ID 7), GB/IE/NZ/MT 1000 (ID 1). The German cash book remains a distinct view. The four service profiles' old Cash Book tab actually represented bank account 1000 and now reads Bank Ledger. This existing transient view is not the new exact evidence-backed export.

The exact export shares `management_report.c`'s current-posting/captured-revision/reversal verification, date validation, checked integer minor-unit totals and cutoff logic. Every report row carries the document, revision and retained entry IDs. It reconciles signed opening, debit receipts, credit payments and running/closing balance to the verified GL account, including an idle interval. Drafts and later postings do not enter the selected interval. Missing or inconsistent retained evidence, unsupported source metadata, legacy floats, FX or an unsupported account role refuse the whole report rather than silently omit anything. The full exact graph through the cutoff must qualify, even when an unsupported prior entry belongs to another GL account. Consequently mixed legacy books cannot export a partial "exact" bank ledger. This is a general-ledger management report, not a particular IBAN's bank statement, statutory cash register, legal filing, settlement allocation or bank reconciliation. DE exact supplier payments and all live-cloud regulated bank writes remain unsupported.

## Disposable native witness

Five local synthetic native fixtures post reviewed allocated bank receipts and, in GB/IE/NZ/MT, the supplier payment. DE uses the exact posted domestic source with its retained UBL original. The report reads the saved v11 bytes through the current provider schema with source path absent and a write-refusing callback; it does not activate any cloud endpoint or shipping posting route. Closed January, February receipts and payments, March reversal, and a completely idle April use the ordinary native report settings and HTML export. Before and after XML exports match bytes exactly.

| Profile | February opening | February receipts | February payments | February closing | March reversal result and April closing |
|---|---:|---:|---:|---:|---:|
| DE EUR | 40.01 | 20.03 | 0.00 | 60.04 | 40.01 |
| GB GBP | 40.01 | 20.03 | 10.07 | 49.97 | 29.94 |
| IE EUR | 40.01 | 20.03 | 10.07 | 49.97 | 29.94 |
| NZ NZD | 40.01 | 20.03 | 10.07 | 49.97 | 29.94 |
| MT EUR | 40.01 | 20.03 | 10.07 | 49.97 | 29.94 |

Native regression also corrupts current amount, unretained currency/FX metadata and the domestic account role, requiring no output. Existing management-report regressions cover missing captured entries and excluded drafts, period history, unsupported source dimensions and exact native mock-cloud replay. Existing generic bank tests cover allocation/reversal integrity; this report does not allocate or post.

Offscreen Mac reproduction from repository root (the QA binary is explicitly excluded from distribution):

```sh
make -j2 share build/bin/test_ledger_management_report_test build/bin/ledger-qa
./build/bin/test_ledger_management_report_test
python3 -IB apps/ledger/tests/review_bank_report_desktop.py \
  --app build/bin/ledger-qa --test-binary build/bin/test_ledger_management_report_test \
  --header build/generated/apps/ledger/ledger.h --proof /tmp/ledger-bank-report-proof
```

The desktop witness materializes fresh synthetic files, navigates the five actual offscreen native report pages, verifies the cash/bank tab caption, selects the new form in the native chooser and exercises native Save File/Export. Its proof folder contains genuine screenshots and actual HTML outputs. It is not a live Appwrite qualification; NZ in particular remains storage-policy blocked on the unqualified cloud endpoint.
