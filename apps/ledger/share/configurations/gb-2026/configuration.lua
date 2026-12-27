-- Accounting data only. Posting behaviour is separate in rules.lua.
return {
  settings = {
    { id = 1, code = "gb-2026", name = "United Kingdom 2026 (development)", country = "United Kingdom", currency = "GBP", currency_code = "GBP", language = "en", tax_name = "VAT", tax_id_name = "VAT registration number", version = "0.1.2026", cash_account_id = 1, bank_account_id = 1, opening_account_id = 9, basis = "Development profile for domestic service invoices on invoice basis. Not a complete statutory accounting or filing solution. See COVERAGE.md. Reviewed 2026-10-28." },
  },
  import_options = {
    { id = 1, enterprise_data_xml = false, onecd_file = false, onecd_stage_xml = false, unf_odata_catalogs = false, camt053_v08_preview = true },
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
  },
  vat_rates = {
    { id = 1, code = "standard", name = "VAT 20%", rate = 20, treatment = "standard", valid_from = "2026-01-01", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
    { id = 2, code = "reduced_5", name = "VAT 5%", rate = 5, treatment = "reduced", valid_from = "2026-01-01", valid_to = "2026-12-31", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
    { id = 3, code = "zero", name = "VAT 0%", rate = 0, treatment = "zero", valid_from = "2026-01-01", valid_to = "2026-12-31", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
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

    { id = 1, doc_type_id = 2, name = "Service tax invoice", template = "invoice.html", validate_script = "validate_invoice", valid_from = "2026-01-01", basis = "VAT Regulations 1995 reg. 14; HMRC Notice 700/21 §4.1; see dated workflow reviews" },
    { id = 3, doc_type_id = 5, name = "VAT credit note", template = "vat-credit-note.html", optional = true, validate_script = "refuse_direct_supply_correction", valid_from = "2027-01-01", valid_to = "2027-12-31", basis = "Only the authorized local full unpaid offset workflow may issue this document" },
    { id = 2, doc_type_id = 0, report = "vat_summary", name = "VAT working paper (not a return)", template = "tax-working-paper.html", basis = "Internal reconciliation only; no statutory return mapping" },
    { id = 7, doc_type_id = 0, report = "exact_bank", name = "Bank Ledger (internal, exact)", template = "bank-ledger.html", basis = "Internal posted-evidence report only; not a bank statement or statutory filing" },
  },
  workflow_reviews = {
    { id = 1, code = "gb_legacy_2026", family = "gb_domestic_vat", scope = "Original 2026 development workflows only; no new tax treatments", valid_from = "2026-01-01", reviewed_through = "2026-12-31", reviewed_on = "2026-10-28", rate_source_id = 1 },
    { id = 2, code = "gb_domestic_b2b_service", family = "gb_domestic_vat", scope = "VAT-registered GB parties; ordinary invoice-basis domestic services, GBP, standard rate, same-day supply/issue/tax point, no advance or discounted terms", valid_from = "2027-01-01", reviewed_through = "2027-12-31", reviewed_on = "2026-12-25", rate_source_id = 2, form_source_id = 3, period_source_id = 4 },
    { id = 3, code = "gb_oneoff_sent", family = "gb_completed_service", scope = "Outgoing already delivered full invoice, one completed ordinary GB service, no prior invoice/payment, standard accounting without elections or extension; normal tax point up to 14 days after completion, reviewed delay at most 30 days", valid_from = "2027-01-01", reviewed_through = "2027-12-31", reviewed_on = "2026-12-25", rate_source_id = 2, form_source_id = 7, period_source_id = 6 },
    { id = 4, code = "gb_full_unpaid_supply_offset", family = "supply_correction", scope = "Internal native evidence; cloud issuance unsupported. Ordinary domestic GBP VAT-registered services; a genuine agreed full price reduction offset against an unpaid identified invoice, with note issued on the actual offset date; no bad debt", valid_from = "2027-01-01", reviewed_through = "2027-12-31", reviewed_on = "2026-12-26", rate_source_id = 2, form_source_id = 8, period_source_id = 9 },
  },
  regulations = {
    { id = 1, area = "vat", title = "VAT rates and guidance", reference = "United Kingdom tax authority; reviewed 2026-10-28", valid_from = "2026-01-01", url = "https://www.gov.uk/vat-rates" },
    { id = 2, area = "vat", title = "VAT standard rate: 20%", reference = "Value Added Tax Act 1994 s.2(1); ordinary taxable supplies only", valid_from = "2011-01-04", url = "https://www.legislation.gov.uk/ukpga/1994/23/section/2" },
    { id = 3, area = "invoice", title = "Full VAT invoice: required fields", reference = "VAT Regulations 1995 reg.14; HMRC Notice 700/21 §4.1", evidence_only = true, checked_on = "2026-12-25", url = "https://www.gov.uk/guidance/record-keeping-for-vat-notice-70021" },
    { id = 4, area = "vat", title = "UK Budget 2026: rate coverage across 1 January 2027", reference = "HM Treasury / HMRC Budget 2026 Annex A, VAT table: April 2026–27 and April 2027–28", evidence_only = true, checked_on = "2026-12-25", url = "https://www.gov.uk/government/publications/budget-2026-overview-of-tax-legislation-and-rates-ootlar/annex-a-rates-and-allowances" },
    { id = 5, area = "invoice", title = "Invoice particulars", reference = "Value Added Tax Regulations 1995 reg.14", evidence_only = true, checked_on = "2026-12-25", url = "https://www.legislation.gov.uk/uksi/1995/2518/regulation/14" },
    { id = 6, area = "vat", title = "Tax point: ordinary services and exceptions", reference = "Value Added Tax Act 1994 s.6; see also HMRC VAT Notice 700 §§14–15", evidence_only = true, checked_on = "2026-12-25", url = "https://www.legislation.gov.uk/ukpga/1994/23/section/6" },
    { id = 7, area = "vat", title = "Completed services and actual issue of a VAT invoice", reference = "HMRC Notice 700 §§14.2.1–2: completion, 14 days, actual delivery, exceptions", evidence_only = true, checked_on = "2026-12-25", url = "https://www.gov.uk/guidance/vat-guide-notice-700" },
    { id = 8, area = "invoice", title = "HMRC: valid VAT credit note contents", reference = "VAT Notice 700 §18.2.3 and §18.2.5: recipient, original invoice, description, amounts and original tax-point rate", evidence_only = true, checked_on = "2026-12-26", url = "https://www.gov.uk/guidance/vat-guide-notice-700" },
    { id = 9, area = "vat", title = "HMRC: actual refund or offset for a genuine reduction", reference = "VATSC06635 and VAT Regulations 1995 reg.15C, 24C and 38; only a same-day actual offset is supported by this workflow", evidence_only = true, checked_on = "2026-12-26", url = "https://www.gov.uk/guidance/vat-guide-notice-700" },
  },
}
