# Ledger business capability manifests

Ledger is still a separately installed accounting application. The operator's
national configuration (for example, `ru-2026` or `de-2026`) is independent
from the service capability profile. Account plans, numbering, tax and posting
rules, closing, reversal, document history and precise amount validation stay
with the existing Ledger datasource and native service. No records or
configuration files migrate as a result of this change.

The host's standard profile (`ledger.accounting`, API 1) composes the catalog,
item, counterparty, document, journal, stock and period capabilities. The former
service commands keep their identifiers, input and result shapes. Query the
enabled commands with:

```json
{"command":"capabilities.list","actor":"local-audit","role":"auditor","args":{}}
```

The successful result contains `api`, `profile`, a dependency-ordered
`modules` array with declared resources, and a sorted `commands` array. Each
command has its identifier, owning module and `read` or `write` mode. Commands
the actor may not invoke are omitted. Discovery itself is built into the service
and does not need a module. It is also available through the existing Ledger
company service, whose independent command and role allowlist remains in force.

## Selecting a pinned service profile

The canonical first-party release is [`share/business/shipped.json`](../share/business/shipped.json).
`ledger.accounting` is the unchanged default; with no selector it enables all
seven packages. `ledger.stockdesk` exposes catalog and stock reads, never
posting or maintenance, even when the host passes an administrator and
`--write`. It resolves four packages: counterparties, items, catalogs, stock.
Neither profile changes the desktop UI, accounting country, persisted data or
the caller’s actual role. The standalone host accepts a selector. A company service keeps the default
unless an operator explicitly [binds that company's profile and backup](../../../docs/server-operations.md#optional-pin-a-ledger-companys-business-modules).

From the repository root, preflight the reviewed release or select it for a
specific local job. Use a new operator-owned directory and synthetic book for
evaluation. Python 3 is the **build/operator tool only**, not a runtime dependency:

```sh
tool=apps/ledger/tools/builtin_profiles.py
python3 -IB "$tool" plan ledger.stockdesk
mkdir -p "$HOME/.config/ledger"
lock="$HOME/.config/ledger/stockdesk.lock"
receipt=$(python3 -IB "$tool" activate ledger.stockdesk "$lock" --expect absent)
build/bin/ledger-run --business-profile "$lock" --config de-2026 \
  --data /path/to/existing/book --request /path/to/request.json
# Deliberate switch back to standard; fails if someone changed the selector.
python3 -IB "$tool" activate ledger.accounting "$lock" --expect "$receipt"
```

A selector is local, exact, and reusable across process restarts. It pins the
publisher (`org.corepunch`), release, access ceiling, all dependency versions,
and exact package/bootstrap source digests. Source bodies live **in the native
executable**: no factory or bootstrap file is read from the selected book,
request or working directory. Unknown, changed, outdated or missing selectors
fail before book creation. No unrequested default-profile fallback. Activating
uses a mode-0600 atomic file replacement and a compare-and-swap receipt; it
refuses to overwrite unrelated files. A .writer left by an interrupted operator
stops further changes: confirm the operator process has ended before clearing it.
On a release change, retain the old selector/binary for recovery, review a new
plan and activate it at a new path; no implicit upgrade. No database or remote
account is migrated by this operation.

Pins establish consistency with the reviewed source and trusted native build,
**not** third-party signature authentication, signer-key rotation, permission
to run downloads, or an OS-level restriction on an administrator choosing a
different executable/selector. Keep the executable, local operator account,
and launch configuration protected. An untrusted client cannot select, install
or upload packages. No external publisher/dependency solver, distributed install,
local script sandbox, live service authentication, schema migration or invoice
issuance is provided by this feature.

See [reviewed source drafts](reviewed-source-drafts.md) for exact booking, supply, tax and due dates, ordinary net-price inputs, native authorization tests, and why an approved source is not an issued invoice.

## Adding a shipped capability

A trusted file under `share/business` returns a factory given the host's
capabilities and policy. The factory declares:

- `id`: stable two-part module name, such as `ledger.documents`.
- `api`: supported manifest version, currently `1`.
- `dependencies`: stable module IDs resolved before this module. Missing IDs,
  duplicate manifests and dependency cycles fail assembly.
- `owns`: logical resource names such as `ib.documents`. Two enabled modules
  cannot declare the same resource. This is metadata, not a database ACL.
- `commands`: entries with `id`, `mode`, `roles` and `run(args)`. A command
  must use its module's namespace. Duplicate commands and an auditor write
  grant are rejected. The host checks the role before calling any handler.

Declare the factory, a monotonically reviewed exact version, dependency pins,
conflicts, publisher and its audited SHA-256 in `shipped.json`. The compiler
requires an exact bound source name, complete acyclic graph, compatible versions
and conflict-free profile closure. It never refreshes hashes from a different
source automatically. Changes to `service.lua`, the registry or shared catalog
writer must be reviewed and pinned separately. Both graph ordering and generated
output are deterministic, independent of manifest serialization order.

The host registers known shipped sources and selects modules explicitly.
Requests are data only and cannot select a profile or load code. As before,
the process invoking `ledger-run --request` must authenticate its actor and
supply the appropriate role, and writes additionally need `--write`. The
native service owns transactions; modules call that boundary rather than
changing accounting tables directly. Do not execute an external module in this
trusted Lua state based on an incoming request. This registry is not a Lua
sandbox, user/package manager, or an authenticated multi-tenant deployment.

This is a service composition seam, not a rewrite of Ledger's desktop UI.
Industry workflows can call the explicit service contract without recreating
postings in Lua. App installation, third-party distribution, migration
contributions, navigation contributions, LAN identity, a new local command-deduplication store, and an event/outbox pipeline are not
supplied here. Existing company-service retry behavior is unchanged.

## Verify

```sh
lua5.4 apps/ledger/tests/business_modules_test.lua
make build/bin/ledger-run build/bin/test_ledger_test
python3 -IB apps/ledger/tests/builtin_profiles_test.py --runner build/bin/ledger-run -v
build/bin/test_ledger_test
```

The first command exercises dependency ordering, role gates, JSON discovery
and real request dispatch against a fixture. Native tests separately exercise
transactions, precise money, posting, reversal and the service's audit history.

`stock.balance` is a read-only company command for the standard Ledger roles,
requiring an item ID and a warehouse ID (zero for legacy/unassigned stock).
Balances are decimal-string thousandths. Transfers, holds and posting stay
behind the [native warehouse API](warehouse-stock.md); no marketplace, workshop
or remote stock write is implied by discovering this capability.
