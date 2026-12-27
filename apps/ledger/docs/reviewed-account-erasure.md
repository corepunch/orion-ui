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

For an authorized decision only, supply `approved.json` in the same private
directory with the original `case` object and an `approval` object. The latter
must contain the independently recorded `case_digest`, an opaque
`review_reference`, `decision` equal to `erase`, and explicit true values for
`no_retention_holds` and `external_sources_reviewed`. The operator must compare
the approved digest against the reviewed record. Never fill these fields
automatically from a pending request.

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
restored user. Separately reconcile pending holds and their access fences,
archived originals, external services and logs.

### Track notice handoff and delivery

The [follow-up tool](../appwrite/normalized/erasure_followup.py) records
operator attestations offline. It cannot authenticate their author, inspect
the external systems or send a notice. Preserve the signed source evidence,
time, recipient, contact and operator identity in the restricted case system.
Use opaque references in the following records. Digests link records for
comparison. They cannot establish approval or delivery on their own.

1. For a retention hold, keep the account fenced and skip `apply`. Set
   `basis` to the full prepared record, `outcome` to `exception` and
   `pending_holds` to true. For completed removal, use the verified result
   as `basis`, `completion` as the outcome and false for holds.
2. Beside `basis`, provide an `attestation` object containing that outcome
   and hold flag, `case_digest`, `operator_reference`, `audit_receipt` and
   `operator_attested`. Include `external_sources` with exactly `backups`,
   `originals`, `logs` and `other_systems`. For each source record
   `evidence_reference`, `reviewed`, `expiry_checked` and `restore_checked`.
   The last category covers the inventory of other processors and stores.
   Document an empty inventory if applicable. Supply `notice_handoff` with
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

A delivered hold notice keeps the stage `erasure_not_performed`. Review the
hold again at its approved deadline. A later completion requires a fresh
review and its own notice. [Synthetic tests](../tests/erasure_followup_test.py)
exercise the hold, delivery failure, retry and completion paths.
