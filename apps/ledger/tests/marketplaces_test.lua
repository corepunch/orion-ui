local repo = assert(arg[0]:match("^(.*)apps/ledger/tests/marketplaces_test%.lua$"))
local dir = repo .. "apps/ledger/share/addons/marketplaces/"
local json = dofile(repo .. "share/lua/orion/json.lua")
local api = dofile(dir .. "marketplaces.lua")
local ebay = dofile(dir .. "ebay.lua")
local ozon = dofile(dir .. "ozon.lua")
local transport = dofile(dir .. "transport.lua")
local picking = dofile(repo .. "apps/ledger/share/addons/fulfillment/pick_lists.lua")
local checks = 0
local function eq(a,b)
  checks=checks+1
  assert(a==b,("%s != %s"):format(tostring(a),tostring(b)))
end
local function reject(fn, needle)
  local ok, err=pcall(fn)
  eq(ok,false)
  assert(tostring(err):find(needle,1,true),tostring(err))
end
local function fixture(name)
  local file=assert(io.open(repo .. "apps/ledger/tests/fixtures/marketplaces/" .. name .. ".json","rb"))
  local data=json.decode(file:read("*a")); file:close()
  return data
end
local function ebay_request(data)
  return function(r)
    eq(transport.allowed("ebay","sandbox",r),true)
    assert(r.url:find("limit=2",1,true))
    local pos = assert(tonumber(r.url:match("[?&]offset=(%d+)")))
    if r.url:find("/fulfillment/",1,true) then
      assert(r.url:find("creationdate%3A%5B",1,true))
      return assert(data.orders[1+pos//2])
    else return assert(data.stock[1+pos]) end
  end
end
local options={account="demo", environment="sandbox",page_size=2,max_pages=3,
  from="2026-01-01T00:00:00Z",until_date="2026-01-02T00:00:00Z"}
local opts=api.options(options,json)
local function run(data)
  return api.snapshot("ebay",opts,ebay_request(data),ebay,json)
end
local snap=run(fixture("ebay"))
eq(#snap.orders,4); eq(#snap.availability,5)
eq(snap.orders[1].eligible,true)
eq(snap.orders[1].lines[1].id,"L1")
eq(snap.orders[1].lines[1].sku,"0007")
eq(snap.orders[4].eligible,false)
eq(snap.orders[4].hold_reason,"missing_sku_or_quantity")
eq(snap.orders[4].lines[2].sku,nil)
eq(json.encode(snap):find("PRIVATE",1,true),nil)
local stock={}
for _,x in ipairs(snap.availability) do
  eq(x.available,nil)
  stock[x.source_location or x.sku]=x.listed_total
end
eq(stock["0007"],12); eq(stock["1008"],0); eq(stock.store,2); eq(stock["warehouse-a"],4)
local input=api.picking(snap,json)
eq(#input.orders,3)
eq(input.orders[1].id,"ebay/sandbox/demo/27-10001-00001")
local plan=picking.plan(input,json)
eq(#plan.picks,2)
eq(plan.picks[1].quantity,5)
eq(plan.picks[2].quantity,1)
eq(#plan.picks[1].orders,2)
local html=picking.pick_list(plan)
assert(html:find("00010",1,true) and not html:find("PRIVATE",1,true) and not html:find("OK-ONE",1,true))
local labelled=picking.order_labels(plan)
assert(labelled:find("Not a carrier shipping label",1,true) and not labelled:find("PRIVATE",1,true))
-- Barcode identity must not disappear merely because the SKU and variant match.
input.orders[1].lines[1].barcode="000123"
input.orders[3].lines[1].barcode="000124"
local distinct=picking.plan(input,json)
eq(#distinct.picks,3)
local with_barcodes=picking.pick_list(distinct)
assert(with_barcodes:find("<th>Barcode</th>",1,true) and with_barcodes:find("000123",1,true))
local a=fixture("ebay")
a.orders[1].orders[1].fulfillmentStartInstructions[2]={fulfillmentInstructionsType="DIGITAL"}
eq(run(a).orders[1].eligible,false)
a=fixture("ebay"); a.orders[1].orders[1].orderPaymentStatus="PENDING"
eq(run(a).orders[1].hold_reason,"not_confirmed_paid")
a=fixture("ebay"); a.orders[1].orders[1].cancelStatus=nil
eq(run(a).orders[1].hold_reason,"cancellation_unknown_or_pending")
for _, state in ipairs({"IN_PROGRESS","CANCELED","CANCEL_REQUESTED","UNRECOGNIZED","NONE",""}) do
  a=fixture("ebay"); a.orders[1].orders[1].cancelStatus.cancelState=state
  local order=run(a).orders[1]
  eq(order.eligible,false)
  eq(order.hold_reason,"cancellation_unknown_or_pending")
end
a=fixture("ebay"); a.orders[1].orders[1].lineItems[1].lineItemFulfillmentStatus="FULFILLED"
eq(run(a).orders[1].hold_reason,"line_not_unstarted")
a=fixture("ebay"); a.orders[2].orders[1].orderId=a.orders[1].orders[1].orderId
reject(function() run(a) end,"duplicate eBay order")
a=fixture("ebay"); a.stock[1].next="https://other.example/sell/inventory/v1/inventory_item?offset=1"
reject(function() run(a) end,"inventory continuation")
a=fixture("ebay"); a.stock[1].next=a.stock[1].next:gsub("offset=1","offset=0")
reject(function() run(a) end,"inventory offset")
a=fixture("ebay"); a.orders[2].total=5
reject(function() run(a) end,"result changed")
local failopts=api.options(options,json); failopts.max_pages=1
reject(function() api.snapshot("ebay",failopts,ebay_request(fixture("ebay")),ebay,json) end,"no partial snapshot")
local wrong=api.options(options,json); wrong.mode="availability"
local only=api.snapshot("ebay",wrong,ebay_request(fixture("ebay")),ebay,json)
eq(#only.orders,0); reject(function() api.picking(only,json) end,"does not contain orders")
reject(function() api.options({account="demo",token="secret"},json) end,"keep credentials out")
reject(function() api.options({account="demo",from="2026-02-31T00:00:00Z",until_date=opts.until_date},json) end,"increasing")

for _, bad in ipairs({
  "https://api.sandbox.ebay.com.attacker.invalid/sell/fulfillment/v1/order",
  "https://api.sandbox.ebay.com@attacker.invalid/sell/fulfillment/v1/order",
  "https://api.sandbox.ebay.com/sell/fulfillment/v1/order/1/issue_refund",
  "https://api.sandbox.ebay.com/sell/fulfillment/v1/order?limit=1#x",
  "https://api.ebay.com/sell/fulfillment/v1/order",
}) do eq(not transport.allowed("ebay","sandbox",{method="GET",url=bad}),true) end
eq(not transport.allowed("ebay","sandbox",{method="POST",url="https://api.sandbox.ebay.com/sell/fulfillment/v1/order"}),true)
eq(not transport.allowed("ozon","production",{method="POST",url="https://api-seller.ozon.ru/v2/posting/fbs/ship",body={}}),true)

local of=fixture("ozon")
local idx={}
local endpoints={["/v4/posting/fbs/list"]="fbs",["/v3/posting/fbo/list"]="fbo",["/v4/product/info/stocks"]="stocks"}
local osnap=api.snapshot("ozon",api.options({
  account="demo",page_size=2,max_pages=3,from=opts.from,until_date=opts.until_date
},json),function(r)
  eq(transport.allowed("ozon","production",r),true)
  local path=r.url:match("^https://api%-seller%.ozon%.ru(.*)")
  local key=assert(endpoints[path])
  idx[key]=(idx[key] or 0)+1
  return assert(of[key][idx[key]])
end,ozon,json)
eq(osnap.provider,"ozon")
eq(#osnap.availability,4)
eq(osnap.orders[1].lines[1].source_item_id,"1904686181")
eq(api.picking(osnap,json).orders[1].id:sub(1,21),"ozon/production/demo/")
-- Exercise the durable workflow using the same normalized adapter output.
local workflow=dofile(dir.."reconciliation.lua")
local ws=workflow.new()
local ids=workflow.sync(ws,snap,100,json)
eq(ids.inserted,4)
eq(workflow.sync(ws,snap,100,json).unchanged,4)
local first=snap.orders[1]
local line=first.lines[1]
eq(workflow.report(ws,json).orders[1].lines[1].issue,"unresolved_sku")
eq(#workflow.picks(ws,json).orders,0)
reject(function() workflow.scan(ws,first.id,"00010","unresolved") end,"unresolved SKU")
workflow.map(ws,line.sku,line.variant,"LEDGER-ITEM-7","0000123")
eq(workflow.report(ws,json).orders[1].lines[1].item_id,"LEDGER-ITEM-7")
reject(function() workflow.map(ws,"AMB-OTHER",nil,"DIFFERENT-ITEM","0000123") end,"different Ledger item")
eq(workflow.picks(ws,json).orders[1].lines[1].quantity,2)
reject(function() workflow.scan(ws,first.id,"123","wrong") end,"does not belong")
eq(workflow.scan(ws,first.id,"0000123","scan-1").picked,1)
ws=workflow.open(json.decode(json.encode(ws)))
eq(workflow.sync(ws,snap,101,json).unchanged,4)
eq(ws.orders[first.id].revision,1)
eq(workflow.scan(ws,first.id,"0000123","scan-1").replayed,true)
reject(function() workflow.scan(ws,first.id,"123","scan-1") end,"different barcode")
eq(workflow.picks(ws,json).orders[1].lines[1].quantity,1)
reject(function() workflow.pack(ws,first.id) end,"not completely picked")
eq(workflow.scan(ws,first.id,"0000123","scan-2").picked,2)
reject(function() workflow.scan(ws,first.id,"0000123","scan-3") end,"already been picked")
workflow.pack(ws,first.id)
eq(workflow.report(ws,json).orders[1].status,"packed")
local pdf="%PDF-1.4\nfixture binary \0\255\n%%EOF\n"
reject(function() workflow.attach(ws,first.id,"tracking-1","<html>internal label</html>") end,"carrier-label PDF")
workflow.attach(ws,first.id,"tracking-1",pdf)
workflow.attach(ws,first.id,"tracking-1",pdf)
reject(function() workflow.attach(ws,first.id,"tracking-2",pdf) end,"already assigned")
eq(workflow.label(workflow.open(json.decode(json.encode(ws))),first.id,"tracking-1"),pdf)
local changed=json.decode(json.encode(snap))
changed.orders[1].lines[1].quantity=3
reject(function() workflow.sync(ws,changed,101,json) end,"conflicting observations")
eq(workflow.sync(ws,changed,102,json).updated,1)
eq(workflow.sync(ws,snap,100,json).stale,4)
eq(workflow.report(ws,json).orders[1].status,"needs_review")
eq(workflow.report(ws,json).orders[1].previous_picks[line.id].picked,2)
reject(function() workflow.label(ws,first.id,"tracking-1") end,"no longer approved")
workflow.restart(ws,first.id)
reject(function() workflow.scan(ws,first.id,"0000123","scan-2") end,"earlier pick")
eq(workflow.picks(ws,json).orders[1].lines[1].quantity,3)
local cancelled=json.decode(json.encode(changed))
cancelled.orders[1].status="CANCELLED"
cancelled.orders[1].eligible=false
cancelled.orders[1].hold_reason="cancelled"
eq(workflow.sync(ws,cancelled,103,json).updated,1)
eq(workflow.report(ws,json).orders[1].status,"cancelled")
reject(function() workflow.sync(ws,changed,104,json) end,"cannot be reopened")
reject(function() workflow.sync(ws,osnap,104,json) end,"different seller")
-- Partial windows omit rather than delete existing orders.
local partial=json.decode(json.encode(cancelled)); table.remove(partial.orders,1)
eq(workflow.sync(ws,partial,104,json).unchanged,3)
eq(#workflow.report(ws,json).orders,4)
eq(workflow.report(ws,json).availability,nil)
-- A bad row never commits earlier changes in the same import call.
local malformed=json.decode(json.encode(partial))
malformed.orders[1].status="NEW"
malformed.orders[2].lines[1].quantity=-1
local before=json.encode(ws)
reject(function() workflow.sync(ws,malformed,105,json) end,"invalid marketplace integer")
eq(json.encode(ws),before)
local ambiguous=json.decode(json.encode(snap))
local dupe=json.decode(json.encode(ambiguous.orders[1].lines[1])); dupe.id="SECOND"
table.insert(ambiguous.orders[1].lines,dupe)
local example=workflow.new()
workflow.sync(example,ambiguous,200,json)
workflow.map(example,line.sku,line.variant,"LEDGER-ITEM-7","0000123")
reject(function() workflow.scan(example,first.id,"0000123","ambiguous") end,"ambiguous barcode")
eq(next(example.orders[first.id].picked),nil)
print(("Marketplace pipeline: %d checks passed"):format(checks))
