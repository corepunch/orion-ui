-- Synthetic native fixture. The app binds the same API as an authorized writable module.
local function only(table_name,field,value)
  local rows=ledger.fetch("ib",table_name,field,value)
  assert(#rows==1);return rows[1].id
end
local sale=only("documents","date","2027-06-03")
local a=only("stock_operations","source_key","marketplace/batch-a")
local b=only("stock_operations","source_key","marketplace/batch-b")
local key="shipment/partial"
local lines={{reservation_id=a,quantity_milli=2500},{reservation_id=b,quantity_milli=1500}}
local function ship(allocations)return ledger.stock_fulfill_batch(key,sale,allocations) end
assert(not pcall(ship,lines)) -- never writable outside the caller's transaction
for _,bad in ipairs({
  {}, {[2]=lines[2]}, {first=lines[1],[1]=lines[2]}, {{reservation_id=a,quantity_milli="2500"},lines[2]},
  {{reservation_id=a,quantity_milli=2500,other=1},lines[2]}, {{reservation_id=a},lines[2]},
  {{reservation_id=a,quantity_milli=0},lines[2]}, {lines[1],lines[1]}
}) do
  assert(not pcall(ledger.transaction,function() ship(bad) end))
end
assert(not pcall(ledger.transaction,function() assert(ship(lines)>0);error("cancel outer transaction") end))
assert(#ledger.fetch("ib","stock_operations","source_key",key)==0)
assert(not ledger.find("ib","documents",sale).posted)
ledger.transaction(function() local first=ship(lines);assert(first>0 and ship({lines[2],lines[1]})==first) end)
