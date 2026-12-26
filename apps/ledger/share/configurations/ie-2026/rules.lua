-- Historical country behavior and current issuance are separate review windows.
local function active(ctx)
  local date=ledger.invoice.date(ctx.document.date,"Invoice date")
  local selected
  for _,w in ipairs(ledger.fetch("cfg","workflow_reviews")) do
    if w.family=="ie_domestic_vat" and date>=w.valid_from and date<=w.reviewed_through then
      assert(not selected,"Overlapping Irish domestic VAT workflow reviews")
      selected=w
    end
  end
  return assert(selected,"No reviewed Irish workflow covers this date")
end

-- Deliberately separate transaction eligibility from the much broader published rate lookup.
-- An ordinary supplier sale cannot be reused as a claim for a customer's hospitality expense.
local function served_meal(ctx)
  local d = ctx.document
  assert(ctx.type.code == "sale", "Table meal workflow is for the restaurant's outgoing sale only")
  local review
  for _,w in ipairs(ledger.fetch("cfg","workflow_reviews")) do
    if w.family=="ie_served_meal" and d.date>=w.valid_from and d.date<=w.reviewed_through then
      assert(not review,"Overlapping table-service reviews");review=w
    end
  end
  assert(review and review.code=="ie_food_table_sale","No reviewed restaurant workflow on this date")
  assert(d.date==d.tax_date and d.date==d.supply_date,"Only same-day food service, issue and tax point are reviewed")
  assert(d.discount_terms=="" and d.advance_invoice_refs=="" and d.payment_reference=="" and d.correction_of==0,
         "Discounts, advances, separate payment references and credit adjustments are outside this invoice")
  local org,party,lines=ledger.invoice.check(ctx,{country="IE"})
  ledger.invoice.registered_parties_and_units(org,party,lines)
  assert(org.vat_id~=party.vat_id, "Both businesses need distinct recorded Irish VAT registrations")
  -- No menu-name matching. The operator confirms the service; the catalogue/unit and the
  -- historical issued line must agree on what was supplied. Don't reprice an old sale from
  -- an editable catalogue default when the rate changes on 1 July.
  local expected=assert(ledger.invoice.classified_rate("ie_cater_food",d.tax_date),"No food-service rate review for this date")
  assert(#lines==1,"Single food-only service line required; mixed meals, drinks and composite prices are not supported")
  local l=lines[1];local item=ledger.find("ib","items",l.item_id);local unit=item and ledger.find("cfg","units",item.unit_id)
  assert(item and item.kind=="service" and unit and unit.code=="MEAL", "Choose a table-service meal item, measured in whole served meals")
  if not d.posted then
    assert(item.price==0 and item.vat_rate_id==0, "Use a dedicated served-meal article with no default price or VAT code; enter both on the document line")
  end
  assert(l.quantity==math.floor(l.quantity) and l.price>0 and l.vat_rate_id==expected,"Positive whole meals and the dated food-service VAT rate required")
  ledger.invoice.outgoing_sequence(ctx)
end

local function validate(ctx,window)
  local d=ctx.document
  assert(d.currency_id==0, "Foreign currency is unsupported")
  if d.supply_kind=="ie_table_meal" then return served_meal(ctx) end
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
  ledger.invoice.require_reviewed_domestic_service(ctx)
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

-- Restricted shared-company authoring, not a general permission to issue or
-- correct invoices. Reuse the ordinary country validation, including lines.
function validate_company_service_facts(ctx)
  local d=ctx.document
  assert(ctx.type.code=="sale" and d.supply_kind=="ie_table_meal" and d.tax_scheme=="ordinary",
         "Unreviewed shared-company service or tax scheme")
  ledger.invoice.required(d.comment,"Source review reference")
  validate_domestic_service(ctx)
end

function refuse_direct_supply_correction()
  error("Use the explicit local credit-note workflow on the issued VAT invoice")
end
