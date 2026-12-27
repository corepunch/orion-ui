# Four-country Ledger R1 verification

On 27 December 2026 the Frankfurt R1 service was checked against the
four-country desktop package based on main `b1e2146a`. The release filter
keeps the original profile IDs 4, 5, 6 and 8. The full source catalog remains
available for development. The public package includes sign-in, signup and
the German guest demo. It uses synthetic data and a local macOS signature.

## Live ordinary books

The deployed `ledger-v5` version `6b30e7eb042199458895` passed both sides
of the following scenarios. Each side used its own password account, four
new books and three independent sessions. Every example used one line of
1.500 units at 13.37 per unit. Values below are observed fixture results.

| Profile | Native service example | Currency | Net | VAT | Gross |
| --- | --- | --- | ---: | ---: | ---: |
| Germany | Consultancy | EUR | 20.06 | 3.81 | 23.87 |
| United Kingdom | Ordinary domestic service | GBP | 20.06 | 4.01 | 24.07 |
| Ireland | Management consultancy | EUR | 20.06 | 4.61 | 24.67 |
| Malta | Hourly IT support | EUR | 20.06 | 3.61 | 23.67 |

The DE purchase is dated 1 January 2026. Other examples are dated 1 January
2027. The [native fixture](../tests/native_service_post.py) verifies the
document type, direction of debit and credit, line, exact amounts and captured
posting. The [cloud check](../tests/appwrite_service_posts_test.py) uses the
standard authenticated Function API. It creates fresh v11 books from
master records, saves drafts, reopens and posts, then checks every returned
row and its order. It never imports historical demo postings.

- An inconsistent journal and capture that both differed from the invoice
  by one minor unit were rejected. A valid posting then succeeded.
- Exact retries kept revision 3. A different stale save and an attempted
  rewrite of posted evidence failed. Direct server reads verified 24 private
  revisions and 16 exact journal entries in the eight books.
- The native VAT working paper and printable preview ran twice on each
  reopened book, reconciled without omissions and left the book unchanged.
- Both owners requested deletion. Each receipt persisted across a fresh
  login, and the server denied book reads and writes. The
  [reviewed operator](reviewed-account-erasure.md) then removed both
  identities and 132 rows, including the eight books. A separate QA
  inventory found no remaining rows for either account.

## Reproduction and limits

`make ledger-check` includes the eight scenarios with an offline provider.
The live harness additionally accepts `--live-r1 sale` or `--live-r1 purchase`
and requires a dedicated disposable R1 email account with
`LEDGER_LIVE_EMAIL`, `LEDGER_LIVE_PASSWORD` and `LEDGER_LIVE_USER_ID`.
Keep the credentials out of command arguments. Each live invocation creates
four books. Use the reviewed removal procedure afterwards.

The deployed server checks invoice, line, capture and journal consistency.
The native engine determines the applicable country rules. These examples
cover the listed domestic services. The [coverage matrix](country-release-readiness.md)
describes the remaining gaps in corrections, allocations, bank and cash
operations, closing periods, statutory submissions and other workflows.
Commercial release also requires the [account lifecycle decisions](account-lifecycle-release-gate.md)
and distribution signing. No store submission or customer-data approval is
implied by the R1 tests.
