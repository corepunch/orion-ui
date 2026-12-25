-- Product-review windows are data and are not legal effective/expiry dates.
-- Do not infer a future rate from a year number or use an unreviewed workflow.
local function workflow_document(ctx)
  local d = ctx.document
  local date = ledger.invoice.date(d.date, "Document date")
  local active
  for _, window in ipairs(ledger.fetch("cfg", "workflow_reviews")) do
    if window.family == "gb_domestic_vat" and date >= window.valid_from and date <= window.reviewed_through then
      assert(not active, "Overlapping UK workflow review windows")
      active = window
    end
  end
  assert(active, "No reviewed UK workflow covers this document date")
  if active.code == "gb_legacy_2026" then
    -- The legacy profile did not accept a standard tax point after its review
    -- window. Its historical invoice IDs, posting behavior and reprints survive.
    if d.tax_date and d.tax_date ~= "" and ctx.type and ctx.type.vat_book ~= 0 then
      assert(d.tax_date <= active.reviewed_through, "Tax point outside original review")
    end
    return false
  end
  assert(active.code == "gb_domestic_b2b_service", "Unknown UK workflow")
  assert(ctx.type and (ctx.type.code == "sale" or ctx.type.code == "purchase"),
         "Only domestic service sales and purchases are reviewed in this interval")
  assert(d.supply_date == date and d.tax_date == date,
         "This workflow requires same-day supply, invoice and tax point; advances/deferred points are not implemented")
  assert(not d.discount_terms or d.discount_terms == "", "Discounted invoice terms require a separate calculation")
  return true
end

-- This slice supports one outgoing sequence per infobase. Separate series,
-- self-billing, gaps and cancelled numbers require a separately evidenced flow.
local function issued_sequence(ctx)
  if ctx.type.code ~= "sale" then return end -- Incoming supplier numbering is not ours to assign.
  local d = ctx.document
  local function serial(number)
    local prefix = ctx.type.prefix
    if number:sub(1, #prefix) ~= prefix then return nil end
    local suffix = number:sub(#prefix + 1)
    if #suffix > 9 or not suffix:match("^%d+$") then return nil end
    return tonumber(suffix)
  end
  local seq = assert(serial(d.number), "Use the configured outgoing invoice number series")
  local previous = 0
  for _, other in ipairs(ledger.fetch("ib", "documents")) do
    if other.id ~= d.id and other.doc_type_id == d.doc_type_id and other.posted then
      local n = assert(serial(other.number), "Existing invoice uses a different series; a series migration is required")
      local earlier = other.date < d.date or (other.date == d.date and other.id < d.id)
      if earlier then previous = math.max(previous, n)
      else assert(n > seq, "Outgoing invoice sequence would overlap a later invoice") end
    end
  end
  assert(seq == previous + 1, "Use the next number in the outgoing invoice series")
end

local function require_reviewed_b2b(org, party, lines)
  ledger.invoice.required(org.vat_id, "Organization VAT registration number")
  ledger.invoice.required(party.vat_id, "Counterparty VAT registration number")
  assert(org.registration_kind == "vat" and party.registration_kind == "vat", "This workflow is for VAT-registered businesses")
  for _, line in ipairs(lines) do
    local item = assert(ledger.find("ib", "items", line.item_id), "Missing service")
    local unit = assert(ledger.find("cfg", "units", item.unit_id), "Service line requires a unit")
    ledger.invoice.required(unit.name, "Extent/unit of service")
    assert(line.quantity > 0 and line.price >= 0, "Positive service quantity and nonnegative price required")
  end
end

function validate_domestic_service(ctx)
  if ctx.document.currency_id ~= 0 then error("Foreign currency is not supported by this profile") end
  local newer = workflow_document(ctx)
  if ctx.type.vat_book ~= 0 then
    local org, party, lines = ledger.invoice.check(ctx, {country="GB", standard_only=true})
    assert(ctx.document.supply_kind == "services", "This profile requires a domestic service supply")
    if newer then require_reviewed_b2b(org, party, lines); issued_sequence(ctx) end
  end
  local lines = ledger.fetch("ib", "doc_lines", "document_id", ctx.document.id)
  if ctx.type.vat_book ~= 0 and #lines == 0 then error("Tax invoices require itemised lines") end
  for _, line in ipairs(lines) do
    local rate = ledger.find("cfg", "vat_rates", line.vat_rate_id)
    if not rate or rate.code ~= "standard" then
      error("Only ordinary domestic standard-rated services are verified; reduced/zero/special treatments require implementation")
    end
    if line.quantity < 0 or line.price < 0 then error("Use a supported correction workflow; credit notes are not implemented") end
  end
end

function validate_invoice(ctx)
  local newer = workflow_document(ctx)
  local org, party, lines = ledger.invoice.check(ctx, {country="GB", standard_only=true})
  ledger.invoice.required(org.vat_id, "Supplier VAT registration number")
  assert(ctx.document.supply_kind == "services", "This profile supports domestic services; goods need inventory and classification rules")
  if newer then require_reviewed_b2b(org, party, lines); issued_sequence(ctx) end
end
