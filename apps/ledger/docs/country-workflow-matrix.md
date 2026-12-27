# Ledger country workflow matrix

Generated from the six active country configurations and named regressions. **No country is certified for commercial release here.** Russia is an internal reference, not a distribution target. Counting definitions or passing a synthetic test does not grant legal coverage.

| Profile | Accounts | Documents | Forms | Closing rules | Balance rules | Payroll rules |
|---|---:|---:|---:|---:|---:|---:|
| ru-2026 | 83 | 25 | 15 | 6 | 10 | 4 |
| de-2026 | 34 | 16 | 13 | 2 | 5 | 21 |
| gb-2026 | 9 | 7 | 6 | 0 | 0 | 0 |
| ie-2026 | 9 | 7 | 6 | 0 | 0 | 0 |
| nz-2026 | 9 | 7 | 7 | 0 | 0 | 0 |
| mt-2026 | 9 | 7 | 6 | 0 | 0 | 0 |

## Authored input policy

The generated policy separates accounting data import from read-only bank statement preview. An enabled input is not a production or filing authorization; 1C remains restricted to its existing internal QA route. The bank preview opens only a user-selected file in a private DE book, never posts or retains it.

| Profile | EnterpriseData XML | 1CD | 1CD staging | UNF OData | camt.053 V08 preview |
|---|---|---|---|---|---|
| ru-2026 | yes | yes | yes | yes | no |
| de-2026 | no | no | no | no | yes |
| gb-2026 | no | no | no | no | yes |
| ie-2026 | no | no | no | no | yes |
| nz-2026 | no | no | no | no | no |
| mt-2026 | no | no | no | no | yes |

## How to read the matrix

- **tested:** A named synthetic/native test exercises the stated subset. Not certification.
- **authored:** A country definition exists; the mapped legal/business workflow is not independently proved.
- **shared:** Shared engine behavior only, not a local document or statutory workflow.
- **gap:** No verified local workflow for the stated purpose.

### How new service documents store money

Posting or printing the right total does not prove that the document, journal and saved revisions store integer minor units. These columns read the actual document-type declarations, not the value displayed on the invoice. An integer declaration alone is not a storage test. Existing books are not converted by changing a declaration.

| Profile | Service purchase: new record | Service sale: new record | Separate storage evidence |
|---|---|---|---|
| ru-2026 | `services`: **legacy floating-point; no stored-integer guarantee** | `sale_services`: **legacy floating-point; no stored-integer guarantee** | Not covered by the four-country storage replay. |
| de-2026 | `expense_invoice`: **legacy floating-point; no stored-integer guarantee**; `consultancy_purchase`: integer minor units declared | `outgoing_invoice`: integer minor units declared | [Native consultancy, saved exact evidence and reports](de-consultancy-purchase.md); cloud not separately verified. |
| gb-2026 | `purchase`: integer minor units declared | `sale`: integer minor units declared | [Native purchase and sale](../tests/country_provider_reference.py); [live outgoing cloud, 35 tables + offline reopen](exact-service-records.md). |
| ie-2026 | `purchase`: integer minor units declared | `sale`: integer minor units declared | [Native purchase and sale](../tests/country_provider_reference.py); [live outgoing cloud, 35 tables + offline reopen](exact-service-records.md). |
| nz-2026 | `purchase`: integer minor units declared | `sale`: integer minor units declared | [Native purchase and sale](../tests/country_provider_reference.py); [live outgoing cloud, 35 tables + offline reopen](exact-service-records.md). |
| mt-2026 | `purchase`: integer minor units declared | `sale`: integer minor units declared | [Native purchase and sale](../tests/country_provider_reference.py); [live outgoing cloud, 35 tables + offline reopen](exact-service-records.md). |

Each cell links to its country section. The detailed table separates document definitions, printable forms, named tests and missing work. The machine-readable export also includes source IDs by topic, rate applicability and evidence windows. A regulator’s homepage is only a pointer, not evidence that a specific workflow complies.

| Workflow | RU | DE | GB | IE | NZ | MT |
|---|---|---|---|---|---|---|
| Domestic service purchase / sale | [authored](#ru-2026) | [tested](#de-2026) | [tested](#gb-2026) | [tested](#ie-2026) | [tested](#nz-2026) | [tested](#mt-2026) |
| Goods purchase / sale and cost | [tested](#ru-2026) | [tested](#de-2026) | [gap](#gb-2026) | [gap](#ie-2026) | [gap](#nz-2026) | [gap](#mt-2026) |
| Expense / employee advance | [authored](#ru-2026) | [tested](#de-2026) | [gap](#gb-2026) | [gap](#ie-2026) | [gap](#nz-2026) | [gap](#mt-2026) |
| Cash receipt / disbursement | [tested](#ru-2026) | [authored](#de-2026) | [gap](#gb-2026) | [gap](#ie-2026) | [gap](#nz-2026) | [gap](#mt-2026) |
| Bank receipts / supplier payments | [authored](#ru-2026) | [tested](#de-2026) | [tested](#gb-2026) | [tested](#ie-2026) | [tested](#nz-2026) | [tested](#mt-2026) |
| Opening balances / manual journal | [tested](#ru-2026) | [authored](#de-2026) | [authored](#gb-2026) | [authored](#ie-2026) | [authored](#nz-2026) | [authored](#mt-2026) |
| Advance VAT / deposit and settlement | [shared](#ru-2026) | [gap](#de-2026) | [gap](#gb-2026) | [gap](#ie-2026) | [gap](#nz-2026) | [gap](#mt-2026) |
| Returns / credit and original invoice | [tested](#ru-2026) | [tested](#de-2026) | [tested](#gb-2026) | [tested](#ie-2026) | [tested](#nz-2026) | [tested](#mt-2026) |
| Warehouse / reserved stock movement | [tested](#ru-2026) | [shared](#de-2026) | [gap](#gb-2026) | [gap](#ie-2026) | [gap](#nz-2026) | [gap](#mt-2026) |
| Asset acquisition / depreciation | [tested](#ru-2026) | [authored](#de-2026) | [gap](#gb-2026) | [gap](#ie-2026) | [gap](#nz-2026) | [gap](#mt-2026) |
| Foreign currency / exchange | [tested](#ru-2026) | [gap](#de-2026) | [gap](#gb-2026) | [gap](#ie-2026) | [gap](#nz-2026) | [gap](#mt-2026) |
| Payroll accrual / payout | [tested](#ru-2026) | [tested](#de-2026) | [gap](#gb-2026) | [gap](#ie-2026) | [gap](#nz-2026) | [gap](#mt-2026) |
| Tax settlements / prepayments | [authored](#ru-2026) | [authored](#de-2026) | [gap](#gb-2026) | [gap](#ie-2026) | [gap](#nz-2026) | [gap](#mt-2026) |
| Period close / immutable lock | [tested](#ru-2026) | [authored](#de-2026) | [shared](#gb-2026) | [shared](#ie-2026) | [shared](#nz-2026) | [shared](#mt-2026) |
| Trial balance / journal reports | [tested](#ru-2026) | [tested](#de-2026) | [tested](#gb-2026) | [tested](#ie-2026) | [tested](#nz-2026) | [tested](#mt-2026) |
| Customer/supplier aging | [shared](#ru-2026) | [tested](#de-2026) | [tested](#gb-2026) | [tested](#ie-2026) | [tested](#nz-2026) | [tested](#mt-2026) |
| Outgoing invoice / evidence form | [tested](#ru-2026) | [tested](#de-2026) | [tested](#gb-2026) | [tested](#ie-2026) | [tested](#nz-2026) | [tested](#mt-2026) |
| VAT/GST working papers / return | [tested](#ru-2026) | [tested](#de-2026) | [tested](#gb-2026) | [tested](#ie-2026) | [tested](#nz-2026) | [tested](#mt-2026) |
| Statutory e-filing / delivery | [gap](#ru-2026) | [gap](#de-2026) | [gap](#gb-2026) | [gap](#ie-2026) | [gap](#nz-2026) | [gap](#mt-2026) |

## ru-2026

[Country data](../share/configurations/ru-2026/configuration.lua) · [posting rules](../share/configurations/ru-2026/rules.lua) · [forms](../share/configurations/ru-2026/print).

| Workflow | Status / exact boundary | Local document codes; form IDs | Regression |
|---|---|---|---|
| Domestic service purchase / sale | **authored**: Separate bought/sold service types; no asserted 2027 statutory issue. | `services`, `sale_services` | — |
| Goods purchase / sale and cost | **tested**: Synthetic receipt, sale, exact stock cost when an exact basis exists; no universal inventory valuation. | `receipt`, `sale` | [`test_cost_of_sales`](../tests/ledger_test.c), [`test_local_exact_trade`](../tests/ledger_test.c) |
| Expense / employee advance | **authored**: Authored staff cash/advance report, not a verified full expense-policies system. | `advance_report`, `cash_to_employee` | — |
| Cash receipt / disbursement | **tested**: Cash movements and national templates; signatures/complete statutory records not proved. | `cash_in`, `cash_out`, `cash_from_bank`, `cash_to_employee`; forms 4, 5, 7, 10 | [`test_cash_book`](../tests/ledger_test.c) |
| Bank receipts / supplier payments | **authored**: Domestic postings/templates, not verified bank-ready transfers. | `bank_in`, `bank_out`, `tax_payment`; forms 6, 9 | — |
| Opening balances / manual journal | **tested**: Manual entries; fixtures are not a reconciled external 1C cutover. | `opening`, `operation` | [`test_manual_operation`](../tests/ledger_test.c) |
| Advance VAT / deposit and settlement | **shared**: Settlement data exists. The statutory advance-VAT and adjustment-invoice sequence is incomplete. | — | [`test_settlement`](../tests/ledger_test.c) |
| Returns / credit and original invoice | **tested**: Synthetic returns and linked accounting reversals; not legal electronic correction issuance. | `return_to_supplier`, `return_from_customer` | [`ledger_home_settlements_test.c`](../tests/ledger_home_settlements_test.c), [`test_exact_correction_countries`](../tests/ledger_test.c) |
| Warehouse / reserved stock movement | **tested**: Native reserve, transfers, partial/multi-line fulfillment; pooled vs location costs remain distinct. | `receipt`, `sale`, `writeoff` | [`ledger_stock_test.c`](../tests/ledger_stock_test.c) |
| Asset acquisition / depreciation | **tested**: Fixture asset register/acquisition/depreciation, not full tax-accounting reconciliation. | `equipment`, `commissioning`, `closing` | [`test_fixed_assets`](../tests/ledger_test.c) |
| Foreign currency / exchange | **tested**: Foreign-amount fixture; exact local-trade path is not a general FX/tax solution. | `currency_out`, `import` | [`test_currency`](../tests/ledger_test.c) |
| Payroll accrual / payout | **tested**: Reviewed 2025–2026 payroll window, sample withholding/contributions and monthly allowance behavior; not a complete approved payroll or filing. | `payroll`, `payout`; forms 8 | [`test_ru_2026`](../tests/ledger_test.c), [`ledger_payroll_window_test.c`](../tests/ledger_payroll_window_test.c) |
| Tax settlements / prepayments | **authored**: Domestic deduction and payment templates; no bank filing or automatic reconciliation. | `vat_deduction`, `tax_payment`; forms 9 | — |
| Period close / immutable lock | **tested**: Fixture close/locking; no independently signed year-end. | `closing` | [`test_month_closing`](../tests/ledger_test.c), [`test_closed_period`](../tests/ledger_test.c) |
| Trial balance / journal reports | **tested**: Native trial balance/journal; no independent 1C financial cutover. | forms 14, 15 | [`test_unpost_and_trial_balance`](../tests/ledger_test.c) |
| Customer/supplier aging | **shared**: Settlements and dashboard balances; not a validated aging-by-due-date report. | — | [`test_settlement`](../tests/ledger_test.c), [`ledger_home_settlements_test.c`](../tests/ledger_home_settlements_test.c) |
| Outgoing invoice / evidence form | **tested**: 2026 native invoice and UPD checks; no future statutory output inferred from posting. | `sale`; forms 1, 2, 3 | [`test_invoice_requirements`](../tests/ledger_test.c), [`year_boundary_test.py`](../tests/year_boundary_test.py) |
| VAT/GST working papers / return | **tested**: Purchase/sales books and VAT summary are working papers, not complete statutory returns. | forms 11, 12, 13 | [`test_ru_2026`](../tests/ledger_test.c) |
| Statutory e-filing / delivery | **gap**: No verified production filing or approved e-delivery route. | — | — |

**Tested product date windows (not statutory effective dates):**
- No dated workflow-review records; do not infer 2027 applicability from 2026 setup.

**Authored source register.** Dates are shown verbatim as claims in the canonical data; a checked date is not a legal effective date.
- 1 · [План счетов бухгалтерского учета и Инструкция по его применению](https://minfin.gov.ru/ru/document/?id_4=2293) · authored from 2001-01-01.
- 2 · [Бухгалтерская (финансовая) отчетность](https://minfin.gov.ru/ru/perfomance/accounting/accounting/standards/fsbu) · authored from 2025-01-01.
- 3 · [Ставка НДС 22% (основная), 10%, 0%](https://www.nalog.gov.ru/rn77/taxation/taxes/nds/) · authored from 2026-01-01.
- 4 · [Формы счета-фактуры, книг покупок и продаж](http://publication.pravo.gov.ru/) · authored from 2012-04-01.
- 5 · [Электронные форматы счета-фактуры и УПД (версия 5.03)](https://www.nalog.gov.ru/rn77/about_fts/docs/) · authored from 2025-04-01.
- 6 · [Декларация по НДС](https://www.nalog.gov.ru/rn77/taxation/taxes/nds/) · authored from 2025-01-01.
- 7 · [НДФЛ: прогрессивная шкала 13/15/18/20/22%](https://www.nalog.gov.ru/rn77/taxation/taxes/ndfl/) · authored from 2025-01-01.
- 8 · [Стандартные вычеты на детей 1 400 / 2 800 / 6 000 руб., предел дохода 450 000 руб.](https://www.nalog.gov.ru/rn77/taxation/taxes/ndfl/nalog_vichet/) · authored from 2025-01-01.
- 9 · [Единый тариф страховых взносов 30% / 15,1% свыше предельной базы](https://www.nalog.gov.ru/rn77/taxation/insprem/) · authored from 2023-01-01.
- 10 · [Единая предельная база 2 979 000 руб.](http://publication.pravo.gov.ru/) · authored from 2026-01-01.
- 11 · [Пониженный тариф МСП 15% свыше 1,5 МРОТ — только приоритетные отрасли](https://www.nalog.gov.ru/rn77/taxation/insprem/) · authored from 2026-01-01.
- 12 · [Тарифы взносов на травматизм 0,2–8,5% по классам риска](https://sfr.gov.ru/) · authored from 2026-01-01.
- 13 · [МРОТ 27 093 руб.](http://publication.pravo.gov.ru/) · authored from 2026-01-01.
- 14 · [Основные средства, амортизация (линейный способ, с месяца после признания)](https://minfin.gov.ru/ru/perfomance/accounting/accounting/standards/fsbu) · authored from 2022-01-01.
- 15 · [Запасы: оценка по средней себестоимости](https://minfin.gov.ru/ru/perfomance/accounting/accounting/standards/fsbu) · authored from 2021-01-01.
- 16 · [Порядок ведения кассовых операций, формы КО-1, КО-2, КО-4](https://www.cbr.ru/) · authored from 2014-06-01.
- 17 · [Платежное поручение, форма 0401060](https://www.cbr.ru/) · authored from 2021-09-10.
- 18 · [Первичные учетные документы: формы утверждает руководитель](http://publication.pravo.gov.ru/) · authored from 2013-01-01.
- 19 · [Универсальный передаточный документ](https://www.nalog.gov.ru/) · authored from 2013-10-21.
- 20 · [Доходы (замена ПБУ 9/99); обязателен с 2027 г., досрочно — с 2026 г.](https://minfin.gov.ru/ru/perfomance/accounting/accounting/standards/fsbu) · authored from 2027-01-01.
- 21 · [Единый налоговый счет и единый налоговый платеж](https://www.nalog.gov.ru/rn77/ens/) · authored from 2023-01-01.
- 22 · [Предельный размер наличных расчетов 100 000 руб. по одному договору (плагин plugins/10-cash-limit.lua)](https://www.cbr.ru/) · authored from 2020-04-27.
- 23 · [Счёт-фактура 2026: строка 5б, реквизиты отгрузки и авансов](https://www.nalog.gov.ru/rn77/news/activities_fts/16614411/) · authored from 2026-04-01.

## de-2026

[Country data](../share/configurations/de-2026/configuration.lua) · [posting rules](../share/configurations/de-2026/rules.lua) · [forms](../share/configurations/de-2026/print).

| Workflow | Status / exact boundary | Local document codes; form IDs | Regression |
|---|---|---|---|
| Domestic service purchase / sale | **tested**: Legacy expense remains supported. Separate exact entry records verified domestic 19% hourly consultancy, not originals or filing; domestic structured sales are separately tested. | `expense_invoice`, `consultancy_purchase`, `outgoing_invoice`; forms 1, 9 | [`test_de_2026`](../tests/ledger_test.c), [`de_structured_invoice_test.py`](../tests/de_structured_invoice_test.py), [`exact_tax_reconciliation_test.py`](../tests/exact_tax_reconciliation_test.py) |
| Goods purchase / sale and cost | **tested**: Synthetic 7% and 19% account mapping; product eligibility must be established separately. | `incoming_invoice`, `outgoing_invoice` | [`test_de_2026`](../tests/ledger_test.c), [`test_local_exact_trade`](../tests/ledger_test.c) |
| Expense / employee advance | **tested**: Fixture service expense retains its own expense account; employee expense and allowances not qualified. | `expense_invoice` | [`test_de_2026`](../tests/ledger_test.c) |
| Cash receipt / disbursement | **authored**: Receipt and cash-book templates; fiscal hardware/GoBD completeness not established. | `cash_in`, `cash_out`; forms 2, 4 | — |
| Bank receipts / supplier payments | **tested**: Local 2027 EUR customer receipts for already-issued exact 19% domestic B2B service invoices only. Verified partial/full allocation, reversal, four age cutoffs and reopen. Legacy bank forms stay unchanged. Internal exact Bank Ledger for domestic 1200, actual native receipt/reversal and v11 non-live readback. No exact supplier/cash allocation, bank submission or cloud payment write. Read-only camt.053.001.08 checks all local allocated receipts and balances against retained bank postings for full days. R1 supports one domestic IBAN and statement arithmetic only. | `bank_in_allocated`, `bank_in`, `bank_out`; forms 11 | [`test_de_allocated_bank_receipt`](../tests/ledger_aging_test.c), [`de_bank_aging_native.lua`](../tests/de_bank_aging_native.lua), [`ledger_camt053_test.c`](../tests/ledger_camt053_test.c), [`review_camt053_desktop.py`](../tests/review_camt053_desktop.py), [`bank_report_country`](../tests/ledger_management_report_test.c) |
| Opening balances / manual journal | **authored**: Separate opening and journal types; no accounting migration opinion. | `opening`, `journal` | — |
| Advance VAT / deposit and settlement | **gap**: No verified local advance-VAT or deposit correction workflow. | — | — |
| Returns / credit and original invoice | **tested**: Internal native proof of full unpaid 2027 EUR 19% single hourly B2B service reduction, with separate EN 16931 UBL 381 and verified original/inverse. Cloud issuance remains unsupported. | `outgoing_invoice`, `journal`; forms 9, 10 | [`test_de_preview_structured_credit`](../tests/ledger_test.c), [`de_credit_ubl_validation_test.py`](../tests/de_credit_ubl_validation_test.py) |
| Warehouse / reserved stock movement | **shared**: Shared exact-trade fixture; no independent country warehouse policy signoff. | `incoming_invoice`, `outgoing_invoice` | [`test_local_exact_trade`](../tests/ledger_test.c) |
| Asset acquisition / depreciation | **authored**: Asset acquisition and close rule exist; useful life and special allowances require independent validation. | `asset_in`, `closing` | — |
| Foreign currency / exchange | **gap**: Foreign-currency invoicing and tax translation not covered. | — | — |
| Payroll accrual / payout | **tested**: Reviewed 2025–2026 payroll window and selected tariff/insurance examples; not BMF PAP-certified wages or payroll filing. | `payroll`, `payout`; forms 3 | [`test_de_2026`](../tests/ledger_test.c), [`ledger_payroll_window_test.c`](../tests/ledger_payroll_window_test.c) |
| Tax settlements / prepayments | **authored**: VAT prepayment posting; no ELSTER submission. | `vat_prepayment` | — |
| Period close / immutable lock | **authored**: Two authored closing rules; no complete annual financial statements. | `closing` | — |
| Trial balance / journal reports | **tested**: Existing journal, balance and DATEV-format export. Internal exact Trial Balance and General Journal from posted evidence in EUR. The recovered synthetic sale and purchase reconcile by account and revision. Native tests cover cutoffs, reversal and refusal of inconsistent evidence. Third-party import and statutory reporting remain unqualified. | forms 5, 7, 8, 12, 13 | [`test_de_2026`](../tests/ledger_test.c), [`bank_report_country`](../tests/ledger_management_report_test.c), [`service_export_evidence.py`](../tests/service_export_evidence.py) |
| Customer/supplier aging | **tested**: Read-only exact local-currency GL aging by booking date. Verified 2027 customer bank allocations and reversals are invoice-specific; supplier and unattributed offsets, missing due dates, legacy or foreign money remain qualified, bounded or refused. No assumed invoice allocation. | — | [`test_country`](../tests/ledger_aging_test.c), [`aging_native.lua`](../tests/aging_native.lua), [`de_bank_aging_native.lua`](../tests/de_bank_aging_native.lua) |
| Outgoing invoice / evidence form | **tested**: 2026 printable and explicitly eligible 2027 structured domestic UBL; no approved transport/CIUS coverage claim. | `outgoing_invoice`; forms 1, 9 | [`de_structured_invoice_test.py`](../tests/de_structured_invoice_test.py) |
| VAT/GST working papers / return | **tested**: Existing summary form retained; tested evidence is the restricted exact-line/GL review recipe, including domestic mixed rates and explicit omissions. No submitted UStVA or filing total. | forms 6 | [`exact_tax_reconciliation_test.py`](../tests/exact_tax_reconciliation_test.py), [`tax_native.lua`](../tests/tax_native.lua) |
| Statutory e-filing / delivery | **gap**: No verified production filing or approved e-delivery route. | — | — |

**Tested product date windows (not statutory effective dates):**
- `de_b2b_structured_2027`: 2027-01-01 to 2027-12-31; reviewed 2026-12-25. Ordinary domestic B2B sales in EUR; 19% or qualified 7%, posted, same-day supply and issue. Structured UBL only; no inferred transition exception or B2G CIUS. (source IDs 2, 3, 17).
- `de_consultancy_purchase`: 2026-01-01 to 2027-12-31; reviewed 2026-12-26. Recording only: verified standard-rated domestic B2B consultancy in EUR, with same-day supply, original invoice, booking and tax dates. No invoice issuance, automatic eligibility, or filing. (source IDs 2, 3).
- `de_full_unpaid_service_credit`: 2027-01-01 to 2027-12-31; reviewed 2026-12-26. Internal native evidence; cloud issuance unsupported. EUR full agreed reduction for one exact 19 percent hourly domestic B2B service, retained native UBL, no payment or refund (source IDs 2, 18, 18).

**Authored source register.** Dates are shown verbatim as claims in the canonical data; a checked date is not a legal effective date.
- 1 · [Kontenrahmen SKR 03 (Standardkontenrahmen 2026)](https://www.datev.de/web/de/service-und-support/wichtige-informationen-zum-jahreswechsel/) · authored from 2026-01-01.
- 2 · [Umsatzsteuersätze 19 % und 7 %; Speisen in der Gastronomie 7 % ab 2026](https://www.gesetze-im-internet.de/ustg_1980/__12.html) · authored from 2026-01-01.
- 3 · [Pflichtangaben der Rechnung](https://www.gesetze-im-internet.de/ustg_1980/__14.html) · authored from 2017-01-01.
- 4 · [E-Rechnung im B2B-Bereich (EN 16931): Empfangspflicht ab 2025, Ausstellungspflicht ab 2027 (Vorjahresumsatz > 800.000 €) bzw. 2028](https://www.bundesfinanzministerium.de/) · authored from 2025-01-01.
- 5 · [Kleinunternehmerregelung: 25.000 € Vorjahr / 100.000 € laufendes Jahr](https://www.gesetze-im-internet.de/ustg_1980/__19.html) · authored from 2025-01-01.
- 6 · [Umsatzsteuer-Voranmeldung, Abgabe bis zum 10. des Folgemonats (ELSTER)](https://www.elster.de/) · authored from 2026-01-01.
- 7 · [Einkommensteuertarif 2026 (Grundfreibetrag 12.348 €)](https://www.gesetze-im-internet.de/estg/__32a.html) · authored from 2026-01-01.
- 8 · [Lohnsteuerabzug: Programmablaufplan 2026, Vorsorgepauschale ab 2026](https://www.bundesfinanzministerium.de/Web/DE/Themen/Steuern/Steuerarten/Lohnsteuer/Programmablaufplan/programmablaufplan.html) · authored from 2026-01-01.
- 9 · [Sozialversicherungs-Rechengrößen 2026: BBG KV/PV 5.812,50 €, RV/AV 8.450 € je Monat](https://www.bundesregierung.de/) · authored from 2026-01-01.
- 10 · [Beitragssätze 2026: KV 14,6 % + Zusatzbeitrag Ø 2,9 %, PV 3,6 %, RV 18,6 %, AV 2,6 %, Insolvenzgeldumlage 0,15 %](https://www.gkv-spitzenverband.de/) · authored from 2026-01-01.
- 11 · [Mindestlohn 13,90 €; Geringfügigkeitsgrenze 603 €](https://www.minijob-zentrale.de/) · authored from 2026-01-01.
- 12 · [Lineare AfA monatsgenau; GWG bis 800 € netto; degressive AfA bis 30 % für Anschaffungen 01.07.2025–31.12.2027](https://www.gesetze-im-internet.de/estg/__7.html) · authored from 2025-07-01.
- 13 · [Kassenbuch: tägliche Aufzeichnung der Kasseneinnahmen und -ausgaben; GoBD](https://www.gesetze-im-internet.de/ao_1977/__146.html) · authored from 2020-01-01.
- 14 · [Buchführungspflicht, Aufbewahrung 8 Jahre für Buchungsbelege](https://www.gesetze-im-internet.de/hgb/__257.html) · authored from 2025-01-01.
- 15 · [DATEV-Buchungsstapel (EXTF) für die Übergabe an den Steuerberater](https://developer.datev.de/datev/platform/de/dtvf) · authored from 2024-01-01.
- 16 · [Solidaritätszuschlag 5,5 %, Freigrenze 20.350 € / 40.700 €, Milderungszone 11,9 % (rules.lua: soli)](https://www.gesetze-im-internet.de/solzg_1995/) · authored from 2026-01-01.
- 17 · [Übergangsregelung 2027: Ausgabeform ist nicht für alle Unternehmen gleich](https://www.gesetze-im-internet.de/ustg_1980/__27.html) · checked 2026-12-25.
- 18 · [BMF: E-Rechnung im inländischen B2B-Bereich](https://www.bundesfinanzministerium.de/Content/DE/FAQ/e-rechnung.html) · checked 2026-12-25.

## gb-2026

[Country data](../share/configurations/gb-2026/configuration.lua) · [posting rules](../share/configurations/gb-2026/rules.lua) · [forms](../share/configurations/gb-2026/print).

| Workflow | Status / exact boundary | Local document codes; form IDs | Regression |
|---|---|---|---|
| Domestic service purchase / sale | **tested**: Same-day purchase and sale; outgoing only: explicitly recorded completed service with confirmed actual issue, no advance/election and verified UK 14-day tax point. | `purchase`, `sale`; forms 1 | [`year_boundary_test.py`](../tests/year_boundary_test.py), [`country_provider_reference.py`](../tests/country_provider_reference.py), [`gb_completed_service_test.py`](../tests/gb_completed_service_test.py) |
| Goods purchase / sale and cost | **gap**: Four-country service scope excludes stock goods and their VAT treatment. | — | — |
| Expense / employee advance | **gap**: No verified local employee-expense or advance-report workflow. | — | — |
| Cash receipt / disbursement | **gap**: No localized cash-register or fiscal receipt workflow. | — | — |
| Bank receipts / supplier payments | **tested**: 2027 local exact GBP bank receipts and supplier payments use only the reviewed domestic service workflow. The native fixture checks durable partial allocations, duplicate source rejection, closed-period handling, and save/reopen; aging applies a reversal and replacement from their respective posting dates. Internal exact Bank Ledger for domestic 1000, actual native receipt/payment/reversal and v11 non-live readback. The 2026 legacy receipt/payment types retain their original dated workflow; cloud providers do not accept these local bank-evidence rows. Separate camt.053.001.08 read-only file preview of an own GBP/GB IBAN checks all local receipts, payments and balances against retained postings for full days. R1 supports one domestic IBAN and statement arithmetic only. | `bank_in`, `bank_out`, `receipt`, `payment`; forms 7 | [`test_exact_bank`](../tests/ledger_aging_test.c), [`exact_bank_native.lua`](../tests/exact_bank_native.lua), [`ledger_camt053_test.c`](../tests/ledger_camt053_test.c), [`review_camt053_desktop.py`](../tests/review_camt053_desktop.py), [`bank_report_country`](../tests/ledger_management_report_test.c) |
| Opening balances / manual journal | **authored**: Manual journal only; no dedicated opening-balance workflow. | `operation` | — |
| Advance VAT / deposit and settlement | **gap**: No verified local advance-VAT or deposit correction workflow. | — | — |
| Returns / credit and original invoice | **tested**: Internal native VAT credit-note proof (cloud issuance unsupported) for a genuine agreed full reduction offset against an unpaid domestic service invoice. Original exact GBP/rate retained; no partial credit, refund, bad debt or filing. | `sale`, `operation`; forms 1, 3 | [`test_gb_issued_offset_credit`](../tests/ledger_test.c) |
| Warehouse / reserved stock movement | **gap**: No qualified local stock transaction/valuation workflow. | — | — |
| Asset acquisition / depreciation | **gap**: No verified local asset/depreciation workflow. | — | — |
| Foreign currency / exchange | **gap**: Foreign-currency invoicing and tax translation not covered. | — | — |
| Payroll accrual / payout | **gap**: No verified local payroll computation, statement or filing. | — | — |
| Tax settlements / prepayments | **gap**: No tax settlement document or approved payment workflow. | — | — |
| Period close / immutable lock | **shared**: Shared period-lock concept; no local close-rule set. | — | — |
| Trial balance / journal reports | **tested**: Internal Trial Balance and General Journal HTML from current exact posted evidence, booking period, opening/turnover/closing, closed-period and later reversal, draft exclusion; session-only period selection (native OK/Cancel and no persistence request), actual native v11 typed mock-cloud committed reopen. Missing or inconsistent evidence, legacy amounts, unsupported FX or non-neutral source metadata refused. Synthetic R1 sale and purchase snapshots reconcile by account and revision after recovery. Statutory statements, filing and production cloud remain unqualified. | forms 5, 6 | [`ledger_management_report_test.c`](../tests/ledger_management_report_test.c), [`appwrite_management_report_native.py`](../tests/appwrite_management_report_native.py), [`service_export_evidence.py`](../tests/service_export_evidence.py) |
| Customer/supplier aging | **tested**: Read-only aging uses exact local-currency amounts and the booking-date cutoff. Verified bank allocations affect only from their posting date; reversals release them from the reversal date and replacement payments apply from their own posting date. Unidentified due dates and unattributed offsets remain explicit ranges; missing or inconsistent allocation/reversal evidence blocks the party row without exposing totals. This is tested product behavior, not certification. | — | [`test_exact_bank_country`](../tests/ledger_aging_test.c), [`bank_aging_native.lua`](../tests/bank_aging_native.lua), [`bank_aging_integrity_native.lua`](../tests/bank_aging_integrity_native.lua) |
| Outgoing invoice / evidence form | **tested**: Full GBP invoice: supply, delivered issue and validated tax point shown separately. VAT working book by tax date; journal by booking date. No proof of transmission or statutory return. | `sale`; forms 1 | [`year_boundary_test.py`](../tests/year_boundary_test.py), [`gb_completed_service_test.py`](../tests/gb_completed_service_test.py) |
| VAT/GST working papers / return | **tested**: Existing generic form retained; tested evidence is the exact domestic invoice review recipe with original posting evidence, stored rate IDs and tax/booking periods. Explicit unresolved legacy, corrections, FX and other tax-account movements; not statutory return. | forms 2 | [`exact_tax_reconciliation_test.py`](../tests/exact_tax_reconciliation_test.py), [`tax_native.lua`](../tests/tax_native.lua) |
| Statutory e-filing / delivery | **gap**: No verified production filing or approved e-delivery route. | — | — |

**Tested product date windows (not statutory effective dates):**
- `gb_legacy_2026`: 2026-01-01 to 2026-12-31; reviewed 2026-10-28. Original 2026 development workflows only; no new tax treatments (source IDs 1).
- `gb_domestic_b2b_service`: 2027-01-01 to 2027-12-31; reviewed 2026-12-25. VAT-registered GB parties; ordinary invoice-basis domestic services, GBP, standard rate, same-day supply/issue/tax point, no advance or discounted terms (source IDs 2, 3, 4).
- `gb_oneoff_sent`: 2027-01-01 to 2027-12-31; reviewed 2026-12-25. Outgoing already delivered full invoice, one completed ordinary GB service, no prior invoice/payment, standard accounting without elections or extension; normal tax point up to 14 days after completion, reviewed delay at most 30 days (source IDs 2, 7, 6).
- `gb_full_unpaid_supply_offset`: 2027-01-01 to 2027-12-31; reviewed 2026-12-26. Internal native evidence; cloud issuance unsupported. Ordinary domestic GBP VAT-registered services; a genuine agreed full price reduction offset against an unpaid identified invoice, with note issued on the actual offset date; no bad debt (source IDs 2, 8, 9).

**Authored source register.** Dates are shown verbatim as claims in the canonical data; a checked date is not a legal effective date.
- 1 · [VAT rates and guidance](https://www.gov.uk/vat-rates) · authored from 2026-01-01.
- 2 · [VAT standard rate: 20%](https://www.legislation.gov.uk/ukpga/1994/23/section/2) · authored from 2011-01-04.
- 3 · [Full VAT invoice: required fields](https://www.gov.uk/guidance/record-keeping-for-vat-notice-70021) · checked 2026-12-25.
- 4 · [UK Budget 2026: rate coverage across 1 January 2027](https://www.gov.uk/government/publications/budget-2026-overview-of-tax-legislation-and-rates-ootlar/annex-a-rates-and-allowances) · checked 2026-12-25.
- 5 · [Invoice particulars](https://www.legislation.gov.uk/uksi/1995/2518/regulation/14) · checked 2026-12-25.
- 6 · [Tax point: ordinary services and exceptions](https://www.legislation.gov.uk/ukpga/1994/23/section/6) · checked 2026-12-25.
- 7 · [Completed services and actual issue of a VAT invoice](https://www.gov.uk/guidance/vat-guide-notice-700) · checked 2026-12-25.
- 8 · [HMRC: valid VAT credit note contents](https://www.gov.uk/guidance/vat-guide-notice-700) · checked 2026-12-26.
- 9 · [HMRC: actual refund or offset for a genuine reduction](https://www.gov.uk/guidance/vat-guide-notice-700) · checked 2026-12-26.

## ie-2026

[Country data](../share/configurations/ie-2026/configuration.lua) · [posting rules](../share/configurations/ie-2026/rules.lua) · [forms](../share/configurations/ie-2026/print).

| Workflow | Status / exact boundary | Local document codes; form IDs | Regression |
|---|---|---|---|
| Domestic service purchase / sale | **tested**: Management consultancy purchase/sale; separate outgoing food-only table-service invoice at dated 13.5%/9%. No hospitality input deduction. | `purchase`, `sale`; forms 1 | [`year_boundary_test.py`](../tests/year_boundary_test.py), [`country_provider_reference.py`](../tests/country_provider_reference.py), [`ie_table_meal_test.py`](../tests/ie_table_meal_test.py) |
| Goods purchase / sale and cost | **gap**: Four-country service scope excludes stock goods and their VAT treatment. | — | — |
| Expense / employee advance | **gap**: No verified local employee-expense or advance-report workflow. | — | — |
| Cash receipt / disbursement | **gap**: No localized cash-register or fiscal receipt workflow. | — | — |
| Bank receipts / supplier payments | **tested**: 2027 local exact bank receipts and supplier payments use the reviewed country service workflow and profile currency (IE management consultancy/EUR, NZ registered domestic taxable-supply information/NZD, Malta Article 10 hourly IT support/EUR). Irish served-meal workflows are excluded. Native cases cover partial allocation and remainder, wrong counterparty, duplicate source, overpayment by 0.01, FX, closed period, reversal/cancellation, and save/reopen. A reversal releases an allocation from the reversal posting date; any replacement applies only from its own posting date. Source IDs remain reserved after reversal. Internal exact Bank Ledger for domestic 1000, actual native receipt/payment/reversal and v11 non-live readback. Existing 2026 receipt/payment documents remain unchanged; cloud providers do not accept these local bank-evidence rows. Read-only camt.053.001.08 preview checks the domestic EUR IBAN and booked statement arithmetic on synthetic files. Local comparison checks all receipts, payments and balances against retained postings for full days. R1 supports one domestic IBAN and statement arithmetic only. | `bank_in`, `bank_out`, `receipt`, `payment`; forms 7 | [`test_exact_bank_country`](../tests/ledger_aging_test.c), [`bank_report_country`](../tests/ledger_management_report_test.c), [`ledger_camt053_test.c`](../tests/ledger_camt053_test.c), [`review_camt053_desktop.py`](../tests/review_camt053_desktop.py) |
| Opening balances / manual journal | **authored**: Manual journal only; no dedicated opening-balance workflow. | `operation` | — |
| Advance VAT / deposit and settlement | **gap**: No verified local advance-VAT or deposit correction workflow. | — | — |
| Returns / credit and original invoice | **tested**: Internal native proof (cloud issuance unsupported): exact full unpaid management-consultancy credit after a real reduction, with linked original and Revenue deadline. Food-only historical rate/reference review does not permit credit issuance for meals. No refunds or filing. | `sale`, `operation`; forms 1, 3 | [`test_ie_issued_consultancy_credit`](../tests/ledger_test.c), [`ie_classification_audit.lua`](../tests/ie_classification_audit.lua) |
| Warehouse / reserved stock movement | **gap**: No qualified local stock transaction/valuation workflow. | — | — |
| Asset acquisition / depreciation | **gap**: No verified local asset/depreciation workflow. | — | — |
| Foreign currency / exchange | **gap**: Foreign-currency invoicing and tax translation not covered. | — | — |
| Payroll accrual / payout | **gap**: No verified local payroll computation, statement or filing. | — | — |
| Tax settlements / prepayments | **gap**: No tax settlement document or approved payment workflow. | — | — |
| Period close / immutable lock | **shared**: Shared period-lock concept; no local close-rule set. | — | — |
| Trial balance / journal reports | **tested**: Internal Trial Balance and General Journal HTML from current exact posted evidence, booking period, opening/turnover/closing, closed-period and later reversal, draft exclusion; session-only period selection (native OK/Cancel and no persistence request), actual native v11 typed mock-cloud committed reopen. Missing or inconsistent evidence, legacy amounts, unsupported FX or non-neutral source metadata refused. Synthetic R1 sale and purchase snapshots reconcile by account and revision after recovery. Statutory statements, filing and production cloud remain unqualified. | forms 5, 6 | [`ledger_management_report_test.c`](../tests/ledger_management_report_test.c), [`appwrite_management_report_native.py`](../tests/appwrite_management_report_native.py), [`service_export_evidence.py`](../tests/service_export_evidence.py) |
| Customer/supplier aging | **tested**: Read-only aging uses exact local-currency amounts and the booking-date cutoff. Verified bank allocations affect only from their posting date; reversals release them from the reversal date and replacement payments apply from their own posting date. Unidentified due dates and unattributed offsets remain explicit ranges; missing or inconsistent allocation/reversal evidence blocks the party row without exposing totals. This is tested product behavior, not certification. | — | [`test_exact_bank_country`](../tests/ledger_aging_test.c), [`bank_aging_native.lua`](../tests/bank_aging_native.lua), [`bank_aging_integrity_native.lua`](../tests/bank_aging_integrity_native.lua) |
| Outgoing invoice / evidence form | **tested**: Full itemized EUR invoice; qualifying in-house served meal only, versioned June/July rate and historical reprint. No drinks, takeaway, bundles or amended invoice. | `sale`; forms 1 | [`year_boundary_test.py`](../tests/year_boundary_test.py), [`ie_table_meal_test.py`](../tests/ie_table_meal_test.py) |
| VAT/GST working papers / return | **tested**: Existing generic form retained; tested evidence is the exact domestic invoice review recipe with original posting evidence, stored rate IDs and tax/booking periods. Explicit unresolved legacy, corrections, FX and other tax-account movements; not statutory return. | forms 2 | [`exact_tax_reconciliation_test.py`](../tests/exact_tax_reconciliation_test.py), [`tax_native.lua`](../tests/tax_native.lua) |
| Statutory e-filing / delivery | **gap**: No verified production filing or approved e-delivery route. | — | — |

**Tested product date windows (not statutory effective dates):**
- `ie_legacy_2026`: 2026-01-01 to 2026-12-31; reviewed 2026-10-28. Original 2026 development workflows; no new tax treatments (source IDs 1).
- `ie_mgmt_2027`: 2027-01-01 to 2027-12-31; reviewed 2026-12-25. Explicit management consultancy only, private Irish VAT-registered B2B, EUR invoice basis, full recovery, same-day supply and issue; no discounts or advances (source IDs 2, 4, 6).
- `ie_food_table_sale`: 2026-01-01 to 2027-12-31; reviewed 2026-12-25. Sale only: one separately priced class of hot prepared food served at table on the Irish supplier premises for immediate consumption. Whole meals only; no beverages, takeaway, tips, bundles, lodging or input VAT claim. (source IDs 8, 4, 10).
- `ie_full_unpaid_consultancy_credit`: 2027-01-01 to 2027-12-31; reviewed 2026-12-26. Internal native evidence; cloud issuance unsupported. Ordinary domestic EUR management consultancy; a documented full reduction on a previously issued unpaid invoice with same-day credit note, within 15 days after the month of supply (source IDs 2, 9, 9).

**Authored source register.** Dates are shown verbatim as claims in the canonical data; a checked date is not a legal effective date.
- 1 · [VAT rates and guidance](https://www.revenue.ie/en/vat/vat-rates/search-vat-rates/current-vat-rates.aspx) · authored from 2026-01-01.
- 2 · [VATCA 2010 section 46](https://revisedacts.lawreform.ie/eli/2010/act/31/section/46/revised/en/html) · checked 2026-12-25.
- 3 · [Revenue: management consultancy services](https://www.revenue.ie/en/vat/vat-rates/search-vat-rates/M/management-consultancy-services.aspx) · checked 2026-12-25.
- 4 · [Revenue: VAT invoice particulars](https://www.revenue.ie/en/vat/vat-records-invoices-credit-notes/invoices/information-required-vat-invoice.aspx) · checked 2026-12-25.
- 5 · [2026 Acts signed by the President](https://president.ie/en/the-president/2026-legislation) · checked 2026-12-25.
- 6 · [Finance (No. 2) Bill 2026 as passed](https://data.oireachtas.ie/ie/oireachtas/bill/2026/98/eng/ver_c/b98c26d.pdf) · checked 2026-12-25.
- 7 · [Revenue: restaurant and catering](https://www.revenue.ie/en/vat/vat-on-services/restaurant-catering-and-canteen-services/index.aspx) · checked 2026-12-25.
- 8 · [Finance Act 2025: changes to section 46(1)(cb)](https://www.irishstatutebook.ie/eli/2025/act/18/enacted/en/print.html) · checked 2026-12-25.
- 9 · [Revenue: VAT credit-note particulars](https://www.revenue.ie/en/vat/vat-records-invoices-credit-notes/credit-notes/information-required.aspx) · checked 2026-12-25.
- 10 · [Finance Act 2025 §71 as enacted](https://www.irishstatutebook.ie/eli/2025/act/18/section/71/enacted/en/html) · checked 2026-12-25.
- 11 · [Finance Act 2025 VAT notes §71](https://www.revenue.ie/en/tax-professionals/documents/notes-for-guidance/vat/vat-guidance-notes-fa2025.pdf) · checked 2026-12-25.

## nz-2026

[Country data](../share/configurations/nz-2026/configuration.lua) · [posting rules](../share/configurations/nz-2026/rules.lua) · [forms](../share/configurations/nz-2026/print).

| Workflow | Status / exact boundary | Local document codes; form IDs | Regression |
|---|---|---|---|
| Domestic service purchase / sale | **tested**: Same-day supported 2027 purchase and sale: registered domestic supplier information; amount thresholds, not a mandatory invoice. | `purchase`, `sale`; forms 3 | [`nz_supply_info_test.py`](../tests/nz_supply_info_test.py), [`country_provider_reference.py`](../tests/country_provider_reference.py) |
| Goods purchase / sale and cost | **gap**: Four-country service scope excludes stock goods and their VAT treatment. | — | — |
| Expense / employee advance | **gap**: No verified local employee-expense or advance-report workflow. | — | — |
| Cash receipt / disbursement | **gap**: No localized cash-register or fiscal receipt workflow. | — | — |
| Bank receipts / supplier payments | **tested**: 2027 local exact bank receipts and supplier payments use the reviewed country service workflow and profile currency (IE management consultancy/EUR, NZ registered domestic taxable-supply information/NZD, Malta Article 10 hourly IT support/EUR). Irish served-meal workflows are excluded. Native cases cover partial allocation and remainder, wrong counterparty, duplicate source, overpayment by 0.01, FX, closed period, reversal/cancellation, and save/reopen. A reversal releases an allocation from the reversal posting date; any replacement applies only from its own posting date. Source IDs remain reserved after reversal. Internal exact Bank Ledger for domestic 1000, actual native receipt/payment/reversal and v11 non-live readback. Existing 2026 receipt/payment documents remain unchanged; cloud providers do not accept these local bank-evidence rows. | `bank_in`, `bank_out`, `receipt`, `payment`; forms 7 | [`test_exact_bank_country`](../tests/ledger_aging_test.c), [`bank_report_country`](../tests/ledger_management_report_test.c) |
| Opening balances / manual journal | **authored**: Manual journal only; no dedicated opening-balance workflow. | `operation` | — |
| Advance VAT / deposit and settlement | **gap**: No verified local advance-VAT or deposit correction workflow. | — | — |
| Returns / credit and original invoice | **tested**: Internal native proof (cloud issuance unsupported): wholly unpaid domestic service cancellation with original taxable supply information retained and one exact failure-closed correction archive. No partial correction, refund or filing. | `sale`, `operation`; forms 3, 4 | [`test_nz_issued_supply_correction`](../tests/ledger_test.c) |
| Warehouse / reserved stock movement | **gap**: No qualified local stock transaction/valuation workflow. | — | — |
| Asset acquisition / depreciation | **gap**: No verified local asset/depreciation workflow. | — | — |
| Foreign currency / exchange | **gap**: Foreign-currency invoicing and tax translation not covered. | — | — |
| Payroll accrual / payout | **gap**: No verified local payroll computation, statement or filing. | — | — |
| Tax settlements / prepayments | **gap**: No tax settlement document or approved payment workflow. | — | — |
| Period close / immutable lock | **shared**: Shared period-lock concept; no local close-rule set. | — | — |
| Trial balance / journal reports | **tested**: Internal Trial Balance and General Journal HTML from current exact posted evidence, booking period, opening/turnover/closing, closed-period and later reversal, draft exclusion; session-only period selection (native OK/Cancel and no persistence request), actual native v11 typed mock-cloud committed reopen. Missing or inconsistent evidence, legacy amounts, unsupported FX or non-neutral source metadata refused. Not statutory financial statements or filing; NZ proof is an explicitly non-live native/typed fixture with ordinary cloud seed/open denied before storage I/O; no IRD approval or live cloud qualification. | forms 5, 6 | [`ledger_management_report_test.c`](../tests/ledger_management_report_test.c), [`appwrite_management_report_native.py`](../tests/appwrite_management_report_native.py) |
| Customer/supplier aging | **tested**: Read-only aging uses exact local-currency amounts and the booking-date cutoff. Verified bank allocations affect only from their posting date; reversals release them from the reversal date and replacement payments apply from their own posting date. Unidentified due dates and unattributed offsets remain explicit ranges; missing or inconsistent allocation/reversal evidence blocks the party row without exposing totals. This is tested product behavior, not certification. | — | [`test_exact_bank_country`](../tests/ledger_aging_test.c), [`bank_aging_native.lua`](../tests/bank_aging_native.lua), [`bank_aging_integrity_native.lua`](../tests/bank_aging_integrity_native.lua) |
| Outgoing invoice / evidence form | **tested**: Actual local output: registered domestic supplier information; amount thresholds, not a mandatory invoice. Incoming does not authorize self-billing. | `sale`; forms 3 | [`nz_supply_info_test.py`](../tests/nz_supply_info_test.py) |
| VAT/GST working papers / return | **tested**: Existing generic form retained; tested evidence is the exact domestic invoice review recipe with original posting evidence, stored rate IDs and tax/booking periods. Explicit unresolved legacy, corrections, FX and other tax-account movements; not statutory return. | forms 2 | [`exact_tax_reconciliation_test.py`](../tests/exact_tax_reconciliation_test.py), [`tax_native.lua`](../tests/tax_native.lua) |
| Statutory e-filing / delivery | **gap**: No verified production filing or approved e-delivery route. | — | — |

**Tested product date windows (not statutory effective dates):**
- `nz_legacy_2026`: 2026-01-01 to 2026-12-31; reviewed 2026-10-28. Original 2026 development workflows only (source IDs 1).
- `nz_service_tsi`: 2027-01-01 to 2027-12-31; reviewed 2026-12-25. Ordinary domestic taxable services; NZD, registered private B2B buyer notified, full recovery, supplier-issued, invoice basis, no advance/discount (source IDs 2, 3, 5).
- `nz_full_unpaid_service_cancel`: 2027-01-01 to 2027-12-31; reviewed 2026-12-26. Internal native evidence; cloud issuance unsupported. Explicit full cancellation of a previously issued unpaid domestic invoice-basis service; local archived evidence only (source IDs 2, 7, 8).

**Authored source register.** Dates are shown verbatim as claims in the canonical data; a checked date is not a legal effective date.
- 1 · [GST rates and guidance](https://www.ird.govt.nz/gst) · authored from 2026-01-01.
- 2 · [IRD: charging GST](https://www.ird.govt.nz/charging-gst) · checked 2026-12-25.
- 3 · [IRD: taxable supply information since April 2023](https://www.ird.govt.nz/gst/tax-invoices-for-gst) · checked 2026-12-25.
- 4 · [IRD: GST-inclusive supply information thresholds](https://www.ird.govt.nz/gst/tax-invoices-for-gst/how-tax-invoices-for-gst-work) · checked 2026-12-25.
- 5 · [2026 No 8: GST Act amendments](https://www.legislation.govt.nz/act/public/2026/8/en/latest/) · checked 2026-12-25.
- 6 · [GST Act 1985: supply, timing, records](https://www.legislation.govt.nz/act/public/1985/141/en/latest/) · checked 2026-12-25.
- 7 · [IRD: GST records and supply correction information index](https://www.ird.govt.nz/gst/tax-invoices-for-gst) · checked 2026-12-26.
- 8 · [GST Act 1985: supply correction and adjustment](https://www.legislation.govt.nz/act/public/1985/141/en/latest/) · checked 2026-12-26.

## mt-2026

[Country data](../share/configurations/mt-2026/configuration.lua) · [posting rules](../share/configurations/mt-2026/rules.lua) · [forms](../share/configurations/mt-2026/print).

| Workflow | Status / exact boundary | Local document codes; form IDs | Regression |
|---|---|---|---|
| Domestic service purchase / sale | **tested**: Same-day supported 2027 purchase and sale: private Article 10 on-site hourly software support (EUR), not fiscal receipts. | `purchase`, `sale`; forms 1 | [`mt_art10_test.py`](../tests/mt_art10_test.py), [`country_provider_reference.py`](../tests/country_provider_reference.py) |
| Goods purchase / sale and cost | **gap**: Four-country service scope excludes stock goods and their VAT treatment. | — | — |
| Expense / employee advance | **gap**: No verified local employee-expense or advance-report workflow. | — | — |
| Cash receipt / disbursement | **gap**: No localized cash-register or fiscal receipt workflow. | — | — |
| Bank receipts / supplier payments | **tested**: 2027 local exact bank receipts and supplier payments use the reviewed country service workflow and profile currency (IE management consultancy/EUR, NZ registered domestic taxable-supply information/NZD, Malta Article 10 hourly IT support/EUR). Irish served-meal workflows are excluded. Native cases cover partial allocation and remainder, wrong counterparty, duplicate source, overpayment by 0.01, FX, closed period, reversal/cancellation, and save/reopen. A reversal releases an allocation from the reversal posting date; any replacement applies only from its own posting date. Source IDs remain reserved after reversal. Internal exact Bank Ledger for domestic 1000, actual native receipt/payment/reversal and v11 non-live readback. Existing 2026 receipt/payment documents remain unchanged; cloud providers do not accept these local bank-evidence rows. Read-only camt.053.001.08 preview checks the domestic EUR IBAN and booked statement arithmetic on synthetic files. Local comparison checks all receipts, payments and balances against retained postings for full days. R1 supports one domestic IBAN and statement arithmetic only. | `bank_in`, `bank_out`, `receipt`, `payment`; forms 7 | [`test_exact_bank_country`](../tests/ledger_aging_test.c), [`bank_report_country`](../tests/ledger_management_report_test.c), [`ledger_camt053_test.c`](../tests/ledger_camt053_test.c), [`review_camt053_desktop.py`](../tests/review_camt053_desktop.py) |
| Opening balances / manual journal | **authored**: Manual journal only; no dedicated opening-balance workflow. | `operation` | — |
| Advance VAT / deposit and settlement | **gap**: No verified local advance-VAT or deposit correction workflow. | — | — |
| Returns / credit and original invoice | **tested**: Internal native proof (cloud issuance unsupported): wholly unpaid Article 10 on-site software-support credit. Original bytes and exact EUR VAT remain retained; one separate contiguous transactional credit-note series. No refund, partial credit or external filing. | `sale`, `operation`; forms 1, 3 | [`test_mt_issued_sequential_credit`](../tests/ledger_test.c) |
| Warehouse / reserved stock movement | **gap**: No qualified local stock transaction/valuation workflow. | — | — |
| Asset acquisition / depreciation | **gap**: No verified local asset/depreciation workflow. | — | — |
| Foreign currency / exchange | **gap**: Foreign-currency invoicing and tax translation not covered. | — | — |
| Payroll accrual / payout | **gap**: No verified local payroll computation, statement or filing. | — | — |
| Tax settlements / prepayments | **gap**: No tax settlement document or approved payment workflow. | — | — |
| Period close / immutable lock | **shared**: Shared period-lock concept; no local close-rule set. | — | — |
| Trial balance / journal reports | **tested**: Internal Trial Balance and General Journal HTML from current exact posted evidence, booking period, opening/turnover/closing, closed-period and later reversal, draft exclusion; session-only period selection (native OK/Cancel and no persistence request), actual native v11 typed mock-cloud committed reopen. Missing or inconsistent evidence, legacy amounts, unsupported FX or non-neutral source metadata refused. Synthetic R1 sale and purchase snapshots reconcile by account and revision after recovery. Statutory statements, filing and production cloud remain unqualified. | forms 5, 6 | [`ledger_management_report_test.c`](../tests/ledger_management_report_test.c), [`appwrite_management_report_native.py`](../tests/appwrite_management_report_native.py), [`service_export_evidence.py`](../tests/service_export_evidence.py) |
| Customer/supplier aging | **tested**: Read-only aging uses exact local-currency amounts and the booking-date cutoff. Verified bank allocations affect only from their posting date; reversals release them from the reversal date and replacement payments apply from their own posting date. Unidentified due dates and unattributed offsets remain explicit ranges; missing or inconsistent allocation/reversal evidence blocks the party row without exposing totals. This is tested product behavior, not certification. | — | [`test_exact_bank_country`](../tests/ledger_aging_test.c), [`bank_aging_native.lua`](../tests/bank_aging_native.lua), [`bank_aging_integrity_native.lua`](../tests/bank_aging_integrity_native.lua) |
| Outgoing invoice / evidence form | **tested**: Actual local output: private Article 10 on-site hourly software support (EUR), not fiscal receipts. Incoming does not authorize self-billing. | `sale`; forms 1 | [`mt_art10_test.py`](../tests/mt_art10_test.py) |
| VAT/GST working papers / return | **tested**: Existing generic form retained; tested evidence is the exact domestic invoice review recipe with original posting evidence, stored rate IDs and tax/booking periods. Explicit unresolved legacy, corrections, FX and other tax-account movements; not statutory return. | forms 2 | [`exact_tax_reconciliation_test.py`](../tests/exact_tax_reconciliation_test.py), [`tax_native.lua`](../tests/tax_native.lua) |
| Statutory e-filing / delivery | **gap**: No verified production filing or approved e-delivery route. | — | — |

**Tested product date windows (not statutory effective dates):**
- `mt_legacy_2026`: 2026-01-01 to 2026-12-31; reviewed 2026-10-28. Original 2026 development workflows only (source IDs 1).
- `mt_art10_2027`: 2027-01-01 to 2027-12-31; reviewed 2026-12-25. Domestic privately supplied hourly on-site software support: Article 10 supplier and identified Article 10 customer, EUR, ordinary full invoice, fully recoverable input where applicable, no advance or discount (source IDs 2, 3, 5).
- `mt_full_unpaid_service_credit`: 2027-01-01 to 2027-12-31; reviewed 2026-12-26. Internal native evidence; cloud issuance unsupported. Full agreed same-day credit on retained and wholly unpaid 2027 EUR Article 10 on-site software support; no partial credit or refund (source IDs 2, 3, 3).

**Authored source register.** Dates are shown verbatim as claims in the canonical data; a checked date is not a legal effective date.
- 1 · [VAT rates and guidance](https://mtca.gov.mt/business-tax/vat1/vat-compliance/vat-rates/vat-rates) · authored from 2026-01-01.
- 2 · [MTCA: VAT rates](https://mtca.gov.mt/business-tax/vat1/vat-compliance/vat-rates) · checked 2026-12-25.
- 3 · [Value Added Tax Act, Cap. 406, Article 50 and Twelfth Schedule](https://legislation.mt/eli/cap/406/20260327/eng/pdf) · checked 2026-12-25.
- 4 · [MTCA registration FAQs](https://mtca.gov.mt/docs/default-source/documents/registrations-and-de-registrations-faqs.pdf) · checked 2026-12-25.
- 5 · [Malta Finance Ministry: Budget Speech 2027](https://finance.gov.mt/wp-content/uploads/2026/11/Budget-Speech-2027.pdf) · checked 2026-12-25.

## Reproduce and propose a change

From the repository root, `python3 -IB apps/ledger/tools/country_workflows.py --json` emits source URLs/IDs, authored effective limits, review windows, raw VAT/applicability rows, per-record fingerprints for all authored tables, and file fingerprints for mapped rules/forms/tests. This reads only repository data. `--compare previous.json` produces a deterministic review diff; it does not fetch remote law, apply changes, file a return or schedule a bot. A changed hash calls for review, not automatic promotion.

Before promoting a country change: identify an official dated text and legal applicability; distinguish proposal/publication/entry into force, including transition rules. Keep old IDs/intervals and historical print behavior; test before/after, rejection controls and affected source postings. Refresh this page only after reviewing the diff. Passing synthetic checks is not an opinion from a local accountant.
