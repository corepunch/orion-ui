# Committed account portability — isolated qualification

**Undeployed engineering witness; commercial account-data portability still open.**
The normal-account and public demo product gates remain disabled. No actual user
accounts, billing, cloud deployment, live schema change, editable local provider,
account deletion, migration or provider-wide export is added by this witness.

## Design

The existing Account/Data form offers an explicit export of the currently open
book. A genuinely account-wide export must enumerate **all committed owned books**,
not just the in-memory book and not an arbitrary provider dump.

- Independently verified JWT account/session and ordinary server scope; reject
  demo, impersonation, expired/unverified session, forged scope or recreated
  provider identity. Generation is the existing server-private random key bound
  to actual account creation metadata. A missing generation has no committed
  books and is not registered by reading. Deletion-pending generation fails closed.
- An indexed owner-generation/name-hash ordered page, at most eight rows, returns
  only opaque book ID, current revision and immutable profile. The existing
  unique index is reused. Cursor HMAC uses the private generation, not caller
  input or global ID; validation also checks the actual owned row. No storage of
  cursors, duplicated data or per-write metadata. An unpublished seed is omitted.
  The existing storage/profile eligibility check applies to all owned records;
  unapproved NZ storage fails the entire request, not a silently incomplete export.
- Opaque-ID open fetches complete current native v11 envelope and counts, not
  mutable caller name. Every typed page uses existing `Store.page` exact
  revision fence (maximum 24 rows, bounded wire size), with profile and owner
  generation checked again. All 41 tables, including empty ones, receive an
  actual terminating empty-page check. The client verifies counts, typed fields,
  native row IDs, increasing order, one profile-bound own organization and
  complete archive parent/chunk byte digests. Issued originals also require
  exact posted document/revision identity, number/date/amounts, profile, form,
  template digest, positive bounded payload, one original per document and
  immutable correction-to-source link. Supplier receipts require the exact DE
  posted consultancy document/revision/party/date/tax identity, unique
  document and source hash or supplier-VAT/source-number identity. Both
  actual and captured revision net/tax debit-credit pairs must match the
  exact supplier counterparty, money/date/amounts, and native line identity.
  The non-bank revision header party field is legitimately zero; it is not
  used as supplier identity. Bounded
  streaming XML parsing binds the retained source number, captured party VAT
  and names, issue/due date, item and currency to the unchanged source bytes;
  DTD and external entity expansion are rejected. This is not a replacement
  for the native original-issue or supplier legal/UBL/posting semantic validator,
  and does not claim supplier authenticity.
- The client captures committed membership+revision vector before, reads each
  book under its revision fence, repeats enumeration after all data and refuses
  if the vector changed. This is a conservative optimistic closure, **not** a
  provider-guaranteed frozen multi-book snapshot. A post-check mutation can
  happen after the vetted snapshot; actual provider list/cursor/read races still
  need live qualification. No financial record is written by export.
- Account archive is deliberately a versioned **read-only NDJSON portability
  artifact**, not an editable local infobase. Header identifies native schema
  digest; book records identify opaque key/revision/profile/root/table counts;
  explicit table and typed row records preserve original native values (including
  int64 and retained original chunks); per-book SHA-256 covers exact canonical
  book/table/row bytes. Manifest is last, with exact total and per-book digests.
  No credential, session token, provider admin key, owner-generation or name-hash
  metadata is exported. Financial-source provenance remains part of typed records.
- Bounded preview: 32 committed books, 64 membership pages, 100,000 rows and
  256 MiB artifact. Refuse rather than truncate. Archive verification streams
  per-original SHA-256 without concatenating payloads. An actual production
  scale/timeout qualification must review these preview boundaries.
- User explicitly chooses destination before any RPC. Native writer uses an
  exclusive private 0600 staging file in the exact selected parent, streams each
  bounded frame, requires a structured final manifest and matching whole-file
  SHA-256 commit followed by EOF, fsyncs, and atomically publishes via a same-dir
  hard link that cannot overwrite a preexisting/concurrent target. On normal
  cancellation/refusal/network failure the incomplete staging file is removed;
  no partially visible final file. Process or OS crash recovery for hidden
  private staging and actual macOS Powerbox folder consent remain release gates.
  Once the exclusive link succeeds, the final path is **never unlinked** by
  the writer, even if directory fsync fails or a concurrent process substitutes
  a different file. A distinct unconfirmed-durability result advises verifying
  the complete possibly-published file, never automatic retry or overwrite.
  Actual native injection covers directory sync failure and real rename plus
  concurrent sentinel replacement; both complete original and sentinel survive.

## Qualification

Source-only native writer test and Python endpoint/client tests use the real
normalized Store and durable local TablesDB protocol model. Ordinary account A
owns checked-in native posted Romashka (16 documents, 58 GL) and a native v11
German supplier original with actual archived source bytes. Account B holds the
existing native DE issued-original fixture (actual native render, issue, commit
and reopen) captured only when both private test output paths are explicitly
provided. The full native core test otherwise behaves unchanged. Two real native
source fixtures are independently parsed, filled out with every current native
table, and seeded with reviewed digests. Account A never sees B's issued book;
B independently exports it and its original payload exactly. Source/issued bytes
are independently compared; synthetic import-attachment digest/chunk witness is
separate, not a claim of native 1C import support. Every successful export checks
canonical full typed snapshots, table order, manifest and actual output bytes,
all read-only provider state, including transactions unchanged.

Negative cases cover scoped/forged/recreated cursors, foreign key access, demo,
marked impersonation, unexpected caller-supplied identity, no registration on
empty read, cancellation before RPC, network loss, revision changes during a
book read, added committed membership, pending deletion, NZ storage refusal,
corrupt archive chunk/excess row behind zero count, wrong own organization profile, existing and concurrent
output sentinel preservation and no staging residue on handled failures. The
adversarial metadata suite changes retained archive fields while keeping
original payload bytes/digest intact (number/date/profile/form/time/template,
posted/correction identity, wrong supplier party, captured source VAT/name/item,
source number, duplicates and zero size). Actual malformed archive-page RPCs
must discard the entire artifact, not silently omit the record.

First complete native/mock witness: A's two committed books, 359 typed rows,
248,539 bytes and 152 bounded read RPCs; B's separate single issued-original
book, 166 typed rows, 116,001 bytes and 78 bounded read RPCs. These are the
full integrity-audited portability export costs, not ordinary interactive
book open/save traffic; the forced eight-row fixture pagination also differs
from the 24-row provider bound. No normal RPC changes. A later bounded batched
page operation could group independent table reads behind one front/back
revision and generation check, while preserving explicit empty-page and
count checks, wire cap, archive validation and final full membership fence.
Do not replace exact verification with a whole-book unbounded response.

The executable is **test-only**, not a shipping account export handler. See [the disabled native preview integration](account-portability-native-preview.md) for the separate product-path witness and its remaining gates. Run on a
fresh isolated checkout after profile-aware Store integration:

```sh
make -j2 share build/bin/test_ledger_account_portability_writer_test \
  build/bin/test_ledger_test build/bin/test_ledger_supplier_test \
  build/bin/test_ledger_appwrite_romashka_test
build/bin/test_ledger_account_portability_writer_test
python3 -IB apps/ledger/tests/account_portability_preview_test.py
```

Still required before normal-account activation: independent review of actual
provider scoped listing/cursor and optimistic snapshot races, maintained auth
and profile approval, real native product modal and positive selected-folder
Powerbox witness, cancellation/timeouts at production scale, tested user-readable
artifact documentation, crash cleanup, complete account-data mapping including
non-book account profile/session/retention receipt disclosures where legally
applicable, and policy-approved deletion/retention worker. The artifact only
covers committed cloud financial books; it must not be labelled as complete
personal-data fulfillment or proof of erasure. No automatic account deletion.
