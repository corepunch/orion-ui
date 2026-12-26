# Переход VAT/GST от окон 2026 к 2027

Срез профилей `codex/ledger-six-country-checks`; ссылки и review windows проверены 25 декабря 2026 года. `reviewed_through = 2026-12-31` — конец продуктового окна проверки, а не срок действия закона. Старые типы и документы сохраняются; новые workflows действуют только в явно перечисленных рамках. Это не заключение о полном соответствии страны и не юридическая консультация.

| Страна | Что заканчивается | Настроенный сценарий 2027 и границы |
|---|---|---|
| **GB** | `gb_legacy_2026`: прежние development workflows, без новых налоговых обработок. | `gb_domestic_b2b_service`: зарегистрированные GB стороны, domestic service, GBP, стандартный VAT, invoice basis; same-day supply/issue/tax point, без аванса и скидки. Отдельный `gb_oneoff_sent` требует реальную доставку outgoing invoice, раздельные даты и ссылку на доказательство. Не товары, иные VAT treatments, MTD или statutory returns. Нормативные ссылки: [VAT Act 1994 s.2](https://www.legislation.gov.uk/ukpga/1994/23/section/2), [VAT Regulations 1995 reg.14](https://www.legislation.gov.uk/uksi/1995/2518/regulation/14), [HMRC Notice 700/21](https://www.gov.uk/guidance/record-keeping-for-vat-notice-70021), [VAT Act s.6](https://www.legislation.gov.uk/ukpga/1994/23/section/6), [HMRC Notice 700](https://www.gov.uk/guidance/vat-guide-notice-700). Бюджетная таблица в профиле — не заменитель принятого акта. |
| **IE** | `ie_legacy_2026`: прежний общий development route. | `ie_mgmt_2027`: только management consultancy для private Irish VAT-registered B2B, EUR, same-day, без аванса/скидки. Самостоятельный `ie_food_table_sale`: продажа одной горячей еды, поданной за столом на месте; исключены напитки, takeaway, tips, bundles, lodging и input VAT claim. [VATCA 2010 s.46](https://revisedacts.lawreform.ie/eli/2010/act/31/section/46/revised/en/html), [Revenue: management consultancy](https://www.revenue.ie/en/vat/vat-rates/search-vat-rates/M/management-consultancy-services.aspx), [invoice particulars](https://www.revenue.ie/en/vat/vat-records-invoices-credit-notes/invoices/information-required-vat-invoice.aspx), [restaurant/catering](https://www.revenue.ie/en/vat/vat-on-services/restaurant-catering-and-canteen-services/index.aspx). Bill/запись о подписанном акте — конкретное свидетельство обзора, не расширение на другие услуги. |
| **NZ** | `nz_legacy_2026`: первоначальный service workflow. | `nz_service_tsi`: ordinary domestic taxable service в NZD, invoice basis, supplier-issued taxable supply information для registered private B2B, disclosed recipient status, same-day, без аванса/скидки. Реквизиты зависят от GST-inclusive суммы; один документ не обязателен, допустим набор записей, профиль предлагает один supplier-issued record. [IRD: GST](https://www.ird.govt.nz/gst), [charging GST](https://www.ird.govt.nz/charging-gst), [taxable supply information](https://www.ird.govt.nz/gst/tax-invoices-for-gst), [2026 No. 8](https://www.legislation.govt.nz/act/public/2026/8/en/latest/), [GST Act 1985](https://www.legislation.govt.nz/act/public/1985/141/en/latest/). |
| **MT** | `mt_legacy_2026`: прежний общий development workflow. | `mt_art10_2027`: private domestic hourly on-site software support между identified Article 10 businesses, EUR, full invoice, same-day, без аванса/скидки. Article 11, fiscal receipts, товары, стройка, telecoms, электронные продукты и прочие услуги вне scope. [MTCA VAT rates](https://mtca.gov.mt/business-tax/vat1/vat-compliance/vat-rates), [VAT Act Cap. 406 Art.50 / Twelfth Schedule](https://legislation.mt/eli/cap/406/20260327/eng/pdf), [registration FAQs](https://mtca.gov.mt/docs/default-source/documents/registrations-and-de-registrations-faqs.pdf). Budget speech — не закон и не основание объявлять меру действующей. |

## Контрольные шаги

1. Сверить первичный акт, редакцию, дату публикации, дату вступления в силу и переходные положения; бюджет, bill или обзор не подменяют принятый акт.
2. Сверить `workflow_reviews`, `regulations`, `print_forms`, профильные `rules.lua`, локальный `COVERAGE.md` и fixtures: тип услуги, стороны, валюта, налоговая дата и форма должны совпадать с таблицей.
3. Прогнать 31 декабря 2026 и 1 января 2027 через `year_boundary_test.py`; затем `gb_completed_service_test.py`, `ie_table_meal_test.py`, `nz_supply_info_test.py`, `mt_art10_test.py` и `country_provider_reference.py`. Запускать из корня проекта после `make build/bin/ledger-fixture-check`; каждому fixture test передать `--checker build/bin/ledger-fixture-check`.
4. Проверить `python3 -IB apps/ledger/tests/country_workflows_test.py`, `python3 -B apps/ledger/tests/country_data_test.py` и `make ledger-regulatory-check`. Разобрать `country_workflows.py --compare` и parity diff по ожидаемым записям; не менять контрольные хэши без проверки данных.

## Сроки и ограничения отчёта

Для двух соседних дней запустите:

```sh
python3 -B apps/ledger/tools/regulatory_deadlines.py --as-of 2026-12-31 --days 0
python3 -B apps/ledger/tools/regulatory_deadlines.py --as-of 2027-01-01 --days 0
python3 -B apps/ledger/tools/regulatory_deadlines.py --as-of 2027-01-01 --days 364 --json
```

Эти четыре перехода выводятся отдельно от четырнадцати строк payroll RU/DE.
На первом native boundary probe четыре валидатора 2027 принимали авансовую
ссылку, `correction_of` и строку с `item.kind = goods`, хотя конфигурация
ограничивает маршруты услугами и без аванса. Это зафиксированный блокер:
преемник в отчёте сам по себе не подтверждает, что ограничения исполняются.
Статус `scoped_2027_successor` означает, что связаны ожидаемые коды, семейства,
диапазоны и источники; `successor_missing_or_outside_2027` требует ручного
разбора. Ни один статус не является юридическим заключением или подтверждением
готовности выпуска.

Дополнительные ссылки: [машинный реестр источников](../regulatory/sources.json),
[каталог ссылок](regulatory-sources.md),
[протокол снимка 26.12.2026](regulatory-review-2026-12-26.ru.md).
