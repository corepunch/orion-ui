# Four-country Ledger R1 verification

## Decision on 27 December 2026

**Synthetic testing only in all four markets.** The desktop candidate is
Ledger 1.0 arm64 from main `a8e106f8` plus the changes in this review for
[#487](https://github.com/corepunch/orion-ui/issues/487). The packaged
catalog contains DE, GB, IE and MT with IDs 4, 5, 6 and 8. Sign-in, signup
and the German guest demo use Frankfurt R1 and policy `synthetic-r1`.
The [in-app scope](../help/book.xml) describes the boundaries of this trial.

| Market | Verified domestic test case | Sales output after reopen | Customer records | Country review / owner approval |
| --- | --- | --- | --- | --- |
| Germany | Service sale and consultancy purchase | AR-0001 UBL XML | Hold | Pending / pending |
| United Kingdom | B2B service sale and purchase | SAL-0001 HTML | Hold | Pending / pending |
| Ireland | Management consulting sale and purchase | SAL-0001 HTML | Hold | Pending / pending |
| Malta | Article 10 IT support sale and purchase | SAL-0001 HTML | Hold | Pending / pending |

All rows use the same build and deployments. None of these narrow checks
qualifies a country for statutory reporting. For every market, exclude
credit notes and corrections, reversals, bank and cash reconciliation,
payment allocation, manual journals, payroll, assets, period locks and
closing, statutory returns and submission. A statement preview is distinct
from a reconciliation. Keep original-document archiving under
[#415](https://github.com/corepunch/orion-ui/issues/415) and wider workflows
under [#371](https://github.com/corepunch/orion-ui/issues/371). See the
[coverage matrix](country-release-readiness.md) for the local engine.

## Live ordinary books

The read-only [R1 check](../appwrite/normalized/verify_r1.py) compared all
47 R1 tables, 580 columns and 110 indexes with the provision plan. Direct
client database access was disabled. The tables had row security and no
table grants. Both Functions were enabled for authenticated users with
row read/write scopes and logging disabled. The active deployment IDs were
`6b30e7eb042199458895` for `ledger-v5` and `6b30d54e47071c19c890` for
`ledger-demo`. No schema or Function changes were needed.

Two ordinary disposable password accounts per side tested a source and an
independent recovery destination. The 16 books used one service line each
at 1.500 units × 13.37. These observed fixture values apply to each side.

| Profile | Native service example | Currency | Net | VAT | Gross |
| --- | --- | --- | ---: | ---: | ---: |
| Germany | Service sale / consultancy purchase | EUR | 20.06 | 3.81 | 23.87 |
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

The server rejected a journal and matching capture that differed from
the invoice by one minor unit. A valid posting succeeded. Exact retries
kept revision 3. Stale writes and changes to posted evidence failed.

The [recovery drill](../tests/appwrite_recovery_drill.py) serialized the
eight reopened source snapshots. A second owner replayed the saved masters,
drafts and postings through the normal API under the same book names.
Fresh sign-ins returned identical ordered business data, with distinct
private keys and histories. Both owners were denied cross-account reads
and writes. Direct inspection confirmed 48 private revisions. This exercise
covers logical reconstruction of known fixtures only. A provider restore
must also preserve history, identity bindings and deletion fences.

The [native export check](../tests/service_export_evidence.py) opened the
recovered v11 data directly. Each sale was printed in two fresh processes.
Bytes matched, including the invoice number and amounts. Supplier purchases
have no outgoing invoice form. The VAT working paper ran twice per book,
matched the recorded journal and had no omissions. Printed fixtures do not
establish original retention, delivery, filing or independent validation.

| Market | Sales invoice SHA-256 prefix | Sales VAT HTML prefix | Purchase VAT HTML prefix |
| --- | --- | --- | --- |
| DE | `d6045e6ebf6921` | `dc3e9fda25c97f` | `827e48d318c50d` |
| GB | `febdf6b6e303d3` | `2c3da79049e511` | `c2cf3acd59aeea` |
| IE | `eeea87c11263e6` | `5baba03be82ae3` | `7e635c3de16cdc` |
| MT | `da58c975ae9261` | `3aa87a18a2a0e9` | `8d70a52648b6c7` |

All four owners requested deletion. Each pending receipt survived a new
login and book reads and writes were refused. The [reviewed operator](reviewed-account-erasure.md)
removed those four disposable identities and 264 rows, including all 16
books. Independent inventory and the read-only post-restore check found
no residual rows or identities. Offline tests reintroduced old rows and
the provider identity and confirmed the check stopped without writes.

## Reproduce the checks

Run `make -j2 ledger-check LEDGER_RECOVERY_EVIDENCE=build/ledger-recovery-proof`
with a new output directory. Without the variable the drill uses temporary
files. The [fixture workflow](../../../.github/workflows/ledger-large-fixtures.yml)
attaches the eight **offline** evidence sets as `ledger-four-country-offline-proof`.
Each directory contains the reopened XML, report, checksums and any invoice
prints. A new run generates its own native revision timestamps.

For read-only R1 inventory, supply `APPWRITE_API_KEY` through the operator
environment and run `python3 -B apps/ledger/appwrite/normalized/verify_r1.py`.
To repeat a live drill, use two new disposable R1 identities per side with
IDs of the form `r1qa-` followed by 24 lowercase hexadecimal digits and an
email of that ID at `example.invalid`. Provide `EMAIL`, `PASSWORD` and
`USER_ID` under each of the `LEDGER_LIVE_` and `LEDGER_RECOVERY_` prefixes.
Keep all credentials out of arguments, output and Git. Run one side at a time
and repeat with `purchase` and a new private output directory.

```sh
python3 -IB apps/ledger/tests/appwrite_recovery_drill.py \
  --checker build/bin/ledger-fixture-check --runner build/bin/ledger-run \
  --live-r1 sale --evidence "$private_new_directory"
```

This creates four books in each account. Reconcile any interrupted run
before retrying. Request deletion for both accounts, then use reviewed
removal. Never upload operator cases or real customer records.

## Remaining decisions in each market

* Record a named accounting reviewer, review date, country-specific
  exclusions, owner decision and approved privacy version against the tested
  build. Complete the [lifecycle review](account-lifecycle-release-gate.md)
  including actual holds, expiry, contact, deadlines and notice delivery.
* Qualify a separate production target. Record quota headroom, failure
  handling, backup expiry, isolated provider restore, post-erasure checks
  and rollback before opening access. The R1 key returned HTTP 401 for
  backup policy and archive lists. Backup status therefore remains unknown.
* The local arm64 ZIP passed profile, routing, signature and extraction
  checks with an ad hoc signature. Require Developer ID signing, notarization,
  clean installation and reopen of the distribution build, plus dated
  approval and publication per channel. The [macOS CI witness](../../../.github/workflows/ledger-macos-sandbox.yml)
  exercises a distinct sandbox QA application with local synthetic books.
