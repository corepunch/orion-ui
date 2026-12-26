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
v10 and adds two append-only tables. Ordinary private Appwrite books continue
using native v8 and the established 35-table manifest v2. The opt-in private
Appwrite v3 manifest represents a native v10 archive and keeps the
same namespace and book key, the same previous revision and the full exact v2
table model, plus `issued_originals` and `issued_original_chunks`. Local bank fields
and allocation tables are excluded from both Appwrite manifests. Unchanged v2
snapshots are reused, not rewritten. Existing released v2 cloud clients reject
the new generation before any data staging. Older local v8 and v9 readers reject v10
before modifying a file. A stale v2 session is rejected using the same revision
CAS before it can stage a write. All new rows use the existing owner-only
read ACL and no update/delete permission; v3 validates retained archive rows
before publishing changes. Later issuances append immutable segments containing only the new record and payload chunks; earlier payloads are referenced, not duplicated. Each segment and the concatenated archive are independently checked.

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

The default provisioning commands still create/check exactly generation 2.
First test generation 3 against disposable synthetic accounts and a separate
test schema. Production activation is a separate operator action:

```sh
python3 -I apps/ledger/appwrite/provision.py --generation 3 --show-schema
python3 -I apps/ledger/appwrite/provision.py --generation 3 --verify-only --env-file apps/ledger/.env
```

The two new tables must exist with identical owner-only row ACL and create-only
authenticated table permission. Provisioning is additive and refuses existing
drift. If either is absent during the first issue, the new native provider stops
before staging a new revision. Do not copy developer credentials into the app.
Do not enable the migration in production until older-client and rollback
tests have passed.

```sh
python3 -B apps/ledger/tests/test_appwrite.py
lua5.4 apps/ledger/tests/appwrite_storage_test.lua
make test
```

The portable tests include the released v2 Lua provider from commit 371a536f,
ordinary v2 reads and writes, v3 preflight and partial-stage failures, stale v2
writer rejection, immutable chunks, and provider reopen. The native integration
test posts GB bank allocations under the accepted v9 layout, issues an invoice
to advance the book to candidate v10, posts more payments and verifies that open,
restore and export preserve both forms of evidence.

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
  --app build/bin/ledger --checker build/bin/ledger-fixture-check \
  --header build/generated/apps/ledger/ledger.h --proof /tmp/ledger-originals-witness --visible
```

Optional isolated real-provider smoke (operator key never leaves the process):

```sh
python3 -B apps/ledger/appwrite/issued_original_smoke.py
python3 -B apps/ledger/appwrite/issued_original_smoke.py --env-file apps/ledger/.env --lua lua --execute-isolated
```

The first invocation only describes the six exact QA tables. The explicitly enabled invocation creates one uniquely named temporary database and two generated user identities, redirects the shipping providers' HTTPS operations only to that database, independently checks owner/unrelated/guest permissions and recovery, then verifies deletion of those generated resources. It does not deploy generation 3 to the production book database. The native application's actual XML codec and interactive renderer are tested separately in the native suite.

**Rollout status:** the isolated live attempt in the existing project on December 25 returned HTTP 403 `additional_resource_not_allowed` when creating the disposable database. Its absence was verified, and no generated user or test table reached creation. The production Ledger database was not changed; cloud issuance remains unavailable until an isolated live test can qualify the new schema and an operator approves provisioning. Native local and provider-callback tests do not constitute a live Appwrite qualification.
