# Exact cloud draft editing and deletion
Release issue [#371](https://github.com/corepunch/orion-ui/issues/371), isolated current v11 Function and native tests; no production enablement, real books, owner schema change, migration or editable offline store.

## User workflow
In a selected ordinary service invoice draft, select a line, click **Delete**, confirm, **Write**, and reopen. Only that line and updated exact draft totals are saved. In the Document Journal select the draft, click **Delete Document**, and explicitly confirm; the complete draft and its lines disappear. The native journal previously called a nonexistent model method, producing a Lua traceback; it now deletes the actual selected row and reports a human-readable refusal, not a stack trace. Posted rows are refused before confirmation. Saving commits the cloud book through the normal provider, no new local fallback.

## Exact policy
- DE type 2 service sale and type 16 consultancy purchase; GB/IE/NZ/MT types 1/2 for ordinary reviewed service kinds. Both prior and retained draft must have exact integer representation, ordinary tax scheme, qualifying service kind/master items, valid date, no foreign currency, linked bank/payment/warehouse/advance/correction/import, shipment or goods/traceability fields and no discount terms. GB `gb_once_sent` attests an already delivered external invoice and is intentionally excluded. NZ ordinary storage remains blocked by its independent IRD policy. RU legacy is not granted this operation.
- Deletion of a line is scoped to its exact committed parent and the aggregate of remaining exact line values; amount + tax = total in the native exact money representation and displayed doubles agree. Whole-draft deletion requires all source lines gone, in the same transaction. No posting, other document/master mutation, history/audit/attachment deletion or partial orphaned group in the same request. Prior and revised date/type must agree; closed date refused. No arbitrary journal/delete or statutory cancellation/credit workflow.
- Fresh generated schema adds 11 private-prefix reverse-reference indexes (corrections, journal source and retained line IDs, stock, reversal original/reverse, issued/supplier originals, import document/source links and revision-bank invoice). Existing indexes cover direct document/source groups, posting revisions, asset, payroll and current bank allocations. Each nonempty referenced table is queried for the exact target ID(s) only, at most one matching row; any match refuses the operation. Only affected draft line groups use bounded complete ordered pages with identity/parent and exact total checks. No full unrelated document, journal or capture scans, no whole-book row-count refusal. Server-owned immutable counts prove empty tables absent without network reads. Provider query syntax: [Appwrite TablesDB Queries](https://appwrite.io/docs/products/databases/tablesdb/queries) and [table indexes](https://appwrite.io/docs/products/databases/tablesdb/tables). The subsequent [actual isolated provider witness](issued-original-live-isolated.md) verified all 109 indexes and actual scoped negative query shape; positive reverse-match branch and production latency remain separate gates.
- The unqualified cloud advance workflow historically has a free-text `advance_invoice_refs` field that can name other documents, not an indexed ID. Current reviewed RU/DE seeds contain no nonempty references; the only explicit RU print fixture is local historical form evidence, not a qualified cloud advance workflow. The ordinary reviewed service rules refuse advance references. Fresh server seed and every document save now explicitly reject nonempty advance references; the immutable revision metadata pins the generated canonical schema digest, rejecting old/missing/mismatched book contract before reads or saves. The seed intent fingerprint also binds schema. No earlier-book invariants inferred, no migration, no live schema change. Imported attachment ownership is an external GUID without trusted reverse linkage; existing imported attachments remain a conservative refusal.
- Dry plan: **46 tables, 574 columns, 109 indexes** (+11 only; native field/table counts unchanged). Conservative max new composite key width 650 bytes, below 768-byte limit. Canonical contract SHA-256 `16c87f006e63bc3e3655dc535412864fcc0d1bd89f322eabdf0d121e3a90a78b`; generated JSON SHA-256 `f3272bca2de8e9f2d6705416eb16bd88181a8c6e388456c04e42c9fac4548d91`. This was a dry plan in #479. Subsequent isolated fresh schema qualification is recorded below. Earlier owner schema-pinned deployments are unchanged and must not be pointed at this package; release authorization remains separate.
- Current v11 source pointers remain protected; the server does not trust a caller's "never posted" assertion. Actual draft deletion before/after delta and actor/token/revision receipt commit together with typed rows using unique next-revision CAS. No unrelated mutation or partial stage publishes. A fresh native reopen may reuse a fully removed never-posted draft/line ID/order; only a new revision can create it. Old exact delete token acknowledges its original receipt and cannot apply to the recreated identity; a distinct stale token conflicts. Historical posted IDs/revisions remain protected. No claims of external immutable draft numbering.

## Measured synthetic evidence

Independent GBP fixture: 22.56 + 4.51 tax = 27.07, 10.01 + 2.00 tax = 12.01, combined 39.08; remove second line → 27.07; delete whole draft without touching unrelated posted 27.07. Real native current v11 GB provider, shipping Lua and actual Function against fake TablesDB: create, post unrelated invoice, save two-line draft, fresh authenticated reopens after line and draft deletion, verify never-posted ID reuse at new revision.

Real native independently materialized reviewed Musterfirma (10 documents, 9 posted, 48 GL entries, Dr=Cr EUR 73,208.49) additionally adds an exact new domestic service draft. EUR 22.56 + 4.29 plus EUR 10.01 + 1.90 = 38.76; after line removal EUR 26.85. Complete deletion restores prior document/line counts, all original entries, posting revisions, captured lines/entries, payroll/asset lines unchanged. Native source readback and report verified before/after. Recreated draft ID belongs to a later revision only.

Each deletion uses one compact native execution RPC and three immutable-transaction operations (two typed row mutations plus receipt):
| Current v11 mock | Native inner/outer bytes | TablesDB GET/POST/PATCH | Request/response bytes |
|---|---:|---:|---:|
| GB remove one line | 269/346 | 15/2/1 | 2782/7138 |
| GB remove whole single-line draft | 148/213 | 15/2/1 | 3248/5478 |
| DE Musterfirma remove one line | 270/347 | 15/2/1 | 2793/7168 |
| DE Musterfirma remove whole single-line draft | 150/215 | 15/2/1 | 3257/5496 |

Lengths reflect actual synthetic receipt tokens and current typed rows, not a live Appwrite throughput claim. GB/DE request counts are identical despite DE's unrelated 48 GL and historic captured rows. Earlier draft-scan prototype DE line response 69,713 B is now 7,168 B (−89.7%), with no full-table reference scan. Portable tests exercise all four storage-permitted commercial profiles, exact receipt replay and new-token conflict after ID reuse, partial stage and competing writer, malformed subset/orphan/amount/reference/period/posted/trace/foreign/attached evidence, advance-ref and mismatched schema refusal. A query-only mock simulates 1,001 logical document/GL/captured-line counts without materializing another giant dataset, asserts every reference list uses exact target ID and limit1, and verifies counts unchanged. This witnesses count-independent query shape, not real large-book performance. NZ retains the existing no-ordinary-storage gate.

Reproduce:
- `python3 -IB apps/ledger/tests/appwrite_normalized_test.py` (portable mock)
- `make build/bin/test_ledger_appwrite_romashka_test && python3 -B apps/ledger/tests/appwrite_romashka_app_native.py` (all native mock, incl GB and DE)
- Optional actual Mac offscreen UI: create a fresh synthetic capture with `LEDGER_DRAFT_UI_FIXTURE=/tmp/new-draft-qa.xml python3 -B apps/ledger/tests/appwrite_romashka_app_native.py --draft-delete-only`; then `python3 -B apps/ledger/tests/review_draft_delete_desktop.py --app build/bin/ledger-qa --header build/generated/apps/ledger/ledger.h --fixture /tmp/new-draft-qa.xml --proof /tmp/ledger-draft-ui`. Separate QA binary only; source is a freshly generated current-v11 synthetic fixture. Native actual UI confirms line-delete, Write, reopen, full draft-delete and refusal to delete posted source. Exact retained posted rows unchanged.

## Subsequent actual isolated provider witness

See [actual outgoing-original and indexed draft qualification](issued-original-live-isolated.md).
The fresh 46/574/109 schema and exact indexed GET-only validation passed.
The initial line-delete transaction exposed a real provider stage defect:
Appwrite refused the present empty delete `data` object. #480 omits that
member only. A single corrected same-project deployment and native line
and complete draft deletion passed, including deliberate exact receipt
discard/replay and fresh reopen. All original 509 rows, including retained
outgoing archives and unrelated books, remained byte-identical; only the
new service master and expected four revision receipts remained. Isolated
resources were deleted and verified absent. No owner deployment, positive
indexed reverse-match provider claim, new cloud issuance or production
throughput qualification.
