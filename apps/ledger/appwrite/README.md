# Ledger cloud storage

Normalized v5 stores books as typed native rows, with immutable revision
receipts and bounded atomic field patches. The native app uses authenticated
Function executions. See the [schema, deployment and qualification details](normalized/README.md).

As of 2026-12-27, the live R1 synthetic test service uses 47 isolated
`r1_` tables with 580 columns and 110 indexes in the existing Frankfurt
project and database. The 46 legacy tables were left untouched. `ledger-v5`
serves password accounts. `ledger-demo` serves the reviewed German
Musterfirma guest demo.

Direct sign-in, book creation, draft saves and sign-in again were verified
for DE, GB, IE and MT. NZ cloud books remain blocked. Separate desktop
checks verified the German guest edit, reopen and restore cycle and a
synthetic account deletion request that blocked further access.

The public package enables this service with `--r1`. Use disposable
accounts and synthetic data only. This service has no production, legal
or accounting approval. The default development configuration leaves
cloud actions disabled. Public packages carry DE, GB, IE and MT.
See [live service postings and account erasure](../docs/four-country-r1.md).
Romashka remains an internal synthetic fixture.

Offline checks:

    python3 -B apps/ledger/tests/appwrite_normalized_schema_test.py
    python3 -B apps/ledger/tests/appwrite_identity_test.py
    python3 -B apps/ledger/tests/appwrite_normalized_test.py
    python3 -B apps/ledger/tests/appwrite_v5_app_test.py

No live provisioning by these commands.
