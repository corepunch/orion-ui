# Which operator workflow should Orion test first?

Latest public-source observation: **2026-12-25 UTC**. Nine sectors; no operators contacted, no observed purchases, no real records. Prices are scoped first-party offers, not a feature-equivalent comparison, market size, Orion pricing, tax advice, or willingness to pay.

## Recommendation

1. **Commerce:** test the reserve/release loop first. An operator can exercise it from the real desktop without assuming a carrier, payment or external stock write.
2. **Hospitality:** separately test a paid stay with an overridden nightly price through backup and recovery. It exercises real Lodge behavior but stops before invoicing or channel distribution.
3. **Vehicle workshop:** test whether an adviser can reconcile an estimate to actual parts and labor. The CLI and unsolved tire custody limit its current applicability.

This ranks existing executable evidence and distance to a *safe pilot*, not sectors by commercial demand. No authenticated pilot, buyer authority, budget, switching cost or price acceptance was established. Before commercial ranking, independently establish who pays, what they pay now (with term and unit), why they would switch, acceptable migration loss and an explicit budget range. If evidence is absent, willingness to pay remains **unknown**, including for the top three.

## Source and update contract

The [machine-readable source](vertical-evidence.json) separates observations, prices, engineering evidence and research hypotheses. An observation date is not a contract or price effective date. Do not compare EUR and USD by silently converting currencies, or compare fees per transaction to subscriptions. A future update job can propose a diff to one stable source/offer ID with a new checked date and exact currency, unit, term and qualifiers. A human must inspect the supplier page, geography and wording; no scraping credentials, automated outreach, vendor sign-up, source rewrite, legal change or price publication occurs here.

Run `python3 -IB apps/ledger/tools/vertical_research.py --check`. Pass `--compare PREVIOUS.json` for sorted changed field paths; `--render` prints the generated page without writing. If a price becomes quote-only or unpublished, change its kind and clear the currency, period and numeric fields in a reviewed change; never enter zero as an unknown price.

## Evidence and limits by sector

### 1. Multichannel commerce / small warehouse

**Buyer / task to test (hypothesis):** Owner-operator or warehouse lead at a small merchant. Check a channel order against physical stock, record a hold, cancel/release and reconstruct the original action after a restart.

**What Orion has:** Native warehouse review/reserve/release and partial fulfillment; order-to-pick workbench is a separate surface. **Release gap:** No proven real seller-to-reservation-to-carrier loop, camera acceptance or fee/return reconciliation. Keep provider writes off.

**Portability:** Export a synthetic order with two lines, a cancellation and repeated SKU; preserve order, line and pick IDs. A summary CSV cannot prove stock ownership. **Data boundary:** Restrict shipment addresses, order details and marketplace credentials to the right company; no terms or live seller data in a pilot.

**Integrations to prove:** Channel order feed, protected warehouse mutation, carrier label and financial settlement are separate gates.

- [Billbee](https://www.billbee.io/en/pricing) (Germany): **EUR 9.00/month**. Net base when zero orders are processed; active stores pay by volume, not a quoted all-in price.
- [Billbee: billbee-price](https://www.billbee.io/en/pricing), checked 2026-12-25: The German-market service prices by billable order volume; no orders still incurs a net base charge.
- [Billbee: billbee-order](https://www.billbee.io/order-management), checked 2026-12-25: The vendor connects marketplace orders, stock, payments and shipping, so a sale-price comparison with an isolated picking screen would be misleading.
- [Shopify: shopify-export](https://help.shopify.com/en/manual/fulfillment/managing-orders/exporting-orders), checked 2026-12-25: Merchants can export orders and transaction history to CSV; this is not evidence that every shipping label or local audit record survives a move.
- Orion evidence: [review_stock_desktop.py](../../../../apps/ledger/tests/review_stock_desktop.py), [ledger_stock_test.c](../../../../apps/ledger/tests/ledger_stock_test.c), [marketplaces.md](../../../../apps/ledger/docs/marketplaces.md).

### 2. Small independent hotel / guesthouse

**Buyer / task to test (hypothesis):** Hotel owner or front-office manager; accountant separately reviews any receiving document. Reconcile actual nightly prices after checkout, confirm the legal payer and recover an approved stay handoff without sending it twice.

**What Orion has:** Lodge has a native reservation/payment lifecycle and recoverable source approval; gross stay handoff is not an invoice. **Release gap:** Distribution/channel sync and downstream receipted invoice issuance remain separate. No proof for extra charges or split/group folios in this handoff.

**Portability:** Restore the full company backup including source identity and receipts; compare both night amounts and prior approval. An iCal feed is not a bookkeeping backup. **Data boundary:** Keep stay dates and named guest details out of exports unless independently essential and authorized; never transfer payment details.

**Integrations to prove:** OTA channel manager, payment processor, local tax/folio rules and destination accounting acceptance.

- [Sirvoy](https://sirvoy.com/pricing/) (EUR display): **EUR 0.00/month**. Free for one room/up to five extras. Not a paid multiroom or OTA plan; paid totals depend on the room count.
- [Sirvoy: sirvoy-price](https://sirvoy.com/pricing/), checked 2026-12-25: Its room-based calculator separates direct-booking tools from OTA channel management; Pro includes the latter.
- [Sirvoy: sirvoy-pms](https://sirvoy.com/property-management-system/), checked 2026-12-25: The vendor describes export and switching support; no staff or actual hotel account was contacted to verify a full-fidelity migration.
- Orion evidence: [FOLIO-HANDOFF.md](../../../../apps/lodge/FOLIO-HANDOFF.md), [approved_handoff_test.py](../../../../apps/lodge/tests/approved_handoff_test.py).

### 3. Vehicle workshop / seasonal tire storage

**Buyer / task to test (hypothesis):** Owner or service adviser at a 2–5-bay garage; the tire-storage operator may be a separate buyer. Compare estimate vs actual parts/labor, book a resource, approve only completed work; separately identify and return a customer-owned wheel set.

**What Orion has:** Shop journal, estimate/actuals, calendar and source handoff are tested. Customer-owned tires are not interchangeable goods available for sale. **Release gap:** CLI is not a shared desktop garage workflow. No custody-grade tire rack/slot, per-wheel condition, dual handover or licensed labor guide.

**Portability:** Restore work-order revisions with vehicle and part IDs. For tires export custody, all wheel positions, season, receipt and rack, not just invoices. **Data boundary:** Do not collect VIN, plates, photos, signatures, or customer/technician history for a generic synthetic rehearsal.

**Integrations to prove:** Inspection, licensed parts/labor catalog, tire labels and optional consent-based reminders; fiscal output is separate.

- [Shopmonkey](https://www.shopmonkey.io/pricing/) (US dollar listing): **USD 239.00/month**. Basic displayed monthly rate; annual-plan indication differs. Not a German invoicing offer or willingness-to-pay study.
- [wagenpuls](https://wagenpuls.de/funktionen/reifeneinlagerung) (Germany): **EUR 19.90/month**. Tire-storage add-on, not total workshop price; base subscription and tax treatment not established in this record.
- [Shopmonkey: shopmonkey-basic](https://www.shopmonkey.io/pricing/), checked 2026-12-25: The displayed Basic listing couples inspection, estimates and a calendar; higher tiers add labor/parts guides and inventory, so these are not like-for-like subscriptions.
- [wagenpuls: wagenpuls-tyres](https://wagenpuls.de/funktionen/reifeneinlagerung), checked 2026-12-25: The separately priced module records a specific customer wheel set, place and condition; printed/signed handoff and seasonal retrieval are materially different from merchant stock.
- Orion evidence: [workshop_handoff_test.lua](../../../../apps/ledger/tests/workshop_handoff_test.lua), [workshop_calendar_test.py](../../../../apps/ledger/tests/workshop_calendar_test.py), [workshop.md](../../../../apps/ledger/docs/workshop.md).

### Defer: Residential/commercial cleaning

**Buyer / task to test (hypothesis):** Owner-dispatcher managing recurring visits and substitute cleaners. Move one recurring visit, replace an unavailable cleaner, reconcile the performed visit without shifting the rest of the series.

**What Orion has:** Workshop resource intervals are adjacent; no recurring cleaning series or dispatch/payout workflow validated. **Release gap:** Need per-visit exception rules, crew access, recurring change/replay and actual visit charge reconciliation.

**Portability:** ZenMaid documents permission-gated CSV for appointments, assignments, charges and contacts. Check preserved visit IDs and series exceptions. **Data boundary:** Use synthetic sites only; restrict door codes, household routines and worker times; no geographic tracking by default.

**Integrations to prove:** Recurring scheduler, restricted field assignment, opt-in communications and accounting export.

- [ZenMaid](https://zenmaid.com/answers/en/articles/2423512-how-much-does-zenmaid-cost) (USD billing): **USD 19.00/month**. Starter, owner only, up to 40 appointments monthly; additional active profiles USD 4/month on this plan.
- [ZenMaid: zenmaid-starter](https://zenmaid.com/answers/en/articles/2423512-how-much-does-zenmaid-cost), checked 2026-12-25: The US-dollar Starter rate includes owner only and up to 40 appointments per month; extra active users cost more.
- [ZenMaid: zenmaid-current](https://get.zenmaid.com/pricing), checked 2026-12-25: Public plan overview corroborates the Starter base and appointment limit; paid add-ons and larger teams are not comparable to one owner.
- [ZenMaid: zenmaid-exports](https://zenmaid.com/answers/en/articles/5085915-how-to-run-exports-from-zenmaid), checked 2026-12-25: The help center explains CSV reports for separate categories with export permissions.

### Defer: Electronics repair

**Buyer / task to test (hypothesis):** Repair store manager or bench supervisor. Check in a device, authorize a quote, link a consumed part to its ticket, track return or warranty repair.

**What Orion has:** Workshop actual-parts concept is adjacent; no verified device-specific ticket lifecycle. **Release gap:** Need device/serial custody, repeat repair and warranty/return state, real ticket-to-parts controls and independent acceptance.

**Portability:** Import/export synthetic device, ticket, estimate revision, consumed serial/part and return links; catalog-only migration is insufficient. **Data boundary:** Never store unlock codes, personal files or identity photos in an ordinary repair journal.

**Integrations to prove:** Parts/POS, shipping for mail-in repair and approved service-ticket printing.

- [RepairDesk](https://www.repairdesk.co/cell-phone-repair-shop-software/) (US dollar listing): **USD 99.00/month**. Starting subscription per store; number of users, extras and annual billing may affect price.
- [RepairDesk: repairdesk-plan](https://www.repairdesk.co/cell-phone-repair-shop-software/), checked 2026-12-25: An entry plan is priced per store and bundles repair tickets, stock and POS. These are vendor feature claims, not validation of a transfer to Orion.

### Defer: Field service / construction trades

**Buyer / task to test (hypothesis):** Owner-dispatcher or operations manager at a small trade contractor, not a general contractor managing large projects. Quote a site visit, assign a crew, account for change orders and completed labor/materials before billing.

**What Orion has:** Workshop scheduling and itemized approval offer adjacent concepts; no field dispatch, route optimization or construction contract case validated. **Release gap:** Need mobile/offline job events, time corrections, change-order approval, handling of partial acceptance; specialist construction tax not covered.

**Portability:** Jobber exports clients and reports, documents individually as PDF and products/services as CSV. Verify changes and job IDs round-trip. **Data boundary:** Site addresses, door codes, geolocation and crew payroll should not enter generic prototype records.

**Integrations to prove:** Dispatch/calendar, mobile check-in, approved estimate changes and local invoicing.

- [Jobber](https://www.getjobber.com/faq/) (US dollar listing): **USD 29.00/month on annual billing**. Core starting monthly equivalent on annual billing; not a flexible monthly or a guaranteed regional quote.
- [Jobber: jobber-core](https://www.getjobber.com/faq/), checked 2026-12-25: Vendor FAQ lists annual starting prices and differentiates team plans. The comparison is for field-service management, not full construction project accounting.
- [Jobber: jobber-exports](https://help.getjobber.com/en/articles/export-your-data-from-jobber/), checked 2026-12-25: Products/services and reports are exportable; PDFs and emailed files do not establish round-trip reconstruction.

### Defer: Equipment rentals

**Buyer / task to test (hypothesis):** Rental counter manager or equipment fleet owner. Reserve a specific asset for a date range; process pickup, late/partial return, damage and any deposit.

**What Orion has:** Warehouse stock and Lodge nights are adjacent but neither provides an asset rental contract. **Release gap:** Missing future asset availability, serialized custody, condition/damage, overlapping extensions and deposit reversals.

**Portability:** Booqable describes CSV/Excel import and customer/order/inventory/report export. Test item IDs, date ranges, loss and partial returns separately. **Data boundary:** Use dummy serials; no identity documents, card tokens, deposits or signatures in feasibility tests.

**Integrations to prove:** Booking inventory/calendar, payments and refundable deposits, contract/signature workflow.

- [Booqable](https://booqable.com/pricing/) (USD display): **USD 35.00/month**. Start billed monthly; annual alternative advertised at USD 29/month, no FX conversion.
- [Booqable: booqable-start](https://booqable.com/pricing/), checked 2026-12-25: The vendor presents Start monthly and discounted annual prices, availability planning, pickup/return, imports and exports. Deposits are not ordinary sales.

### Defer: Salon / barber studio

**Buyer / task to test (hypothesis):** Salon proprietor with a bookable team. Find a practitioner and service duration; reschedule a client and separate cancellation, tips and sales.

**What Orion has:** Workshop resource availability is adjacent; no demonstrated salon appointment, no-show or commission path. **Release gap:** Need consumer booking, consent, no-show/appointment changes and role-scoped commission before a salon pilot.

**Portability:** Fresha documents permission-controlled client CSV/Excel and appointment export. Verify recoverable booking history, not just contacts. **Data boundary:** Exclude medical, allergy and treatment notes from generic customer profiles; never infer permission to market from a booking.

**Integrations to prove:** Client booking portal, messaging consent and payment terminal/tip reconciliation.

- [Fresha](https://www.fresha.com/pricing) (US dollar display): **USD 19.95/month**. Independent one-bookable-person plan; marketplace introduction, messages or payment processing can add charges.
- [Fresha: fresha-plan](https://www.fresha.com/pricing), checked 2026-12-25: The vendor distinguishes a single practitioner from per-bookable-team-member subscriptions and additional marketplace or payment charges.
- [Fresha: fresha-export](https://www.fresha.com/help-center/knowledge-base/clients/58-export-your-client-list), checked 2026-12-25: Export requires the client-download permission and supports Excel or CSV; appointment records are separately exportable.

### Defer: Sports clubs / associations

**Buyer / task to test (hypothesis):** Volunteer treasurer and membership secretary, not necessarily a fitness studio owner. Reconcile recurring dues and event fees, a guardian paying for two members, refunds and who may read the roster.

**What Orion has:** Generic accounting entries alone do not prove household permissions, season membership or fee splits. **Release gap:** No membership/guardian model, consent controls, dues processor or refund-to-member reconciliation proved.

**Portability:** Spond documents payment export. Require season/member IDs and household relationship permissions in a portability test, not only payout totals. **Data boundary:** Do not use minors, guardian details or health records in a synthetic product feasibility exercise.

**Integrations to prove:** Payment collections, scheduling/registration and guardian/member identity with strict audience separation.

- [Spond](https://help.spond.com/club/en/articles/58192-what-is-the-transaction-fee-in-spond-club) (DE/IE and other listed EUR markets): **EUR 0.20/transaction + 2.50%**. Payment fee per collected transaction: fixed sum plus the listed percentage; not a monthly plan.
- [Spond: spond-fees](https://help.spond.com/club/en/articles/58192-what-is-the-transaction-fee-in-spond-club), checked 2026-12-25: Club payment fees vary by currency and may be borne by the club or member; this is a transaction fee, not a subscription.
- [Spond: spond-export](https://help.spond.com/club/en/articles/197545-managing-club-accounts-and-payment-exports-in-spond-club), checked 2026-12-25: The vendor documents club payout accounts and payment exports, not a blanket right to export every member record.
