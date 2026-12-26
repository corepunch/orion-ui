# Trusted native accounting intents: isolated pinned NZ proof, not a cloud release

The public Appwrite v5 Function continues to reject new regulated archival
and correction writes. This test-only prototype adds no dispatch endpoint,
provider permission, UI action, deployment, schema, or retained local book.
Ordinary ledger-run builds reject the prototype mode and result flag before
accessing a book; the binary must be explicitly compiled for this proof.

## Demonstrated calculation/publication boundary

The synthetic current-v11 NZ book passes three fixed intents:

1. Post one reviewed ordinary exact domestic service draft with the existing
   native recalculation and posting functions.
2. Issue actual native taxable-supply original with its configured form.
3. Process explicit wholly unpaid full cancellation through the existing
   native correction code, retaining both original bytes and the distinct
   inverse and correction archive.

Only an operation, source native ID, and for cancellation an actual event
date, documented reason and explicit confirmation are accepted. No GL, XML,
path, executable, arbitrary script, actor or clock is accepted from a caller.
A separate **test server** book grant binds exact book, generation, seed and
jurisdiction. This is not a customer-supplied configuration selector; the
production registry does not currently have a qualified durable profile grant
for these intents. The actor is derived from the verified synthetic account
and owner generation is checked separately. For production, actual server
UTC converts with the jurisdiction's civil timezone, and the day is rechecked
after computation. This initial narrow path only admits same-local-day posting,
issue or cancellation in the reviewed window. The fixture injects explicit
test UTC to exercise January 2027, not a claim of a real 2027 legal issue. Actual
native capture and archive UTC fields are independently checked against the
execution clock interval; they are not forged into the fixture's future day.

## Pinned, confined native execution qualified on the isolated Linux host

The build operator packages the same C/Lua ledger-run binary, its loaded
ELF shared library closure/interpreter, one reviewed jurisdiction and standard
runtime Lua modules, plus needed Orion resources. The manifest hashes every
file, launcher code and host bubblewrap/prlimit executables. The expected
manifest SHA-256 is supplied independently to the worker and rechecked with
the complete file set before **each** calculation. No executable, generated
package, dependency copy or accounting fixture output is committed. A real
deployment must use a pinned, independently built root/operator-owned
read-only runtime image; the test build directory is not such a deployment.

The actual isolated host runs the pinned executable under bubblewrap mount,
user, PID, IPC and UTS namespaces; capabilities dropped, future user
namespaces disabled, no host directory mounted writable, and no shell,
provider credentials, or inherited extra descriptors. The package is mounted
read-only; the sole writable work filesystem is a 1 MiB private tmpfs.
Anonymous supervisor-owned descriptors carry at most 128 KiB native input and
result; the temporary book and backup exist only inside the namespace.
A default-deny seccomp allowlist blocks network sockets (including UNIX),
child-process creation, mount, ptrace, and other nonrequired calls. The initial
exec is permitted to start the pinned worker, but no external executable
is mounted. The outer supervisor uses CPU 8 s, wall 15 s, address space
256 MiB, file 128 KiB, no core, 64 descriptors. The child has no filesystem
access to a host secret sentinel; a separate benign C probe verifies PID1,
no inherited descriptors, readonly pin, TCP/UNIX socket and fork denial, no
shell, actual resource caps, and aggregate tmpfs exhaustion. Tampered and
incorrect pins are refused. No unsandboxed retry or fallback is available.

The isolated host does not support a separate network namespace (bubblewrap
returned NETLINK_ROUTE EPERM) or Landlock (ABI query unavailable). Network
denial in this proof is the **actual seccomp syscall allowlist** with no
inherited network descriptors, not a claim of a usable network namespace.
The confinement and adversarial witness ran on Linux x86-64 only; the actual
Appwrite Function runtime has **not** been shown to allow this execution
environment. If it cannot, use a separately qualified trusted computation
service or refuse, not an unrestricted subprocess inside the Function.

Trusted native startup now refuses a failed or missing country policy,
failed standard/configuration plugin load or any data-directory plugin.
Ordinary Lua behavior is unchanged. An independently repinned but deliberately
invalid synthetic policy proves startup cannot continue with incomplete
policy. The gated worker returns only bounded persisted native XML on an
anonymous output descriptor; it cannot select a destination.

Implementation references: [Bubblewrap official documentation](https://github.com/containers/bubblewrap),
[Linux kernel seccomp documentation](https://docs.kernel.org/userspace-api/seccomp_filter.html),
[libseccomp source/API](https://github.com/seccomp/libseccomp). Actual behavior
above is test evidence, not an assertion that any sandbox tool is secure by
default.

## Indexed complete graph and atomic publication proof

The private harness queries every current-v11 table using existing indexed
(book_key, seed_key, ord) keyset pages, **including declared zero-count
tables**. A short page is not exhaustion: an actual empty page proves the
end, with requested rows capped at remaining count plus one. Count, exact
typed row ID, ordering, private owner/seed identity and unchanged head all
must match. 256 rows and 128 KiB input are strict bounds, assessed before
materialization; oversized/missing/extra rows refuse before native execution.
This closes the earlier proof's blind spot whereby ordinary Store.open skips
declared empty tables; a hidden historical payment under a zero-count
table could otherwise be missed. Ordinary Store.open and the actual provider
remain untouched.

This is a **complete small-book closure only**, not a scalable projection.
All existing IDs and legal sequence candidates are retained; a separate
unrelated draft ID999 proves the resulting correction ID1000. No claim is
made that an omitted history or arbitrary projected subset preserves global
numbering. The native engine remains the sole accounting/tax computation.
Independent structural checks verify exact current/captured posting fields,
original and inverse entries including both sides and exact amounts, capture
line identity and exact money, archive original link, correction reason/event,
complete individually hashed archive chunks and unchanged old protected rows.
The reviewed ordinary-sale customer must agree with the captured receivable
account subaccount; non-bank captures cannot contain bank-only metadata, and
any non-neutral current-only entry field that cannot be represented in the
immutable capture (including imported source and per-side FX/quantity) is
refused. The 25 independently mutated capture, source header, current-only,
date and text probes all refused. A one-cent corruption
of a source capture or current GL is refused without publication. Allowed
append/update sets are scoped by intent; no deletion/reorder or arbitrary
client GL/XML.

The real normalized Tables transaction adapter is exercised with a synthetic
REST transport. Recheck exact owner generation and head before publication;
stage the allowed data rows and one immutable revision receipt atomically
against the unique revision slot. The exact wire body (including revision
receipt and permission envelope) is capped at 128 KiB, at most 99 data
operations plus receipt. This is not a live provider transaction or a
production 1 MiB archive allowance.

Synthetic evidence (NZD 1250.00 net +187.50 GST =1437.50):

| Operation | Revision | Actual transaction operations including receipt | Encoded REST body |
|---|---:|---:|---:|
| Native post | 2 | 8 | 11,731 bytes |
| Original issue | 3 | 4 | 10,106 bytes |
| Linked cancellation | 4 | 10 | 18,276 bytes |

Previous isolated proof: correction 10 operations /18,138 encoded operation
array bytes without this pin/context/envelope; current body includes the
worker digest in the retained receipt. Same initial tiny fixture ordinary
read uses 10 indexed business-row GETs; strict complete closure uses 46
(the deliberate price of verifying every table, not a normal read regression).
Actual mock request count: post 69 RPCs, cancellation 66 including lost
commit reply, fresh exact receipt retry 5 with no writes, even after the
civil-day rollover. Two competing issue intents result in one commit and one
conflict. A partial staged transaction, wrong/recreated owner, unbound/wrong
profile, stale revision, wrong event date, crossed midnight, changed duplicate
token, forged caller GL/clock/actor, hidden zero-count payment, missing row,
oversized metadata, or corrupted source capture/GL all refuse. Both commit reply
and first receipt read were dropped; a fresh Store/registry/transport adapter
with only persisted synthetic provider rows resolves the same receipt. This
is a mock durability witness, not a hosted process restart or live Appwrite
transaction.

## Actual Appwrite Cloud benign runtime check, 2026-12-26

This check ran only in a verified, unclaimed disposable Frankfurt Appwrite
Zero project shared with account-fence QA. There was no billing change,
claim, normal Ledger Function, owner project, or financial operation.
The minimal benign probe is separate from the native engine:
13 hashed Linux x86-64 files (5,858,343 bytes), no accounting data or SDK
calls, 2.5 MB compressed, manifest SHA-256
`d7a24acb07bffc6e63cc3005df488218af544b490dba03f63aa7990b76bf3504`.
It reuses the actual #468 benign sandbox witness, compiled seccomp filter,
and pinned bwrap/prlimit runtime libraries. It ignores request input and
returns only a sanitized capability stage and pin. The exact archive
SHA-256 was
`40a47ac2eac20aeeee38bf9381e84b897daef0f655cf1fc50a9eb2b651fe6990`.
The same packaged probe passed locally.

The real provider API returned Python `python-3.12` and an enabled runtime
specification `s-0.5vcpu-512mb` only. Two initial creation requests used that
slug for both build and runtime; they returned HTTP400
`general_argument_invalid` without creating a resource, with the corrected
minimal request reporting:

> Invalid `buildSpecification` param: Specification must be one of: s-2vcpu-2gb

This was **not a paid-tier or provider defect**: the official
[compute documentation](https://appwrite.io/docs/advanced/billing/compute)
and [Functions resource limits](https://appwrite.io/docs/products/functions/functions)
distinguish the Free default build (2 CPU/2 GB) from Free execution
(0.5 CPU/512 MB). The final request used exactly those included defaults,
and succeeded without upgrade, claim or additional paid capacity.

The preflight verified zero existing Functions. Exactly one Function was
created and read back with `enabled=false`, `execute=[]`, `scopes=[]`,
`events=[]`, empty schedule, build `s-2vcpu-2gb`, runtime
`s-0.5vcpu-512mb`. Exact archive deployment
`6b304521bcf910a3f3d4` reached ready and was confirmed active. The sole
administrator-triggered benign execution `6b3045342d0a64d30b41` was
completed HTTP200 after **3.358 s**. Its response was:

```json
{
  "qualified": false,
  "stage": "sandbox_probe_failed",
  "exit": 1,
  "pin": "d7a24acb07bffc6e63cc3005df488218af544b490dba03f63aa7990b76bf3504"
}
```

The Python runtime and exact package pin ran, but the nested confinement
witness did **not** pass. This response does not establish which individual
namespace, mount, syscall or probe assertion caused exit 1. No more detailed
root cause was exposed by the sanitized response, and no retry, alternative
sandbox, weaker execution or native financial operation was attempted.
The exact disposable Function was deleted (HTTP204); subsequent GET404 and
function-list total0 were verified before project cleanup. No commercial
Appwrite runtime qualification is inferred from local Linux passes or
successful hosted build/execution.

Appwrite's [runtime incident response](https://appwrite.io/blog/post/incident-report-sites-functions-runtime-vulnerability)
documents a mandatory security profile and restricted execution identity;
this is not evidence that an extra nested user/mount namespace is allowed.
Its [runtime lifecycle](https://appwrite.io/docs/products/functions/runtimes/lifecycle)
describes maintained images and C++ availability; the
[Functions overview](https://appwrite.io/docs/products/functions) describes
isolated containers. These reinforce the need for the exact actual probe.
[Appwrite Zero](https://appwrite.io/docs/zero) has separate temporary free
limits; no financial operation or production route is enabled.

### Bounded next architecture (design only)

Keep the authenticated Appwrite Function as the owner/ACL, typed-graph and
atomic publication authority. A dedicated **no-Appwrite-scope** computation
service on an independently qualified execution host could receive only
a bounded, authenticated server-generated intent and immutable graph,
execute the same pinned native worker with the actual #468 confinement
(including per-job tmpfs, no writable host mount, default-deny network/
process syscall restrictions and bounded anonymous input/output), and return
a bounded result. The trusted Function would independently verify the
exact graph, worker pin, owner/generation, clock and revision receipt before
publication. The worker must not hold or receive the Function's database/API
key, normal product route, arbitrary script, customer-supplied path, retained
financial replica or broad network access. Separate authenticated transport
does not authorize public exposure of the native executable.

Qualify machine/service identity, replay controls, end-to-end privacy and
retention, resource/cost bounds, concurrency/admission limits and revocation/
commit fencing before a live financial test. Use existing authorized capacity
only if it can enforce the same or stronger policy; no paid host, project,
provider upgrade or deployment is approved by this note. A separately
isolated no-scope Function is a possible design only if its actual per-job
security controls are independently shown equivalent; the observed failed
nested witness is not grounds to drop confinement. If neither route can be
qualified, continue refusing regulated cloud operations.

## Remaining production gates (not established)

- Qualify the exact packaged native worker in the real execution host (or
  independently qualified separate service), operator-owned readonly pins
  including OS image/runtime dependencies, syscall policy and resource
  quotas, authenticated dedicated intent endpoint, real provider atomicity/
  durable receipt, and non-demo verified ownership/profile binding. Actual
  account revocation/cleanup concurrent with publication must be serialized
  on the provider; prepublication owner recheck is not atomic ACL revocation.
  Qualify the provider's civil-day commit/issuance boundary too: rechecking
  just before transaction stage does not prove a delayed remote commit
  cannot cross midnight.
- Large book graph must be an indexed, consistent, bounded authoritative
  closure: source document/current lines/entries, complete latest capture,
  original/all chunks, effective counterparty/items/organization/policy,
  period locks, all matching reversal and historical allocated-payment
  evidence, same-party settlement evidence, and authoritative global native
  IDs/legal issue-series high-water. Add book+seed scoped indexes for
  revision entries/lines by revision_id, archive by document_id/chunks by
  original_id and ordinal, reversal original_id/reversal_id, historical
  allocation invoice_id and relevant settlement account/party. Prove complete
  indexed groups, global allocations, unique sequence and same revision; if
  not, refuse. **No production schema/index changes in this patch.**
- Actual native and real provider tests for each legal country: NZ proof
  narrower than GB/IE/MT/DE, no automatic extension from internal country
  engines. Paid/part-paid invoices, refund, partial reduction, filing,
  delivery and unsupported dates remain gated.
- Native archive chunk max 1,533 decoded bytes (2,044 base64 chars), but cloud
  transaction budget is independently stricter. No partially published
  archive; truly larger issue needs a separately qualified protocol.

## Reproduce privately

In a fresh isolated Linux x86-64 build tree, with bubblewrap, libseccomp and
the usual native build dependencies installed (do not reuse a release binary):

    make -j2 OPT='-O2 -DLEDGER_TRUSTED_INTENT_PROTOTYPE' share build/bin/ledger-run
    # Operator creates a new build output; no user or provider credentials.
    pin=$(python3 -B apps/ledger/tests/trusted_native_worker_qa.py --runner build/bin/ledger-run --output /tmp/ledger-worker-qa-bundle)
    python3 -B apps/ledger/tests/trusted_native_intent_prototype_test.py --bundle /tmp/ledger-worker-qa-bundle --pin "$pin"
    cc -O2 -Wall -Wextra -Werror apps/ledger/tests/fixtures/trusted_worker_sandbox_probe.c -o /tmp/ledger-worker-sandbox-probe
    PYTHONPATH=apps/ledger/tests python3 -B -c 'from trusted_native_worker_qa import Worker, probe; import sys; probe(Worker(sys.argv[1], sys.argv[2]), sys.argv[3])' /tmp/ledger-worker-qa-bundle "$pin" /tmp/ledger-worker-sandbox-probe

Keep production pins independent of package input; the shell variables above
are a private test convenience. The output and probe are disposable build
artifacts only. The test harness has no public Function endpoint and no
hosted credentials.
