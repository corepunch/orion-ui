local settings=ledger.find("cfg","settings",1)
local incoming_key="QA-BANK-IN"
local outgoing_key="QA-BANK-OUT"
local types={};for _,t in ipairs(ledger.fetch("cfg","doc_types")) do types[t.id]=t end
local documents=ledger.fetch("ib","documents")
local party,supplier,invoice_id,purchase_id
for _,rev in ipairs(ledger.fetch("ib","posting_revisions")) do
  if rev.bank_transaction==incoming_key and rev.action=="post" then
    party=rev.counterparty_id
    local allocations=ledger.fetch("ib","revision_bank_allocations","revision_id",rev.id)
    assert(#allocations==1,"the receipt points to one exact invoice")
    invoice_id=allocations[1].invoice_id
  elseif rev.bank_transaction==outgoing_key and rev.action=="post" then
    supplier=rev.counterparty_id
    local allocations=ledger.fetch("ib","revision_bank_allocations","revision_id",rev.id)
    assert(#allocations==1,"the supplier payment points to one exact invoice")
    purchase_id=allocations[1].invoice_id
  end
end
local old_id,other_id
for _,doc in ipairs(documents) do
  local t=types[doc.doc_type_id]
  if t and t.code=="sale" and doc.counterparty_id==party then
    if doc.date=="2027-01-01" then old_id=doc.id end
    if doc.date=="2027-01-14" then other_id=doc.id end
  end
end
assert(party and supplier and invoice_id and purchase_id and old_id and other_id and invoice_id~=old_id,
  "isolated customer and supplier invoices exist")
local function reasons(row)
  local out={};for code,count in pairs(row and row.reasons or {}) do out[#out+1]=code.."="..count end
  table.sort(out);return table.concat(out,",")
end
local function report(date)
  local result=ledger.automation.preview("report.debt_aging",{as_of=date})
  local receivable,payable
  for _,p in ipairs(result.rows) do
    if p.direction=="receivable" and p.counterparty_id==party then receivable=p end
    if supplier and p.direction=="payable" and p.counterparty_id==supplier then payable=p end
  end
  assert(receivable,"no receivable row at "..date)
  local ar,ap={},{}
  for _,line in ipairs(receivable.invoice_lines or {}) do ar[line.document_id]=line end
  for _,line in ipairs(payable and payable.invoice_lines or {}) do ap[line.document_id]=line end
  return receivable,payable,ar,ap
end
local function line(lines,id,date,row)
  return assert(lines[id],"no invoice line at "..date.." status="..tostring(row.status).." reasons="..reasons(row))
end
local function band(row,name,expected,date)
  local b=assert(row.buckets and row.buckets[name],"missing "..name.." at "..date.." status="..tostring(row.status).." reasons="..reasons(row))
  assert(b.minimum_minor==expected and b.maximum_minor==expected,
    date.." "..name.." expected "..expected.." got "..tostring(b.minimum_minor).."–"..tostring(b.maximum_minor))
end
local gross=assert(ledger.find("ib","documents",invoice_id)).total_minor
assert(gross>0,"fixture invoice has a positive exact local amount")
local before,before_payable,before_lines=report("2027-01-31")
assert(before.status=="exact_bands" and not before.invoice_lines,
  "future payment allocations are invisible before payment: status="..tostring(before.status).." reasons="..reasons(before))
local invoice_count=4
assert(before.raised_minor==invoice_count*gross,
  "pre-payment ledger total expected "..tostring(invoice_count*gross).." got "..tostring(before.raised_minor).." status="..tostring(before.status).." reasons="..reasons(before))
band(before,"days_1_30",gross,"2027-01-31")
band(before,"not_due",gross,"2027-01-31")
band(before,"unknown_due",2*gross,"2027-01-31")
assert(before_payable and before_payable.net_due_minor==gross,"supplier invoice remains open before its payment date")

local paid,paid_payable,paid_lines,paid_purchase_lines=report("2027-02-01")
assert(paid.status=="allocation_exact" and paid_payable and paid_payable.status=="allocation_exact",
  "allocation totals at payment cutoff: receivable="..tostring(paid.status).." payable="..tostring(paid_payable and paid_payable.status).." reasons="..reasons(paid))
local old=line(paid_lines,old_id,"2027-02-01",paid);local newer=line(paid_lines,invoice_id,"2027-02-01",paid)
assert(old.allocated_minor==0 and old.balance_minor==gross and old.bucket=="days_31_60",
  "the older invoice remains open in its own age band; no FIFO allocation")
assert(newer.allocated_minor==gross and newer.balance_minor==0,"only the referenced newer invoice is settled")
local other=line(paid_lines,other_id,"2027-02-01",paid)
assert(other.allocated_minor==0 and other.balance_minor==gross,"the separate unpaid invoice remains open")
assert(paid.net_due_minor==old.balance_minor+other.balance_minor,"net equals independent invoice residuals")
band(paid,"unknown_due",gross,"2027-02-01")
local purchase=line(paid_purchase_lines,purchase_id,"2027-02-01",paid_payable)
assert(purchase.allocated_minor==gross and purchase.balance_minor==0 and paid_payable.net_due_minor==0,
  "supplier invoice is settled by its own outgoing allocation")
band(paid,"days_31_60",gross,"2027-02-01")

local reversed,_,reversed_lines=report("2027-03-01")
local old_after=line(reversed_lines,old_id,"2027-03-01",reversed);local new_after=line(reversed_lines,invoice_id,"2027-03-01",reversed)
assert(old_after.balance_minor==gross and new_after.allocated_minor==0 and new_after.balance_minor==gross,
  "the reversal releases only its referenced invoice at the reversal cutoff")
assert(reversed.net_due_minor==3*gross,
  "cutoff after reversal expected "..tostring(3*gross).." got "..tostring(reversed.net_due_minor))
band(reversed,"days_31_60",gross,"2027-03-01");band(reversed,"not_due",gross,"2027-03-01")
band(reversed,"unknown_due",gross,"2027-03-01")

local replaced,_,replacement_lines=report("2027-03-02")
local old_final=line(replacement_lines,old_id,"2027-03-02",replaced);local new_final=line(replacement_lines,invoice_id,"2027-03-02",replaced)
assert(old_final.balance_minor==gross and new_final.allocated_minor==gross and new_final.balance_minor==0,
  "replacement payment applies only from its own booking date")
assert(replaced.net_due_minor==2*gross,
  "later replacement leaves the older and other invoices open")
band(replaced,"days_31_60",gross,"2027-03-02")
band(replaced,"unknown_due",gross,"2027-03-02")
