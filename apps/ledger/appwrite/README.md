# Ledger / Appwrite

Runtime: native Ledger on macOS and Linux. The existing embedded Lua VM runs the
provider in process using Orion’s exact-int64 JSON codec, libxml, platform SHA-256,
and a fixed-origin libcurl transport. No end-user Python, shell command, or child
process is required. The Python files here are operator tools and independent QA
clients; they are not installed as application resources.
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
    python3 -B apps/ledger/appwrite/provision_namespace.py --env-file apps/ledger/.env

The local ignored file contains APPWRITE_API_KEY. Never upload it. The CLI uses a short-lived private
configuration directory, never the user's global login. Use a short-lived key with only database/table,
column and index administration for provisioning, and rows read/write for publishing the two templates.
Test cleanup also needs users write scope. Users and the shipped app need none of those scopes.

Provisioning is additive: existing schema/ACL drift stops with an error; nothing is dropped or widened.
The default 35 business tables and types are generated from the persistent v8 baseline in ledger.orion. The optional [issued original archive](../docs/issued-originals.md) introduces an explicitly provisioned v3 generation only on the first issued original. Use --generation 3 only after isolated migration verification and explicit operator approval. After
a schema change, design the migration explicitly and regenerate the runtime type map:

    python3 -I apps/ledger/appwrite/provision.py --write-runtime-schema

The separate book_revisions table records a private book's committed revisions. example_templates has
**no table-level permissions**: the public seed filters `cloud_example=1` through the release-country
allowlist in `tools/release_profiles.py`; the command currently selects only the DE example. Seeded
template rows use authenticated read permission. The RU fixture remains available to internal local
and 1C workflows; this selection change does not remove existing cloud rows.
They are versioned source fixtures, not a public directory of user books. Each is pinned to the exact
bundled file before native migration/posting. Re-running the seed command cannot replace a modified fixture. The catalog explicitly marks published examples. Only after verifying the new live examples and release, the operator may add `--retire-verified-2003-templates` to remove the two former known template IDs, only if bytes, SHA and ACL match. No business rows are listed or deleted. See the app README for existing private-book recovery.

## Private namespaces and operator recovery

`ledger-namespace` is a small Appwrite Function with **zero resource scopes** and no SDK
or dependencies. Only authenticated users can execute it; execution logging is disabled. It asks
Appwrite to verify the invoking session's JWT and derives one opaque namespace per authenticated
identity using HMAC-SHA-256. It has no financial row access, and does not accept a user id or
book name from the request. This prevents unrelated accounts from computing revision identifiers
and lets two clients for the same account agree on the very first book revision.

Function provisioning requires function/deployment and function-variable administration. The first
setup generates a 32-byte secret, stores it as a secret Appwrite variable, and saves an operator
recovery copy in `.env.namespace` **alongside the supplied .env**, mode 0600. Both files are ignored.
Back up that secret in your private credential vault, never in the app or Git. Re-running provisioning
does not overwrite it. `--deploy` publishes a new version of the function without rotating its key.

**Do not rotate this variable in place.** A lost or replaced secret changes the computed namespaces;
the rows still exist, but old books cannot be addressed normally. For disaster recovery, restore the
original `.env.namespace` from the vault before reprovisioning a missing variable. If a changed
variable still exists, restore its **original** value via the Appwrite console's secret field and
redeploy. Do not initialize a new secret for a project with existing books. A planned rotation
requires an explicitly verified migration of existing book mappings; that migration is not built in.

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
  client honors rate limits rather than embedding a privileged key. Each cloud open or save has a
  five-minute total monotonic wall-clock budget, including quota backoff, and each individual HTTP
  request is limited to 25 seconds. Native interactive sign-in, loading, saving and read-only 1C catalog requests
  use a worker and a modal elapsed-time indicator. Other edits stay locked during a save. Do not close
  Ledger during publication: there is no mid-publish cancellation or offline write queue.
- Appwrite mode requires a network connection; Windows native transport is not yet
  implemented. Raw 1CD conversion uses a short-lived private staging directory on native cloud imports;
  legacy filesystem print workflows require local mode or a
  separate explicit export. Local or remote mode behavior is unchanged.

## Verification

    lua apps/ledger/tests/appwrite_storage_test.lua
    python3 -B apps/ledger/tests/test_appwrite.py
    make -j2 build/bin/ledger build/bin/ledger-fixture-check
    python3 -B apps/ledger/appwrite/live_smoke.py --env-file apps/ledger/.env --checker build/bin/ledger-fixture-check
    python3 -B apps/ledger/appwrite/native_smoke.py --env-file apps/ledger/.env --checker build/bin/ledger-fixture-check

The live tests require permission to create **temporary synthetic users** and clean up only their
test rows/accounts. They never open a real local infobase or accept a path to personal bookkeeping
data in the native smoke. The native test launches the same transport and storage entry as the
account dialog, creates and reopens both examples, compares every persistent table to the posting
engine on a new local fixture, and verifies debit and credit turnover. The native test forbids external programs on PATH. The session-isolation test also sends
a signed 64-bit amount across the C/Lua/Appwrite boundary in both directions and checks
that an unrelated account opening the same book name sees no entries. The separate
ledger_cloud_startup_test enters both real application startup paths and inspects the masked sign-in dialog.
