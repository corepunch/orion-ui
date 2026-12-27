# DE 2026 payroll coverage boundary

The payroll configuration can preview and post accruals dated 2025-01-01 through 2026-12-31. It uses the dated 2025/2026 tariff and social-insurance rows in `configuration.lua`. Dates before 2025 and after 2026 are refused at document validation, for both preview and posting. This prevents a future payroll from silently appearing with zero tax rows after the configured intervals end.

This is a product review boundary, not a claim that the profile is a complete or officially approved payroll system. The native regression `apps/ledger/tests/ledger_payroll_window_test.c` checks both supported years, refusal on both sides, a payroll draft with lines and an empty draft, and an already-posted demo payroll. Existing posted data and reports remain readable; the boundary applies when previewing or posting a payroll document.

Unsupported payroll drafts do not retain calculated withholding or net pay after automatic recalculation; if validation refuses recalculation of a previously posted document, its stored posted amounts are preserved. Dates and other document details remain editable under the ordinary document rules.

### Read-only bank statement preview

The separately gated, camt.053.001.08 preview reviews one recorded own German EUR IBAN and booked entries, unique references, signed cents, opening/closing and optional transaction summary. A full-period comparison requires exact local bank postings and retained revisions. The preview never writes payments, retains XML or connects to a bank. R1 supports one domestic IBAN and statement arithmetic only. Unsupported, ambiguous or inconsistent evidence is refused. This is not a full ISO/DK schema implementation or all-bank eligibility. See [DE camt.053 preview](../../../docs/de-camt053-preview.md).
