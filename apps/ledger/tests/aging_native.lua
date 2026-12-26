local settings=ledger.find("cfg","settings",1)
local gross=10000+({["de-2026"]=1900,["gb-2026"]=2000,["ie-2026"]=2300,["nz-2026"]=1500,["mt-2026"]=1800})[settings.code]
local p={};for _,r in ipairs(ledger.fetch("ib","counterparties")) do p[r.name]=r.id end
local function report(date)
  local r=ledger.automation.preview("report.debt_aging",{as_of=date})
  assert(r.configuration==settings.code and r.currency==settings.currency_code and r.as_of==date and r.format=="html")
  local by={receivable={},payable={}}
  for _,row in ipairs(r.rows) do by[row.direction][row.counterparty_id]=row end
  return by,r.document
end
local function ar(by,name)return assert(by.receivable[p[name]]) end
local function bcheck(row,k,minimum,maximum) local b=assert(row.buckets[k]);assert(b.minimum_minor==minimum and b.maximum_minor==maximum,k..": "..tostring(b.minimum_minor).."-"..tostring(b.maximum_minor)) end
local early=report("2026-12-30")
assert(ar(early,"AGING-QA-B").raised_minor==4*gross,"later booking or draft must not participate")
local at=report("2026-12-31");local a=ar(at,"AGING-QA-A <&>");local b=ar(at,"AGING-QA-B");local payable=at.payable[p["AGING-QA-B"]]
assert(a.status=="exact_bands" and a.net_due_minor==2*gross and a.opposite_minor==0)
bcheck(a,"days_over_90",gross,gross);bcheck(a,"not_due",gross,gross)
assert(b.status=="exact_bands" and b.net_due_minor==5*gross and b.opposite_minor==0)
for _,k in ipairs({"not_due","days_1_30","days_31_60","days_61_90","unknown_due"}) do bcheck(b,k,gross,gross) end
bcheck(b,"days_over_90",0,0)
assert(payable and payable.status=="exact_bands" and payable.net_due_minor==gross);bcheck(payable,"days_1_30",gross,gross)
for _,name in ipairs({"AGING-QA-C","AGING-QA-FX"}) do local v=ar(at,name);assert(v.status=="blocked" and not v.net_due_minor and not v.buckets and #v.unknown_entry_ids>0) end
assert(at.receivable[0] and at.receivable[0].reasons.missing_party and at.receivable[0].status=="blocked")
local unusual=ar(at,"AGING-QA-DUE");assert(unusual.net_due_minor==gross);bcheck(unusual,"unknown_due",gross,gross)
assert(ar(at,"AGING-QA-C").reasons.legacy_money==1 and not ar(at,"AGING-QA-C").reasons.foreign_currency)
assert(ar(at,"AGING-QA-FX").reasons.foreign_currency==1 and ar(at,"AGING-QA-FX").reasons.legacy_money==1)
local late,html=report("2027-01-03");a=ar(late,"AGING-QA-A <&>")
assert(a.status=="range_required" and a.raised_minor==2*gross and a.opposite_minor==gross and a.net_due_minor==gross and a.excess_minor==0)
bcheck(a,"days_over_90",0,gross);bcheck(a,"not_due",0,gross)
local next=ar(late,"AGING-QA-B");assert(next.net_due_minor==5*gross);bcheck(next,"days_31_60",gross,gross);bcheck(next,"days_61_90",gross,gross);bcheck(next,"days_over_90",gross,gross)
assert(html:find("AGING-QA-A &lt;&amp;&gt;",1,true) and not html:find("AGING-QA-A <&>",1,true))
assert(html:find("Unattributed offset",1,true) and html:find("Review required",1,true))
for _,bad in ipairs({"2027-02-29","2026-13-01","TODAY","2027-1-01"}) do assert(not pcall(ledger.automation.preview,"report.debt_aging",{as_of=bad})) end
assert(not pcall(ledger.automation.preview,"report.debt_aging",{as_of="2027-01-03",execute=true}))
