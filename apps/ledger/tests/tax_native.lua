local settings=ledger.find("cfg","settings",1)
local vat=({["de-2026"]=1900,["gb-2026"]=2000,["ie-2026"]=2300,["nz-2026"]=1500,["mt-2026"]=1800})[settings.code]
local function report(f,t)return ledger.automation.preview("report.exact_tax_reconciliation",{date_from=f,date_to=t}) end
local function omission(r,id) for _,v in ipairs(r.omissions) do if v.id==id then return v.reason end end end
local link=assert(ledger.fetch("ib","reversal_links")[1])
local original=ledger.find("ib","documents",link.original_id)
assert(original.date=="2026-08-01")
local function correction(r)
  assert(r.status=="incomplete" and #r.corrections==1)
  local c=r.corrections[1]
  assert(c.original_id==original.id and c.original_number==original.number and c.original_revision_id==link.revision_id)
  assert(c.original_tax_date=="2026-08-01" and c.reversal_booking_date=="2027-01-02" and c.reversal_id==link.reversal_id)
  assert(c.reversal_revision_id~=c.original_revision_id and #c.rates==1)
  local value=c.rates[1]
  assert(value.vat_rate_id==1 and value.net_minor==10000 and value.vat_minor==vat and value.gross_minor==10000+vat)
  assert(omission(r,link.reversal_id):find("separate statutory correction",1,true))
  assert(r.document:find("not credit notes",1,true) and not r.document:find("No unmatched records",1,true))
end
local aug=report("2026-08-01","2026-08-31")
correction(aug)
assert(#aug.documents==1 and aug.documents[1].id==original.id)
assert(aug.groups[1].tax.net_minor==10000 and aug.groups[1].booking.vat_minor==vat)
local jan=report("2027-01-01","2027-01-31")
correction(jan)
assert(#jan.documents==0 and #jan.groups==0)
-- Feed only the report a corrupted copy of a native fetch, without writing
-- records or bypassing the database's production protections.
local original_fetch=ledger.fetch
local function rejected_evidence(table_name,edit)
  ledger.fetch=function(db,table_id,...)
    local rows=original_fetch(db,table_id,...)
    if db=="ib" and table_id==table_name then edit(rows) end
    return rows
  end
  local ok,result=pcall(report,"2026-08-01","2026-08-31")
  ledger.fetch=original_fetch
  assert(ok and result.status=="incomplete" and #result.corrections==0 and #result.documents==0)
  assert(omission(result,original.id))
end
rejected_evidence("reversal_links",function(rows) rows[1].revision_id=0 end)
rejected_evidence("reversal_links",function(rows) rows[#rows+1]=rows[1] end)
rejected_evidence("entries",function(rows)
  for _,row in ipairs(rows) do if row.document_id==link.reversal_id then row.amount_minor=row.amount_minor+1;return end end
  error("test require real reversal entries")
end)
rejected_evidence("entries",function(rows)
  for _,row in ipairs(rows) do if row.document_id==link.reversal_id then row.debit_subconto_id=row.debit_subconto_id+999;return end end
  error("test requires real reversal entries")
end)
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
