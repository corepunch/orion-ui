# Online account lifecycle and deletion release gate

**Open gate, not a deletion service.** In **File → Account and Data**, a
regular authenticated Ledger account may export the currently open book only.
This unencrypted export is a user-controlled snapshot, not an editable
local provider; it may include changes applied in memory but not synchronized,
and excludes unsaved forms, other books and account-level data. Demo and
developer fixture sessions cannot open account management. A production
account-deletion request is not sent by this build. The separate
[isolated request and transaction-fence proof](account-lifecycle-isolated-proof.md)
qualifies synthetic local protocol behavior only; it is not deployed. The
[disposable actual provider transaction witness](account-lifecycle-provider-proof.md)
qualifies the minimal nonce/receipt mechanism and ordinary JWT metadata, not
production V5 integration, legal retention, or actual account deletion.

[Apple 5.1.1(v)](https://developer.apple.com/help/app-review/guideline-reference/5-1-1-account-deletion/)
requires apps supporting account creation to permit people to initiate deletion
inside the app. Export, logout, closing a book or disabling access are not
account deletion. Do not enable commercial signup or submit a signup-enabled
build until actual lawful retention/deletion workflow and disclosures pass.

## Undispatched request contract, tests only

`tests/account_deletion_contract.mjs` models recent independently verified
reauthentication, explicit current policy consent and an idempotent pending
receipt, scoped to an immutable authenticated **account generation**. It has
no Appwrite transport, privileged key, provisioning action, shipping UI
handler or deletion operation, and does not claim that a request deletes data.
It must not be added to a public Function without a reviewed durable adapter.

## Required before release

- Publish reviewed privacy/retention policy for all five countries, including
  actual retained data categories, legal basis, durations, controller/support
  contact, completion time, shared-business responsibilities and access/export.
  A business-record editing restriction is not blanket permission to retain
  all personal data forever. Online-only operation does not remove a user's
  right to obtain their records.
- Establish identity and recent reauthentication server-side, bind to the
  verified account creation identity and immutable generation, and reject
  expired, anonymous/demo, retained or otherwise ineligible actors. Never use
  a caller-supplied user ID, book name, role or mutable email as ownership.
- Implement durable least-privilege pending receipt/progress. Acceptance is not
  deletion; retries return the same pending result for the same generation.
  Confirm actual completion or explain lawful exceptions and timing.
- Make deletion/revocation and publication race-safe at the same durable
  boundary. A Function preflight read alone is insufficient. Verify competing
  stale-stage/commit cannot publish after the account's deletion fence.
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
  publication/deletion conflict, actual isolated erasure under a synthetic
  reviewed retention policy, old-session denial, retained-original expiry and
  backup expiry. Then review a real distribution build and its privacy
  disclosures. Do not use customer accounts or assert legal approval from
  these test-only contract checks.
