-- Accounting data only. Posting behaviour is separate in rules.lua.
return {
  settings = {
    { id = 1, code = "mt-2026", name = "Malta 2026 (development)", country = "Malta", currency = "EUR", currency_code = "EUR", language = "en", tax_name = "VAT", tax_id_name = "VAT registration number", version = "0.2.2026", cash_account_id = 1, bank_account_id = 1, opening_account_id = 9, basis = "Development profile for domestic service invoices on invoice basis. Not a complete statutory accounting or filing solution. 2027 limited Article 10 service review; see COVERAGE.md." },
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
  },
  vat_rates = {
    { id = 1, code = "standard", name = "VAT 18%", rate = 18, treatment = "standard", valid_from = "2026-01-01", valid_to = "2027-12-31", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
    { id = 2, code = "reduced_12", name = "VAT 12%", rate = 12, treatment = "reduced", valid_from = "2026-01-01", valid_to = "2026-12-31", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
    { id = 3, code = "reduced_7", name = "VAT 7%", rate = 7, treatment = "reduced", valid_from = "2026-01-01", valid_to = "2026-12-31", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
    { id = 4, code = "reduced_5", name = "VAT 5%", rate = 5, treatment = "reduced", valid_from = "2026-01-01", valid_to = "2026-12-31", revenue_id = 7, expense_id = 8, output_tax_id = 5, input_tax_id = 3 },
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

    { id = 1, doc_type_id = 2, name = "Service tax invoice", template = "invoice.html", validate_script = "validate_invoice", valid_from = "2026-01-01", valid_to = "2027-12-31", basis = "Preserves 2026 form; 2027 restricted Article 10 EUR service tax invoice. See COVERAGE.md." },
    { id = 2, doc_type_id = 0, report = "vat_summary", name = "VAT working paper (not a return)", template = "tax-working-paper.html", basis = "Internal reconciliation only; no statutory return mapping" },
    { id = 3, doc_type_id = 5, name = "VAT credit note", template = "vat-credit-note.html", optional = true, validate_script = "refuse_direct_supply_correction", valid_from = "2027-01-01", valid_to = "2027-12-31", basis = "Local Article 10 full unpaid credit only; separate sequential MT-CN series." },
    { id = 7, doc_type_id = 0, report = "exact_bank", name = "Bank Ledger (internal, exact)", template = "bank-ledger.html", basis = "Internal posted-evidence report only; not a bank statement or statutory filing" },
  },
  workflow_reviews = {
    { id = 1, code = "mt_legacy_2026", family = "mt_domestic_vat", scope = "Original 2026 development workflows only", valid_from = "2026-01-01", reviewed_through = "2026-12-31", reviewed_on = "2026-10-28", rate_source_id = 1 },
    { id = 2, code = "mt_art10_2027", family = "mt_domestic_vat", scope = "Domestic privately supplied hourly on-site software support: Article 10 supplier and identified Article 10 customer, EUR, ordinary full invoice, fully recoverable input where applicable, no advance or discount", valid_from = "2027-01-01", reviewed_through = "2027-12-31", reviewed_on = "2026-12-25", rate_source_id = 2, form_source_id = 3, period_source_id = 5 },
    { id = 3, code = "mt_full_unpaid_service_credit", family = "supply_correction", scope = "Internal native evidence; cloud issuance unsupported. Full agreed same-day credit on retained and wholly unpaid 2027 EUR Article 10 on-site software support; no partial credit or refund", valid_from = "2027-01-01", reviewed_through = "2027-12-31", reviewed_on = "2026-12-26", rate_source_id = 2, form_source_id = 3, period_source_id = 3 },
  },
  vat_class_windows = {
    { id = 1, activity = "mt_it_support", scope = "Ordinary private, human-delivered hourly on-site software support; excludes goods, electronic products, construction, telecoms, exemptions and special schemes", valid_from = "2027-01-01", reviewed_through = "2027-12-31", reviewed_on = "2026-12-25", vat_rate_id = 1, source_id = 2 },
  },
  regulations = {
    { id = 1, area = "vat", title = "VAT rates and guidance", reference = "Malta tax authority; reviewed 2026-10-28", valid_from = "2026-01-01", url = "https://mtca.gov.mt/business-tax/vat1/vat-compliance/vat-rates/vat-rates" },
    { id = 2, area = "vat", title = "MTCA: VAT rates", reference = "18 percent default for domestic supplies not subject to a reduced rate or exemption", evidence_only = true, checked_on = "2026-12-25", url = "https://mtca.gov.mt/business-tax/vat1/vat-compliance/vat-rates" },
    { id = 3, area = "invoice", title = "Value Added Tax Act, Cap. 406, Article 50 and Twelfth Schedule", reference = "Article 10 supplier; identified VAT customer, full supplier invoice particulars, EUR VAT and sequencing", evidence_only = true, checked_on = "2026-12-25", url = "https://legislation.mt/eli/cap/406/20260327/eng/pdf" },
    { id = 4, area = "registration", title = "MTCA registration FAQs", reference = "Distinguish Article 10 from Article 11 exempt small enterprises and fiscal receipts; registration evidence is not an online check", evidence_only = true, checked_on = "2026-12-25", url = "https://mtca.gov.mt/docs/default-source/documents/registrations-and-de-registrations-faqs.pdf" },
    { id = 5, area = "status", title = "Malta Finance Ministry: Budget Speech 2027", reference = "Pages 7, 42-43: VAT rate policy and announced construction reverse charge; speech is not legislation and construction is excluded", evidence_only = true, checked_on = "2026-12-25", url = "https://finance.gov.mt/wp-content/uploads/2026/11/Budget-Speech-2027.pdf" },
  },
}
