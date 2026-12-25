# Approved accommodation intent (shared Lodge)

This produces an immutable **source-side request for Ledger review**, not a tax invoice, payment request or financial posting. It does not send anything to Ledger. Use the existing authenticated company command service and `tools/orion_client.py`; keep its access token in the configured environment variable, not in command files. No schema change to a local hotel.xml or a Ledger book is needed. The standalone desktop does not gain a folio issuance button.

## Operator path

1. Read the source and destination company IDs from the two services’ `/v1/status`. An admin submits `folio.bind` **once**: `source_company`, `destination_company` (the separate Ledger service ID), `supplier_ref` (hotel’s legal entity reference), `book` (operator's stable ASCII book ID), and `configuration` (`de-2026` for Germany/EUR or `ru-2026` for Russia/RUB). Keep the returned binding including its version. The binding is an explicit operator mapping, not remote authentication of the destination; this service does not connect to it. An incorrect mapping needs controlled reconciliation, not an in-place retargeting.
2. Admin, reception or auditor may inspect `folio.charges` for a `reservation_id`. It returns only the native stay ID, guest reference, arrival/departure, currency, dates and booked minor-unit nightly charges. It does **not** export guest contact data, names, notes, passport fields, room/housekeeping records or payment instrument data.
3. Identify the actual legal customer in the selected destination: guest reference is not sufficient. Record an explicit `counterparty_id` and internal `party_evidence` reference supporting the selection. Confirm that these exact booked amounts are **gross** under the recorded tariff; provide `basis_evidence`. Neither the hotel location nor a tax code is evidence of legal eligibility. Do not include names or free-text private details in these opaque references. Map **every actual night**, including overrides, to a reviewed destination item ID and tax code. Supply the actual issue, completed-stay supply, tax and due dates.
4. Send `folio.preview` with that proposed mapping. Example **arguments** (synthetic placeholders, replace with returned IDs and actual nightly data):

    ```json
    {
      "reservation_id":1,
      "binding":{"version":1,"source_company":"11111111111111111111111111111111","destination_company":"22222222222222222222222222222222","supplier_ref":"hotel-17","book":"training-operations","configuration":"de-2026"},
      "guest_ref":1,"counterparty_id":924,"party_evidence":"billing-order-44",
      "currency":"EUR","price_basis":"gross","basis_evidence":"tariff-2026-A",
      "issue_date":"2026-12-22","supply_date":"2026-12-21","tax_date":"2026-12-21","due_date":"2027-01-21",
      "nights":[{"night":"2026-12-19","quantity_milli":1000,"unit_minor":9995,"item_id":13,"tax_code":"reviewed-accommodation"},{"night":"2026-12-20","quantity_milli":1000,"unit_minor":11237,"item_id":13,"tax_code":"reviewed-accommodation"}]
    }
    ```

    Inspect the returned candidate: exact amounts and nights, source party/supplier, separate destination company/book, date basis and currency. Stop here to cancel. A preview does not bind payables, change any financial figures, send an invoice or create an outbox event. Its ordinary service request receipt remains audited.
5. The **same authenticated admin** who previewed the final revision explicitly sends `folio.approve` with those exact arguments plus `preview_request` (the successful preview request ID) and `preview_sha256` (from that preview). Use a new request ID for approval. A second operator, changed price, changed mapping, stale source revision or fabricated/missing preview cannot approve. After uncertain transport, retry the same exact approval envelope, including its original request ID and expected revision. A new approval never overwrites an existing one.
6. Admin/auditor uses `folio.export` with the stay ID to obtain the approved record from the sealed source snapshot. It includes the source/review/release revision, recorded actor, timestamp, stable ID (`lodge:<source-company>:stay:<id>`) and immutable per-night evidence. Distinct hotels’ stay no. 1 cannot collide. Reopening or restoring the **full existing company backup** reproduces the same intent and original retry receipt. Copying hotel.xml alone does **not** include server receipts, namespace or handoffs.

For each command, submit a normal protocol envelope with `request_id`, current `expected_revision`, `command`, and `args`; from a terminal use `python3 tools/orion_client.py --url https://<your-company-host> request request.json`. These commands work over the existing authenticated API. A JSON error is a refusal, not a partially completed reservation or approval.

## Boundaries

- Only one paid, checked-out, non-group stay, 1–31 positive accommodation nights and no unitemized extras; the native reservation total and actual paid amount must reconcile. No split folios, groups, net prices, credit balances, complimentary nights, local levies, food, minibar or tax calculation. Days represent one actual room night, quantity 1000 milli, never minutes or number of guests. The only supported date shape here is supply upon departure with coincident tax date and issue no earlier than completion; do not assume it applies to your transaction.
- Post-approval refunds or corrections **do not change the original**. No correction document, downstream receipted posting, e-invoicing, bank delivery or legal archive is claimed. A receiving Ledger adapter must validate destination/legal party, applicable dates, item and tax mapping, and allocate the legal invoice number only on its own authorized commit with a persistent source receipt. An intent ID is **not** an invoice number. Until then, do not treat an export as issued or silently reissue it.
- Exact bound-source and per-stay data are part of the existing private sealed snapshot store (same maximum total snapshot/file limits), not a globally visible table. This is application-level non-overwrite behavior, not WORM/tamper-proof legal archiving. Version 1 has no automatic transport/garbage collection. Independent hotel pilots, migration and regional tax validation remain open.
