# Exact domestic bank receipts and payments

Use **Documents → Record Bank Payment** in the local `gb-2026`, `ie-2026`, `nz-2026`, or `mt-2026` book to record an already booked bank transaction. The 2027 workflow is limited to GBP in GB, EUR in IE, NZD in NZ, and EUR in MT. It allocates a customer receipt or supplier payment to posted, exact-money, standard-rate domestic service invoices under that profile's reviewed 2027 workflow:

- **GB:** ordinary domestic B2B service.
- **IE:** management consultancy (`ie_mgmt`); Irish served-meal workflows are excluded.
- **NZ:** registered domestic B2B taxable supply information (`nz_b2b_tsi`).
- **MT:** Article 10 hourly on-site software support (`mt_it_support`).

Invoice tax, supply and issue dates must meet the selected country's existing rules. The bank booking date must fall from 2027-01-01 through 2027-12-31 and follow the invoice date. This is a bounded local accounting workflow; it does not make the remaining country workflows release-ready.

1. Choose receipt or payment, then select the counterparty and the organization's own bank account in the book's functional currency.
2. Enter the bank booking date, a stable bank transaction ID, and the positive local currency amount with two decimal places. Each transaction ID must be unique in the book. Never submit an ID that is already recorded, including an ID from a reversed or cancelled payment; use a different ID only for a genuinely distinct bank transaction. IDs accept letters, digits and `-_.:/`. Prefix one with an account identifier if the bank only guarantees uniqueness per account.
3. Allocate the full amount across one or more eligible invoices for that counterparty and direction. A partial allocation leaves the balance open. An invoice can appear once per payment; a payment can cover up to 100 invoices.
4. Save and post. The journal stores one exact local minor-unit bank/trade-control movement and the posting history retains each source invoice and revision. Check the invoice's settlement status and the captured allocation details.

Reverse a posted payment through the journal with a reason and a booking date in an open period. The reversal posts the opposite movement and releases its allocations, while retaining and reserving the original bank transaction ID. Do not reuse that ID after reversal or cancellation; a replacement requires a genuinely distinct bank transaction and ID. Reallocating a transaction after a data-entry error needs a separate correction workflow. If an unattributed manual or legacy movement makes a party's trade-control balance ambiguous, settlement status is unavailable and additional allocations for that party and direction are blocked pending review.

This is manual recording of operator-provided bank evidence. Keep the underlying bank statement as the source. It does not import or match statements, contact a bank, submit payments, or support cloud posting. Cash accounting, FX, advances, refunds, discounts, same-day or backdated allocation sequencing, other service or goods classes, tax filing and broader statutory workflows are outside this scope. Existing 2026 `receipt` and `payment` document behavior remains unchanged. Russia and Germany do not gain this bank allocation workflow.

The GB native synthetic fixture checks partial allocations, duplicate source rejection, period lock and reversal, persisted journal amounts, and save/reopen. IE, NZ and MT native cases check partial allocation plus remainder, a wrong counterparty, duplicate source, overpayment by 0.01, foreign currency, a closed period, cancellation/reversal, and save/reopen in the profile currency. Irish served-meal workflows remain excluded. [Native fixture](../tests/ledger_aging_test.c) · [GB captured posting evidence](../tests/exact_bank_native.lua)
