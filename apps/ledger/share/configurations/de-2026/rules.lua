-- Regeln der Konfiguration de-2026, die über die Tabellen von configuration.lua
-- hinausgehen. Die Plattform ruft die Funktionen über die Felder script= von
-- Belegtypen, Lohnabzügen und Abschlussregeln auf (apps/ledger/ledger_script.c,
-- COMPLIANCE.md). Gesetzesänderungen sind Änderungen dieser Datei und der
-- configuration.lua, kein neuer Programmstand.

-- The configured Lohnsteuer and social-insurance figures are reviewed for
-- 2025 and 2026 only. This document validator runs for both preview and post.
function validate_payroll_review_window(ctx)
  local date = ctx.document.date
  assert(date >= "2025-01-01" and date <= "2026-12-31",
    "German payroll parameters are reviewed only for 2025–2026; verify the dated rules before calculating this payroll")
  local groups
  local suffix = ""
  if date < "2026-01-01" then
    suffix = "_2025"
  end
  groups = {}
  for _, base in ipairs({ "kv_an", "pv_an", "rv_an", "av_an", "lst",
      "kv_ag", "pv_ag", "rv_ag", "av_ag", "u3" }) do
    local expected = base .. suffix
    groups[#groups + 1] = { expected, { base .. "_2025", base } }
  end
  if suffix == "_2025" then
    groups[#groups + 1] = { false, { "soli_2025", "soli" } }
  else
    groups[#groups + 1] = { "soli", { "soli_2025", "soli" } }
  end
  local active = {}
  for _, tax in ipairs(ledger.fetch("cfg", "payroll_taxes")) do
    if (not tax.valid_from or tax.valid_from == "" or date >= tax.valid_from) and
        (not tax.valid_to or tax.valid_to == "" or date <= tax.valid_to) then
      active[tax.code] = (active[tax.code] or 0) + 1
    end
  end
  for _, group in ipairs(groups) do
    local count = 0
    for _, code in ipairs(group[2]) do count = count + (active[code] or 0) end
    local expected = group[1]
    assert(count == (expected and 1 or 0) and (not expected or active[expected] == 1), string.format(
      "German payroll configuration requires %s active row(s) in tax group %s on %s (found %d)",
      expected and "exactly one" or "no", expected or "Soli", date, count))
  end
end

-- Solidaritätszuschlag 5,5 % der Lohnsteuer (§§ 3, 4 SolZG). Freigrenze 2026:
-- 20.350 € Jahreslohnsteuer in Steuerklasse I, monatlich 1.695,83 €;
-- Milderungszone: höchstens 11,9 % des die Freigrenze übersteigenden Betrags.
-- Die Lohnsteuer kommt aus der vorher berechneten Zeile mit code "lst".
function soli(ctx)
  local lst = ctx.taxes.lst or 0
  local exempt = 20350 / 12
  if lst <= exempt then return 0 end
  return ledger.round2(math.min(lst * 0.055, (lst - exempt) * 0.119))
end

-- Pflegeversicherung Arbeitnehmeranteil mit Zuschlag für Kinderlose
-- (§ 55 Abs. 3 SGB XI: + 0,6 Prozentpunkte ab 23 Jahren ohne Kinder).
-- Beispiel für eine Regel, die Mitarbeiterdaten liest: ohne Kinderfeld im
-- Schema gilt der Zuschlag für Mitarbeiter, deren Position "(kinderlos)" nennt.
-- Einschalten mit script="pv_an_kinderlos" statt der Zeile pv_an.
function pv_an_kinderlos(ctx)
  local base = math.min(ctx.line.amount, ctx.tax.cap_month)
  local rate = ctx.tax.rate
  if string.find(ctx.employee.position or "", "(kinderlos)", 1, true) then rate = rate + 0.6 end
  return ledger.round2(base * rate / 100)
end

-- Uses the native exact line/revision path. This is a new bounded intake type,
-- not a migration or a supplier invoice generator.
function validate_consultancy_purchase(ctx)
  local d = ctx.document
  local date = ledger.invoice.date(d.date, "Booking date")
  local settings = assert(ledger.find("cfg", "settings", 1))
  assert(settings.currency_code == "EUR" and d.currency_id == 0,
    "The reviewed consultancy purchase requires domestic EUR")
  local review
  for _, w in ipairs(ledger.fetch("cfg", "workflow_reviews")) do
    if w.family == "de_domestic_consultancy_purchase" and date >= w.valid_from and date <= w.reviewed_through then
      assert(not review, "Overlapping German consultancy purchase review windows")
      review = w
    end
  end
  assert(review and review.code == "de_consultancy_purchase", "German consultancy purchase date outside the reviewed window")
  assert(d.exact_money, "Create a new exact consultancy purchase; legacy drafts are not converted")
  assert(d.supply_kind == "de_consultancy" and d.tax_scheme == "ordinary",
    "This route is only for reviewed ordinary domestic consultancy")
  assert(d.supply_date == date and d.tax_date == date,
    "This route requires booking, supplier invoice, completion and reviewed tax dates on the same day")
  assert(d.advance_invoice_refs == "" and d.payment_reference == "" and d.discount_terms == "" and d.correction_of == 0,
    "Advances, payments, discounts and corrections need their own workflows")
  local due = ledger.invoice.date(d.due_date, "Supplier due date")
  assert(due >= date, "Supplier due date precedes the invoice")
  ledger.invoice.required(d.comment, "Reference to the retained original supplier invoice")
  local org = assert(ledger.find("ib", "organizations", 1), "Purchasing organization is required")
  local supplier = assert(ledger.find("ib", "counterparties", d.counterparty_id), "Supplier is required")
  for _, party in ipairs({org, supplier}) do
    assert(party.country_code == "DE" and party.registration_kind == "vat" and
      #party.vat_id == 11 and party.vat_id:match("^DE%d+$"),
      "Both parties need explicit domestic VAT registration details")
    ledger.invoice.required(party.name, "Legal party name")
    ledger.invoice.required(party.address, "Party address")
  end
  assert(org.vat_id ~= supplier.vat_id, "Supplier and buyer must be different entities")
  local lines = ledger.fetch("ib", "doc_lines", "document_id", d.id)
  assert(#lines > 0, "Itemized service lines are required")
  for _, line in ipairs(lines) do
    local item = assert(ledger.find("ib", "items", line.item_id), "Consultancy item is required")
    local unit = assert(ledger.find("cfg", "units", item.unit_id), "Service unit is required")
    ledger.invoice.required(item.name, "Consultancy line description")
    local rate = ledger.find("cfg", "vat_rates", line.vat_rate_id)
    assert(item.kind == "service" and unit.code == "HUR",
      "This route only admits explicitly classified hourly services")
    assert(rate and rate.rate == 19 and rate.input_tax_id == ctx.type.vat_debit_id,
      "This route only admits the configured ordinary 19% input-tax treatment")
  end
end

-- Ordinary domestic invoice output. Special regimes require dedicated forms.
function validate_invoice(ctx)
  local org,_,lines = ledger.invoice.check(ctx, {country="DE"})
  assert(org.tax_id~="" or org.vat_id~="", "Supplier tax number or VAT identification number is required")
  ledger.invoice.required(org.legal_details,"Legal registration details (where applicable)")
  for _,line in ipairs(lines) do
    local tax=ledger.find("cfg","vat_rates",line.vat_rate_id)
    if tax.rate==0 then ledger.invoice.required(ctx.document.legal_note,"Legal basis for a zero-rate or exempt supply") end
  end
end

function validate_ubl(ctx)
  validate_invoice(ctx)
  ledger.invoice.date(ctx.document.due_date,"Payment due date for the electronic invoice")
  assert(ctx.document.total>0,"This electronic invoice profile requires a positive payable amount")
  local strict = false
  for _,w in ipairs(ledger.fetch("cfg","workflow_reviews")) do
    if w.code=="de_b2b_structured_2027" and ctx.document.date>=w.valid_from and ctx.document.date<=w.reviewed_through then strict=true end
  end
  if strict then
    local d=ctx.document
    assert(d.posted,"Post the reviewed invoice before exporting its structured issue format")
    assert(d.supply_date==d.date and d.tax_date==d.date,"The reviewed workflow requires same-day supply, issue and tax point")
    assert(d.supply_kind=="goods" or d.supply_kind=="services","Only ordinary supplies are supported")
    assert(d.discount_terms=="","Discounts, advances and adjustments require a separate workflow")
    assert(d.advance_invoice_refs=="","Advance invoice references require a separate workflow")
    assert(d.correction_of==0,"Corrections and reversals require a separate workflow")
    local buyer=assert(ledger.find("ib","counterparties",d.counterparty_id))
    assert(buyer.tax_id~="" or buyer.vat_id~="","Record the domestic business counterparty's tax identity; do not infer B2B from its name")
  end
  for _,line in ipairs(ledger.fetch("ib","doc_lines","document_id",ctx.document.id)) do
    local rate=ledger.find("cfg","vat_rates",line.vat_rate_id)
    assert(rate and rate.rate>0,"Zero/exempt/reverse-charge invoices require an explicit electronic tax category")
    if strict then assert(rate.rate==19 or rate.rate==7,"Only ordinary 19% or eligible 7% lines are reviewed") end
    local item=ledger.find("ib","items",line.item_id)
    local unit=item and ledger.find("cfg","units",item.unit_id)
    -- Native unit must exist; the structured renderer resolves only the
    -- reviewed Rec.20/Rec.21 mapping and refuses any unmapped nonempty code.
    assert(unit and unit.code~="","UBL quantity requires a UN/ECE unit code")
  end
end

function refuse_direct_supply_correction()
  error("Use the explicit local structured credit-note workflow; ordinary journal printing does not issue it.")
end
