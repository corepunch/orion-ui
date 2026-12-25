# Ledger / Appwrite

Runtime: Python 3 standard library over HTTPS and the native Ledger application on macOS/Linux.
No API key, account ID, password or service credential belongs in the build. The endpoint and project
ID identify the project; the account is the authenticated user returned by Appwrite, not the console account.
The native password control is masked. Passwords and session cookies stay in memory; closing the book revokes
the session when the network is available. If connectivity is lost, the app discards its in-memory cookie;
a server-side session can still expire or be revoked separately.

## Operator provisioning

From the repository root, install the **official Appwrite CLI** (verified with 29.0.1) and run:

    python3 -I apps/ledger/appwrite/provision.py --env-file apps/ledger/.env
    python3 -I apps/ledger/appwrite/provision.py --env-file apps/ledger/.env --verify-only
    python3 -B apps/ledger/appwrite/seed_examples.py apps/ledger/.env

The local ignored file contains APPWRITE_API_KEY. Never upload it. The CLI uses a short-lived private
configuration directory, never the user's global login. Use a short-lived key with only database/table,
column and index administration for provisioning, and rows read/write for publishing the two templates.
Test cleanup also needs users write scope. Users and the shipped app need none of those scopes.

Provisioning is additive: existing schema/ACL drift stops with an error; nothing is dropped or widened.
The 35 business tables and types are generated from the persistent v8 fields in ledger.orion. After
a schema change, design the migration explicitly and regenerate the runtime type map:

    python3 -I apps/ledger/appwrite/provision.py --write-runtime-schema

The separate book_revisions table records a private book's committed revisions. example_templates has
**no table-level permissions**: exactly two synthetic examples have row-level authenticated read permission.
They are versioned source fixtures, not a public directory of user books. Each is pinned to the exact
bundled file before native migration/posting. Re-running the seed command cannot replace a modified fixture.

## Runtime guarantees and current limits

- A book is identified by its account, native configuration, and chosen name. All business rows,
  postings, posting revision history, imported extensions, attachments and locked periods use the native
  typed schema. Signed minor/milli amounts use 64-bit integer columns, not floating-point JSON coercions.
  Derived reports are rebuilt in Ledger, not stored as editable balances.
- Appwrite is authoritative. Ledger uses its existing transactional in-memory database and posting
  engine. The storage boundary serializes a snapshot in RAM only; the provider writes **typed rows**
  to Appwrite, not a serialized infobase file. Local storage does not participate in this mode.
- Business tables grant authenticated create **only**. The app creates immutable rows with a single
  owner read ACL. It gives no global read, update or delete rights. Across all changed tables, only
  creation of a uniquely numbered revision publishes a complete book. Competing editors cannot
  silently overwrite that revision; stale sessions must reopen before saving again. Storage does not
  repeat posting logic. A lost acknowledgment can be reconciled only for the same exact saved state.
- A failed or conflicting stage can leave private, unreferenced staging rows in Appwrite but cannot
  expose a partially committed **book**. Older revisions are retained. Automatic garbage collection,
  collaboration, real-time cross-device updates and continuous local/cloud replication are not implemented.
  Initial uploads are proportional to book size, and a change rewrites only the affected tables. The
  client honors rate limits rather than embedding a privileged key. Large first saves can take minutes;
  this release does not provide background progress or an offline write queue.
- Appwrite mode requires Python 3 and a network connection; Windows native transport is not yet
  implemented. Raw 1CD conversion and legacy filesystem print workflows require local mode or a
  separate explicit export. Local or remote mode behavior is unchanged.

## Verification

    python3 -B apps/ledger/tests/test_appwrite.py
    make -j2 build/bin/ledger build/bin/ledger-fixture-check
    python3 -B apps/ledger/appwrite/live_smoke.py --env-file apps/ledger/.env
    python3 -B apps/ledger/appwrite/native_smoke.py --env-file apps/ledger/.env --checker build/bin/ledger-fixture-check

The live tests require permission to create **temporary synthetic users** and clean up only their
test rows/accounts. They never open a real local infobase or accept a path to personal bookkeeping
data in the native smoke. The native test launches the same transport and storage entry as the
account dialog, creates and reopens both examples, compares every persistent table to the posting
engine on a new local fixture, and verifies debit and credit turnover. GUI interaction itself is
not driven by this fixture.
