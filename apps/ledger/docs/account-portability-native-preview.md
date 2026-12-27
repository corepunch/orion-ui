# Native committed account archive — disabled isolated product wiring

**Not deployed to the owner service or commercially available.** The proof in #473 is reused in
actual native provider code, but this is an isolated capability only. The
ordinary/private and public demo product gates remain false; the packaged
`account_export_preview` flag is false. The server requires the separate
`LEDGER_V5_ACCOUNT_EXPORT_PREVIEW=isolated-read-only` and the existing exact
isolated qualification environment. Owner/internal QA and public-demo
environments cannot enable it, including accidental coexisting flags. The
shipping native transport still pins the existing owner origin and project;
it cannot reach this isolated server capability even if a local preview flag
were edited. Actual provider-native qualification requires a separately
approved isolated QA build with a compile-time pinned endpoint/project, not
a generic runtime endpoint override and not an owner-service deployment. The
original preview commit includes no owner deployment, new schema, migration,
deletion request, account mutation, offline editable fallback or new
privileged client key. See the later isolated provider witness below.

## Native path

- The dry-built normalized Function imports the single reviewed pure owner
  generation/cursor/revision service and shared regular-session verifier.
  The existing authenticated JWT `Account.get` plus JWT-only current-session
  metadata qualifies ordinary password session; demo/impersonated/expired or
  unqualified MFA metadata denies. Separate guest route and actual profile
  eligibility remain unchanged. The client cannot choose actor, roles,
  generation or foreign book key namespace. Only the three bounded read
  operations are reachable under the explicit isolated capability. Neither
  ordinary open/save nor guest functionality changes.
- Product C/Lua uses the existing authenticated native storage session and
  execution RPC, not a subprocess or temporary editable infobase. Separate
  modal choices distinguish an open-view copy (may include unsynchronized
  data) from committed account books (all saved books, no account details).
  The existing modal stays unchanged unless the distinct preview gate and
  ordinary cloud gate are both enabled and session is not guest/demo.
- The user must positively choose the destination and exact native parent
  folder permission before the archive RPC. Escape/cancel cannot authorize
  export. C owns the private same-directory writer; Lua receives only an
  append callback, never a path. Existing destination is refused before RPC.
  Shared native writer publishes only complete manifest-last matching SHA
  data using a same-directory atomic no-replace link; after link it never
  removes the final name. Distinct directory-sync uncertainty retains the
  complete possible artifact and tells the operator to verify, not retry or
  overwrite automatically. Native injected failure and real rename/sentinel
  substitution tests cover both possibilities.
- Streaming Lua repeats the scoped membership before/after and validates
  complete v11 root/counts, bound and typed rows, IDs, table order, profile-
  bound own organization, exact per-book revision fences and empty pages.
  It keeps compact metadata for archive relationships and streams hashes via
  native digest contexts. Issued original metadata and correction identity
  verify native posted document/revision, monetary values, size, template
  digest, one document original, byte count and hash. Supplier records
  additionally verify native current/captured exact posting pairs and line
  identity, source uniqueness, then native existing full narrow supplier XML
  source-validation helper against the captured receipt and native line.
  Only bounded retained source bytes are temporarily assembled (1 MiB per
  source, 8 MiB active aggregate); malformed chunk/source refuses the whole
  artifact. No arbitrary DTD, external source or network XML processing.
- No ordinary provider writes; the full 41-table audit is deliberately
  bounded and read-only. NDJSON object keys/order, native Lua JSON integer and
  binary64 formatting (`%.17g`) preserve exact parsed typed values. Per-book
  hashes are of the actual emitted bytes; the native JSON double spelling can
  differ from the earlier isolated Python serialization, without changing
  parsed native values or original payload hashes.

## Native isolated evidence

The C writer shared with the product path passes its 2 native tests; the
native preview modal passes 3 actual modal cases including Escape and both
explicit choices. The real C/Lua current-session code communicates only over
a compile-time synthetic HTTP seam; the dry-built Function is exercised with
independently injected JWT/account/session and isolated durable TablesDB
model. Synthetic Account A owns native posted Romashka plus actual DE
received original; Account B owns the separate native DE issued original.
Actual native source payloads retain exact 2,711 / 2,943 bytes and SHA-256
identity. Initial native route witness A=359 typed rows/250,136 bytes/152
bounded read RPCs, B=166/117,154/78 (fixture forces small eight-row pages;
not normal ordinary open/save traffic). Independent full parsed typed
snapshot comparison, per-book raw-record digest and manifest comparison
verify exact contents; persisted provider rows and transactions are unchanged.
Refuse preview disabled, server capability disabled, guest, active
impersonation, cross-account cursor, wrong retained issued/supplier metadata,
network loss, newer revision during read, preexisting and concurrently-created
sentinel output, with no partial artifact. The existing #473 prototype
qualifications cover other metadata/original/cursor/membership/NZ/deletion
pending failures. Native source legal semantics are the exact existing narrow
native helper; no supplier authenticity or general legal compliance claim.

## Subsequent actual isolated provider witness

See [actual isolated Appwrite qualification](account-portability-live-isolated.md)
for the later two-account ordinary-password native test, exact indexed
scoped cursor/revision denials and full no-write row-digest comparison.
The original evidence above remains the native test-seam result.

## Still not qualified

A further [actual outgoing-original provider witness](issued-original-live-isolated.md)
qualified actual multi-book/retained issued-payload export on the isolated
current-v11 model. Active impersonation/MFA provider qualification,
production-scale timeout/cancellation, crash cleanup,
actual positive human Powerbox-selected destination on shipping signed Mac,
non-book personal-data scope, policy-approved deletion/retention worker and
actual public/normal enablement. Existing ordinary cloud gate remains false.
The preview route is deliberately unreachable on owner/public services. Do
not enable as a fallback or present as complete personal-data fulfillment.
