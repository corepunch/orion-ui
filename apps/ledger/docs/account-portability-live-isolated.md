# Actual isolated Appwrite account archive qualification

**Qualification only, not a product rollout.** On 2026-12-27 the native account
archive preview in #475 (`d689f846e6344bdb7157c8299cf44f89591e818a`,
`253c9ce53763738a05e7a368aed3d269e0a31da1`) was exercised against the actual
Frankfurt Appwrite Cloud service in one separately disposable, unclaimed,
no-charge Zero project. The shipping owner project, public demo, normal
cloud capability and account archive capability were not changed or enabled.
No production accounts, data, payment or billing action were involved.

## Exact environment and isolation

- Fresh private CLI 29.0.1 environment, separate from the owner's CLI; create-only
  canonical normalized model, one database **disabled for direct clients**,
  46 tables, 574 columns, 98 indexes. Independently fetched metadata from every
  table and checked exact key/type/required/size and index columns/order, all
  available, row security enabled, table permissions empty.
- One dedicated Function, authenticated `users` execution only, scopes
  `rows.read` and `rows.write` (the latter needed for reviewed seed; archive
  itself is read-only). Five exact isolated preview variables, no owner/public
  flags, no event or schedule. Included Python 3.12 runtime 0.5 CPU/512 MB and
  build 2 CPU/2 GB. Build ready in 14s. Downloaded deployed source matched all
  12 exact approved package file hashes; archive package SHA-256
  `d153158ec3e9d9e7b86c40458e1333eb83c1094b19938864c7529de848b0d5db`.
- Separate private arm64 native QA checkout patched only the compile-time project
  ID and headless fixture driver. No test transport, runtime endpoint override,
  server key or credentials in the client binary. Direct TLS native C/libcurl
  and Lua used ordinary email-password signup, sign-in, reviewed example seed,
  reopen, sign-out, then fresh sign-in and native `exportAccount`. The initial
  non-escalated local process could not access the network; one approved
  same-account retry with the runner's required network permission succeeded.
  The initial failure created no users or executions; no Auth bypass/server
  fixture account creation was needed.
- Exact independently materialized fresh native v11 DE synthetic review fixture,
  one book per account, 167 typed rows per book, 52 GL entries per book and one
  2,711-byte retained supplier original per book. Native source digest
  `ce368c397d47a42ad169413e548c45849212acb2d3df9871a5e67bf2d09d7e8d`;
  canonical reviewed typed snapshot digest
  `0c2a63f5a1fb9be6379cea2208d259cbd8643a7e95067bf755fca4d1998f5925`.
  No arbitrary large dataset, no real customer/supplier information and no
  issued originals in this fixture.

## Measured result

| Real actual native path | A | B |
| --- | ---: | ---: |
| Native signup/seed/reopen | passed | passed |
| Fresh authenticated export | passed | passed |
| Distinct owned book | 1 | 1 |
| Exact typed business rows | 167 | 167 |
| Exact retained source bytes | 2,711 | 2,711 |
| Complete 0600 NDJSON artifact bytes | 117,767 | 117,767 |
| Bounded export RPCs (identical fixture path; 134 total) | 67 | 67 |

An independent verifier compared all 41 native table values, root/counts,
ordered scoped book identity, decoded retained source bytes and SHA-256,
raw emitted per-book SHA and final manifest. The two artifacts have distinct
opaque owned books; neither includes the other's data. All 46 server table
row identities/counts and complete API-row hashes (including metadata) were
captured after seed/reopen and before export, then again after both exports
and the access controls. Every row hash, count and table digest was identical:
342 total rows (334 business, 2 revisions, 2 seed intents, 2 generations,
2 book rows, no demo slots). Readback snapshot SHA-256 was
`a56f0ef4f99d51e77501a7b80e7cfa53d5bafe4484687f3d29a3c3c23fec8982` both times.
No committed storage writes occurred during exports or controls.

Independent actual ordinary client sessions asserted:

| Access control | Actual result |
| --- | --- |
| Owner list and scoped next cursor | 200 |
| B reuses A's cursor | 403 |
| B opens A's book | 403 |
| B pages A's book | 403 |
| Owner submits one-past-current nonexistent revision (open, page) | 409 each |
| Owner alters one character in signed cursor | 403 |
| Authenticated client directly accesses private disabled typed table | 404 |
| Unauthenticated Function execution | 401 (`user_unauthorized`) before execution |

The stale probes are mismatched revision fences, not a concurrent actual writer
race. Prior synthetic native tests cover torn revision and membership changes;
prior actual provider primitive tests qualify transaction overlay/conflict
semantics independently. A real production concurrent archive/export race is
not claimed here.

Actual Function execution metadata for the primary test: 149/149 completed,
141 HTTP 200, two expected missing-book HTTP 404 before seed, four access HTTP
403, two revision HTTP 409. Aggregate execution duration 90.115s, median
0.511s, max 5.507s (provider compute/runtime duration, not end-to-end client
wall time). Six seed/reopen calls, 134 export calls, nine scope/fence calls.
The 67 bounded reads per book are the full audit including empty tables and
membership/revision checks, **not ordinary open/save overhead**. No competing
DB mutations or arbitrary bulk tests were run. The unauthenticated 401 is
rejected before Function execution and is not included in the 149 count.

## Remaining release gates

At the time of this witness, actual multi-book archive and actual issued-
original payload bytes were still unqualified. The later [actual isolated
outgoing-original witness](issued-original-live-isolated.md) qualified both
with a separate current-only fixture and no new cloud issuance. Active
impersonation/MFA provider qualification (this actual witness is only ordinary
password sessions), production-scale timeout/cancellation/crash behavior,
actual human positive Powerbox selection on the shipping signed Mac, full
non-book personal-data scope, policy-approved deletion/retention worker and
actual owner/public service enablement remain separate gates. The private
native selected path is not a Powerbox witness. This proof does not constitute
complete legal data portability or release approval.

## Independent guest isolation contrast and teardown

After both native archive outcomes and their no-write snapshot were complete,
one separately scoped, independently reviewed test-only German guest Function
was deployed in the *same* disposable project, using the remaining included
free Function slot. Its package was pinned to that exact disposable project,
DE-only qualification flag, database and reviewed fixture digest
`b3bfe915a6151994d492efd92b2a8de4db062a07b9044d9a30907d22a4f6b984`.
The private QA-only gate refused owner, Russian and account-export routes;
no shipping or owner package/config mutation. Downloaded deployed source
again matched all 12 approved file hashes; archive package SHA-256
`9c6a53e293b6742bdc13b2289cc353497d2a0000ba327e0b133e74bf8a348a96`.

Actual HTTP/JWT-only guest qualification (not a native GUI witness): the two
fresh independent anonymous sessions each verified actual `Account.get` and
current-session `provider=anonymous`, then seeded
independent exact 146-row native v11 snapshot books, each revision 1. One field
edit advanced only the first guest to revision 2; exact reopen matched the
single change and the second remained unchanged. A current page returned 24
rows. Wrong RU profile returned 404; ordinary authenticated password account
attempt on guest Function returned 403; ordinary private operation in guest
Function returned 403; cross-guest page/save before/after admission 403;
stale save/page 409. Anonymous account calling the primary account-export
Function returned a denial in the asserted set HTTP 401/403 (exact individual
status was not retained); direct table access and unauthenticated guest
Function execution also denied. Both synthetic guest sessions were explicitly
revoked. The guest Function aggregate was 14 completed executions: six 200,
five 403, two 409, one 404 (including the independent ordinary-account control).

Final combined all-table readback before teardown contained 645 rows: 342
original ordinary synthetic rows plus 303 guest rows (292 business rows,
3 revisions, 2 seed intents, 2 generations, 2 books, 2 demo slots). Scoped
recomputation of every original ordinary row ID/hash from their exact two
opaque book IDs and owner generations matched the complete original 342-row
snapshot, including all 46 table digests. The guest test did not change
ordinary private books.

The exact project inventory immediately before teardown was one database,
two Functions, four synthetic users, no buckets. Official Zero CLI deletion
returned exit 0. Immediate old authenticated resource reads briefly returned
200 during asynchronous deletion; no premature deletion claim was made.
After the short purge, public requests with the exact deleted project header
for Account, Project, primary Function and Database each returned **HTTP 404
`project_not_found`**. The isolated CLI list had total 0/projects empty, status
returned nonzero with no project, and the isolated stored session was absent.
No erased key was recovered/recreated to test a 401. No owner project or
other project was touched, no claim/upgrade/payment was performed.
