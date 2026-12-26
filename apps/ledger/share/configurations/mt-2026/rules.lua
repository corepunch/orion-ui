-- Reject cases this development profile cannot calculate accurately.
local function legacy_post(ctx)
  if ctx.document.currency_id ~= 0 then error("Foreign currency is not supported by this profile") end
  if ctx.document.date < "2026-01-01" or ctx.document.date > "2026-12-31" then
    error("This configuration has only been reviewed for 2026")
  end
  if ctx.type.vat_book ~= 0 then
    ledger.invoice.check(ctx, {country="MT",standard_only=true})
    assert(ctx.document.tax_date<="2026-12-31","Tax point outside original 2026 review")
    assert(ctx.document.supply_kind=="services", "This profile requires a domestic service supply")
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

local function legacy_invoice(ctx)
  local org,buyer = ledger.invoice.check(ctx, {country="MT",standard_only=true})
  ledger.invoice.required(org.vat_id,"Supplier VAT identification number")
  assert(ctx.document.supply_kind=="services", "This profile supports domestic services; goods need inventory and classification rules")
  assert(org.registration_kind=="article10", "A Maltese tax invoice requires an Article 10 supplier")
  assert(buyer.registration_kind=="article10", "Use a fiscal receipt workflow for an Article 11 customer")
  ledger.invoice.required(buyer.vat_id,"Customer VAT identification number")
  ledger.invoice.date(buyer.vat_verified_on,"Customer VAT verification date")
  ledger.invoice.required(buyer.vat_verification_reference,"Customer VAT verification reference")
  assert(buyer.vat_verified_on<=ctx.document.date,"Customer VAT verification must not be dated after the invoice")
end

local function current_window(ctx)
  local date=ledger.invoice.date(ctx.document.date,"Invoice date")
  local selected
  for _,w in ipairs(ledger.fetch("cfg","workflow_reviews")) do
    if w.family=="mt_domestic_vat" and date>=w.valid_from and date<=w.reviewed_through then
      assert(not selected,"Overlapping Maltese domestic VAT workflow reviews")
      selected=w
    end
  end
  return assert(selected,"No reviewed Maltese workflow covers this date").code
end

local function verified(p,date)
  assert(p.registration_kind=="article10","This workflow requires two Article 10 businesses; Article 11 is a different regime")
  assert((p.vat_id or ""):match("^MT%d%d%d%d%d%d%d%d$"),"MT VAT ID required; the identifier format does not establish registration")
  ledger.invoice.date(p.vat_verified_on,"Documented VAT verification date")
  ledger.invoice.required(p.vat_verification_reference,"Documented VAT verification reference")
  assert(p.vat_verified_on<=date,"VAT verification cannot be later than the invoice")
end

local function art10(ctx)
  local d=ctx.document
  assert(ctx.type.code=="sale" or ctx.type.code=="purchase","Only reviewed service sales or received supplier invoices")
  assert(d.supply_kind=="mt_it_support","Select mt_it_support for eligible domestic on-site software support; no inference from item names")
  assert(d.date==d.tax_date and d.date==d.supply_date,"Same-day issue/supply/tax point required; no advances")
  assert(not d.discount_terms or d.discount_terms=="","Discount adjustments are not supported")
  ledger.invoice.require_reviewed_domestic_service(ctx)
  local org,party,lines=ledger.invoice.check(ctx,{country="MT",standard_only=true})
  local supplier=ctx.type.code=="sale" and org or party
  local buyer=ctx.type.code=="sale" and party or org
  verified(supplier,d.date);verified(buyer,d.date)
  assert(supplier.vat_id~=buyer.vat_id,"Supplier and recipient need distinct VAT registrations")
  local rate=assert(ledger.invoice.classified_rate(d.supply_kind,d.date),"No reviewed tax classification")
  for _,l in ipairs(lines) do
    local item=assert(ledger.find("ib","items",l.item_id))
    local unit=assert(ledger.find("cfg","units",item.unit_id),"Missing service unit")
    assert(unit.code=="HUR" and unit.name~="","This workflow requires an hourly service")
    assert(l.vat_rate_id==rate and l.quantity>0 and l.price>0,"Only positive taxable service lines at the reviewed standard rate")
  end
  ledger.invoice.outgoing_sequence(ctx)
end

function validate_domestic_service(ctx)
  local code=current_window(ctx)
  if code=="mt_legacy_2026" then return legacy_post(ctx) end
  assert(code=="mt_art10_2027","Unknown Malta workflow");art10(ctx)
end

function validate_invoice(ctx)
  local code=current_window(ctx)
  if code=="mt_legacy_2026" then
    assert(ctx.document.tax_date<="2026-12-31","Tax point outside original 2026 review")
    return legacy_invoice(ctx)
  end
  assert(code=="mt_art10_2027" and ctx.type.code=="sale","No buyer-created tax invoice")
  art10(ctx)
end

-- Shared-company authoring qualifies only the existing 2027 reviewed sale,
-- never old generic profiles, purchases or an automatically inferred supply.
function validate_company_service_facts(ctx)
  local d=ctx.document
  assert(ctx.type.code=="sale" and d.supply_kind=="mt_it_support" and d.tax_scheme=="ordinary",
         "Unreviewed shared-company service or tax scheme")
  assert(current_window(ctx)=="mt_art10_2027","No reviewed shared-company workflow covers this date")
  ledger.invoice.required(d.comment,"Source review reference")
  for _,line in ipairs(ledger.fetch("ib","doc_lines","document_id",d.id)) do
    local item=assert(ledger.find("ib","items",line.item_id),"Missing service item")
    assert(item.kind=="service","Use an explicitly classified service item")
  end
  validate_domestic_service(ctx)
end

function refuse_direct_supply_correction()
  error("Use the explicit local credit-note workflow on the issued VAT invoice")
end
