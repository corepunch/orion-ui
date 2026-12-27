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
