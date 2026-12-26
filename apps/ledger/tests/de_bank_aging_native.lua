local party,invoice_id
for _,rev in ipairs(ledger.fetch("ib","posting_revisions")) do
  if rev.action=="post" and rev.bank_transaction=="QA-DE-PARTIAL" then
    party=rev.counterparty_id
    local rows=ledger.fetch("ib","revision_bank_allocations","revision_id",rev.id)
    assert(#rows==1 and rows[1].amount_minor==4001)
    invoice_id=rows[1].invoice_id
  end
end
assert(party and invoice_id)
for _,case in ipairs({
  {"2027-01-31",23800,0,"exact_bands"},
  {"2027-02-01",19799,4001,"allocation_exact"},
  {"2027-02-12",11900,11900,"allocation_exact"},
  {"2027-03-01",15901,7899,"allocation_exact"},
}) do
  local report=ledger.automation.preview("report.debt_aging",{as_of=case[1]})
  local customer
  for _,row in ipairs(report.rows) do
    if row.counterparty_id==party and row.direction=="receivable" then customer=row end
  end
  assert(customer and customer.net_due_minor==case[2] and customer.bank_allocated_minor==case[3] and
    customer.status==case[4],"unexpected DE aging evidence at "..case[1]..": "..
    tostring(customer and customer.status).."; "..tostring(customer and customer.net_due_minor))
  for _,line in ipairs(customer.invoice_lines or {}) do
    assert(line.gross_minor==11900 and line.allocated_minor==(line.document_id==invoice_id and case[3] or 0))
  end
end
