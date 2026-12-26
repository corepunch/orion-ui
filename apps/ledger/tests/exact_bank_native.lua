local sources = {
  ["QA-BANK-1"] = {amount=11005, debit=1, credit=2, allocated={1004, 10001}},
  ["QA-BANK-2"] = {amount=12000, debit=4, credit=1, allocated={12000}},
  ["QA-BANK-3"] = {amount=12000, debit=1, credit=2, allocated={12000}},
}
for _, revision in ipairs(ledger.fetch("ib", "posting_revisions")) do
  local expected = sources[revision.bank_transaction]
  if expected then
    sources[revision.bank_transaction] = nil
    assert(revision.exact_money and revision.vat_minor == 0 and revision.total_minor == expected.amount)
    assert(revision.bank_account_number == "QA-BOOK-BANK" and revision.counterparty_id > 0)
    local allocations = ledger.fetch("ib", "revision_bank_allocations", "revision_id", revision.id)
    assert(#allocations == #expected.allocated)
    local amounts = {}
    for _, allocation in ipairs(allocations) do
      local invoice = assert(ledger.find("ib", "posting_revisions", allocation.invoice_revision_id))
      assert(invoice.document_id == allocation.invoice_id and invoice.exact_money and invoice.total_minor == 12000)
      amounts[#amounts+1] = allocation.amount_minor
    end
    table.sort(amounts)
    for i, amount in ipairs(expected.allocated) do assert(amounts[i] == amount) end
    local actual = ledger.fetch("ib", "entries", "document_id", revision.document_id)
    local original = ledger.fetch("ib", "revision_entries", "revision_id", revision.id)
    for _, entries in ipairs({actual, original}) do
      assert(#entries == 1)
      local entry = entries[1]
      assert(entry.exact_money and entry.amount_minor == expected.amount and entry.date == revision.date)
      assert(entry.debit_id == expected.debit and entry.credit_id == expected.credit)
    end
    if revision.bank_transaction == "QA-BANK-1" then
      local links = ledger.fetch("ib", "reversal_links", "original_id", revision.document_id)
      assert(#links == 1 and links[1].revision_id == revision.id)
      local reverse = ledger.fetch("ib", "entries", "document_id", links[1].reversal_id)
      assert(#reverse == 1 and reverse[1].exact_money and reverse[1].date == "2027-03-01")
      assert(reverse[1].amount_minor == 11005 and reverse[1].debit_id == 2 and reverse[1].credit_id == 1)
    end
  end
end
assert(next(sources) == nil)
local function vat(from, to)
  local r = ledger.automation.preview("report.exact_tax_reconciliation", {date_from=from, date_to=to})
  assert(#r.omissions == 0)
  return r
end
local january = vat("2027-01-01", "2027-01-31")
assert(#january.documents == 4 and #january.groups == 2)
for _, group in ipairs(january.groups) do
  local count = group.book == 1 and 3 or 1
  for _, total in ipairs({group.tax, group.booking}) do
    assert(total.documents == count and total.net_minor == count * 10000)
    assert(total.vat_minor == count * 2000 and total.gross_minor == count * 12000)
  end
end
for _, period in ipairs({{"2027-02-01", "2027-02-28"}, {"2027-03-01", "2027-03-31"}}) do
  local result = vat(period[1], period[2])
  assert(#result.documents == 0 and #result.groups == 0)
end
