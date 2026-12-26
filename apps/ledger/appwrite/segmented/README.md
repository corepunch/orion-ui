# Protocol 4 offline implementation witness

This directory is **not packaged** as the production Appwrite provider, has no
deployment command and never loads credentials. Current v2/v3 providers remain
unchanged. See #415 before planning any compatible migration.

`client.lua` takes the existing native XML/JSON/SHA transport primitives plus
a deliberately injected authenticated RPC function. It runs the native v8
schema only and rejects unsupported generations. `prototype.py` contains a
reference server handler and an in-memory atomic store, not a deployed server
function. A real Appwrite adapter must verify the invoking JWT, derive the
account book key and ACL on the server, enforce request/time/rate bounds, store
immutable segments privately, publish via durable CAS, and retain old revisions.
It must never let a caller provide a principal, namespace or ACL. This code
does not qualify cloud bank evidence or issued-original archive migrations.

The segment hash follows the shipping provider's canonical length-prefixed
typed-row codec, including float binary64 and exact int64. IDs map to stable
128-ID ranges; a large range is split into bounded byte-size parts. The
manifest separately records exact native row order and verifies completeness,
duplicate/misplaced identities and root schema metadata. Changed content is
staged immutably, prior posting revisions, captured lines/entries, reversal links, period-closure
history and stock operations cannot be rewritten or removed. Prior posted
document groups cannot gain, lose or change rows, and legacy unpost/recalc
therefore intentionally fail closed in this narrowed prototype. New linked reversals and new period closes are deliberately rejected
until the complete native inverse-GL, captured-post and authenticated closure
witnesses qualify them. Existing closed books and prior reversal evidence are
protected; deletion, duplicate links and lock regression reject.
and an identical ambiguous commit retry returns the prior revision. Native
posting semantics still belong to Ledger; the reference handler does not
independently validate every accounting fact or confer regulatory compliance.

`MemoryStore.handle(verified_principal, operation, request)` dispatches
head/status/missing/stage/commit/manifest/segment requests. The client only
asks for unknown segment hashes and sends only new or changed row bodies with
explicit prior-bucket hashes and removed-ID metadata; the handler reconstructs the new bounded segment against the
prior committed bucket. Untouched rows are not uploaded.
Initial publication sends the full manifest; subsequent publication sends only
changed bucket references and native-order removal/insertion metadata when
necessary. Normal one-row edits do not send unchanged row IDs. Server commit
resolves the full manifest from its predecessor and verifies complete data; its
CPU and internal reads still need realistic indexed implementation. The SQLite
witness persists immutable segments and receipts, transactionally compares
and updates the head, and survives a new instance after a lost reply. It
loads the private reference state per request; this is not a production scale
implementation or cloud qualification.

Run the reference checks from the repository root:

    python3 -B apps/ledger/tests/appwrite_segmented_protocol_test.py
    texlua apps/ledger/tests/appwrite_storage_test.lua

The reference uses the checked-in internal ООО Ромашка source example (68 seed
rows, 16 documents), not generated invoice volumes. Raw-seed mock baseline
uses 69 POST+1 GET initial, 14 GET+2 auth POST reopen, 1 GET+17 POST for a
single draft comment change. New reference uses six publication calls
initial (12 immutable segments in three stage batches) and one changed row for the draft comment edit. The cache-enabled Lua client's
publication uses status, missing, stage-delta and commit; the reference Python
client additionally reads prior snapshot and manifest independently. the original and new reopened snapshots are equal. The independent actual native repost witness measured 192 typed rows, 16
documents and 58 GL entries, total debit=credit 703,666,400 minor RUB. Initial
194 shipping requests / 154,454 request-body bytes versus 7 RPC / 123,384 bytes.
One supplier edit: 7 shipping requests, 5 rows, 8,509 bytes versus 4 RPC, one
changed row, 1,213 bytes. Failed precommit 4 RPC / 1,216 bytes, retry zero rows
3 RPC / 521 bytes, lost acknowledgment retry 2 RPC / 364 bytes, no-op zero
RPC. These are native local/mock results, not real HTTPS performance. The
latest server graph checks still require rerun against that harness before
qualifying this exact head. No production query or
deployment is part of these tests.

The current protocol gate rejects native v9/v10/v11 and unknown tables before
publication. Full native schema support must be explicitly integrated with
exact bank transaction identity, allocation rows, reversal/immutable
revision entries and issued original bytes. There is no silent projection.

The real shipped and frozen legacy Lua providers are separately tested against
a simulated unknown-version head. Both reject opens and stale writes without
creating any new rows. New protocol opt-in remains blocked until isolated
Appwrite capacity and migration qualification are explicitly authorized.

## Concrete qualification-only Appwrite Function

`appwrite_backend.py` and `main.py` implement the isolated server path, using
Appwrite TablesDB REST, not the local SQLite store. It is **disabled by
default**, refuses existing `ledger` and requires an isolated database name
`ledger-v4-qualification-<suffix>`. No provision/deploy command is supplied.

Dry package only (creates a new directory, includes canonical generated native
schema copied from share with SHA-256 receipts):

    python3 -B apps/ledger/appwrite/segmented/package_function.py /tmp/new-ledger-v4-dry-package
    python3 -B apps/ledger/tests/appwrite_segmented_backend_test.py

After separate authorization and isolated capacity, the operator must create
the table contract in `qualification-schema.json` in a wholly separate
qualification database, disable direct client database access, configure
empty table permissions + row security and exact indexes, verify metadata and
index availability using `verify_schema.py` locally. Set authenticated-user
execute access only; no anonymous access or public Function domain permission.
The Function uses verified JWT-only Account.get to derive principal, never
a caller user-id field, and a distinct injected ephemeral key with only
`rows.read`/`rows.write` for the server storage path. It never writes other
database tables, provisions schema, reads operator `.env` or exposes keys.

The two **unique** revision indexes (book/revision and book/token hash) are
essential; verify no shortened index prefixes. The deterministic <=36-character
revision slot N+1 contains the full immutable manifest plus the exact request
fingerprint as its durable receipt. Publication and acknowledgment state are
one atomic create, not a mutable head update or upsert. If 409/429/5xx/network
loss follows a possible insert, query the exact private receipt; only matching
fingerprint/revision succeeds, otherwise the request is unresolved and must be
reopened or retried with exactly the same token. Do not retry a fresh token.
A restart that lost its RAM-only pending token must reopen the committed
book before editing; no cross-process local pending write queue is promised.

Stage writes are server-only documented atomic bulk create of up to four
immutable segment rows. The current bounded private commit validator reads
only specifically referenced IDs using indexed, cursor-paged groups of at
most four, no unrelated snapshots/table scan. It still verifies the complete
predecessor/proposed book and may exceed the intended performance goal;
avoid interpreting client RPC reductions as system performance. Future
incremental graph verification must retain trusted prior evidence and cannot
weaken audit invariants. Read count/time and request/response UTF8 size limits
fail closed. The documented `ttl=0` and `total=false` options need actual
isolated API capability qualification before enabling.

Backend mock tests force two-row cursor pages; initial actual native Function
witness 7 client RPC + 7 JWT account reads + 24 TablesDB GET + 5 POST, 136,049
server request-body bytes. Ordinary supplier edit four client RPC plus four
JWT account reads +17 GET +2 POST, 6,791 server request-body bytes. With four
rows/page, edit has 13 GET; current full graph verification reads ~156 KB
actual fake backend response data. This is system-side read amplification,
not yet a fully optimized cloud implementation. All metrics are in-process
fake HTTPS transport counts, not real network rates or Appwrite capacity.

Required before enablement: independently verified schema metadata and
function scopes, no direct user ACL, per-principal/book staging quotas and
request rate limits, two disposable identities, actual concurrent unique-slot
and token conflicts, expired JWT/unauthorized cross-account, timestamps and
Int64/Unicode envelope, dropped responses, actual platform deployment/body and
timeout limits, quota/recovery and bounded cleanup. No production changes,
billing change, actual customer data or unqualified migration allowed.

Sources: [Functions development](https://appwrite.io/docs/products/functions/develop),
[REST authentication](https://appwrite.io/docs/apis/rest),
[table/index specification](https://appwrite.io/docs/products/databases/tablesdb/tables),
[bulk creates](https://appwrite.io/docs/products/databases/tablesdb/bulk-operations),
[transactions](https://appwrite.io/docs/products/databases/tablesdb/transactions),
[queries/pagination](https://appwrite.io/docs/products/databases/tablesdb/pagination).
Bulk create handles each bounded stage atomically; the single revision/receipt
create is a smaller atomic commit than staging a separate mutable head and
receipt in a multi-row transaction.
