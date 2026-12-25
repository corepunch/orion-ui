# Physical warehouse stock

Ledger owns the physical inventory. Current on-hand quantity comes from
posted entries on the configuration's goods cost accounts, plus tracked
transfers. It uses the warehouse analytics slot if one is stored, otherwise
the document's warehouse. Goods posted without a warehouse remain in a
separate unassigned bucket; Ledger does not infer a physical location or
relabel past accounting entries. Goods purchased and sold at named warehouses
participate automatically. Existing monetary valuation and journal reports
are unchanged, and marketplace-reported quantities are not local stock.

Trusted Ledger scripts can read exact thousandths with
`ledger.stock_balance(item_id, warehouse_id)`. It returns
`on_hand_milli`, `reserved_milli`, and `available_milli`. Callers use a
stable, printable ASCII idempotency key unique to an operation and infobase.
Keep the provider, account and order/line IDs (or work-order IDs) in the key
and use different keys for reserve, cancel and completion. Successful retries
with the same payload return the original operation ID. A different payload
with the same key fails.

Example for a draft goods sale that ships the held quantity:

```lua
local hold = ledger.transaction(function()
  return ledger.stock_reserve("marketplace/account-1/order-2/line-1/reserve",
    21, 4, 2500)
end)
local stock = ledger.stock_balance(21, 4)
assert(stock.available_milli == stock.on_hand_milli - stock.reserved_milli)

-- Choose one based on the business event.
-- On cancellation: ledger.stock_release("marketplace/account-1/order-2/line-1/cancel", hold)
-- On completion: ledger.stock_fulfill("marketplace/account-1/order-2/line-1/ship", hold, draft_id)
-- Mutations, including both calls above, go inside a writable ledger.transaction.
```

Reservations and transfers use a separate append-only operation journal, not
additional accounting postings. A transfer must have sufficient available
stock, moves it to another named warehouse without changing the infobase's
total quantity, and is corrected by a separately recorded transfer reversal.
Releasing a reservation restores availability. Fulfillment posts exactly
one matching draft goods sale, consuming the complete reservation and
physical quantity in the same transaction. An accounting reversal to a
fulfilled sale restores its physical stock at the original warehouse; it
does not reopen the completed reservation. Posted changes that would deplete
held stock are rejected. Save the infobase normally to persist operations.

This API represents current balances, not dated warehouse valuation or a
complete warehouse-management UI. It does not yet expose per-location costing, intrawarehouse bins, an allocator
for historical unassigned balances, or per-item base-unit conversion.
Configurations without goods cost accounts cannot reserve or transfer
stock via this API. Re-importing a historical infobase after live allocation
requires reconciliation. Provider and work-order integrations must explicitly
adopt the native commands; a read-only marketplace preview cannot reserve
or change physical stock.

A native sale after 1CD import uses pooled cost only from posted, exact native
entries and 1CD entries whose source amount parsed exactly into minor units.
Imported quantities come from the goods side of each movement, not the
legacy shared quantity. Older imports without the exact-source marker and
source amounts that do not fit cents are not silently rounded for posting.
Reconcile opening valuation in a disposable infobase before cutover; do not
re-import over active warehouse operations without reconciling them.


## One invoice, multiple or partially consumed reservations

An operator-authorized adapter submits one real draft goods sale from a **single
named warehouse**. For each reservation it specifies a positive integer in
thousandths of that item's base unit. Every sale line must be covered exactly;
the same SKU may have multiple sale lines or several distinct holds. Limits:
1–128 distinct reservations; no mixed warehouses, invented stock, implicit
product mapping or COGS estimates. An unapproved order preview cannot write.

```lua
ledger.transaction(function()
  return ledger.stock_fulfill_batch("marketplace/account-1/order-2/shipment-1", draft_sale_id, {
    {reservation_id=hold_a, quantity_milli=2500},
    {reservation_id=hold_b, quantity_milli=1500},
  })
end)
```

One normal sale and one audit operation per allocation are committed together.
A repeated identical command, even in a different allocation order, returns
the same receipt. Changed quantities, partial retries of the same key and
different keys for an already shipped sale fail. Stock and accounting updates
roll back together if the second SKU lacks verified cost or the enclosing
transaction is cancelled. Save the parent book before acknowledging durability
to another system. A second shipment uses a new idempotency key and a new
invoice. `stock_release` cancels **only the outstanding part** of a hold.
An ordinary accounting reversal restores sold units without recreating a
reservation that the operator already consumed. Stock remains pooled for
valuation; this is not a carrier label, external sync or statutory returns API.

## Operator reservations on the desktop

In **Items**, select one item and its named warehouse, then choose **Stock**
(**Catalogs → Warehouse Stock**, Cmd/Ctrl+Shift+I). The workspace shows the
native posted on-hand, reserved and available amounts and the item's currently
configured base unit. Other channels' existing holds reduce the same available
balance; the manual reference field only manages operator-created reservations.

Enter a unique order-line reference (e.g. `PO-204/2`), enter a positive quantity
using the interface's decimal separator and at most three decimal places, and
choose **Review reservation**. Check the quantity and reference. **Confirm and
save** writes through the selected book; closing review changes nothing. An
identical reference/quantity is not reserved twice, and reusing a reference
for another amount, SKU or warehouse is rejected. **Release entire remainder** releases
only that reservation's current outstanding quantity. A failed/unconfirmed
save is not acknowledged: reopen the original book and check the same reference
before retrying. No remote marketplace order is changed. This does not add
historical unit conversion, bin-level counts or an inventory valuation method.

[Reserve review](../../../docs/ledger/img/warehouse-stock/reserve-review.png) ·
[Release review](../../../docs/ledger/img/warehouse-stock/release-review.png).
Reproduce on a disposable synthetic book:
`python3 -B apps/ledger/tests/review_stock_desktop.py --app /path/to/ledger --header build/generated/apps/ledger/ledger.h`.
A valid exact purchase is posted in the real desktop journal, immediately edited
review is invalidated, and a new process reloads the same saved book after each
operator decision. This test never uses real company data.

## Compare a physical count (read-only)

In **Items**, choose the actual goods item and a named warehouse. Open **Stock**, enter the amount actually counted in the displayed base unit, and click **Compare count**. Zero is a valid observation; an empty entry is not zero. Up to three decimal places are supported. The comparison never confirms an adjustment or saves a physical-count receipt. A separately prepared reservation is cleared to prevent the wrong confirmation.

Difference is **counted minus on hand**, not counted minus available to sell. For example, with 10 on hand, 2.5 reserved and 7.5 available, counting 2 units gives a **−8** discrepancy and leaves **0.5** reserved units physically uncovered. Reservations are not automatically cancelled. Unknown/missing goods types, warehouses or base units are rejected, not assigned to a default location. One incoming reference is not multiplied by an inferred pack size; no bins, historical as-of date, cost, signed count audit or monetary posting is implied. Reopen or refresh the book before comparing if another operator can update it.

![Actual native window: two counted vs ten on hand, 0.5 reserved units not covered](images/stocktake-comparison.png)

## Amend an order without surrendering the rest of its reservation

In **Items → Stock**, enter the original operator order-line reference, the **quantity to release** in the displayed base unit, and a distinct upstream amendment reference. Choose **Review partial release**. Review the amount before and after the amendment, then **Confirm and save**. The requested amount must be positive and smaller than this particular hold’s currently outstanding amount. Use **Release entire remainder** only for an intentional full cancellation. Stock on hand, inventory cost, financial postings and bills do not change. This does not amend an external order. The desktop action manages only the operator reservation identified in this book, not another connector’s holds.

Native writable extensions inside `ledger.transaction` call `ledger.stock_release_quantity("amend/1 <source-revision-line>", hold_id, expected_remaining_milli, release_milli)`. Include a stable, opaque order-revision/line identity; do not generate a new key on retry. The version tag and single space are required so *all older* unversioned stock commands reject the key instead of treating an amendment as full cancellation. Unit quantities are integers in thousandths. A stale expectation, changed amount, reused key for another hold, or lost update is rejected. An exact accepted retry returns the original receipt even after later shipments or a subsequent full cancellation. A fresh process reopening the same book sees an ordinary protected release entry on the original hold. Competing orders may reserve only the quantity now actually available; reversing a later shipment returns physical stock without re-creating cancelled holds.

Reproduce current / historical native reader compatibility on a **disposable synthetic** order:
```sh
python3 -B apps/ledger/tests/stock_amendment_compat.py --stock-test build/bin/test_ledger_stock_test --runner build/bin/ledger-run --previous /path/to/previous/ledger-run
```

![Signed native warehouse review: release 0.75 of 2.5; keep 1.75 reserved](images/stock-partial-release.png)
