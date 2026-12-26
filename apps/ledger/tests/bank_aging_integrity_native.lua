local counterparty
for _,revision in ipairs(ledger.fetch("ib","posting_revisions")) do
  if revision.bank_transaction=="QA-BANK-IN" and revision.action=="post" then counterparty=revision.counterparty_id end
end
assert(counterparty,"fixture receipt revision is present")
local report=ledger.automation.preview("report.debt_aging",{as_of="2027-02-01"})
for _,row in ipairs(report.rows) do
  if row.direction=="receivable" and row.counterparty_id==counterparty then
    assert(row.status=="blocked" and row.reasons.allocation_integrity==1,
      "corrupt allocation/reversal evidence must block the customer row; status="..tostring(row.status))
    assert(row.net_due_minor==nil and row.buckets==nil and row.invoice_lines==nil and row.raised_minor==nil,
      "blocked allocation evidence must expose no apparently reconciled totals")
    return
  end
end
assert(false,"missing allocation evidence must not hide the customer bank movement")
