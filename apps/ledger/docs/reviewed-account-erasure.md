# Supervised removal of a Ledger R1 account

The R1 service uses synthetic data. Use this procedure for a single authorized
case on the Frankfurt project pinned in [main.py](../appwrite/normalized/main.py).
The [release gate](account-lifecycle-release-gate.md) tracks the decisions
still needed before customer onboarding.

## Intake and privacy

1. The signed-in owner selects **File → Account and Data**, exports the open
   book if desired, reauthenticates and confirms the deletion request. The
   app displays the receipt. A retry returns the same receipt. Ledger blocks
   access and publication for this account generation immediately.
2. Use a protected operator workspace, a dedicated admin credential and an
   exclusive operator window. Serialize user provisioning and erasure across
   hosts. Appwrite's user delete uses the user ID alone. The operator checks
   creation identity again before deleting the user and locks the local
   script against a competing invocation on that copy.
3. Put the receipt from trusted intake in a private file named `receipt`
   as one line with a terminating newline. Keep identifiers, credentials,
   decisions and case files out of source control, terminal logs and tickets.
   Load `APPWRITE_API_KEY` through the operator environment. The following
   commands run from the repository root with Python 3.12.

```sh
umask 077
operator=apps/ledger/appwrite/normalized
python3 -B "$operator/deletion_review.py" < "$case_dir/receipt"
python3 -B "$operator/erase_reviewed_account.py" prepare \
  < "$case_dir/receipt" > "$case_dir/prepared.json"
```

Set `case_dir` to an existing, empty private directory before recording the
receipt. The first command returns only counts and outstanding checks.
Preparation performs reads only and records a **private** snapshot with
generation, book keys, row fingerprints, policy and provider binding.
The digest detects changes to that snapshot. The credential and external
review process establish operator authority.

## Decision and execution

Review the complete record inventory, retention obligations, original
documents, any shared interests, logs, backups and other data sources.
Record how the owner can receive the outcome before removing the identity.
If anything is disputed, retained or unaccounted for, leave the case pending.
There is no partial retention mode. R1 is bound to the `synthetic-r1` policy.

### Review each external source

Before approving any removal, create a private `source-input.json`. Set
`basis` to the complete prepared record and `external_sources` to an object
with exactly `backups`, `originals`, `logs` and `other_systems`. For each
source provide the following fields.

| Field | Required evidence |
| --- | --- |
| `state` | `absent` after verifying an empty inventory, `removed` after verifying removal, or `retained` for any remaining records |
| `evidence_reference` | Opaque reference to the restricted review, including the actual inventory and reviewer |
| `reviewed`, `expiry_checked`, `restore_checked` | True only after checking coverage, expiry and the effect of restoring a copy |
| `retention_reference`, `review_at` | Required only when retained. Give the decision reference and next review time in whole Unix seconds, UTC |

Include other processors, historical stores and any empty inventory in the
evidence. If a category contains multiple holds, preserve the individual
decisions privately and use the earliest outstanding review time. An
unknown state or missing check must stop the process.

```sh
python3 -B "$operator/erasure_followup.py" review \
  < "$case_dir/source-input.json" > "$case_dir/source-review.json"
```

Check `retained` and `review_due` in the output. A successful review command
means that the evidence has the required structure. **Any retained category
blocks erasure**, even at or after the review deadline. Reassess the hold,
obtain fresh evidence and repeat the review. The date never releases data
automatically. Use the exception path below for unresolved holds. Keep
the review and case digests inside the restricted register.

### Review deadlines across pending cases

Run the [offline deadline queue](../appwrite/normalized/retention_queue.py)
on the current restricted register. Its JSON object has
`format` set to `ledger.r1-retention-register.v1` and an array named `cases`.
Each element contains the original `case`, `case_digest`, `external_sources`
and `source_review_digest` from the steps above. Include each pending
request once. The limit is 1,000 cases and 8 MiB of ASCII JSON per file.

```sh
python3 -B "$operator/retention_queue.py" \
  < "$case_dir/retention-register.json" > "$case_dir/review-queue.json"
```

The queue sorts cases by the earliest deadline. Use the one-based
`register_position` to find the original case in that exact input. A case
with both overdue and upcoming reviews counts once as due. Deadline counts
include every retained source separately. Cases without retained sources
still await operator review. Keep both files restricted. Missing evidence,
a changed digest or conflicting cases stop the entire run. The tool cannot
authenticate the register, establish completeness or grant permission to erase.

### Compare pending reviews across two register snapshots

To check a handoff, supply a restricted JSON object with two keys,
`prior` and `successor`, each containing a full register in the format
above. Run the [continuity check](../appwrite/normalized/retention_transition.py)
offline. Keep the input and result with the operator records.

```sh
python3 -B "$operator/retention_transition.py" \
  < "$case_dir/handoff.json" > "$case_dir/continuity.json"
```

The check validates both registers, matches cases by digest and reports
aggregate counts. Reordering cases is harmless. Investigate additions,
disappearances, missing holds, due deadlines and reused evidence. A review
date that has passed needs a fresh evidence reference and a later review
date for a continuing hold. Changing whitespace or copying an earlier
reference from another source cannot satisfy this check.

Reconcile a removed case or released hold against the independent decision
record. A clean comparison cannot prove that a new reference is genuine,
confirm delivery, or authorize deletion. Invalid inputs stop the comparison.

### Apply an approved decision

For an authorized decision only, supply `approved.json` in the same private
directory with the original `case` object and an `approval` object. The latter
must contain the independently recorded `case_digest`, an opaque
`review_reference`, `decision` equal to `erase`, and explicit true values for
`no_retention_holds` and `external_sources_reviewed`. Include the reviewed
`external_sources` and its case-bound `source_review_digest` in `approval`.
Compare both digests against the approved records. The operator checks them
before revoking any sessions. Never populate approval from a pending request.
An older approval without source evidence requires renewed review.

```sh
python3 -B "$operator/erase_reviewed_account.py" apply \
  < "$case_dir/approved.json" > "$case_dir/result.json"
```

The operator tool re-reads the exact pending generation and every owned row,
checks the authenticated identity, revokes sessions and deletes the provider
user. It removes only server-derived row IDs. Ambiguous ownership, changed
data, linked memberships or login methods, guest demos, legacy records and
unsupported profiles stop the operation. Current bounds are 9,000 rows and
49 books per erasure. Ownership and receipt rows remain until the final
transaction. The [operator](../appwrite/normalized/erase_reviewed_account.py)
is excluded from the deployed Function and the desktop package.

## Recovery and completion

After a timeout, first reconcile provider state. With exclusive access, retry
the **same approved case**. Surviving rows must belong to the approved set.
If the final commit acknowledgement was lost, the tool checks for absence
instead of issuing a new deletion. Unexpected data or identity reuse requires
manual investigation. Never recreate the user to recover a pending case.

The result `r1_identity_and_rows_absent` means the provider identity, pending
receipt, ownership metadata, seed records, revisions and every typed table
for the reviewed books were checked for absence. Record the result in the
restricted review system. `customer_notification_pending` remains true until
an operator separately delivers and records the outcome using the approved
channel. This tool cannot certify external logs, backups, user exports or
unattributed records. Apply the approved retention schedule to the case
files themselves.

### Check a restored database before reopening access

Keep the database isolated from clients. Reconcile every previously completed
case against the independent restricted operator register, including cases
completed after the backup was taken. Keep that register outside the
snapshot being restored. Supply a JSON object with `case` from the original
prepared record and `result` from the completed erasure.

```sh
python3 -B "$operator/erase_reviewed_account.py" check-restore \
  < "$case_dir/restore-check.json" > "$case_dir/restore-result.json"
```

This command is pinned to R1 and uses GET only. The result
`previous_erasure_verified` covers the checked generation and its known
book keys. Missing independent evidence, a failed lookup, identity reuse or
the reappearance of a single owned row must stop reopening. Investigate in
isolation. Never automatically repeat a destructive approval against a
restored user.

For the full operator register use the [read-only audit](../appwrite/normalized/restore_audit.py).
Keep clients disconnected and pause all other writers and operators on
every host. Use a restricted JSON file exported from the independent register.
Its exact top-level fields are

| Field | Contents |
|---|---|
| `format` | `ledger.r1-restore-audit.v1` |
| `erased` | Array of objects with the original `case` and verified `result`, including the external source review digest |
| `held` | Array of objects containing only `case` from each prepared pending request |

Include both arrays, even when one is empty. Supply 1–1,000 cases in total.
Keep the original signed register and compare the audit counts against it.

```sh
python3 -B "$operator/restore_audit.py" \
  < "$case_dir/restore-register.json" > "$case_dir/restore-audit.json"
```

The audit compares **all** pending receipts and fenced generations with
the held list. It repeats the absence checks for each erasure and rebuilds
each held inventory from the restored database and identity service. A
changed case, missing fence, unlisted pending request, duplicate case or
failed lookup stops the audit. The restricted result contains counts, the
register digest, check time and status. Retain it with the original register.
A pass covers only the supplied erasures. It cannot detect an omitted
historical erasure when its evidence is missing from both systems. Reconcile
surviving books, archived originals, external services and logs separately.
The [synthetic rehearsal](../tests/restore_audit_test.py) runs on independent
copies of modeled R1 rows. It never restores provider backups or opens access.

### Track notice handoff and delivery

The [follow-up tool](../appwrite/normalized/erasure_followup.py) records
operator attestations offline. It cannot authenticate their author, inspect
the external systems or send a notice. Preserve the signed source evidence,
time, recipient, contact and operator identity in the restricted case system.
Use opaque references in the following records. Digests link records for
comparison. They cannot establish approval or delivery on their own.

1. For a retention hold, keep the account fenced and skip `apply`. Set
   `basis` to the full prepared record, `outcome` to `exception` and
   `pending_holds` to true. For completed removal, `basis` must contain the
   original `case` and the verified `result`, using the same structure as
   `check-restore`. A result alone cannot confirm completion. Set the outcome
   to `completion` and holds to false.
2. Beside `basis`, provide an `attestation` object containing that outcome
   and hold flag, `case_digest`, `operator_reference`, `audit_receipt` and
   `operator_attested`. Include the same reviewed `external_sources` as
   above. Completion checks that this evidence matches the erasure result.
   A changed record requires reconciliation. Supply `notice_handoff` with
   `attested` and `reference`. All attestations and review checks must be
   true and backed by actual evidence. Missing evidence leaves the case open.
3. For delivery, provide the full `handoff_receipt` and a new `attestation`
   with `case_digest`, `receipt_digest`, `operator_reference`, `audit_receipt`,
   `evidence_reference`, `delivery_attested` set to true and `outcome` set
   to `delivered` or `exception`. Record a failed delivery as an exception,
   keep it pending and preserve the attempt when retrying.

```sh
python3 -B "$operator/erasure_followup.py" handoff \
  < "$case_dir/handoff-input.json" > "$case_dir/handoff-result.json"
python3 -B "$operator/erasure_followup.py" delivery \
  < "$case_dir/delivery-input.json" > "$case_dir/delivery-result.json"
```

Version 2 handoffs include the sorted `retained_sources` and their earliest
`next_review_at`, or an empty list and null. Delivery requires the complete
version 2 record. Reconcile older records with the original evidence before
creating a fresh handoff. Preserve the earlier audit trail. The delivery
receipt reports `attestation_status` as `operator_attested_unverified` and
`delivery_verified` as false even when an operator records delivery. Check
the independent delivery evidence before closing a case.

A delivered hold notice keeps the stage `erasure_not_performed`. Review the
hold again at its approved deadline. A later completion requires a fresh
review and its own notice. [Synthetic tests](../tests/erasure_followup_test.py)
exercise the hold, delivery failure, retry and completion paths.
