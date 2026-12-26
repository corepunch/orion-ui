# Account-generation fence: actual disposable provider witness (2026-12-26)

**Minimal synthetic provider qualification, not product deployment or account
erasure.** The [local full-native lifecycle proof](account-lifecycle-isolated-proof.md)
remains distinct: it exercises the actual V5 Store/Registry with the posted
Romashka fixture and native intent dialog, while the actual-provider experiment
below verifies the underlying transaction and ordinary JWT metadata behavior.
No production Function, owner project, real customer book/account, billing,
shipping gate, owner provisioning schema or product client was changed.

## Independent environment and protocol

One unclaimed [Appwrite Zero project](https://appwrite.io/docs/zero) in
Frankfurt, with the included one-hour Free-plan window, was created using a
separate CLI configuration (no claim, card, upgrade or owner login). Its
read-only inventory initially showed zero databases, users, Functions or
buckets. Provisioned exactly **one disabled database, four private tables,
17 available columns, six available unique indexes**, verified by actual
provider schema readback. The four tables held only synthetic account
generation, deletion request, one editable test field per fixture, and save
revision receipt rows. All row permissions were empty. This was not a copy
of the owner Ledger schema or any user financial content.

Tested the documented [TablesDB transaction API](https://appwrite.io/docs/products/databases/tablesdb/transactions)
with separate preflight and staged operations:

1. Read exact active private generation; create a transaction. Stage one
   update of its mutable nonce, without overwriting account state.
2. Read the actual generation row with `transactionId`: confirm the staged
   nonce is visible, exact generation unchanged and state active. An ordinary
   non-transactional GET still sees the old nonce before commit.
3. Append the two business operations (field and revision receipt) or deletion
   request receipt and pending generation update to the **same transaction**.
   Verify the provider recognizes exactly three staged operations; commit only
   after the transaction view check. On denial roll back known pending work.
4. Check readback of field, revision, request receipt and generation with
   independent calls. On ambiguous acknowledgement, do not claim new success;
   recover only the exact existing receipt. The experiment intentionally
   discarded successful acknowledgements at the caller boundary; it did not
   inject a network outage or claim an actual wire-level failure.

This mechanism adds **one existing-row touch** to an ordinary save: two
business operations become three, no permanent extra per-write row. The
100-operation Free limit would reserve one nonce touch and one book revision
receipt, leaving at most 98 native data mutations in a qualified future save.
The proposed nonce field and pending receipt table are not provisioned in the
owner schema. Appwrite's actual transaction-view read may overlay newer
committed state, not a frozen snapshot: after touch but before read this
provider exposed `deletion_pending` **and the transaction's own staged nonce**.
The explicit active-state check safely rolls back in that case; a change after
the check is rejected by commit conflict detection.

## Real provider results

| Schedule | Actual response and persisted outcome |
| --- | --- |
| Ordinary field edit | Staged nonce visible to transaction, invisible to ordinary GET; append count 3; HTTP 200 committed, exact field and save receipt |
| Deletion committed before save touch | Transactional state `deletion_pending`; save rolled back, original field unchanged |
| Deletion committed after touch but before transaction read | Transaction view had `deletion_pending`; save rolled back, original field unchanged |
| Deletion committed after all save operations staged | Save commit HTTP 409 `transaction_conflict`, status `failed`; no losing field or revision |
| Save committed first | Save HTTP 200; deletion HTTP 409 `transaction_conflict`, status `failed`; no pending receipt until explicit new retry, then HTTP 200 |
| Two competing exact deletion commits | One HTTP 200 committed, one HTTP 409 `transaction_conflict` failed; one exact durable pending receipt and no extra-write replay |
| Caller discards successful save/deletion acknowledgements | Exact saved-field/receipt readback, exact pending deletion receipt on retry; no duplicate or additional mutation |

Final primary census was **six synthetic generations, six retained business
rows, six deletion request receipts and two save revisions**. Thirteen primary
transactions: eight committed, three failed, two rolled back; zero pending.
A preliminary slow-transport interruption was separately reconciled before the
primary run: one committed transaction and exactly one owned synthetic
account/business/save-revision set, no pending receipt or users; only those
three test rows removed and all four tables verified empty before rerun.

A fresh independent provider process and connection subsequently checked the
exact edited business field, save receipt, pending deletion receipt and fenced
generation using deterministic identities, with **zero writes**. Global
transaction census including the reconciled preliminary transaction: 14 total
(9 committed, 3 failed, 2 rolled back), zero pending. No account data was erased
by the pending-request experiment. These retained rows were only disposable
synthetic fixtures; deletion state and receipt are not deletion completion.

## Real ordinary JWT metadata — narrow test-only correction

Two ordinary synthetic email/password accounts yielded distinct verified
creation-identity bindings; direct database row reads returned HTTP 404 for
both authenticated JWTs and an unauthenticated caller. The test-only predicate
incorrectly refused the ordinary accounts despite `provider=email`, current
session true, factors exactly `[password]`, and boolean MFA false.

A third exact disposable synthetic login then used a **new JWT-only client**:
no Cookie or X-Appwrite-Key header in either Account.get or current-session
request, and exact account/session identity matched. It established:

| Auth metadata | Actual ordinary result |
| --- | --- |
| `Account.get.impersonator` | boolean false |
| `Account.get.impersonatorUserId` | explicit null |
| Current session impersonation capability and marker | absent |
| Session provider/current/factors; account MFA | email / true / password; boolean false |

The presence-only marker check denied this genuine ordinary JWT shape.
Normalizing **only** the null/absent marker made all other original checks pass.
The bounded test-only fix accepts a missing or null marker and absent or
boolean-false capability; it denies any other marker (including empty string,
nonempty ID, false/zero or unknown type) and any true or unknown capability.
The actual provider observed null and absent, not a string sentinel; do not
broaden by inference or install compatibility paths. Independent fresh-session,
password, identity/generation, explicit policy consent and MFA checks remain.
Actual active impersonation and a real second MFA factor were **not** exercised;
non-null/unknown markers and unqualified factor metadata remain local adversarial
refusal tests. See [user model](https://appwrite.io/docs/references/cloud/models/user),
[session model](https://appwrite.io/docs/references/cloud/models/session), and
[impersonation documentation](https://appwrite.io/docs/products/auth/impersonation).

## Exact disposable cleanup

Before project deletion, the same isolated project inventory verified one
owned disabled database, four synthetic tables, exactly three disposable
synthetic Auth accounts, zero Functions, zero buckets, and all 14 transactions
terminal (zero pending). A separate benign runtime probe used the same
unclaimed project under its own qualification scope and was independently
removed; exact Function GET returned 404 and the Function list was empty.
The official `zero delete` command exited 0 on the exact linked disposable
project. Immediate readback of its database with the old dedicated key
returned HTTP 404 `database_not_found`; the CLI subsequently had no active
Zero session/key, `zero list` total 0 and `zero status` reported no Zero
project. A 401 invalid-key response was not observed and the erased temporary
key was not recovered. Temporary private configuration/access/claim material
was removed after the check. No real account/project cleanup or claim, billing
or owner schema action occurred.

## Remaining release gate

The provider primitive is demonstrated on the exact four-table synthetic
experiment, not the full native V11 V5 account/product deployment. Before any
commercial activation: qualify the final schema and full native provider
transaction/seed/save/read/lost-ACK paths under actual authenticated Function
scope, including real recent-auth/MFA and impersonation semantics; qualify
all-book/account export, independently reviewed retention/privacy policy,
revocation and cleanup worker, lawful erasure/retention exceptions and backup
expiry, and completion evidence. The pending request does not complete privacy
law obligations or Apple 5.1.1(v). Do not enable commercial signup or claim
actual account deletion from the witness.
