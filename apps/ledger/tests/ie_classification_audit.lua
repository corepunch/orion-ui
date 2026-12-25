-- Operator-independent update witness, not a financial posting or a credit-note issuer.
-- Reads the actual data-only country config via the normal authoring helper's JSON.
local root=assert(arg[1])
local json=assert(loadfile(root.."/../../share/lua/orion/json.lua"))()
local cfg=json.decode(io.read("*a"))
ledger={fetch=function(db,table_name) assert(db=="cfg"); return assert(cfg[table_name]) end}
assert(loadfile(root.."/share/stdplugs/30-invoices.lua"))()
local function rate(activity,date)
  local id=ledger.invoice.classified_rate(activity,date)
  for _,r in ipairs(cfg.vat_rates) do if r.id==id then return r.rate end end
end
assert(rate("ie_cater_food","2026-06-30")==13.5)
assert(rate("ie_cater_food","2026-07-01")==9)
assert(rate("ie_cater_food","2027-01-01")==9)
assert(rate("ie_cater_food","2028-01-01")==nil)
assert(rate("ie_mgmt","2027-01-01")==23)
for _,activity in ipairs({"takeaway","alcohol","bottled_water","soft_drinks","livestock","farm_compensation"}) do
  assert(not rate(activity,"2026-07-01"))
end
-- Updating numeric rate rows alone would miss this change. A reviewer's
-- independently recorded original invoice ID/date/rate survives the update.
local archive={
  A={issued="2026-06-30",rate=13.5,activity="ie_cater_food"},
  B={issued="2026-07-01",rate=9,activity="ie_cater_food"},
}
local function adjustment_expected(original_ref,credit_date)
  local original=assert(archive[original_ref],"Missing original reference")
  assert(credit_date>=original.issued and rate(original.activity,original.issued)==original.rate,"Review original")
  return original.rate
end
assert(adjustment_expected("A","2026-07-15")==13.5)
assert(adjustment_expected("B","2026-07-15")==9)
assert(not pcall(adjustment_expected,"unknown","2026-07-15"))
assert(not pcall(adjustment_expected,"B","2026-06-30"))
archive.A.rate=9;assert(not pcall(adjustment_expected,"A","2026-07-15"))
print("IE reference audit: July eligibility changed, original June/July references remain distinct; no credit issued.")
