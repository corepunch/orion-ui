# Online account lifecycle and deletion release gate

Commercial signup and customer account deletion remain gated. In
**File → Account and Data**, an authenticated regular account can export the
open book as an unencrypted snapshot. It can include changes already applied
in memory and excludes unsaved forms, other books and account-level data.

## R1 synthetic verification

On 2026-12-27, a native Ledger session against Appwrite R1 verified fresh
sign-in, confirmed submission, the same pending receipt after signing in
again, and refusal to read the fenced account's books. A separate QA operator
then removed that synthetic owner, four books and 42 rows and verified their
absence. That QA-only utility remains restricted to disposable identities.

The subsequent [reviewed erasure procedure](reviewed-account-erasure.md)
was exercised against ordinary password accounts with synthetic service
invoices. It verifies removal from the active R1 database and Appwrite
identity service. Commercial operation still requires an approved policy,
external retention handling and delivery of a completion notice.

The [four-market recovery run](four-country-r1.md) verified four
additional disposable identities, 16 books and 264 removed rows.
The [restore check and notice records](reviewed-account-erasure.md#check-a-restored-database-before-reopening-access)
cover reappearing active data and separate operator attestations. No customer
notices were sent. No external retention period was inferred from the trial.

The [local protocol proof](account-lifecycle-isolated-proof.md) covers
transaction races and retries. The [provider transaction witness](account-lifecycle-provider-proof.md)
covers the underlying nonce, receipt and JWT metadata behavior.

[Apple 5.1.1(v)](https://developer.apple.com/help/app-review/guideline-reference/5-1-1-account-deletion/)
requires apps supporting account creation to permit people to initiate deletion
inside the app. Export, logout, closing a book or disabling access are not
account deletion. Do not enable commercial signup or submit a signup-enabled
build until actual lawful retention/deletion workflow and disclosures pass.

## Required before release

- Publish reviewed privacy/retention policy for DE, GB, IE and MT, including
  actual retained data categories, legal basis, durations, controller/support
  contact, completion time, shared-business responsibilities and access/export.
  A business-record editing restriction is not blanket permission to retain
  all personal data forever. Online-only operation does not remove a user's
  right to obtain their records.
- Qualify server-side identity and recent reauthentication for release. Bind
  requests to the verified account creation identity and immutable generation, and reject
  expired, anonymous/demo, retained or otherwise ineligible actors. Never use
  a caller-supplied user ID, book name, role or mutable email as ownership.
- Qualify the durable pending receipt and least-privilege access in the release
  environment. Retries must return the same pending result for the same
  generation. Confirm erasure separately and explain lawful exceptions and timing.
- Verify that publication shares a durable fence with deletion and revocation
  in the release environment. Competing stale transactions must fail even
  when their Function preflight succeeded.
- Inventory all data owned by the account: independent book keys and typed
  rows, imported attachments, issued and received originals, seed intents,
  immutable receipts, staging artifacts, logs and backups. Preserve only
  independently justified retention under reviewed legal obligations, with
  controlled access and expiry. Revoke sessions and remove other private data.
  Exported copies retained by the user are not remotely erased.
- The [Appwrite server user API](https://appwrite.io/docs/references/cloud/server-rest/users)
  is one step, not a cascade that proves Ledger records were removed. Prove
  reused provider IDs and re-registration cannot inherit previous generations,
  grants, receipts or retained evidence. Guest demo expiry/cleanup is a
  separate narrow service and must not grant regular-account deletion rights.
- Exercise exact-generation ownership, recent auth, pending-receipt retry,
  publication/deletion conflict, old-session denial, erasure under the reviewed
  policy, retained-original expiry and backup expiry using isolated fixtures.
  Review the distribution build and its privacy disclosures before release.
