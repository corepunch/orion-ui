# Account data and deletion release gate

**Open, not an available deletion service.** In **File → Account and Data**,
Ledger says whether the currently open book is local or from Appwrite. The
existing offline copy action copies that book only, not unsaved form edits,
other books, or account-level data. It does not publish an export to a server,
change provider, or delete anything. The Appwrite view explicitly says this
build does not send a deletion request.

[Apple 5.1.1(v)](https://developer.apple.com/help/app-review/guideline-reference/5-1-1-account-deletion/)
requires users to be able to initiate account deletion inside an app that
offers account creation. Logout, closing a book, blocking an account, and
an export do not satisfy that requirement. Do not submit a signup-enabled
build until the real deletion workflow below has been qualified.

## Undispatched server contract

`appwrite/account-deletion/contract.mjs` defines a test-only request boundary:
an explicit confirmation of the reviewed policy version, a corroborated
server-side account identity with recent reauthentication, an atomic
one-pending-request-per-account repository, and an opaque **pending review**
receipt. No production transport, provisioning change, database, Appwrite
scope, or deletion method is wired to it. Its fake actor tests cover scope,
retries, and ambiguous acknowledgements without deleting even synthetic books.

## Before enabling account creation in a store build

- Publish the reviewed privacy and retention policy, showing retained data
  categories, reasons, durations, owner/support details, completion timing,
  shared-book responsibilities and how users can export first. Review each
  release territory; no statutory retention exemption is assumed here.
- Use the existing Appwrite authentication boundary to establish the caller
  server-side and add independently verified recent reauthentication. An
  ordinary client token, body user ID, book name or mutable profile field
  cannot establish ownership or recent confirmation.
- Implement a durable, least-privilege request repository and explicit
  progress/receipt UI. If processing is asynchronous, distinguish pending,
  completed and exceptions; confirm completion to the account holder.
  Acceptance of a request is not deletion. Retries must not produce separate
  erasures or expose another account's records.
- Inventory the account's data across all owned/shared books, namespaces,
  imported attachments, issued originals, typed rows, revisions, future
  append-only receipts/segments, logs, backups and any other processors.
  Preserve independently reviewed legal holds, handle ownership transfers,
  revoke sessions/credentials, and remove data no longer justified. An
  offline book the user exported is outside the remote erasure operation.
- Treat the [Appwrite server user API](https://appwrite.io/docs/references/cloud/server-rest/users)
  as only one step, not a cascade that proves Ledger records were removed.
  Verify that a newly registered identity cannot inherit any old user or
  namespace grant, including when a provider identifier can be reassigned.
- Prove isolated end-to-end account export, reauthentication, deletion request,
  replay/recovery, actual eventual erasure under a synthetic retention policy,
  old-client/session refusal and cross-account isolation with fake identities
  in an approved test environment. Then review a real distribution build and
  its privacy disclosures before any rollout. Do not use customer accounts.
