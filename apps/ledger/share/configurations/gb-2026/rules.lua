-- Product-review windows are data and are not legal effective/expiry dates.
-- Do not infer a future rate from a year number or use an unreviewed workflow.
-- Calendar arithmetic on already validated civil dates; no timezone or elapsed-hour rounding.
local function civil_day(value)
  local y, m, d = tonumber(value:sub(1,4)), tonumber(value:sub(6,7)), tonumber(value:sub(9,10))
  local offset = ({0,31,59,90,120,151,181,212,243,273,304,334})[m]
  if m > 2 and y%4 == 0 and (y%100 ~= 0 or y%400 == 0) then offset = offset+1 end
  y = y-1
  return 365*y+math.floor(y/4)-math.floor(y/100)+math.floor(y/400)+offset+d
end

local function once_sent(ctx, issue, posting)
  local d = ctx.document
  assert(ctx.type.code == "sale", "The completed-service timing route is only for outgoing full VAT invoices")
  local completion = ledger.invoice.date(d.supply_date,"Completion date")
  local tax = ledger.invoice.date(d.tax_date,"Actual tax point")
  local review
  for _,w in ipairs(ledger.fetch("cfg","workflow_reviews")) do
    if w.family == "gb_completed_service" and completion >= w.valid_from and issue <= w.reviewed_through then
      assert(not review,"Overlapping completed-service timing reviews");review=w
    end
  end
  assert(review and review.code == "gb_oneoff_sent", "Both completion and issue must fall in the reviewed UK service period")
  -- The supply kind is a positive operator attestation, not a guess from an unpaid balance.
  -- The memo identifies the operator's original outbound invoice/dispatch evidence.
  ledger.invoice.required(d.comment,"Reference to the already delivered VAT invoice")
  assert(d.advance_invoice_refs == "" and d.payment_reference == "" and d.correction_of == 0,
         "Earlier invoices, payment evidence and corrections require separate review")
  assert(d.due_date == "" or d.due_date >= issue,"Earlier due terms are outside the reviewed one-off service route")
  local age=civil_day(issue)-civil_day(completion)
  assert(age >= 0 and age <= 30, "Reviewed route covers invoice delivery on completion through 30 calendar days later")
  local expected=age <= 14 and issue or completion
  assert(tax==expected,"Supplied tax point differs from the ordinary 14-day rule: expected " .. expected)
  local org = ledger.find("ib","organizations",1)
  local buyer = ledger.find("ib","counterparties",d.counterparty_id)
  local function domestic(id) return type(id)=="string" and #id==11 and id:match("^GB%d+$") end
  assert(org and buyer and domestic(org.vat_id) and domestic(buyer.vat_id) and org.vat_id ~= buyer.vat_id,
         "Two distinct GB registrations in canonical GB + 9 digit form are required for this route")
  if posting or not d.posted then
    for _,lock in ipairs(ledger.fetch("ib","period_locks")) do
      assert(tax > lock.closed_through,"Tax point is in a closed accounting period; review the original, do not move its date")
    end
  end
end

local function workflow_document(ctx, posting)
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
    assert(d.supply_kind ~= "gb_once_sent", "No reviewed completed-service timing route in the original profile")
    return false
  end
  assert(active.code == "gb_domestic_b2b_service", "Unknown UK workflow")
  assert(ctx.type and (ctx.type.code == "sale" or ctx.type.code == "purchase"),
         "Only domestic service sales and purchases are reviewed in this interval")
  if d.supply_kind == "gb_once_sent" then once_sent(ctx,date,posting)
  else assert(d.supply_date == date and d.tax_date == date,
              "Same-day supply, invoice and tax point required without explicit completed-service issue evidence") end
  assert(not d.discount_terms or d.discount_terms == "", "Discounted invoice terms require a separate calculation")
  ledger.invoice.require_reviewed_domestic_service(ctx)
  return true
end

function validate_domestic_service(ctx)
  if ctx.document.currency_id ~= 0 then error("Foreign currency is not supported by this profile") end
  local newer = workflow_document(ctx, true)
  if ctx.type.vat_book ~= 0 then
    local org, party, lines = ledger.invoice.check(ctx, {country="GB", standard_only=true})
    assert((ctx.document.supply_kind == "services" or ctx.document.supply_kind == "gb_once_sent"), "This profile requires a domestic service supply")
    if newer then ledger.invoice.registered_parties_and_units(org, party, lines); ledger.invoice.outgoing_sequence(ctx) end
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
  local newer = workflow_document(ctx, false)
  local org, party, lines = ledger.invoice.check(ctx, {country="GB", standard_only=true})
  ledger.invoice.required(org.vat_id, "Supplier VAT registration number")
  assert((ctx.document.supply_kind == "services" or ctx.document.supply_kind == "gb_once_sent"), "This profile supports domestic services; goods need inventory and classification rules")
  if newer then ledger.invoice.registered_parties_and_units(org, party, lines); ledger.invoice.outgoing_sequence(ctx) end
end

-- Restricted shared-company authoring, not a general permission to issue or
-- correct invoices. Reuse the ordinary country validation, including lines.
function validate_company_service_facts(ctx)
  local d=ctx.document
  assert(ctx.type.code=="sale" and d.supply_kind=="gb_once_sent" and d.tax_scheme=="ordinary",
         "Unreviewed shared-company service or tax scheme")
  ledger.invoice.required(d.comment,"Source review reference")
  validate_domestic_service(ctx)
end

function refuse_direct_supply_correction()
  error("Use the explicit local credit-note workflow on the issued VAT invoice")
end
