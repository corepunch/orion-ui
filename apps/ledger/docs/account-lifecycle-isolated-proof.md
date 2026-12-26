# Account deletion request and generation fence — isolated qualification

**Not deployed. No account is deleted.** The product's Account and Data dialog
and both commercial cloud gates remain unchanged. The separate files under
`tests/` are a reproducible proof, not another storage provider or public
Function. They have no real credentials, production URL or admin access. The
SQLite file used by the local REST fixture is temporary test-server state,
not a Ledger local-book mode. The pending request does not complete privacy
law obligations or Apple's in-app deletion requirement.

## Proposed small server boundary

- The normal Function would verify the caller's JWT via `Account.get` and the
  current session, not a caller-provided identity or role. The test adapter
  deliberately admits only a verified regular email/password session with a
  current password factor, checks session/identity creation and expiration,
  requires sign-in within five minutes for a request, and fails closed on
  unknown/anonymous/impersonated/MFA metadata or a trusted server scope
  identifying even a password-authenticated internal demo. Active
  `impersonatorUserId` must be absent or null independently of impersonator
  capability (itself absent or boolean false). Any non-null marker, including
  empty string and unknown types, is denied. See the
  [disposable actual provider witness](account-lifecycle-provider-proof.md)
  for the ordinary JWT null/absent metadata shape. MFA is an explicit boolean, with unique known password + email/phone/TOTP
  factors and a matching fresh timestamp. Recovery-code and custom factors
  remain unqualified. Actual Appwrite session/factor metadata needs isolated
  live qualification before enabling.
- An authenticated, non-writing review returns the current test policy version
  and an opaque account-switch binding derived from the verified provider ID
  and creation identity. The confirmed intent must echo them both. The binding
  is **not** an authorization token; the server verifies fresh auth again and
  resolves the immutable registry generation. Switch/recreated-ID consent is
  refused. A pending-generation retry can recover only its own exact receipt.
- Proposed additions, **not in current provisioning schema**: one mutable
  32-hex nonce on the existing `account_generations` row, and one private
  `account_deletion_requests` row when a deletion is requested. Its exact
  generation, policy version, request fingerprint, UTC time and pending state
  are durable; user ID/email, password, JWT, account secrets and full book
  data are not stored in the receipt. Deterministic receipt ID prevents a
  duplicate; none of these metadata is a financial replica.
- Every mutating V5 account operation (including new book, seed intent, each
  bulk staging batch, first published seed revision and ordinary save) stages
  an update to the **same existing generation row** inside the same transaction.
  Stage only the nonce touch first. Read that row with `transactionId` and
  validate exact generation, expected nonce and `active` state in the
  transaction's view. Then stage the business operation(s) and verify operation
  count before commit. No preflight-only write authorization. A deletion request
  touches that same row and stages receipt create and state change to
  `deletion_pending`. If deletion precedes touch, the transactional read refuses;
  if it follows touch, conflict detection rejects the stale commit. If an earlier
  publication wins, deletion must retry with fresh verified authority; it never
  reports a nonexistent receipt. The final normal read checks the generation
  again before returning the result; already returned data cannot be recalled.
- Account creation is a separate immutable generation bootstrap, not an edit of
  a prior row; pending states are never purged in this proof. Real cancellation,
  retention adjudication, session revocation and cleanup need a separate
  reviewed lifecycle before deleting that identity record. Old provider IDs
  recreated with a new creation timestamp must never inherit existing books,
  authorizations or pending receipts.
- Cost: **one extra transaction operation per ordinary mutation, no extra live
  row per write**. A field-only change uses three operations (nonce, changed
  field, revision receipt), versus two before the fence. The documented free
  100-op cap would reduce the maximum V5 data changes per save from 99 to 98
  (one nonce and one book revision). No per-account mutation event history.
  Additional transaction stage/read RPCs must be measured and reviewed on a
  real isolated provider before production adoption. This prototype does not
  add columns/indexes or activate any Function.

The native synthetic dialog shows the current-book-only unencrypted export
restriction, account-wide pending access fence, actual lack of reviewed legal
policy or completed erasure, and the fresh-auth requirement. It requires a
checked acknowledgement and explicit non-default request action; escape,
unchecked request, export selection and close emit no deletion intent. The
confirmed JSON from the **actual native modal control path** goes to the test
server with separately provided synthetic proof, not a fabricated success
message. The test-only export selection itself writes no file; the existing
shipping export function remains separately qualified.

## Repeatable evidence

From repository root, build the test binaries and run:

```sh
make -j2 share build/bin/test_ledger_account_deletion_preview_test \
  build/bin/test_ledger_appwrite_romashka_test
build/bin/test_ledger_account_deletion_preview_test
python3 -B apps/ledger/tests/account_lifecycle_preview_test.py \
  --native-bin build/bin/test_ledger_account_deletion_preview_test \
  --romashka-bin build/bin/test_ledger_appwrite_romashka_test
```

The second binary independently materializes the checked-in Romashka into a
native posted V11 book and its typed approval digest. The existing Function
packager must independently parse the materialized XML and reproduce that
digest; no repinning. All test scenarios use only this synthetic book.
A local SQLite-backed REST model serializes transactions across independent
connections and persists staged state and committed acknowledgements. It
exercises the actual V5 `Store`, `Registry`, and transaction wire format:

- wrong/stale/fresh auth, guest, current-session identity, MFA/impersonation,
  malformed/unchecked/policy/foreign-account confirmation and account switch;
- one request with lost acknowledgement/restart; two competing requests;
  provider identifier recreation; concurrent no-book bootstrap fences only one
  generation and returns the same receipt; unrelated book still editable;
- stale save blocked when deletion wins before touch, during transactional read
  and before commit; publication wins first then deletion explicit retry;
- deletion during a normal book read returns no data; incomplete seed retains
  only prior committed staging, cannot publish after fence; pre-fence lost
  save ACK exact retry then post-fence refusal; partial touch and unavailable
  transaction read fail closed; immutable native evidence unchanged by request;
- exact native modal confirmed body accepted only with fresh same-account
  authority. Export/close/Escape/unchecked paths never send an intent.

This is a **local protocol/durability model**, not by itself evidence that
Appwrite's actual isolation and `transactionId` read behavior match all modeled
races. The [separate disposable actual provider witness](account-lifecycle-provider-proof.md)
qualifies the minimal transaction mechanism, not the full production V5 Function.
[Appwrite transactions](https://appwrite.io/docs/products/databases/tablesdb/transactions)
document atomic staged writes and conflict detection; the
[TablesDB REST reference](https://appwrite.io/docs/references/cloud/server-rest/tablesDB)
and [session model](https://appwrite.io/docs/references/cloud/models/session)
are the implementation references. Before any release change the full V5 Function on an actual isolated provider
must still qualify native seed/publication, fresh auth and MFA, consistent
request/fence handling, and lawful retention/erasure. The minimal provider
transaction-view, before/after-stage conflict and lost-ACK witness is linked above.

The remaining blockers are explicitly tracked in
[Account lifecycle release gate](account-lifecycle-release-gate.md): country
retention/privacy review and export of all in-scope records, durable worker and
session revocation, actual qualified erasure/retention exceptions, backups and
completion evidence, and Apple 5.1.1(v). Do not enable commercial signup or
promise deletion from this proof.
