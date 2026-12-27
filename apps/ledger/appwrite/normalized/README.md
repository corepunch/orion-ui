# Normalized Ledger cloud model (v5 R1 synthetic test)

As of 2026-12-27, R1 is live for synthetic testing in the existing Frankfurt
Appwrite project and database. R1 uses 47 isolated `r1_` tables with
580 columns and 110 indexes. The 46 legacy tables were left untouched.
`ledger-v5` serves password accounts, and `ledger-demo` serves the reviewed
DE Musterfirma guest demo.

Direct sign-in, book creation, draft saves and sign-in again were verified
for DE, GB, IE and MT. NZ cloud books remain blocked. Separate desktop checks
verified editing, reopening and restoring a field in the DE guest book and
submitting a synthetic deletion request that blocked further account access.
See [four-country qualification](../../docs/four-country-r1.md) for the later
live posting, reopening and supervised erasure checks.

The public `--r1` build is for disposable accounts and synthetic data only.
R1 has no production, legal or accounting approval. Every new R1 book uses
the current native schema with complete typed tables and no migration history.

## Storage and one compact save

- One private Appwrite database, not one database or collection set per user.
  The generated schema is derived from the actual native `ledger.orion`:
  current v11 source has 41 native persistent typed business tables (425 native
  fields), plus immutable revisions, seed intents and authenticated identity/book
  registry. Every table is server-only with row security and no table/row
  permissions; indexed book+seed+native ID and unique stable order. No floating
  representation for minor-unit int64 values.
- Each authenticated account gets a server-issued immutable generation bound to
  the verified Appwrite account creation identity; a reused account ID cannot
  regain old books. Book identifiers are random, independent of email or UID.
  Owner-only membership is verified every operation; account deletion,
  membership changes and transfer are **not enabled** by this prototype.
- Fresh approved seed uses deterministic private generation and one immutable
  seed intent per book; exact same token+approved normalized SHA may resume.
  A concurrent different token cannot attach to an abandoned seed. Ordinary
  new book may contain genuinely empty/master setup; arbitrary historical seed
  is explicitly rejected. The internal Romashka demo must be independently
  materialized using the actual native engine; an authorized server-side
  reviewed canonical digest (or no seed approval) is configured, not supplied
  in an untrusted request. Private staged typed rows are bulk-created in
  <=50-row batches, exact generation contents/order verified, and first
  immutable revision selects the generation; no visible partial book.
- Native transport sends one compact authenticated edit RPC. Example:
  `{"o":"save","b":"<opaque book>","r":1,"t":"edit-token","p":[["counterparties",1,"u",{"name":"New name"}]]}`.
  Only changed field values and stable identities are sent; no full row,
  table, segment, manifest, status/missing preflight or unchanged rows. Created
  row patches use generated **explicit typed-default presence ordinals** to
  avoid repeatedly shipping empty strings, zeros and false fields. The
  generated-schema digest binds ordinals; server restores exact field presence;
  absent/null differs from present zero/default. No ad hoc tax/default rules.
- Trusted server validates exact types, permissions, native field/version
  membership, prior references and protected audit structure. It stages only
  touched typed rows plus a deterministic unique immutable revision slot
  N+1 in the **same Appwrite transaction**. Revision contains authenticated actor
  generation, exact request fingerprint/token receipt and reversible changed
  before/after fields. No mutable head row, no upsert, no client privileged
  actions. Disjoint competing writers share revision-slot CAS; one wins, the
  other leaves all rows untouched. Exact lost commit acknowledgment reuses the
  same token and receipt. Unconfirmed stays unresolved; never auto-rebase,
  create a new token or rollback unknown committing transaction.
- Indexed reads fence latest immutable head before and after the current-row
  read, TTL0 and bounded pagination. If revision changes, reject/reopen rather
  than return mixed current rows. In-memory native XML serializes exact typed
  fields, stable order and the full current root. No cloud migration reader,
  schema projection or table-presence patch is supported. Native schema
  metadata retains source field generation annotations for the accounting
  engine; cloud storage availability is **not** workflow/compliance qualification.

## Honest scope

Ordinary supplier/catalog edits and a complete new exact-money captured
ordinary document post are tested. Existing ordinary draft posting validates
the complete indexed prior source group plus the proposed changes, including
untouched lines. A prior posting revision, provisional journal, payroll,
asset or bank allocation group is rejected; the bounded group read never
loads the entire book. Portable structural tests cover omission and mutation
of previously saved source lines. Fresh live R1 service books also passed draft-to-post
checks for DE, GB, IE and MT. New invoice transactions must reconcile each
line, document gross and total journal in minor units. Booking dates must
match, and debit and credit accounts must differ. Arbitrary raw GL append, changed/missing
captured rows, account transfers, deletion outside the narrow ordinary draft workflow, stock/import writes, bank
allocations, original archive creation, correction/reversal, period close and
unsupported native transitions fail closed. Existing immutable data in the
approved fresh sample remains protected. The server verifies structural
header/source line/GL capture correspondence and period locks but does not
duplicate country-specific posting/tax business logic. Native accounting
engine remains authoritative; approved demo/empty seed is not a general
migration/import or hostile-client statutory assurance claim.

Ordinary exact never-posted service draft line removal and complete draft
deletion are additionally qualified against the isolated current-v11 native
provider mock, including reviewed Musterfirma with unrelated historical
postings. Other deletion remains unsupported. See [draft deletion scope,
exact native UI witness and bounded reference reads](../../docs/cloud-draft-deletion.md).
Neither release gate nor live provider was changed.

The local preview enforces <=99 data ops plus one revision in an atomic
transaction; over-limit saves stop with no partial write. Initial seed bulk
stages outside publication because Free plan supports 100 operations per
transaction and 100 rows per bulk request; actual limits and runtime body
sizes must be verified. Larger cold opens use bounded current-row page reads after an exact native root
+ table-count manifest. Each private table page fences the immutable current
revision before and after the read, checks stable native ordinal and scoped
cursor, and the Lua client exposes no book until all counts and ordered IDs
are assembled. Concurrent edits force an explicit reopen, never mixed revisions
or a second writable active store. Tested with forced 8-row pages on existing
Romashka only; real provider performance remains unqualified. Appwrite schema capacity
and one shared database plan are not inferred from mocks.

## Offline commands and exact evidence

    python3 -B apps/ledger/appwrite/normalized/schema.py --verify
    python3 -B apps/ledger/tests/appwrite_normalized_schema_test.py
    python3 -B apps/ledger/tests/appwrite_identity_test.py
    python3 -B apps/ledger/tests/appwrite_normalized_test.py
    python3 -B apps/ledger/appwrite/normalized/package_function.py /tmp/new-ledger-normalized-dry-package
    python3 -B apps/ledger/appwrite/normalized/provision_plan.py --project qualification-offline --database ledger-normalized-test --r1

Both commands run offline. The plan above includes all 47 prefixed tables
and assumes a fresh database. Omit `--r1` to inspect the legacy schema.
The package command defaults to legacy. For R1 select
`package_function.py --r1-role accounts` or `--r1-role demo`. The demo role
requires the reviewed German snapshot and digest.

The legacy schema spec with identity and seed intent is 46 tables, 574 columns,
109 indexes (seven scoped affected-document group indexes and eleven fresh draft reverse-reference indexes); max estimated native inline row 14,996 bytes. Fresh revision metadata pins the canonical generated schema contract; no earlier book is opened with this new contract. Verify all columns,
available unique indexes, server-only ACL, DB direct-user access disabled if
supported, regional endpoint/identity, actual staged transaction operation
counts, HTTP limits/quotas and isolated capacity before any provisioning.
The legacy isolated Function hard gate is `LEDGER_V5_PREVIEW_ENABLED=isolated-qualification-only`
and a separately verified `LEDGER_V5_ISOLATED_DATABASE=ledger-normalized-...`;
`LEDGER_V5_REVIEWED_SEED_SHA` is a pinned independently reviewed normalized
sample digest. Authenticated execute only, no anonymous or public direct
table access; JWT-only Account.get validation then separate dynamic server
key with only necessary permitted scopes for isolated rows/transactions.
Explicitly qualify storage quota/rate limits, pending seed and transaction
expiry, read/retry, concurrent disable/deletion before any release.

Independent native Romashka generation9 mock: 192 typed rows before append,
16 documents,58 GL entries, debit=credit 703,666,400 minor RUB. One supplier
field edit one client RPC 149-byte Function envelope (138 args,36B value);
actual native purchase append compressed 3,076-byte envelope, 8 exact new rows
versus prior v2 149,175 request-body bytes/168 calls. Function+Registry+Tables
fake witness supplier one JWT +5 GET/2 POST/1 PATCH, 1,774B server request,
2,633B response; purchase one JWT +13 GET/2 POST/1 PATCH, 15,152B server
requests, 2,066B response. Exact 17 docs/60 GL entries,
debit=credit 703,739,600 after append and fresh native reopens.
Stale concurrent writer, failed atomic commit, exact lost acknowledgment retry,
no-op, over-limit, owner isolation and legacy version refusal were exercised.
These are in-process native/fake HTTP results, **not real Appwrite latency,
cost or deployment approval**.

Official sources: [TablesDB transactions](https://appwrite.io/docs/products/databases/tablesdb/transactions),
[bulk](https://appwrite.io/docs/products/databases/tablesdb/bulk-operations),
[Functions JWT/dynamic key](https://appwrite.io/docs/products/functions/develop),
[pagination](https://appwrite.io/docs/products/databases/tablesdb/pagination),
[table/index schema](https://appwrite.io/docs/products/databases/tablesdb/tables).

## Native application integration and explicit gate

The staged Ledger app includes only the v5 client and generated canonical
schema, copied from this directory. The old manifest provider, schemas and
live CLI entrypoints have been removed. `cloud_native.c` uses fixed regional HTTPS
and an explicit public project identifier from the packaged
`appwrite-v5.json`. The development configuration leaves actions disabled.
Public staging applies the R1 routes and action gates with `--r1`.
No app API key, direct
TablesDB access, disk cookie jar or local fallback. When a separately approved
build enables it, the account session invokes authenticated synchronous
Function execution, verifies its acknowledged response, retains an exact
pending save token and checks the revision before exposing native XML.
The cloud uses the full current native typed book schema without older-root migration or projection.
An explicit create opens an empty native book, then confirms its first
publication; Open never creates. Configuration-prefixed book names isolate
same-named companies across jurisdictions. Only explicit QA builds include
the local fixture provider.

A reviewed example is optional **server-owned** isolated QA data. Supply the
already independently approved materialized synthetic native fixture,
its reviewed profile and exact digest to the dry package builder; arbitrary caller history is not
approved. This command only creates a new local package directory:

    python3 -B apps/ledger/appwrite/normalized/package_function.py /tmp/ledger-v5-example-package       --reviewed-profile de-2026 --reviewed-example /path/to/approved-synthetic-native.xml       --reviewed-digest <independently-reviewed-normalized-digest>

For legacy isolated qualification, exactly one server environment profile
`LEDGER_V5_REVIEWED_EXAMPLE_CONFIG` (ru-2026 internal or de-2026 synthetic) and
its independently approved exact digest must be set; package receipt includes the
reviewed profile, actual organization name and exact digest for configured picker.
Unapproved, absent or
changed fixture fails closed. Commercial builds exclude the internal RU
profile. The example is seeded before open without re-posting immutable
native accounting records. Other country examples are not yet reviewed.
Cloud import, regulated archive mutations and other unqualified writes are
not silently offered as supported.

Portable app seam check uses actual app Lua module, actual Function and fake
TablesDB endpoint: four eligible profile-specific empty books and NZ offshore refusal, separately scoped
same-name reopen, approved canonical example, lost response exact retry,
changed pending refusal and zero-RPC no-op. No network:

    python3 -B apps/ledger/tests/appwrite_v5_app_test.py

Live synthetic verification and production approval are separate.

## Legacy owner-internal QA gate

The separately provisioned owner database is restricted to the exact public
Frankfurt endpoint, owner project identifier and `ledger-normalized-v5` DB.
It cannot be selected through the isolated qualification gate. For an
independently authorized disposable-account test only, set:

- `LEDGER_V5_OWNER_QA_ENABLED=owner-internal-qa-only`
- `LEDGER_V5_OWNER_QA_DATABASE=ledger-normalized-v5`
- `LEDGER_V5_OWNER_QA_USERS`: comma-delimited exact verified disposable user
  identifiers, one to eight distinct IDs. No wildcard or user-supplied value.

The actual Function execute ACL must additionally be restricted to these
same synthetic users (no `users`, guest or public execute while in owner
QA); authenticate each request with the independently verified Appwrite JWT.
Keep database direct-user access disabled and dynamic server key scopes
restricted to required rows read/write. Missing, mismatched or simultaneous
isolated/owner gates fail before provider calls. These settings apply to
legacy deployments only. The R1 public configuration uses the DE example. Clear owner QA variables and revoke disposable execute access
when qualification ends. Account lifecycle/deletion, export/retention,
commercial country workflows and final public activation remain separate gates.

## Legacy owner-internal editable demo

Owner-internal QA may explicitly designate a subset of the existing exact
synthetic execute allowlist in `LEDGER_V5_OWNER_QA_DEMO_USERS` (comma-delimited
verified account IDs). These accounts, including an independently verified
preapproved anonymous identity, may call ONLY `demo_open`, `demo_page` and
`demo_save`. Ordinary account/book/create/import/export operations are not
accepted for demo principals. Ordinary users cannot guess or claim the
reserved per-principal demo book namespace. No caller-supplied book name or
seed digest; the server uses one packaged reviewed fresh current-v11 sample,
one deterministic seed intent and one private editable sandbox per account
generation. Exact retry and reopen preserve that book, no new copy each click.

Each demo admits read/write requests for one hour from verified account
creation; at most 512 native rows, 32 committed revisions and 32 data ops in
one atomic edit, with a durable one-second save interval using the previous
authenticated Appwrite revision creation time. Expiry is rechecked before
private stage and final commit request; if a pending transaction crosses the
deadline it rolls back only known pending work. An already-started final
commit may acknowledge within the bounded Function deadline; no new commit
request after expiry. Same-token receipt recovery does not duplicate rows or
spend a subsequent revision. Expired account cannot open/read/edit again.

`demo_cleanup.py` is an operator-only read-only inventory helper, not a
Function entrypoint or packaged client capability. It requires independently
approved expired demo identities and a six-minute grace after expiry, lists
only their exact reserved book, immutable seed intent, revision receipts and
native row IDs including partially staged generation, and preserves any
ordinary book/account ownership. Operator must revoke disposable sessions
and restrict/remove execute access, separately authorize exact deletion and
verify zero scoped records. The owner allowlist applies to legacy internal
tests. R1 uses the dedicated anonymous Function and cleanup path below.

## One-click anonymous demo (reviewed synthetic sample, not a normal book)

Native Appwrite anonymous auth runs in the background without any human sign-in,
email/password, or embedded credentials. R1 routes guest sessions to the
dedicated `ledger-demo` Function and password accounts to `ledger-v5`.
The `ru-2026` Romashka fixture remains internal. R1 admits the reviewed
`de-2026` Musterfirma GmbH (DEMO) sample. The public package lists four country
profiles (DE, GB, IE and MT). The demo picker shows only the deployment-configured profile and
its exact reviewed organization display name (`reviewed_example` and
`reviewed_example_name` in the packaged app service config) if the dedicated
demo gate is enabled; never enumerate local sample XML as available online.

The R1 demo Function is bound to the exact project, regional endpoint,
R1 table set, approved DE profile and current-v11 fixture digest.
`LEDGER_V5_PUBLIC_DEMO_ENABLED=anonymous-demo-only` and
`LEDGER_V5_PUBLIC_DEMO_DATABASE=ledger-normalized-v5` select the legacy demo gate.
Execute ACL authenticated users (including anonymous sessions), never any or
unauthenticated guests. Verify JWT Account.get AND current session provider
anonymous, exact user ID, blank email/phone; only demo_open/page/save; registered
accounts and ordinary book actions deny before privileged row I/O. No users
admin scope on public Function, no local/old cloud fallback.

Additional server-private demo_slots table has unique identity and eight
fixed immutable row IDs, providing an atomic global admission bound. Exact
retry reuses the same guest generation. A slot binds the exact immutable
reviewed profile and source digest, and forbids reassigning an anonymous
identity to another profile/sample. The fixed reserved book name is the same
for both profiles; its registry and receipt metadata must match the
deployment-selected profile. The ninth gets 429. Slots occupy
until complete expired cleanup. One hour from verified account creation,
512-row / 32-revision / 32-operation save caps, one-second committed-save
throttle. Direct Appwrite anonymous auth (https://appwrite.io/docs/products/auth/anonymous)
uses platform rate limits; raw unadmitted anonymous account creation and
Function invocation quotas are separate from Ledger admitted-book bound.
Monitor those limits before commercial enablement.

Operator-only expiry cleanup: run exactly one serialized worker, no concurrent
workers on different hosts. Set a restricted admin key in environment
LEDGER_DEMO_CLEANUP_API_KEY and exact project confirmation in
LEDGER_DEMO_CLEANUP_PROJECT; use a private persistent lock file. Dry run:

    python3 -B apps/ledger/appwrite/normalized/cleanup_public_demo.py --r1 --lock-file /private/ledger-demo-cleanup.lock

Omitting `--r1` selects the legacy tables. Add `--apply-expired` only with authorized scheduled expiry cleanup. It checks
slot/generation, one-hour expiry + six-minute pending-transaction grace,
exact reserved demo book/seed/row/revision identity, ordinary-book absence,
current blank email/phone/password, no OAuth identities/passkeys/memberships,
only anonymous sessions. Converted/reused/inconsistent records fail closed.
Revoke disposable sessions, delete exact staged/current rows, immutable
receipts, seed intent/book/generation, verify account again before deleting,
then free slot last. Lost ACK/partial failure resumes from remaining rows.
Dry-run prints aggregate counts only. No public RPC invokes cleanup. Operator
requires rows read/write and user/session read/write; verify provider API
response/scopes before scheduling. Does not delete unadmitted anonymous
identities or unrelated users. Keep Function disabled on persistent cleanup
failure or exhausted capacity.

Qualification requires actual anonymous session/provider, exact canonical
192-row internal RU or 146-row DE native sample, editable same guest reopen, cross-guest denial,
registered account rejection, no public direct tables, rate/expiry/cap and
cleanup verification. No normal accounting release follows from a working demo.


## New Zealand record storage eligibility (2026-12-26 review)

[Inland Revenue record keeping](https://www.ird.govt.nz/managing-my-tax/record-keeping)
states that offshore electronic records require approval of either the
taxpayer or cloud provider. The
[approved provider list](https://www.taxtechnical.ird.govt.nz/general-articles/third-party-providers-approved-to-store-taxpayer-electronic-records-offshore)
does not identify Ledger or Appwrite; no applicable individual authorization
has been independently verified. Therefore normal NZ profile storage is
unavailable in the Frankfurt-only provider, not a claim that offshore storage
is categorically unlawful. No local or other region is assumed to qualify.
An independently reviewed approval, exact provider/region and effective
scope (including taxpayer identity where appropriate) is needed before
enabling. Other countries are not thereby certified commercially ready.

The required immutable `books.profile` is validated at creation against the
canonical name prefix (the reserved reviewed RU demo has a fixed profile)
and native organization country. Exactly one own organization is required as
the native configuration declares; country removal/reassignment and additional
own organizations are refused. Other detail edits and foreign counterparties remain allowed. The profile is
also bound to immutable revision metadata, verified against registry identity
on open, page, and save/retry. Direct unsupported NZ ordinary RPC returns
`storage_authorization_unverified` before registry registration or staging;
opaque keys are resolved and the same policy checked before protected
reads/writes. Native export/open is not an alternate authorization route;
future account-wide export must enforce the same server profile gate.
NZ configuration visibility and the reviewed synthetic RU demo are
unchanged. This is a conservative provider gate, not evidence that a
user-entered country proves a taxpayer's actual legal domicile.

R1 applies the NZ guard through its isolated table set and keeps the
legacy deployment separate.

### Reviewed German demo (R1 synthetic test)

The authored test fixture `apps/ledger/tests/fixtures/de-reviewed-demo.xml`
is a sanitized synthetic Musterfirma goods/payroll scenario, not an actual
company or taxpayer. Native current-v11 re-post materializes nine posted
documents plus one existing draft, 48 GL entries and nine immutable posting
revision captures with 48 matching revision entries. Independent Decimal
sum and native report agree on debit=credit **EUR 73,208.49**, 146 native typed
rows. No issued or received legal originals/chunks and no real-looking
tax ID, bank/payment account, phone, person or address fields. The accounting
example uses existing legacy sample movement arithmetic, not proof of
current German e-invoice issuance, payroll or filing compliance.

The actual native app C/Lua offline provider test materializes this source,
captures independent typed JSON and independently parses the native XML in
the package builder with the exact reviewed profile/digest. It then tests
both RU and DE anonymous online-only mock transports: verified session
identity, exact native reopen and edit, cross-guest/ordinary-route rejection,
stale/rate/expired refusal, no local fallback, wrong profile/digest before
admission, eight-slot cap and expired cleanup. The emitted time-dependent
native snapshot is pinned for each explicit reviewed package; a different
digest is never automatically admitted.

The R1 demo Function pins the reviewed profile and digest to its
isolated tables. Use the R1 cleanup operator switch for those slots.

### Native demo checks

After building `build/bin/test_ledger_cloud_startup_test`, run
`python3 -B apps/ledger/tests/review_demo_desktop.py --lang de --guest-profile de-2026 --dark` to
check login, registration and demo confirmation in a temporary stage.
This route cancels before any network call. Use `--proof DIR` to save captures.

For an approved live check, stage a separate copy of the QA driver with
its libraries and the R1 share directory so the driver uses the staged
project, Function IDs and reviewed DE sample configuration. The client
needs no API key. Use `--guest-profile ru-2026` only with the legacy
internal stage. For R1, run

    python3 -B apps/ledger/tests/review_demo_desktop.py --guest --guest-profile de-2026 --app /path/to/qa/bin/test_ledger_cloud_startup_test --verify-guest-save

The test starts a new anonymous session through the welcome screen, edits
one counterparty, reopens the same demo, restores the name and reopens it
again. Both reads must match the expected name and the 146-row sample with
10 documents and 48 entries. Omitting `--verify-guest-save` checks opening
only. Either live route consumes one slot until the expired guest is cleaned
up by the operator.
