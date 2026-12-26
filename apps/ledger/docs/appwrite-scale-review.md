# Appwrite request-amplification incident (2026-12-26)

**Historical diagnosis, not an active provider design or compatibility promise.**
The retired v2 provider on `9b669af0` amplified writes by resending all rows
of affected tables. The current provider uses normalized V5 typed rows and the
exact current native v11 envelope; historic V2/V3/V4 cloud data formats,
legacy projections, local editable books, and old provider scripts are not
supported or shipped. See [the current normalized architecture](../appwrite/normalized/README.md).

## Observed historical baseline

The historical mock executed the then-shipping Lua provider with deterministic
fake HTTP, typed synthetic rows, and a mock XML object boundary. Its invoice
fixture used six associated financial rows per invoice: document, line, two GL
entries, posting revision and revision line. It checked exact int64 totals,
owner permissions, unchanged save and reopen of the appended invoice. It did
not certify tax eligibility or measure a live network. No production data,
credentials, or paid resources were used.

| Historical workload | Old v2 initial save | Old v2 cold open | Old v2 no-op | Old v2 append one invoice |
|---|---:|---:|---:|---:|
| 100 invoices | 602 POST | 32 GET + 2 auth POST | 1 GET | 607 POST |
| 10,000 invoices | 60,002 POST + 1 GET | 2,505 GET + 2 auth POST | 1 GET | 60,007 POST + 1 GET |

The 10,000-invoice mock completed in 50.456 seconds of local CPU/mock time.
A single appended invoice rewrote 60,006 financial rows and created one
revision; the 60,007 POSTs alone would require roughly 600 seconds at 10 ms per
sequential request. This is the diagnosed application bug, not an Appwrite
platform defect. A large native accounting stress run or small cloud smoke was
not evidence of acceptable cloud scalability.

The historical reproducer remains available only in the exact diagnostic commit
[`95d484938e78f828d164fe3deb127c9216d65da1`](https://github.com/corepunch/orion-ui/commit/95d484938e78f828d164fe3deb127c9216d65da1).
It is not a current test entrypoint. No large fabricated invoice dataset is
required for the routine current-provider regression.

## Current resolution and qualification boundaries

The segmented V4 prototype was superseded by V5's direct typed current rows,
compact changed-field patches, and immutable next-revision receipt published
in the same bounded atomic transaction. The native/provider boundary remains
shared; the authenticated client never receives the server key. The server
verifies identity from Appwrite, derives ownership, uses server-only table/row
ACLs, rejects stale revisions, and replays only the exact idempotent request.
Cold/paged readback is revision-fenced and verified before exposing native XML.
Current cloud books accept the exact complete native v11 envelope, without
migration history or legacy projection.

Independent native **mock** witness in #461 used the existing canonical ООО
Ромашка fixture (16 documents, 58 GL entries, debit and credit turnover both
703,666,400 minor RUB). A supplier name edit was 164 bytes of Function JSON,
229 bytes of actual outer execution request body, one RPC; a new native draft
and subsequent native posting were 1,317 and 2,409 outer body bytes respectively,
one RPC each. No-op sends no RPC. Exact typed native readback, dirty-state
retention on failure, stale rejection, exact lost-ACK retry and transaction
rollback were exercised. Earlier 10k counts and current canonical counts are
different workload/representation stages; they are not a live scalability or
wall-clock comparison.

The current native qualification can be run on the checked-in sample using
`make ledger-check` (see the Makefile and current provider test documentation).
Archive ownership, corrections, bank allocations and other workflow gates are
explicitly separate from the ability to encode current v11 rows. Structural
validation is not a legal/accounting certification or commercial readiness.
Neither historical mocks nor current native mocks establish live quotas,
concurrent network throughput, actual provider pricing, or production storage
retention. Real cloud rollout requires narrowly scoped provider qualification,
account lifecycle/retention, and verified supported workflows.

## Official Appwrite architecture references

- [Rows and table permission model](https://appwrite.io/docs/products/databases/tablesdb/permissions)
- [Bulk operations (server SDK only)](https://appwrite.io/docs/products/databases/tablesdb/bulk-operations)
- [Transactions, operation limits, and conflicts](https://appwrite.io/docs/products/databases/tablesdb/transactions)
- [Cursor pagination and count optimization](https://appwrite.io/docs/products/databases/tablesdb/pagination)
- [Indexes and TablesDB](https://appwrite.io/docs/products/databases/tablesdb/tables)

Platform documentation is not evidence of the deployed project's particular API
capabilities or resource limits.
