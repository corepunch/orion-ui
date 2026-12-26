# RU 2026 payroll coverage boundary

The payroll configuration can preview and post accruals dated 2025-01-01 through 2026-12-31. It uses the dated 2025/2026 tax and contribution rows in `configuration.lua`. Dates before 2025 and after 2026 are refused at document validation, for both preview and posting. This prevents a future payroll from silently appearing with zero tax rows after the configured intervals end.

This is a product review boundary, not a claim that the profile is a complete or officially approved payroll system. The native regression `apps/ledger/tests/ledger_payroll_window_test.c` checks both supported years, refusal on both sides, a payroll draft with lines and an empty draft, and an already-posted demo payroll. Existing posted data and reports remain readable; the boundary applies when previewing or posting a payroll document.

For `ndfl`, the recorded employee allowance is applied once per calendar month across separate payroll documents. Later accruals use the actual withholding stored on earlier posted payroll lines. The native regression compares split and single same-month payroll, same-day ordering, a neighboring month, a separate employee, and income at 450,000 ₽ and one ruble above. The supported inputs are the profile's existing employee allowance and gross payroll lines in the 2025–2026 window.

Each payroll document is limited to one payroll line per employee. The RU document validator rejects duplicate employee lines during both preview and posting, before payroll entries or revisions are written. Separate same-day payroll documents remain supported. Also outside this calculation are residency/dividend cases, mid-year changes to the recorded allowance, and negative withholding corrections.

Unsupported payroll drafts do not retain calculated withholding or net pay after automatic recalculation; if validation refuses recalculation of a previously posted document, its stored posted amounts are preserved. Dates and other document details remain editable under the ordinary document rules.
