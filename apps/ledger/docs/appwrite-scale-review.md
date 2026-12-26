# Appwrite architecture and scale gate (2026-12-26)

Code baseline: `9b669af0`. No production credentials, live data, paid resources
or schema/provisioning changes were used.

## Keep the existing provider boundary

Ledger's accounting/posting engine uses the same typed infobase and transactions
regardless of local file or authenticated Appwrite. The native cloud adapter
runs the in-process Lua provider using fixed-origin TLS and exact int64 codecs;
do not put service API keys in the app, duplicate posting logic in cloud code,
or maintain two writable authoritative books.

The v2 provider projects 35 native v8 business tables, plus a separate
revision table. Table ACLs permit authenticated create, not global read/update/
delete. Rows have owner-read permissions, and the zero-scope authenticated HMAC
namespace service derives the opaque revision key. Publication is one unique
revision row after all referenced rows have been staged; a competing writer,
partial staging failure or ambiguous publish acknowledgment must not overwrite
the current book. Row order and checksums are verified on read. Local v9 bank
allocations and v10 issued-original storage are separate generations. The
optional cloud v3 archive remains unqualified for deployment (#415).

## Measured request amplification

From repository root:

    texlua apps/ledger/tests/appwrite_request_census.lua 100
    texlua apps/ledger/tests/appwrite_request_census.lua 10000

Ordinary Lua 5.3+ can run the same harness. It executes the **shipping** Lua
provider with a deterministic fake HTTP transport, a mock XML object boundary
(the production boundary is native XML, not unrestricted JSON), and typed
synthetic rows. Each invoice has a document, line, two GL entries, posting
revision and revision line. No accounting-tax eligibility is inferred from this
fixture. The fake HTTP backend indexes snapshots/cursors and counts every
request; it verifies owner permissions via the provider, exact int64 totals,
concurrency-free unchanged save and reopen of the appended invoice.

For 100 invoices: first save 602 POST requests, open 32 GET + 2 auth POST,
unchanged edit 1 GET and zero POST, one extra invoice 607 POST.

The actual 10,000-invoice mock run completed in 50.456 seconds (CPU/mock time only): initial 60,002 POST + 1 GET, reopening 2,505 GET + 2 auth POST. The unchanged save used 1 GET + zero POST. One
additional invoice rewrites 60,006 financial rows and creates one revision
(60,007 POST + 1 GET). This is a lower bound without additional business tables,
attachments, or retries. Even 10 ms per sequential HTTP request takes 600
seconds, beyond the existing 300-second budget. Therefore a local 10k stress
test and a small live cloud smoke do **not** establish cloud scalability.
Reopen currently reads all tables and paginates at 24 rows per call. The open
path materializes the full native book, then parses it; no claimed interactive
cloud performance evidence at this size exists.

## Proposed bounded protocol, not yet deployed

1. **Compatibility and transaction seam.** Keep the native schema and shared
   database provider contract. Introduce a new explicitly negotiated cloud
   protocol generation rather than interpreting v2/v3 manifests differently.
   Existing books must stay readable, old writers fail closed on new versions
   and migration preserves original posting/issued-original bytes. Do not infer
   new cloud bank allocation or archive support.
2. **Incremental immutable segments.** Stable row IDs and bounded segments per
   table (e.g. 128 rows, or smaller for large fields), content hashes over the
   canonical exact data and a manifest referencing immutable segments. A single
   appended sale touches at most five segments for this six-row fixture; don't
   rewrite unchanged segments. Existing immutable snapshots remain readable.
   Deletions use explicit tombstones in the new version, not mutation of a
   published prior revision. Segment reuse must preserve serialized row order
   and checksum, including exact ints and binary archive bytes.
3. **Server-validated publication.** The client passes authenticated session
   identity/opaque book reference, expected head and an idempotency key plus
   bounded validated deltas. A server Function obtains verified identity,
   derives its own namespace, validates row ownership, schema/amount bounds,
   payload sizes, source IDs, old-to-new immutability and rate limits. It uses
   narrowly scoped server credentials, sets owner-read ACL itself, never trusts
   caller-supplied ACL/user identity, and rejects stale writer before staging.
   Bulk operations are explicitly server-only per Appwrite; never expose keys
   or unrestricted bulk endpoints in the native client.
4. **Commit.** Stage immutable, content-addressed records/segments idempotently,
   then atomically publish a new uniquely identified revision using expected
   predecessor token; transactions can help bounded publication but are plan-
   limited (Free 100, Pro 1,000, Scale 2,500 operations at review). Do not wrap
   tens of thousands of row creates in an assumed unlimited transaction. For
   large initial upload keep the existing stage-then-publish model with bounded,
   resumable chunks and a complete manifest verification; no staged book is
   visible before the commit. Duplicate/lost acknowledgments return the same
   committed revision for the exact same request, but reject different payloads.
5. **Read performance.** Preserve indexed cursor pagination and limit response
   size. Official API offers `total=false` for lists where exact count is not
   used; this must be capability-tested on the actual deployed API before
   shipping. Immutable segment hash/count provides the completeness invariant.
   Avoid loading unrelated data, use verified immutable index/segment references
   and a measured cache; cold open and exact offline export still reproduce the
   complete native book. Never use an offline replica as a second writer.
6. **Recovery and retention.** Keep committed revisions and audit-required
   originals. Define server-side cleanup only for expired *unreferenced*
   staging segments, marked by complete reachability across **all** retained
   revisions and concurrent in-progress transactions. No broad deletion or
   automatic age-only cleanup. Explicit export/recovery and namespace-secret
   continuity must be operationally tested before migration. Keep user-directed
   deletion separate from statutory financial retention review.

The client currently supplies permissions and revision/manifest data on row
creation. Cooperative shipped-client checks are valuable but do not alone prove
immutable audit or tenant-safe integrity against an arbitrary authenticated
client, especially when that client makes malformed rows or grants broader
permissions on its own newly created rows. New publication must be server-
validated; test malicious caller input and restrict direct writes only as part
of an authorized migrated scheme. Never remove v2 write access without proving
compatibility and a rollback path.

## Acceptance checks before live qualification

- Fake transport request census for 100 and 10,000 documents; record baseline,
  initial upload, one-document append, edit, unchanged write and cold reopen.
  Proposed incremental target: a one-document add changes only its six business
  rows / bounded segments independent of total book size. Measure actual API
  request counts rather than equating a segment with a network request.
- Compare complete reconstructed snapshots, exact int64 fields, canonical
  order and original SHA hashes to native fixture data; explicit old-reader /
  schema-version boundaries. Test with actual native local load/save/post,
  not just the provider mock.
- Server contract tests with two synthetic identities; guest/cross-owner
  access, malformed ACL/namespace, forged row/reference, unsupported fields,
  stale head, lost acknowledgment, duplicate idempotency key, interruption at
  each stage, failed/aborted transaction and unreferenced stage recovery.
- Validate one ordinary supported outgoing service and incoming vendor invoice
  in each country, and separately qualify bank/v9 and original/v10 cloud
  projections (not the currently deployed v8 projection).
- Only after isolated capacity and operator approval, replicate these checks
  against real HTTPS Appwrite with synthetic identities, cleanup scoped IDs,
  cold/warm wall-clock timings, peak memory, request count, rate limits and
  quotas. No production modification or billing workaround.

## Official Appwrite architecture references

- [Rows and table permission model](https://appwrite.io/docs/products/databases/tablesdb/permissions)
- [Bulk operations (server SDK only)](https://appwrite.io/docs/products/databases/tablesdb/bulk-operations)
- [Transactions, operation limits, and conflicts](https://appwrite.io/docs/products/databases/tablesdb/transactions)
- [Cursor pagination and count optimization](https://appwrite.io/docs/products/databases/tablesdb/pagination)
- [Indexes and TablesDB](https://appwrite.io/docs/products/databases/tablesdb/tables)

These pages describe the currently documented platform, not a proof of the
deployed project's API version or resource-plan capabilities.
