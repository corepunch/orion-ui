-- Accounting data only. Posting behaviour is separate in rules.lua.
return {
  settings = {
    { id = 1, code = "ie-2026", name = "Ireland 2026 (development)", country = "Ireland", currency = "EUR", currency_code = "EUR", language = "en", tax_name = "VAT", tax_id_name = "VAT registration number", version = "0.1.2026", cash_account_id = 1, opening_account_id = 9, basis = "Development profile for domestic service invoices on invoice basis. Not a complete statutory accounting or filing solution. See COVERAGE.md. Reviewed 2026-10-28." },
  },
  import_options = {
    { id = 1, enterprise_data_xml = false, onecd_file = false, onecd_stage_xml = false, unf_odata_catalogs = false },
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
    { id = 1, code = "standard", name = "VAT 23%", rate = 23, treatment = "standard", valid_from = "2026-01-01", valid_to = "2026-12-31", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
    { id = 2, code = "reduced_13.5", name = "VAT 13.5%", rate = 13.5, treatment = "reduced", valid_from = "2026-01-01", valid_to = "2026-12-31", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
    { id = 3, code = "reduced_9", name = "VAT 9%", rate = 9, treatment = "reduced", valid_from = "2026-01-01", valid_to = "2026-12-31", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
    { id = 4, code = "reduced_4.8", name = "VAT 4.8%", rate = 4.8, treatment = "reduced", valid_from = "2026-01-01", valid_to = "2026-12-31", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
    { id = 5, code = "zero", name = "VAT 0%", rate = 0, treatment = "zero", valid_from = "2026-01-01", valid_to = "2026-12-31", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
  },
  doc_types = {
    { id = 1, code = "purchase", name = "Service purchase", prefix = "PUR-", form = "document", base = "net", debit_id = 8, credit_id = 4, vat_debit_id = 3, vat_credit_id = 4, vat_book = 2, auto_accounts = true, validate_script = "validate_domestic_service" },
    { id = 2, code = "sale", name = "Service invoice", prefix = "SAL-", form = "document", base = "net", debit_id = 2, credit_id = 7, vat_debit_id = 2, vat_credit_id = 5, vat_book = 1, auto_accounts = true, validate_script = "validate_domestic_service" },
    { id = 3, code = "receipt", name = "Customer payment", prefix = "REC-", form = "document", base = "total", debit_id = 1, credit_id = 2, vat_debit_id = 0, vat_credit_id = 0, vat_book = 0, auto_accounts = false, validate_script = "validate_domestic_service" },
    { id = 4, code = "payment", name = "Supplier payment", prefix = "PAY-", form = "document", base = "total", debit_id = 4, credit_id = 1, vat_debit_id = 0, vat_credit_id = 0, vat_book = 0, auto_accounts = false, validate_script = "validate_domestic_service" },
    { id = 5, code = "operation", name = "Manual journal", prefix = "JRN-", form = "operation" },
  },
  print_forms = {
    { id = 1, doc_type_id = 2, name = "Service tax invoice", template = "invoice.html", validate_script = "validate_invoice", valid_from = "2026-01-01", valid_to = "2026-12-31", basis = "Domestic service invoice; see COVERAGE.md" },
    { id = 2, doc_type_id = 0, report = "vat_summary", name = "VAT working paper (not a return)", template = "tax-working-paper.html", basis = "Internal reconciliation only; no statutory return mapping" },
  },
  regulations = {
    { id = 1, area = "vat", title = "VAT rates and guidance", reference = "Ireland tax authority; reviewed 2026-10-28", valid_from = "2026-01-01", url = "https://www.revenue.ie/en/vat/vat-rates/search-vat-rates/current-vat-rates.aspx" },
  },
}
