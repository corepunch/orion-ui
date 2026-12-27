-- Accounting data only. Posting behaviour is separate in rules.lua.
return {
  settings = {
    { id = 1, code = "ie-2026", name = "Ireland 2026 (development)", country = "Ireland", currency = "EUR", currency_code = "EUR", language = "en", tax_name = "VAT", tax_id_name = "VAT registration number", version = "0.2.2026", cash_account_id = 1, bank_account_id = 1, opening_account_id = 9, basis = "Development. 2026 domestic-service profile; Separate dated sale-only restaurant meal and 2027 management consultancy workflows. Not a filing solution. See COVERAGE.md; reviewed 2026-12-25." },
  },
  import_options = {
    { id = 1, enterprise_data_xml = false, onecd_file = false, onecd_stage_xml = false, unf_odata_catalogs = false, camt053_v08_preview = false },
  },
  subconto_kinds = {
    { id = 1, code = "counterparty", name = "Counterparty", table = "counterparties" },
  },
  accounts = {
    { id = 1, code = "1000", name = "Bank", kind = "Asset", section = "Ledger chart (not a statutory chart)", subconto_kind_id = 0, currency = false },
    { id = 2, code = "1100", name = "Trade receivables", kind = "Asset", section = "Ledger chart (not a statutory chart)", subconto_kind_id = 1, currency = false },
    { id = 3, code = "1200", name = "Recoverable VAT", kind = "Asset", section = "Ledger chart (not a statutory chart)", subconto_kind_id = 0, currency = false },
    { id = 4, code = "2000", name = "Trade payables", kind = "Liability", section = "Ledger chart (not a statutory chart)", subconto_kind_id = 1, currency = false },
    { id = 5, code = "2100", name = "VAT payable", kind = "Liability", section = "Ledger chart (not a statutory chart)", subconto_kind_id = 0, currency = false },
    { id = 6, code = "3000", name = "Capital", kind = "Equity", section = "Ledger chart (not a statutory chart)", subconto_kind_id = 0, currency = false },
    { id = 7, code = "4000", name = "Service revenue", kind = "Income", section = "Ledger chart (not a statutory chart)", subconto_kind_id = 0, currency = false },
    { id = 8, code = "5000", name = "Service expenses", kind = "Expense", section = "Ledger chart (not a statutory chart)", subconto_kind_id = 0, currency = false },
    { id = 9, code = "9000", name = "Opening balances", kind = "Equity", section = "Ledger chart (not a statutory chart)", subconto_kind_id = 0, currency = false },
  },
  units = {
    { id = 1, code = "HUR", name = "hour" },
    { id = 2, code = "MEAL", name = "served meal" },
  },
  vat_rates = {
    { id = 1, code = "standard", name = "VAT 23%", rate = 23, treatment = "standard", valid_from = "2026-01-01", valid_to = "2027-12-31", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
    { id = 2, code = "reduced_13.5", name = "VAT 13.5%", rate = 13.5, treatment = "reduced", valid_from = "2026-01-01", valid_to = "2026-12-31", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
    { id = 3, code = "reduced_9", name = "VAT 9%", rate = 9, treatment = "reduced", valid_from = "2026-01-01", valid_to = "2027-12-31", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
    { id = 4, code = "reduced_4.8", name = "VAT 4.8%", rate = 4.8, treatment = "reduced", valid_from = "2026-01-01", valid_to = "2026-12-31", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
    { id = 5, code = "zero", name = "VAT 0%", rate = 0, treatment = "zero", valid_from = "2026-01-01", valid_to = "2026-12-31", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
  },
  doc_types = {
    { id = 1, code = "purchase", name = "Service purchase", prefix = "PUR-", form = "document", base = "net", debit_id = 8, credit_id = 4, vat_debit_id = 3, vat_credit_id = 4, vat_book = 2, auto_accounts = true, exact_money = 1, validate_script = "validate_domestic_service" },
    { id = 2, code = "sale", name = "Service invoice", prefix = "SAL-", form = "document", base = "net", debit_id = 2, credit_id = 7, vat_debit_id = 2, vat_credit_id = 5, vat_book = 1, auto_accounts = true, exact_money = 1, validate_script = "validate_domestic_service" },
    { id = 3, code = "receipt", name = "Customer payment", prefix = "REC-", form = "document", base = "total", debit_id = 1, credit_id = 2, vat_debit_id = 0, vat_credit_id = 0, vat_book = 0, auto_accounts = false, validate_script = "validate_domestic_service" },
    { id = 4, code = "payment", name = "Supplier payment", prefix = "PAY-", form = "document", base = "total", debit_id = 4, credit_id = 1, vat_debit_id = 0, vat_credit_id = 0, vat_book = 0, auto_accounts = false, validate_script = "validate_domestic_service" },
    { id = 5, code = "operation", name = "Manual journal", prefix = "JRN-", form = "operation" },
    { id = 6, code = "bank_in", name = "Customer bank receipt", prefix = "BNR-", form = "bank_payment", base = "total", debit_id = 1, credit_id = 2, exact_money = 1 },
    { id = 7, code = "bank_out", name = "Supplier bank payment", prefix = "BNP-", form = "bank_payment", base = "total", debit_id = 4, credit_id = 1, exact_money = 1 },
  },
  print_forms = {
    { id = 5, doc_type_id = 0, report = "exact_balances", name = "Trial Balance (internal)", template = "trial-balance.html", basis = "Internal posted-evidence report only; not a statutory filing" },
    { id = 6, doc_type_id = 0, report = "exact_journal", name = "General Journal (internal)", template = "general-journal.html", basis = "Internal posted-evidence report only; not a statutory filing" },

    { id = 1, doc_type_id = 2, name = "Service tax invoice", template = "invoice.html", validate_script = "validate_invoice", valid_from = "2026-01-01", valid_to = "2027-12-31", basis = "2026 domestic service; Reviewed management consultancy and separate food-only restaurant sale scope. See COVERAGE.md." },
    { id = 3, doc_type_id = 5, name = "VAT credit note", template = "vat-credit-note.html", optional = true, validate_script = "refuse_direct_supply_correction", valid_from = "2027-01-01", valid_to = "2027-12-31", basis = "Only the authorized local full unpaid management-consultancy reduction workflow may issue this document" },
    { id = 2, doc_type_id = 0, report = "vat_summary", name = "VAT working paper (not a return)", template = "tax-working-paper.html", basis = "Internal reconciliation only; no statutory return mapping" },
    { id = 7, doc_type_id = 0, report = "exact_bank", name = "Bank Ledger (internal, exact)", template = "bank-ledger.html", basis = "Internal posted-evidence report only; not a bank statement or statutory filing" },
  },
  workflow_reviews = {
    { id = 1, code = "ie_legacy_2026", family = "ie_domestic_vat", scope = "Original 2026 development workflows; no new tax treatments", valid_from = "2026-01-01", reviewed_through = "2026-12-31", reviewed_on = "2026-10-28", rate_source_id = 1 },
    { id = 2, code = "ie_mgmt_2027", family = "ie_domestic_vat", scope = "Explicit management consultancy only, private Irish VAT-registered B2B, EUR invoice basis, full recovery, same-day supply and issue; no discounts or advances", valid_from = "2027-01-01", reviewed_through = "2027-12-31", reviewed_on = "2026-12-25", rate_source_id = 2, form_source_id = 4, period_source_id = 6 },
    { id = 3, code = "ie_food_table_sale", family = "ie_served_meal", scope = "Sale only: one separately priced class of hot prepared food served at table on the Irish supplier premises for immediate consumption. Whole meals only; no beverages, takeaway, tips, bundles, lodging or input VAT claim.", valid_from = "2026-01-01", reviewed_through = "2027-12-31", reviewed_on = "2026-12-25", rate_source_id = 8, form_source_id = 4, period_source_id = 10 },
    { id = 4, code = "ie_full_unpaid_consultancy_credit", family = "supply_correction", scope = "Internal native evidence; cloud issuance unsupported. Ordinary domestic EUR management consultancy; a documented full reduction on a previously issued unpaid invoice with same-day credit note, within 15 days after the month of supply", valid_from = "2027-01-01", reviewed_through = "2027-12-31", reviewed_on = "2026-12-26", rate_source_id = 2, form_source_id = 9, period_source_id = 9 },
  },
  vat_class_windows = {
    { id = 1, activity = "ie_mgmt", scope = "Management consultancy (not all advisory services)", valid_from = "2027-01-01", reviewed_through = "2027-12-31", reviewed_on = "2026-12-25", vat_rate_id = 1, source_id = 3 },
    { id = 2, activity = "ie_cater_food", scope = "Reference only: qualifying on-premises food-only catering. Excludes takeaway goods, alcohol, soft drinks and bottled water.", valid_from = "2026-01-01", reviewed_through = "2026-06-30", reviewed_on = "2026-12-25", vat_rate_id = 2, source_id = 7 },
    { id = 3, activity = "ie_cater_food", scope = "Reference only: same qualifying food service after the statutory change; not an authorization to issue this invoice.", valid_from = "2026-07-01", reviewed_through = "2026-12-31", reviewed_on = "2026-12-25", vat_rate_id = 3, source_id = 8 },
    { id = 4, activity = "ie_cater_food", scope = "Same qualifying food-service classification in the 2027 review window. Posting is separately gated by the on-premises food-only restaurant sale workflow.", valid_from = "2027-01-01", reviewed_through = "2027-12-31", reviewed_on = "2026-12-25", vat_rate_id = 3, source_id = 10 },
  },
  regulations = {
    { id = 1, area = "vat", title = "VAT rates and guidance", reference = "Ireland tax authority; reviewed 2026-10-28", valid_from = "2026-01-01", url = "https://www.revenue.ie/en/vat/vat-rates/search-vat-rates/current-vat-rates.aspx" },
    { id = 2, area = "vat", title = "VATCA 2010 section 46", reference = "Ordinary standard rate, s46(1)(a); not every consultancy is standard-rated", evidence_only = true, checked_on = "2026-12-25", url = "https://revisedacts.lawreform.ie/eli/2010/act/31/section/46/revised/en/html" },
    { id = 3, area = "vat", title = "Revenue: management consultancy services", reference = "Activity-specific standard-rate classification", evidence_only = true, checked_on = "2026-12-25", url = "https://www.revenue.ie/en/vat/vat-rates/search-vat-rates/M/management-consultancy-services.aspx" },
    { id = 4, area = "invoice", title = "Revenue: VAT invoice particulars", reference = "Sequential unique series, names/addresses, extent, unit price, rates and tax totals", evidence_only = true, checked_on = "2026-12-25", url = "https://www.revenue.ie/en/vat/vat-records-invoices-credit-notes/invoices/information-required-vat-invoice.aspx" },
    { id = 5, area = "status", title = "2026 Acts signed by the President", reference = "Finance (No. 2) Act 2026, No. 46, signed 22 December; enactment record, not full statutory text", evidence_only = true, checked_on = "2026-12-25", url = "https://president.ie/en/the-president/2026-legislation" },
    { id = 6, area = "vat", title = "Finance (No. 2) Bill 2026 as passed", reference = "Final print §§57,61: farm compensation and particular livestock vaccines do not reclassify management advice", evidence_only = true, checked_on = "2026-12-25", url = "https://data.oireachtas.ie/ie/oireachtas/bill/2026/98/eng/ver_c/b98c26d.pdf" },
    { id = 7, area = "vat", title = "Revenue: restaurant and catering", reference = "Food-only qualifying service; explicit exclusions and separate takeaway treatment", evidence_only = true, checked_on = "2026-12-25", url = "https://www.revenue.ie/en/vat/vat-on-services/restaurant-catering-and-canteen-services/index.aspx" },
    { id = 8, area = "vat", title = "Finance Act 2025: changes to section 46(1)(cb)", reference = "Qualifying Schedule 3 supplies; applicability changes from 1 July 2026", evidence_only = true, checked_on = "2026-12-25", url = "https://www.irishstatutebook.ie/eli/2025/act/18/enacted/en/print.html" },
    { id = 9, area = "invoice", title = "Revenue: VAT credit-note particulars", reference = "Original invoice, rate, consideration and linked timing guidance. Food-only credit issuance remains out of scope.", evidence_only = true, checked_on = "2026-12-25", url = "https://www.revenue.ie/en/vat/vat-records-invoices-credit-notes/credit-notes/information-required.aspx" },
    { id = 10, area = "vat", title = "Finance Act 2025 §71 as enacted", reference = "Section 71 amends VATCA s.46(1)(cb) for specified Schedule 3 supplies from 1 July 2026", evidence_only = true, checked_on = "2026-12-25", url = "https://www.irishstatutebook.ie/eli/2025/act/18/section/71/enacted/en/html" },
    { id = 11, area = "vat", title = "Finance Act 2025 VAT notes §71", reference = "Revenue notes on specific Schedule 3 supplies under VATCA 2010 s.46(1)(cb), effective 1 July 2026; no universal restaurant basket rate", evidence_only = true, checked_on = "2026-12-25", url = "https://www.revenue.ie/en/tax-professionals/documents/notes-for-guidance/vat/vat-guidance-notes-fa2025.pdf" },
  },
}
