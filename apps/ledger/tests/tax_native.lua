local settings=ledger.find("cfg","settings",1)
local vat=({["de-2026"]=1900,["gb-2026"]=2000,["ie-2026"]=2300,["nz-2026"]=1500,["mt-2026"]=1800})[settings.code]
local function report(f,t)return ledger.automation.preview("report.exact_tax_reconciliation",{date_from=f,date_to=t}) end
local function omission(r,id) for _,v in ipairs(r.omissions) do if v.id==id then return v.reason end end end
local link=assert(ledger.fetch("ib","reversal_links")[1])
local original=ledger.find("ib","documents",link.original_id)
assert(original.date=="2026-08-01")
local aug=report("2026-08-01","2026-08-31")
assert(aug.status=="incomplete" and omission(aug,link.original_id):find("reversal",1,true) and #aug.documents==0)
local jan=report("2027-01-01","2027-01-31")
assert(jan.status=="incomplete" and omission(jan,link.reversal_id):find("Unmatched",1,true) and #jan.documents==0)
local dec=report("2026-12-01","2026-12-31")
assert(dec.status=="incomplete" and #dec.documents==4)
local g=assert(dec.groups[1]);assert(#dec.groups==1 and g.book==1 and g.vat_rate_id==1)
for _,v in ipairs({g.tax,g.booking}) do assert(v.documents==4 and v.net_minor==40000 and v.vat_minor==4*vat and v.gross_minor==40000+4*vat) end
local adj
for _,e in ipairs(ledger.fetch("ib","entries")) do if e.debit_id==(settings.code=="de-2026" and 11 or 3) and e.amount==1.23 and e.date=="2026-12-01" then adj=e.document_id end end
assert(adj and omission(dec,adj):find("Unmatched",1,true))
for _,row in ipairs(dec.omissions) do if row.id==adj then assert(row.unmatched_entries==1 and #row.entry_ids==1) end end
assert(dec.document:find("INCOMPLETE",1,true))
for _,bad in ipairs({{date_from="2027-02-29",date_to="2027-03-01"},{date_from="2027-03-01",date_to="2027-01-01"}}) do assert(not pcall(ledger.automation.preview,"report.exact_tax_reconciliation",bad)) end
