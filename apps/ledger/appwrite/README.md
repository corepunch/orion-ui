# Ledger cloud storage

The unreleased old manifest provider, provisioning scripts, resource
schemas and compatibility tests are removed. The old Ledger database was
not migrated. Historical measured evidence remains in Git history and PR
reports, not executable compatibility code.

The active cloud architecture is normalized v5: one shared private database,
typed native rows, immutable revision/receipt and bounded atomic field
patches. See [normalized architecture and qualification](normalized/README.md).
The native app always uses this provider through authenticated Function
executions. No privileged client key, direct TablesDB calls, previous cloud
fallback or second writable local book. The default shipped resource
`appwrite-v5.json` keeps `enabled` and `public_demo` false until their respective
deployments are qualified. The local fixture provider is compiled only for
explicit QA builds.

Public country packages do not ship the internal Russian configuration.
A server-reviewed canonical Romashka example is an isolated QA fixture only;
optional packaging requires its independently reviewed digest. Empty new
books are profile-separated for the five active countries, without claiming
that every regulated workflow is qualified for cloud writes.

Offline checks:

    python3 -B apps/ledger/tests/appwrite_normalized_schema_test.py
    python3 -B apps/ledger/tests/appwrite_identity_test.py
    python3 -B apps/ledger/tests/appwrite_normalized_test.py
    python3 -B apps/ledger/tests/appwrite_v5_app_test.py

No live provisioning by these commands.
