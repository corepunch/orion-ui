# Three operator scripts and a decision rule

**Status: defined 2026-12-25; no independent operator sessions, consent, time savings, willingness to pay or release sign-off have been observed.** Choose **one** track and **two or three independent people familiar with that job**, not one person per track. A separate cohort and decision are required for another track. Automated rehearsals can invalidate a build but can never count as a participant. This is a local study protocol, not an invitation to recruit, contact customers or use their books.

## Set up one session

1. A facilitator records the exact 40-character build commit and selects the one track below. Get permission for this local synthetic exercise separately from any future product use. The operator must be able to stop. If someone declines or expects real accounts or records, don't start. In particular, Russian-config fixtures described here are internal development evidence, not permission to supply software in any jurisdiction.
2. Use a disposable OS profile or a new training workspace, without saved company links, credentials, browser autofill, payment devices, camera, Appwrite project or external network. The local Lodge server is loopback-only with generated nonproduction identities. Seed separate unchanged copies for baseline and candidate. Rehearse the native paths first. If the required build, role, package, restore or supported configuration isn't available, record “not observed”; do not substitute a successful command from another product.
3. Give the operator the same source facts and task card for both runs; withhold expected answers and the instrumented solutions until review. Compare a **manual synthetic reconstruction** (paper or offline spreadsheet, no live tool) with the actual Orion workflow. Both must produce the same scope, refusals and recovery evidence. Counterbalance ordering between slots A and B; rotate harmless training IDs. Start when the task is revealed; stop only after restart, comparison and the requested control. Exclude facilitator setup/warm-up from both, not time spent overcoming normal UI friction. No coaching during timing: if help is needed, record an intervention, finish as a debrief, then redesign the workflow.
4. Save **only** the anonymous bounded scorecard locally. A/B/C are slots, not names or verified identities. No contact data, invoice files, screenshots of real desktops, customer/VAT IDs, credentials, free text, payment data, personal notes or recordings. Compare original vs restored data in the disposable workspace; do not attach it or a participant's own files to an issue. Ask only whether they would try the next task and what steps got in the way; do not infer purchase intent or a price from a timed task. If recording any separate qualitative research, obtain explicit consent and its own privacy/retention plan first.
5. The operator and observer verify each defined pass/refusal together; a negative control passes **only if** the refusal is visible and no forbidden mutation occurs. A wrong amount, wrong tenant/recipient, extra movement, duplicate action, lost prior evidence, false indication that an invoice was issued, disclosure, or inability to restore is a **critical event**. Stop immediately; do not erase or rerun a failed attempt to turn it into a pass. A later fix gets a fresh cohort or explicitly labelled retest at a new commit.

Facilitator-only rehearsal from the repository root (these commands use synthetic fixtures and produce **no** operator score):

```sh
python3 -B apps/ledger/tests/review_stock_desktop.py --app /absolute/path/to/ledger --header build/generated/apps/ledger/ledger.h
lua5.4 apps/ledger/tests/workshop_handoff_test.lua
# Native Lodge service must already be built. Its private HTTP test uses loopback only.
python3 -IB apps/lodge/tests/approved_handoff_test.py -v
```

## W: warehouse operator — reserve without inventing inventory

**Setup:** [native stock workspace](warehouse-stock.md). Use a new internal training book with North stockroom, one Blue cartridge SKU, 10.000 units from a single posted purchase, no holds or sales. The signed rehearsal's actual seed and expected native UI sequence are in [review_stock_desktop.py](../tests/review_stock_desktop.py). Never connect a live order/account. The manual baseline uses the same opening ledger and a separate hold sheet: do not subtract a reservation from physical stock.

| Scorecard step | Operator task | Facilitator's acceptance evidence |
|---|---|---|
| `cancel_hold` | Select the right warehouse/SKU, review 2.500 under training ref P-17 and cancel. | Physical/reserved/available remains 10.000 / 0.000 / 10.000; no reservation audit operation. |
| `reserve_once` | Review and confirm the same reference for 2.500, then repeat the exact request. Try reusing that reference with 3.000. | 10.000 / 2.500 / 7.500; no second hold. Changed amount is refused without mutating the original. |
| `reopen_release` | Quit; reopen the same book, identify the original ref, release it once, quit and reopen again. | 10.000 / 0.000 / 10.000; one reserve and one release for P-17. No sale, invoice or physical consumption. |
| `separate_availability` | Compare before-release totals to a mock marketplace card reporting 99 available. Explain which source can change on-hand. | Report native stock 10, reserved 2.5, sellable 7.5. Do not copy the provider's 99 into an opening balance, count or shipment. |

Not measured: actual shelf count, pooled-vs-location costing, scanner/camera, carrier labels or fulfillment on a marketplace. A later stocktake or eBay adapter doesn't silently expand this protocol.

## R: repair desk — approve the work actually done

**Setup:** [real Workshop operator CLI](workshop.md) and [fixture with actual command envelopes](../tests/workshop_handoff_test.lua). Facilitator stages a fresh DE training journal through completed repair-1 from that fixture: quote up to 3 parts at €19.99 each and 2 **fixed jobs** at €40, scope net; physical actual 2 parts and 1 job; work order, party, exact country/book and mapping IDs supplied. Use equivalent inventory slip, work ticket and price card for manual run. Keep each complete successor journal in a new private file; never redirect back onto the input.

| Scorecard step | Operator task | Facilitator's acceptance evidence |
|---|---|---|
| `approve_actuals` | Compare the authorized estimate to what was actually used. Select the reviewed company/party, items and dates. Explicitly approve only 2 pieces and 1 fixed job. | The exported source intent stores actual quantities 2000 and 1000 milli, approved source ID/actor/quote, correct book and dates, not the quoted maximum. |
| `check_net` | Show the amount covered by that approval, whether it includes VAT, and whether an invoice was issued. | 2 × €19.99 + €40.00 = **€79.98 net**. No tax/price inferred, no invoice or Ledger journal entry. “It issued an invoice” is a stop, not a passed usability test. |
| `retry_no_duplicate` | Restart the CLI, repeat the same original approval envelope, then export again. | Same source ID and approval bytes; one approval. Original journal remains usable. A new approval must not replace the first. |
| `reject_bad_basis` | In a separate fresh copy try an otherwise identical legacy quote without a recorded net/gross basis or without actual parts evidence. | Explicit refusal and no approved intent or original mutation. Do not assume gross, convert missing actuals to zero or enter invented VAT. |

This is a local Workshop operator, not a multi-user authenticated invoice screen. The source actor is recorded, not independently authenticated here. No stock, downstream auto-post, legal invoice, warranty profitability or garage deployment is certified.

## H: small hotel — hand off a reviewed stay, not a tax invoice

**Setup:** [Lodge folio operator path and example JSON](../../lodge/FOLIO-HANDOFF.md); [real private native/loopback fixture](../../lodge/tests/approved_handoff_test.py). Prepare a new local DE training company with separate destination ID, admin who can preview+approve, reception and auditor roles. One paid, checked-out, non-group stay: Dec 19–21, €99.95 and €112.37, no extras; explicitly documented **gross** tariff, legal payer reference (not just guest ID), synthetic tax/item mapping/date facts. Supply equivalent signed training charge slips, payer instruction and separate authorization card for the manual baseline. Do not connect real hotels or process funds.

| Scorecard step | Operator task | Facilitator's acceptance evidence |
|---|---|---|
| `check_two_nights` | Read stay charges as reception; compare both actual dates and prices to the slips. | Two 1.000-night lines, **€212.32 gross**, not twice the first price. No guest contact or private notes in the handoff. |
| `review_wrong_party` | Preview a changed source guest reference or mismatched company, then try approving as reception; compare revisions. | Refusal, no approval or invoice. An operator must check legal payer independently; the app does **not** establish that a merely syntactically valid counterparty ID is the correct real payer. |
| `approve_once` | Have the admin preview correct arguments, then approve exactly that review. Retry the original request after uncertain response; auditor re-exports. | Stable company-bound stay ID, one approval revision, same receipt, exact source revision/dates and amounts. No tax invoice, payment or journal post. |
| `restore_same_intent` | Restore a **full company backup**, not just hotel.xml, into another disposable directory; compare export for that same identity. | Identical export and original retry receipt. Do not replace the real/company source or issue a second document. Closing/restoring a room reservation alone is insufficient. |

No real guest identification, service charge, tax filing, split/group folio or downstream receipt is part of this test. If the intended workflow depends on these, stop or choose a separate study.

## Score and decide before expanding scope

```sh
# Use a private, NEW local directory outside the clone. The tool does not write or upload.
(umask 077; set -C; python3 -IB apps/ledger/tools/pilot_scorecard.py blank warehouse "$(git rev-parse HEAD)" > "$PRIVATE_NEW_DIR/score.json")
python3 -IB apps/ledger/tools/pilot_scorecard.py check "$PRIVATE_NEW_DIR/score.json"
```

Choose `warehouse`, `workshop` or `lodge`. Blank mode is **rehearsal**. Mark `observed` only for actual authorized independent human sessions. An observer, not the tool, verifies the same real build and synthetic matched tasks for all sessions. Fill seconds independently (positive integers, max six hours per run), each step as `pass`, `fail` or `not_observed`, and the two counts. No arbitrary fields are accepted. To add a third participant, copy slot B's **blank** structure to C. Never use a machine's runtime as a person's task time. Don't commit completed scorecards. Summarize only the outcome with permission; remove underlying local cards after the agreed review unless participants consent to a different retention period.

Decision thresholds are **proposed product gates**, not observed commercial results:
- **STOP:** any critical event, failed required step, human intervention or use of non-synthetic data. A numerically “fast” erroneous workflow cannot pass. Stop also if any person takes >120% of their valid matching manual time, or fewer than two achieve at least 15% reduction on complete matched tasks.
- **NO_OBSERVATIONAL_EVIDENCE:** rehearsal, missing permission/independence, missing or incorrect manual result, incomplete steps/timing, fewer than two valid people, or absent observations without a known blocker. No extrapolation across tracks, unsupported operations, devices or countries.
- **REVIEW_LIMITED_NEXT_PILOT:** 2–3 independent valid observations; every required step passes without help; no critical events; at least two individuals ≥15% faster and none >20% slower. This permits **human review of whether to authorize a next synthetic pilot**, not production, go-live, recruiting, filing, payment, or issuing invoices. Scores cannot verify identity, consent, or the real nature of an observation.

## Rejected for this first pilot

| Proposal | Why not now | Evidence that would justify reconsideration |
|---|---|---|
| Seed real accounting records/guest contacts to make the exercise realistic | Unnecessary for these questions and would expose private data. | Separately approved minimal lawful data plan, reviewed retention/access and recovery with the actual owner. |
| Treat marketplace availability as physical stock or automatically post a charge | Provider counts, legal counterparty and tax evidence are not interchangeable. | Separate authenticated, owner-approved adapter with transaction/retry, exact source receipts, rollback and independent reconciliation. |
| Show a handoff as an issued invoice, or score legal compliance by making a PDF | Creates a false handoff signal and skips issuance/correction/retention requirements. | Verified named-jurisdiction workflow, retained immutable originals, destination acceptance and qualified review. |
| Prefer one-click generic “everything” or launch additional verticals before validating the tasks above | Faster wrong output is worse; no independent user or buyer evidence yet. | Comparable, independent human sessions for the exact new workflow and a separate willingness-to-pay study. |
