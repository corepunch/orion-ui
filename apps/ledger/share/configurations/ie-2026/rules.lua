-- Historical country behavior and current issuance are separate review windows.
local function active(ctx)
  local date=ledger.invoice.date(ctx.document.date,"Invoice date")
  for _,w in ipairs(ledger.fetch("cfg","workflow_reviews")) do
    if w.family=="ie_domestic_vat" and date>=w.valid_from and date<=w.reviewed_through then return w end
  end
  error("No reviewed Irish workflow covers this date")
end

local function validate(ctx,window)
  local d=ctx.document
  assert(d.currency_id==0, "Foreign currency is unsupported")
  if window.code=="ie_legacy_2026" then
    if ctx.type.vat_book~=0 then
      ledger.invoice.check(ctx,{country="IE",standard_only=true})
      assert(d.supply_kind=="services","This profile requires a domestic service supply")
      assert(d.tax_date<=window.reviewed_through, "Tax point outside original review")
    end
    for _,line in ipairs(ledger.fetch("ib","doc_lines","document_id",d.id)) do
      local rate=ledger.find("cfg","vat_rates",line.vat_rate_id)
      assert(rate and rate.code=="standard" and line.quantity>=0 and line.price>=0,"Unsupported rate or credit")
    end
    return
  end
  assert(window.code=="ie_mgmt_2027" and (ctx.type.code=="sale" or ctx.type.code=="purchase"),
    "Only ordinary domestic management consultancy sales and purchases are reviewed in this interval")
  assert(d.supply_kind=="ie_mgmt","For verified management consultancy enter ie_mgmt as Supply kind; other classes are not reviewed")
  assert(d.date==d.tax_date and d.date==d.supply_date,"Same-day issue, supply and tax point required; advances/deferred points are not supported")
  assert(not d.discount_terms or d.discount_terms=="","Discount adjustments are not supported")
  local org,party,lines=ledger.invoice.check(ctx,{country="IE",standard_only=true})
  ledger.invoice.registered_parties_and_units(org,party,lines)
  assert(org.vat_id~=party.vat_id,"Separate customer and supplier registrations required for this workflow")
  local expected=assert(ledger.invoice.classified_rate(d.supply_kind,d.date),"No reviewed activity classification")
  for _,line in ipairs(lines) do assert(line.vat_rate_id==expected,"Rate does not match the reviewed activity") end
  ledger.invoice.outgoing_sequence(ctx)
end

function validate_domestic_service(ctx) validate(ctx,active(ctx)) end
function validate_invoice(ctx)
  local w=active(ctx)
  validate(ctx,w)
  local org=assert(ledger.find("ib","organizations",1))
  ledger.invoice.required(org.vat_id,"Supplier VAT registration number")
end
