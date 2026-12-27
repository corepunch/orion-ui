# Four-country Ledger R1 verification

## Decision on 27 December 2026

**Synthetic testing only in all four markets.** The first desktop candidate
was Ledger 1.0 arm64. The original live recovery drill landed in
[main at 45c578b6](https://github.com/corepunch/orion-ui/commit/45c578b6eac69b017b257f6b6f1f57de11849e95).
The follow-up below uses its verified synthetic snapshots for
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
payment allocation, manual journals, payroll, assets, automated month-end
entries, statutory returns and submission. A [posting lock](#inclusive-posting-lock-in-private-r1-books)
is available in private R1 books. A statement preview is distinct
from a reconciliation. Keep original-document archiving under
[#415](https://github.com/corepunch/orion-ui/issues/415) and wider workflows
under [#371](https://github.com/corepunch/orion-ui/issues/371). See the
[coverage matrix](country-release-readiness.md) for the local engine.

## Windows x64 on 27 December 2026

The [Windows check](https://github.com/corepunch/orion-ui/actions/runs/52167509979)
used the UCRT64 client and the DLLs and settings from the unpacked Ledger
ZIP. The entry screen offered sign-in, signup and the shared guest demo
for DE, GB, IE and MT. The packaged client was tested through the native
provider in a test executable alongside Ledger. The live steps ran with
the system directory on PATH and no operator key.

* One disposable identity registered, signed out and signed back in.
  Registration is independent of the country selected for a book.
* A separate disposable owner created one book per country, saved a
  different organization name in each, signed out and signed back in.
  All four reopened books matched both the expected country and the edit.
  The service accepted the owner's test deletion request.
  The operator verified zero active sessions and removed both disposable
  users and the 22 rows belonging to the four-book test.
* The guest changed a counterparty in Musterfirma GmbH, reopened the book,
  restored the original name and reopened it again. Each read contained
  146 rows including 10 documents and 48 entries. The approved guest
  fixture is German across all four entry points.

The [platform workflow](../../../.github/workflows/platform-builds.yml)
runs the offline startup and archive writer checks, then tests all four
welcome screens with `--check-r1` from the extracted download. The live
account and book checks above were an explicit one-off qualification.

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

## Follow-up from the merged recovery build

All eight saved v11 snapshots were checked against their original manifests
and the two digests of the reopened data sets. The native engine exported a
Trial Balance and General Journal twice per book for the booking day. It
verified that each file repeated byte for byte and that the on-disk book
was unchanged. The [independent checks](../tests/service_export_evidence.py)
reconstruct each account balance from the journal, reconcile both sides
and check the document, entry, revision and retained-entry IDs. Outputs
also matched independently generated offline fixtures.

| Profile | Internal forms | Sale balance / journal SHA-256 prefixes | Purchase balance / journal prefixes |
| --- | --- | --- | --- |
| DE | 12 and 13 | `3a423c8a746c` / `30dc3aea00c5` | `abfb0b4192ab` / `9bd0f9a86085` |
| GB | 5 and 6 | `c33963904832` / `0cb1b48e8edc` | `d62a16b5e00d` / `a8fa78d74f50` |
| IE | 5 and 6 | `0c2bad33949e` / `6d4a3108da60` | `729d1bf55eee` / `6f57042132f3` |
| MT | 5 and 6 | `6f21e4ac2555` / `747d25842ee7` | `2337832c8336` / `fdc36306c610` |

Germany keeps the existing forms 5, 7 and 8. Its new internal reports
refuse inconsistent or missing posted evidence. A separate [multi-period
test](../tests/ledger_management_report_test.c) checks draft exclusion,
a later reversal, the earlier cutoff and refusal after changing an amount.

The offline recovery drill also drops a staged operation during each
recovery draft and loses the reply after committing each posting. A failed
stage must return HTTP 503 with an explicit rollback and no published
changes. An exact same-token retry after losing a commit reply must keep
the same receipt and all rows unchanged. These faults are injected in the
isolated TablesDB test provider only.

The [operator source review](reviewed-account-erasure.md#review-each-external-source)
blocks removal while a source is retained, including when a review becomes
overdue. The stricter approval and notification path was tested offline.
The live R1 deletion evidence above predates this change.

## Reproduce the checks

Run `make -j2 ledger-check LEDGER_RECOVERY_EVIDENCE=build/ledger-recovery-proof`
with a new output directory. Without the variable the drill uses temporary
files. The [fixture workflow](../../../.github/workflows/ledger-large-fixtures.yml)
attaches the eight **offline** evidence sets as `ledger-four-country-offline-proof`.
Each directory contains the reopened XML, VAT report, checksums, both
internal reports and any invoice prints. A new run generates its own native revision timestamps.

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

## Bank account setup and local comparison on 27 December 2026

After [#491](https://github.com/corepunch/orion-ui/pull/491), the original
accounts package matched all 14 files built from the merged source. The new
`ledger-v5` deployment `6b3151d385ea6caf989a` changed only `store.py`.
The source downloaded after the build matched the candidate. R1 still
uses the same 47 tables, 580 columns, 110 indexes, Function permissions
and `ledger-demo` deployment. The previous accounts deployment
`6b30e7eb042199458895` was retained for rollback.

One new disposable ordinary identity ran the service sale above in DE,
GB, IE and MT. Each book reopened with exact entries and repeatable VAT
reports at revision 3. The next standalone save added a synthetic own
IBAN. The identical retry returned revision 4. A third-party account
and a second account were refused. A fresh login reopened all four books
at revision 4 with the expected rows and account numbers. The [packaged
role test](../tests/appwrite_r1_test.py) and [bank setup tests](../tests/appwrite_own_bank_test.py)
cover the protocol and rollback on interrupted staging.
The [native account dialog tests](../tests/ledger_camt053_test.c) use a
local provider for all four profiles. They check cancellation, foreign
IBANs, long names, rollback after a failed save and a successful retry.
The live account setup above used the API directly.

The [native file picker](../tests/review_camt053_desktop.py) opened and
cancelled, then reviewed a statement against a disposable XML copy of each
reopened R1 book. The input and book remained byte-identical. These
checks cover statement arithmetic only. A second run with [native posted
fixtures](../tests/ledger_management_report_test.c) matched each movement
and both balances to captured postings. See [the comparison and limits](de-camt053-preview.md).
R1 still excludes bank postings, allocations, reversals and reconciliation.

The same account requested deletion. Another login preserved the pending
receipt and all four books rejected reads and writes. The audit checked
74 rows including the four bank accounts. Scoped QA cleanup removed that
identity and its 74 rows. Separate checks confirmed absence of the identity
and all known records. No customer data or external notices were involved.

The [restore audit](reviewed-account-erasure.md#check-a-restored-database-before-reopening-access)
rejected stale data and missing holds on independent copies of synthetic
R1 rows. Live read-only counts found zero pending receipts and zero fenced
generations on 27 December. The audit still needs a provider backup restore
and an independent operator register before it can support reopening.

## Inclusive posting lock in private R1 books

The four-profile R1 build supports **Documents → Close Accounting Period**
in a private book. The date includes the selected day. Review all drafts
through that day, choose **Review period close**, then confirm the date.
The next confirmation can only move the boundary forward. After signing
in again, check **Reports → Period Close History**. If saving was interrupted,
reopen the book and inspect the boundary before attempting another change.

This is a write restriction for documents and their lines and postings.
It does not calculate closing entries, freeze master data, certify balances,
issue corrections or file a return. **Close Month** remains unavailable
in cloud books. Guest demo sessions cannot change the boundary.

The R1 accounts deployment `6b315afbdac630003e3d` changes only
`store.py` from the preceding deployment `6b3151d385ea6caf989a`.
The operator verified all 14 files in both source packages, the unchanged
demo deployment and the original table and index inventory. The lock and
its next history row must arrive together as a standalone save. The server
checks existing history and all document dates before publishing both
rows and the revision in one transaction. Invalid dates and drafts on or
before the cutoff block the operation. Later drafts remain editable.
The closure timestamp comes from the desktop clock. The server revision
records the authenticated owner generation and commit time.

The [service test](../tests/appwrite_service_posts_test.py) covers sales
and purchases in all four profiles. It refuses a lock over an unposted
draft, posts the document, locks the booking day, extends by one day,
reopens at revision 5, then checks the journal and VAT evidence. It
rejects stale changes, a backward boundary and a new draft dated exactly
on the cutoff. The [store tests](../tests/appwrite_period_lock_test.py)
also exercise atomic rollback, missing or tampered history and both full
and paginated opening. The offline recovery drill now locks the restored
copy after reproducing revision 3. The other owner's source stays unchanged.

```sh
python3 -IB apps/ledger/tests/appwrite_service_posts_test.py \
  --checker build/bin/ledger-fixture-check --runner build/bin/ledger-run
```

For a live operator repeat, use a fresh disposable R1 identity with the
`LEDGER_LIVE_` variables described above and append `--live-r1 sale
--lock-periods` or `--live-r1 purchase --lock-periods`. This intentionally
leaves four locked test books for operator inspection and supervised removal.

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
