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

Existing 35-table Appwrite v2 books and native XML v8 books continue to load and
save the same generation until the first original. Native v9 is deferred:
only first issuance introduces two append-only persistent tables, with a
migration-history generation marker. The private Appwrite v3 manifest keeps the
same namespace and book key, the same previous revision and the full exact v2
table model, plus `issued_originals` and `issued_original_chunks`. Unchanged v2
snapshots are reused, not rewritten. Existing released v2 cloud clients reject
the new generation before any data staging. Older local v8 readers reject v9
before modifying a file. A stale v2 session is rejected using the same revision
CAS before it can stage a write. All new rows use the existing owner-only
read ACL and no update/delete permission; v3 validates retained archive rows
before publishing changes. Later issuances append immutable segments containing only the new record and payload chunks; earlier payloads are referenced, not duplicated. Each segment and the concatenated archive are independently checked.

This is an application archive, not certified statutory storage, digital
signature, legal time-stamp, external retention policy or tax-network delivery.
Maintain independent private backups. An offline book copy contains the issued
bytes in full, and can be reopened in the current client without authentication.
A backup predating an issue cannot recreate it. The current client refuses an
in-place restore whose backup omits or changes any retained deferred record;
recover an older backup separately. Restoring an unreadable source first
retains its exact original bytes as a non-replacing `.pre-restore` recovery
file. This file is not an active infobase. Older released v8 clients are not
safe recovery tools for newer books, even if they refuse ordinary v9 opens:
never use an older client's explicit `--restore-backup` override on a v9 book.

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

The test includes the released v2 Lua provider from commit 371a536f, normal v2
reads/writes, v3 missing-table and partial-stage failures, stale v2 write
refusal, immutable chunks, provider reopen, native RU/DE validated issuance,
reversal, and byte-identical exported/offline recovery. The focused native UI
workflow uses a posted synthetic German invoice, chooses a form and issues it,
exports through the real Orion Save File dialog, closes/reopens after a changed
master, verifies an existing destination cannot be replaced, and writes a new
copy with the original SHA-256. It also checks the actual picker path helper
and explicit backup restore refusal. The Linux native UI witness completed
this entire sequence with byte-for-byte identical exports. The two hosted
macOS attempts built and ad-hoc signed the genuine native Ledger binary and
passed all 106 native tests (Ledger, runtime forms, shared file picker and
native panel routing), but neither interactive renderer qualified: the
visible attempt exited before the app started its remote UI listener because
`GLSL version '150' is not supported`. The pinned platform falls back from an
unavailable accelerated OpenGL 3.2 Core context to a legacy profile; Orion's
renderer requires GLSL150. The hosted UI job is now manual-only, not an
automatic blind retry. A signed native interactive witness on a supported Mac
remains a release gate. Run the existing synthetic UI driver offscreen on an
authorized fresh signed build with adequate storage; no real user book or
account is needed:

```sh
python3 -B apps/ledger/tests/review_issued_original_desktop.py \
  --app build/bin/ledger --checker build/bin/ledger-fixture-check \
  --header build/generated/apps/ledger/ledger.h --proof /tmp/ledger-originals-witness
```

No real company or tax identity is needed.

Optional isolated real-provider smoke (operator key never leaves the process):

```sh
python3 -B apps/ledger/appwrite/issued_original_smoke.py
python3 -B apps/ledger/appwrite/issued_original_smoke.py --env-file apps/ledger/.env --lua lua --execute-isolated
```

The first invocation only describes the six exact QA tables. The explicitly enabled invocation creates one uniquely named temporary database and two generated user identities, redirects the shipping providers' HTTPS operations only to that database, independently checks owner/unrelated/guest permissions and recovery, then verifies deletion of those generated resources. It does not deploy generation 3 to the production book database. The native application's actual XML codec and interactive renderer are tested separately in the native suite.

**Rollout status:** the isolated live attempt in the existing project on December 25 returned HTTP 403 `additional_resource_not_allowed` when creating the disposable database. Its absence was verified, and no generated user or test table reached creation. The production Ledger database was not changed; cloud issuance remains unavailable until an isolated live test can qualify the new schema and an operator approves provisioning. Native local and provider-callback tests do not constitute a live Appwrite qualification.
