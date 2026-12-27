-- Accounting data only. Posting behaviour is separate in rules.lua.
return {
  settings = {
    { id = 1, code = "nz-2026", name = "New Zealand 2026 (development)", country = "New Zealand", currency = "NZD", currency_code = "NZD", language = "en", tax_name = "GST", tax_id_name = "GST registration number", version = "0.2.2026", cash_account_id = 1, bank_account_id = 1, opening_account_id = 9, basis = "Development profile: historical 2026 service invoices plus reviewed 2027 ordinary supplier-issued domestic NZD service evidence. Not a complete filing solution; see COVERAGE.md." },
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
    { id = 3, code = "1200", name = "Recoverable GST", kind = "Asset", section = "Ledger chart (not a statutory chart)", subconto_kind_id = 0, currency = false },
    { id = 4, code = "2000", name = "Trade payables", kind = "Liability", section = "Ledger chart (not a statutory chart)", subconto_kind_id = 1, currency = false },
    { id = 5, code = "2100", name = "GST payable", kind = "Liability", section = "Ledger chart (not a statutory chart)", subconto_kind_id = 0, currency = false },
    { id = 6, code = "3000", name = "Capital", kind = "Equity", section = "Ledger chart (not a statutory chart)", subconto_kind_id = 0, currency = false },
    { id = 7, code = "4000", name = "Service revenue", kind = "Income", section = "Ledger chart (not a statutory chart)", subconto_kind_id = 0, currency = false },
    { id = 8, code = "5000", name = "Service expenses", kind = "Expense", section = "Ledger chart (not a statutory chart)", subconto_kind_id = 0, currency = false },
    { id = 9, code = "9000", name = "Opening balances", kind = "Equity", section = "Ledger chart (not a statutory chart)", subconto_kind_id = 0, currency = false },
  },
  units = {
    { id = 1, code = "HUR", name = "hour" },
  },
  vat_rates = {
    { id = 1, code = "standard", name = "GST 15%", rate = 15, treatment = "standard", valid_from = "2026-01-01", valid_to = "2027-12-31", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
    { id = 2, code = "zero", name = "GST 0%", rate = 0, treatment = "zero", valid_from = "2026-01-01", valid_to = "2026-12-31", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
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
  workflow_reviews = {
    { id = 1, code = "nz_legacy_2026", family = "nz_tsi", scope = "Original 2026 development workflows only", valid_from = "2026-01-01", reviewed_through = "2026-12-31", reviewed_on = "2026-10-28", rate_source_id = 1 },
    { id = 2, code = "nz_service_tsi", family = "nz_tsi", scope = "Ordinary domestic taxable services; NZD, registered private B2B buyer notified, full recovery, supplier-issued, invoice basis, no advance/discount", valid_from = "2027-01-01", reviewed_through = "2027-12-31", reviewed_on = "2026-12-25", rate_source_id = 2, form_source_id = 3, period_source_id = 5, exclusive_form_id = 3 },
    { id = 3, code = "nz_full_unpaid_service_cancel", family = "supply_correction", scope = "Internal native evidence; cloud issuance unsupported. Explicit full cancellation of a previously issued unpaid domestic invoice-basis service; local archived evidence only", valid_from = "2027-01-01", reviewed_through = "2027-12-31", reviewed_on = "2026-12-26", rate_source_id = 2, form_source_id = 7, period_source_id = 8 },
  },
  supply_evidence_reviews = {
    { id = 1, workflow_id = 2, currency = "NZD", seller_registration_above_minor = 20000, buyer_identification_above_minor = 100000, source_id = 4 },
  },
  print_forms = {
    { id = 5, doc_type_id = 0, report = "exact_balances", name = "Trial Balance (internal)", template = "trial-balance.html", basis = "Internal posted-evidence report only; not a statutory filing" },
    { id = 6, doc_type_id = 0, report = "exact_journal", name = "General Journal (internal)", template = "general-journal.html", basis = "Internal posted-evidence report only; not a statutory filing" },

    { id = 1, doc_type_id = 2, name = "Service tax invoice", template = "invoice.html", validate_script = "validate_invoice", valid_from = "2026-01-01", valid_to = "2026-12-31", basis = "Domestic service invoice; see COVERAGE.md" },
    { id = 3, doc_type_id = 2, name = "Taxable supply information", template = "taxable-supply-info.html", optional = true, validate_script = "validate_invoice", valid_from = "2027-01-01", valid_to = "2027-12-31", basis = "One possible supplier-issued record of an ordinary NZ domestic taxable service, not a mandatory tax invoice" },
    { id = 4, doc_type_id = 5, name = "Supply correction information", template = "supply-correction-information.html", optional = true, validate_script = "refuse_direct_supply_correction", valid_from = "2027-01-01", valid_to = "2027-12-31", basis = "Precisely linked to the retained original; only the explicit local cancellation workflow may issue this document" },
    { id = 2, doc_type_id = 0, report = "vat_summary", name = "GST working paper (not a return)", template = "tax-working-paper.html", basis = "Internal reconciliation only; no statutory return mapping" },
    { id = 7, doc_type_id = 0, report = "exact_bank", name = "Bank Ledger (internal, exact)", template = "bank-ledger.html", basis = "Internal posted-evidence report only; not a bank statement or statutory filing" },
  },
  regulations = {
    { id = 1, area = "vat", title = "GST rates and guidance", reference = "New Zealand tax authority; reviewed 2026-10-28", valid_from = "2026-01-01", url = "https://www.ird.govt.nz/gst" },
    { id = 2, area = "vat", title = "IRD: charging GST", reference = "Standard 15% for ordinary domestic taxable services, not exempt, zero-rated or special supplies", evidence_only = true, checked_on = "2026-12-25", url = "https://www.ird.govt.nz/charging-gst" },
    { id = 3, area = "invoice", title = "IRD: taxable supply information since April 2023", reference = "Single documents or a collection of records are permitted; this route offers one supplier-issued record", evidence_only = true, checked_on = "2026-12-25", url = "https://www.ird.govt.nz/gst/tax-invoices-for-gst" },
    { id = 4, area = "invoice", title = "IRD: GST-inclusive supply information thresholds", reference = "Up to $200; over $200 through $1,000; over $1,000: recipient identity after registration disclosed", evidence_only = true, checked_on = "2026-12-25", url = "https://www.ird.govt.nz/gst/tax-invoices-for-gst/how-tax-invoices-for-gst-work" },
    { id = 5, area = "act", title = "2026 No 8: GST Act amendments", reference = "Sections 158 and 159: registered recipient notification and identifying details; see GST Act sections 19E and 19K(8B)", evidence_only = true, checked_on = "2026-12-25", url = "https://www.legislation.govt.nz/act/public/2026/8/en/latest/" },
    { id = 6, area = "vat", title = "GST Act 1985: supply, timing, records", reference = "Sections 8, 9 (ordinarily earlier of invoice or payment), 19E, 19F and 19K. No prepayment in this workflow", evidence_only = true, checked_on = "2026-12-25", url = "https://www.legislation.govt.nz/act/public/1985/141/en/latest/" },
    { id = 7, area = "invoice", title = "IRD: GST records and supply correction information index", reference = "Supplier identity, date provided, original taxable supply reference and changed amount; ordinary cancellations", evidence_only = true, checked_on = "2026-12-26", url = "https://www.ird.govt.nz/gst/tax-invoices-for-gst" },
    { id = 8, area = "act", title = "GST Act 1985: supply correction and adjustment", reference = "Sections 19E, 19N and 25; no return-period inference in this local record", evidence_only = true, checked_on = "2026-12-26", url = "https://www.legislation.govt.nz/act/public/1985/141/en/latest/" },
  },
}
