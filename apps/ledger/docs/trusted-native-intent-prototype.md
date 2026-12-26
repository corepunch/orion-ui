# Trusted native accounting intents: bounded NZ proof, not a cloud release

The public Appwrite v5 Function continues to reject new regulated archival
and correction writes. This isolated prototype introduces no dispatch verb,
provider permission, UI action, deployment or new database schema. Ordinary
ledger-run builds reject the prototype mode; it is compiled explicitly
for test use.

## Demonstrated calculation/publication boundary

The synthetic NZ v11 book passes three fixed intents:

1. Post one ordinary exact domestic service draft with the existing native
   recalculation and posting functions.
2. Issue the actual native taxable-supply original using its configured form.
3. Process the explicit wholly unpaid full cancellation through the existing
   native correction code, retaining both original bytes and the distinct
   inverse and correction archive.

The test-only authenticated server harness reads a complete, revision-fenced,
strictly bounded synthetic book through normalized typed Store. It accepts
only an operation, the source native ID and (where appropriate) actual event,
reason and confirmation; no GL, XML, executable, paths, or arbitrary script
from a caller. The test clock is injected to exercise future synthetic 2027
examples; the native record timestamp is the test execution timestamp, not
evidence of an actual 2027 legal issue.

The harness materializes a private temporary directory, invokes the same
C/Lua accounting implementation with server-selected configuration and actor,
parses the resulting typed graph, restricts changed and added rows by intent,
and removes the transient directory. This is a calculation input/output
buffer, not a second retained writable book or offline provider. All authoritative
rows remain in Appwrite's typed model. The real normalized Tables transaction
adapter is exercised with a synthetic REST transport; no actual Appwrite
request or user financial record is used.

The source is NZD 1250.00 net + 187.50 GST = 1437.50. Native capture and archive
identify the verified synthetic actor. The original issue and correction
produce exact separately hashed byte arrays. A linked inverse, captured
posting, archive and archive chunks are published in one revision-fenced
transaction; the immutable revision receipt shares that transaction. Test
results: post r2, issue r3, credit r4; the latter takes 10 operations including
receipt and about 18 KiB encoded operations. A lost commit reply returns the
exact receipt, including retry on another test civil date. A partial staged
transaction, wrong owner, stale revision, wrong event date, arbitrary caller
GL and changed duplicate request all fail closed.

## Production prerequisites (not established by the prototype)

- Use a server-only trusted native executable from a pinned, independently
  tested binary/configuration/template revision; sandbox the subprocess,
  bound resource use/time, make packaged resources read-only and use
  private restricted temporary storage cleaned on all exits. Do not expose
  the test CLI's path/actor options to the Function request. Bind actor only
  from verified account ownership; validate all operator attestations, the
  actual civil event date in the applicable jurisdiction and reviewed policy.
- Replace this bounded complete-synthetic-book materialization with a
  consistent, bounded authoritative posting graph. Exact closure includes:
  source document and current lines/entries, complete latest native posting
  revision and captured lines/entries, its immutable original plus all chunks,
  counterparties/items/organization and necessary effective policy, period
  locks, all matching reversal and historical allocated-payment evidence, and
  any other same-party settlement evidence required by the native engine.
  Include authoritative ID/sequence high-water numbers from all existing rows
  (do not reuse IDs/issue numbers because omitted rows are invisible). If
  completeness cannot be proved or the read revision changes, refuse rather
  than treat a partial graph as a complete book.
- Existing native identity/order indexes are insufficient for efficient cloud
  graph discovery. Verify and provision book+seed scoped indexes for
  posting capture revision_id, archive document_id and original_id
  chunks (ordered ordinal/ID), reversal original_id and reversal_id,
  historical allocated-payment invoice_id, relevant settlement party/account
  and legal issue series/number. The production design must establish
  uniqueness via transactional revision serialization and dedicated constraints;
  no client-owned number reservation.
- Before publication validate the native result is an allowed, complete
  append-only archival/inverse graph, exact old rows unmodified; source
  original has verified chunk length and SHA-256, native captured evidence
  corresponds to actual original and inverse, and all ownership/identity links
  are in the same revision. Recheck ordinary posting against existing Store
  structural validation. Publish all rows and one receipt in one transaction
  against immutable book head and request fingerprint; retain exact receipt
  across timeout/retry, and never retry with a changed request under the same token.
- Enforce existing 99 data operations plus one receipt; each archive chunk is
  at most 1,533 decoded bytes (2,044 base64 characters). The actual operation
  body/receipt must remain below qualified byte limits; reject rather than
  partially save when too large. A native 1 MiB archive ceiling is not a
  cloud transaction allowance. The test limits materialized snapshot and
  delta to 128 KiB and at most 256 source rows; no production-sized book
  acceptance is implied. Separate unpublished staging would require an
  explicitly verified protocol, not the current prototype.
- Integrate the authenticated, dedicated intent RPC and native app route only
  after fail-closed synthetic tests through the actual packaged server and
  verified isolated provider tests. Repeat country-specific legal workflows
  on the same architecture; no automatic extension of this NZ proof to DE,
  GB, IE, MT or refunds, paid invoices, partial reductions, filing or delivery.

## Reproduce privately

In a fresh isolated build tree (do not reuse a release build binary):

    make -j2 OPT='-O2 -DLEDGER_TRUSTED_INTENT_PROTOTYPE' share build/bin/ledger-run
    python3 -B apps/ledger/tests/trusted_native_intent_prototype_test.py --runner build/bin/ledger-run

The mode is not included in a standard application build. The test-only
Python harness intentionally has no Function endpoint or hosted credentials.
