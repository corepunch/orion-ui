-- Reject cases this development profile cannot calculate accurately.
local function legacy(ctx)
  if ctx.document.currency_id ~= 0 then error("Foreign currency is not supported by this profile") end
  if ctx.document.date < "2026-01-01" or ctx.document.date > "2026-12-31" then
    error("This configuration has only been reviewed for 2026")
  end
  if ctx.type.vat_book ~= 0 then
    ledger.invoice.check(ctx, {country="NZ",standard_only=true})
    assert(ctx.document.tax_date<="2026-12-31","Tax point outside original review")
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


local function window(d)
  local date=ledger.invoice.date(d.date,"Document date")
  local selected
  for _,w in ipairs(ledger.fetch("cfg","workflow_reviews")) do
    if w.family=="nz_tsi" and date>=w.valid_from and date<=w.reviewed_through then
      assert(not selected,"Overlapping NZ taxable-supply workflow reviews")
      selected=w
    end
  end
  return assert(selected,"No reviewed NZ supply-information workflow covers this date")
end

local function has(s) return type(s)=="string" and s:match("%S")~=nil end
local function supply(ctx,w)
  local d=ctx.document
  assert(w.code=="nz_service_tsi" and (ctx.type.code=="sale" or ctx.type.code=="purchase"),"Only domestic supplier-issued service sales/purchases reviewed")
  assert(d.supply_kind=="nz_b2b_tsi","Confirm ordinary taxable domestic B2B service, invoice basis, and disclosed recipient status using nz_b2b_tsi")
  assert(d.date==d.tax_date and d.date==d.supply_date and not has(d.discount_terms),"Separate tax points, advances or discounts require separate review")
  ledger.invoice.require_reviewed_domestic_service(ctx)
  local policy
  for _,row in ipairs(ledger.fetch("cfg","supply_evidence_reviews")) do if row.workflow_id==w.id then policy=row end end
  assert(policy and policy.currency=="NZD","Missing NZD evidence policy")
  local function parties(org,other)
    local seller,buyer=org,other
    if ctx.type.code=="purchase" then seller,buyer=other,org end
    ledger.invoice.required(seller.name,"Registered supplier name or trade name")
    assert(seller.registration_kind=="vat" and buyer.registration_kind=="vat","This B2B workflow requires two registered parties")
    if has(seller.vat_id) and has(buyer.vat_id) then assert(seller.vat_id~=buyer.vat_id,"Supplier and recipient cannot be the same registration") end
    -- Classified against the actual GST-inclusive sum (not pre-tax price).
    -- Legacy currency is checked to within a cent and far below binary64's
    -- precision limit. Reject unrepresentable totals rather than guessing a band.
    local minor=d.total_minor
    if not d.exact_money then
      assert(type(d.total)=="number" and d.total>=0 and d.total<1e10,"Unsupported consideration")
      minor=math.floor(d.total*100+0.5)
      assert(math.abs(d.total-minor/100)<0.00001,"Consideration is not a two-decimal NZD amount")
    end
    assert(math.type(minor)=="integer" and minor>0,"Positive NZD consideration required")
    if minor>policy.seller_registration_above_minor then ledger.invoice.required(seller.vat_id,"Supplier GST number") end
    if minor>policy.buyer_identification_above_minor then
      ledger.invoice.required(buyer.name,"Registered notified recipient name")
      assert(has(buyer.address) or has(buyer.phone),"Disclosed recipient postal/physical address or contact phone required by this workflow")
    end
  end
  ledger.invoice.check(ctx,{country="NZ",standard_only=true,validate_parties=parties})
end

function validate_domestic_service(ctx)
  local w=window(ctx.document)
  if w.code=="nz_legacy_2026" then legacy(ctx) else supply(ctx,w) end
end
function validate_invoice(ctx)
  local w=window(ctx.document)
  if w.code=="nz_legacy_2026" then
    local org=ledger.invoice.check(ctx,{country="NZ",standard_only=true})
    ledger.invoice.required(org.vat_id,"Supplier GST number")
    assert(ctx.document.supply_kind=="services" and ctx.document.tax_date<=w.reviewed_through,"Unsupported original supply")
  else supply(ctx,w) end
end

-- Shared-company authoring qualifies only the existing 2027 reviewed sale,
-- never old generic profiles, purchases or an automatically inferred supply.
function validate_company_service_facts(ctx)
  local d=ctx.document
  assert(ctx.type.code=="sale" and d.supply_kind=="nz_b2b_tsi" and d.tax_scheme=="ordinary",
         "Unreviewed shared-company service or tax scheme")
  assert(window(d).code=="nz_service_tsi","No reviewed shared-company workflow covers this date")
  ledger.invoice.required(d.comment,"Source review reference")
  for _,line in ipairs(ledger.fetch("ib","doc_lines","document_id",d.id)) do
    local item=assert(ledger.find("ib","items",line.item_id),"Missing service item")
    assert(item.kind=="service","Use an explicitly classified service item")
  end
  validate_domestic_service(ctx)
end

-- An ordinary journal or an unissued preview cannot create this original.
function refuse_direct_supply_correction()
  error("Use the explicit local full-cancellation workflow on the issued taxable supply information")
end
