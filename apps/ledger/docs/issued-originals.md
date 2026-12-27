# Issued original archive

A print preview is not an issued invoice. Choose **Documents → Issue or Export Original…**
on a posted exact-money document, or **Original…** in its editor. The first
explicit, confirmed issue uses the current dated configuration's verified print
validator and records the one emitted file in the same private infobase as its
actual posting revision. It records the document number/date, selected form and
configuration, UTC issue time, authenticated owner where available, template
SHA-256, byte length and output SHA-256. A local standalone account has no
verified actor; the actor is intentionally blank there. There is no automatic
issuance from a Workshop intent, no send to a tax or EDI network and no inferred
approval. Imported documents and unverified historical or synthetic posting
records are refused, not reconstructed or claimed as issued originals.

A later Print or Original command for that document opens the archive, even if
the counterparty, configuration or template changes. Export reads the saved
ordered chunks, verifies their length and hash, then publishes a new file to an
explicitly chosen path without overwriting even an existing empty file. No
preview, reconstruction, additional posting or sidecar infobase is needed.
The document, lines and accounting entries remain protected; corrections use
the existing separate posting reversal, which retains the original.

Issuance must be acknowledged by the primary store before the app reports it.
On a failed or uncertain provider response, reopen before retrying: if the
revision was committed, the stored original is reused; no second one is made.
Ordinary unissued previews can be explicitly saved from either provider. The
user chooses where to put the copy. A cancelled export does not cancel issuance.

## Storage and compatibility

Local v8 books migrate additively to the v9 bank allocation layout. Existing
local v9 books keep that layout until first issuance, which advances them to
v10 and adds two append-only tables. The retired private Appwrite manifest implementation has been removed.
The current cloud model requires the exact full current native envelope. The fresh normalized v5 provider retains
typed fields and immutable previously approved archive evidence, while new
cloud archive creation remains explicitly disabled until independently
qualified. No previous cloud-model migration or fallback is supported.

This is an application archive, not certified statutory storage, digital
signature, legal time-stamp, external retention policy or tax-network delivery.
Maintain independent private backups. An offline book copy contains the issued
bytes in full, and can be reopened in the current client without authentication.
A backup predating an issue cannot recreate it. The current client refuses an
in-place restore whose backup omits or changes issued originals or retained bank evidence;
recover an older backup separately. Restoring an unreadable source first
retains its exact original bytes as a non-replacing `.pre-restore` recovery
file. This file is not an active infobase. Use the current client's explicit `--restore-backup` for books containing
archive or bank evidence. Earlier releases lack this restore check.

## Operator deployment and test

Use local/native archive tests and the normalized v5 qualification plan.
Legacy cloud provisioning/smoke CLI entrypoints were removed; the old
model is not recreated.

```sh
python3 -B apps/ledger/tests/appwrite_normalized_schema_test.py
python3 -B apps/ledger/tests/appwrite_normalized_test.py
python3 -B apps/ledger/tests/appwrite_v5_app_test.py
make test
```

The native integration test posts GB bank allocations under the accepted v9
layout, issues an invoice to advance the local book to candidate v10, posts
more payments and verifies that open, restore and export preserve both forms
of evidence. This does not qualify new cloud issuance.

On a synthetic German book, the desktop workflow issues an invoice, exports
through the Orion Save File dialog, then reopens after a master edit. It checks
that an existing destination cannot be replaced. A third launch uses explicit
backup recovery on a damaged copy, verifies the preserved primary bytes and
exports the identical original from the restored book.

Earlier Linux desktop evidence predates the v10 integration. Earlier hosted
macOS builds ad-hoc signed Ledger and passed 106 native tests, but the visible
interactive attempt exited before the remote UI listener started with
`GLSL version '150' is not supported`. That build fell back to a legacy
graphics context when accelerated OpenGL 3.2 Core was unavailable. The workflow
now requires a signed visible macOS witness on pull requests and manual runs.
A successful current-head witness is required for release. To run it on a
supported Mac after building and signing Ledger:

```sh
python3 -B apps/ledger/tests/review_issued_original_desktop.py \
  --app build/bin/ledger-qa --checker build/bin/ledger-fixture-check \
  --header build/generated/apps/ledger/ledger.h --proof /tmp/ledger-originals-witness --visible
```

The [actual isolated current-v11 provider qualification](issued-original-live-isolated.md)
subsequently preserved reviewed existing synthetic outgoing bytes and exact
metadata in three private books, including a real two-book native export.
Current-only/foreign/protected archive mutations were refused without writes.
New authenticated cloud issuance, trusted worker runtime, legal retention
and owner/public deployment remain separate gates; see also the
[normalized provider](../appwrite/normalized/README.md).
