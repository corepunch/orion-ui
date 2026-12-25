-- Trusted read-only local ledger-run script. Query data, never code, arrives on stdin.
local root=assert(debug.getinfo(1,"S").source:match("^@(.*)apps/ledger/tools/marketplace_stock_query%.lua$"),"use the installed checkout review tool")
local json=dofile(root.."share/lua/orion/json.lua")
local raw=io.read(131073);assert(raw and #raw<=131072,"stock query too large")
local request=json.decode(raw)
local function id(n) assert(math.type(n)=="integer" and n>0 and n<=2147483647,"invalid record ID");return n end
local function named(text) return type(text)=="string" and text~="" end
local function row(db,table_name,n)
  return assert(ledger.find(db,table_name,id(n)),"missing mapped native record")
end
local settings=row("cfg","settings",1)
assert(settings.code==request.configuration,"native configuration mismatch")
-- Stock is by warehouse, not by legal entity. Without an immutable company
-- UUID in these books, bind the financial bytes and reject multi-entity books.
local orgs=ledger.fetch("ib","organizations")
local country=settings.code:match("^([a-z][a-z])%-%d%d%d%d$")
assert(#orgs==1 and country and orgs[1].country_code==country:upper(),"cannot identify one organization in this accounting country")
local groups,rows,seen_holds={},json.array(),{}
for _,input in ipairs(request.lines) do
  local m,s=input.mapping,input.source
  local item=row("ib","items",m.item_id)
  assert(item.kind=="goods" and named(item.name) and named(m.book_sku) and item.sku==m.book_sku,"goods item ID/SKU mismatch")
  assert(#ledger.fetch("ib","items","sku",m.book_sku)==1,"duplicate native SKU; resolve before comparing")
  local wh=row("ib","warehouses",m.warehouse_id)
  assert(named(m.warehouse_name) and wh.name==m.warehouse_name,"named warehouse mismatch")
  local unit=row("cfg","units",m.unit_id)
  assert(item.unit_id==unit.id and named(m.unit_code) and unit.code==m.unit_code and named(unit.name),"native goods base unit mismatch")
  assert(m.base_units_milli_per_sold_unit==1000,"must explicitly confirm one native base unit per sold unit")
  local group=item.id..":"..wh.id
  local g=groups[group]
  if not g then
    local balance=ledger.stock_balance(item.id,wh.id)
    g={item_id=item.id,book_sku=item.sku,item_name=item.name,warehouse_id=wh.id,warehouse_name=wh.name,
       unit_id=unit.id,unit_code=unit.code,unit_name=unit.name,ordered_milli=0,picked_milli=0,unpicked_milli=0,
       on_hand_milli=balance.on_hand_milli,reserved_milli=balance.reserved_milli,unreserved_milli=balance.available_milli,
       operator_linked_remaining_milli=0}
    groups[group]=g
  end
  local reported={line_id=s.line_id,workbench_item=s.workbench_item,group=group,ordered=s.ordered,picked=s.picked,
    reservation_link=m.hold.status}
  if m.hold.status=="operator-linked" then
    local h=assert(ledger.stock_reservation(m.hold.source_key,item.id,wh.id),"no matching protected reservation")
    assert(h.id==id(m.hold.id) and not seen_holds[h.id],"duplicate or mismatched linked hold")
    seen_holds[h.id]=true
    reported.hold_id=h.id;reported.original_hold_milli=h.original_milli;reported.remaining_hold_milli=h.remaining_milli
    assert(h.remaining_milli<=g.reserved_milli-g.operator_linked_remaining_milli,"linked holds exceed reserved quantity")
    g.operator_linked_remaining_milli=g.operator_linked_remaining_milli+h.remaining_milli
  else assert(m.hold.status=="unknown","unknown reservation-link declaration") end
  -- Parent validates source bounds; check them again before native aggregation.
  assert(math.type(s.picked)=="integer" and math.type(s.ordered)=="integer" and s.ordered>=1 and
         s.ordered<=1000000 and s.picked>=0 and s.picked<=s.ordered,"invalid source pick count")
  g.ordered_milli=g.ordered_milli+s.ordered*1000;g.picked_milli=g.picked_milli+s.picked*1000
  g.unpicked_milli=g.unpicked_milli+(s.ordered-s.picked)*1000
  rows[#rows+1]=reported
end
local totals=json.array()
for _,g in pairs(groups) do
  -- Do not count unpicked demand twice across lines sharing the same stock,
  -- add reservations to availability, or treat a pick as a posted shipment.
  g.unpicked_exceeds_unreserved=g.unpicked_milli>g.unreserved_milli
  for k,v in pairs(g) do if k:match("_milli$") then g[k]=tostring(v) end end
  totals[#totals+1]=g
end
table.sort(totals,function(a,b)return a.item_id==b.item_id and a.warehouse_id<b.warehouse_id or a.item_id<b.item_id end)
for _,r in ipairs(rows) do
  if r.hold_id then r.remaining_hold_milli=tostring(r.remaining_hold_milli);r.original_hold_milli=tostring(r.original_hold_milli) end
end
io.write(json.encode({groups=totals,lines=rows}),"\n")
