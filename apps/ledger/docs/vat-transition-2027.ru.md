# Переход VAT/GST от окон 2026 к 2027

Срез профилей ветки `codex/ledger-six-country-checks`; ссылки и окна проверки изучены 25 декабря 2026 года. `reviewed_through = 2026-12-31` завершает продуктовое окно проверки, но не срок действия закона. Старые типы и документы сохраняются; новые сценарии доступны только в явно перечисленных границах. Это не заключение о полном соответствии страны и не юридическая консультация.

| Страна | Что заканчивается | Настроенный сценарий 2027 и границы |
|---|---|---|
| **GB** | `gb_legacy_2026`: прежние общие сценарии разработки без новых налоговых обработок. | `gb_domestic_b2b_service`: зарегистрированные стороны GB, внутренняя услуга, GBP, стандартная ставка НДС, метод начисления по счёту; даты поставки, выставления и налога совпадают, аванса и скидки нет. Отдельный `gb_oneoff_sent` требует фактической доставки исходящего счёта, раздельных дат и ссылки на подтверждение доставки. Не распространяется на товары, иные ставки/режимы НДС, цифровую отчётность MTD и сдачу деклараций. Ссылки: [VAT Act 1994, s.2](https://www.legislation.gov.uk/ukpga/1994/23/section/2), [VAT Regulations 1995, reg.14](https://www.legislation.gov.uk/uksi/1995/2518/regulation/14), [HMRC Notice 700/21](https://www.gov.uk/guidance/record-keeping-for-vat-notice-70021), [VAT Act, s.6](https://www.legislation.gov.uk/ukpga/1994/23/section/6), [HMRC Notice 700](https://www.gov.uk/guidance/vat-guide-notice-700). Таблица бюджета — не принятый закон. |
| **IE** | `ie_legacy_2026`: прежний общий сценарий разработки. | `ie_mgmt_2027`: только управленческий консалтинг для частных зарегистрированных плательщиков НДС, EUR, даты совпадают, без аванса и скидки. Отдельный `ie_food_table_sale`: одна горячая еда, поданная за столом на месте; исключены напитки, еда навынос, чаевые, наборы, проживание и вычет входного НДС. [VATCA 2010, s.46](https://revisedacts.lawreform.ie/eli/2010/act/31/section/46/revised/en/html), [Revenue: management consultancy](https://www.revenue.ie/en/vat/vat-rates/search-vat-rates/M/management-consultancy-services.aspx), [данные счёта](https://www.revenue.ie/en/vat/vat-records-invoices-credit-notes/invoices/information-required-vat-invoice.aspx), [услуги ресторанов](https://www.revenue.ie/en/vat/vat-on-services/restaurant-catering-and-canteen-services/index.aspx). Законопроект и запись о подписанном акте подтверждают только конкретную проверку и не расширяют список услуг. |
| **NZ** | `nz_legacy_2026`: первоначальный сценарий услуг. | `nz_service_tsi`: обычная внутренняя облагаемая услуга в NZD, метод начисления по счёту; зарегистрированные частные стороны, поставщик выдаёт сведения об облагаемой поставке, получатель раскрыт; даты совпадают, аванса и скидки нет. Нужные реквизиты зависят от суммы с GST; закон допускает несколько записей, профиль формирует один документ поставщика. [IRD: GST](https://www.ird.govt.nz/gst), [начисление GST](https://www.ird.govt.nz/charging-gst), [сведения об облагаемой поставке](https://www.ird.govt.nz/gst/tax-invoices-for-gst), [поправки 2026 № 8](https://www.legislation.govt.nz/act/public/2026/8/en/latest/), [GST Act 1985](https://www.legislation.govt.nz/act/public/1985/141/en/latest/). |
| **MT** | `mt_legacy_2026`: прежний общий сценарий разработки. | `mt_art10_2027`: частная внутренняя почасовая поддержка программного обеспечения на месте между идентифицированными предпринимателями Article 10; EUR, полный счёт, даты совпадают, аванса и скидки нет. Article 11, фискальные чеки, товары, строительство, связь, цифровые продукты и прочие услуги вне границ. [MTCA: ставки VAT](https://mtca.gov.mt/business-tax/vat1/vat-compliance/vat-rates), [VAT Act Cap. 406, Art.50 / Twelfth Schedule](https://legislation.mt/eli/cap/406/20260327/eng/pdf), [ответы о регистрации](https://mtca.gov.mt/docs/default-source/documents/registrations-and-de-registrations-faqs.pdf). Речь о бюджете — не закон и не основание считать меру действующей. |

## Контрольные шаги

1. Сверить первичный акт, редакцию, дату публикации, дату вступления в силу и переходные положения. Бюджет, законопроект или обзор не заменяют принятый акт.
2. Сверить `workflow_reviews`, `regulations`, `print_forms`, профильные `rules.lua`, `COVERAGE.md` и тестовые примеры: вид услуги, стороны, валюта, налоговая дата и форма должны совпадать с таблицей.
3. Прогнать 31 декабря 2026 и 1 января 2027 через `year_boundary_test.py`; затем `gb_completed_service_test.py`, `ie_table_meal_test.py`, `nz_supply_info_test.py`, `mt_art10_test.py` и `country_provider_reference.py`. Запускать из корня проекта после `make build/bin/ledger-fixture-check`; каждому тесту примеров передать `--checker build/bin/ledger-fixture-check`.
4. Проверить `python3 -IB apps/ledger/tests/country_workflows_test.py`, `python3 -B apps/ledger/tests/country_data_test.py` и `make ledger-regulatory-check`. Разобрать различия `country_workflows.py --compare` и parity по ожидаемым записям; не менять контрольные хэши без сверки содержимого.

## Сроки и ограничения отчёта

Для двух соседних дней запустите:

```sh
python3 -B apps/ledger/tools/regulatory_deadlines.py --as-of 2026-12-31 --days 0
python3 -B apps/ledger/tools/regulatory_deadlines.py --as-of 2027-01-01 --days 0
python3 -B apps/ledger/tools/regulatory_deadlines.py --as-of 2027-01-01 --days 364 --json
```

Эти четыре перехода выводятся отдельно от четырнадцати строк параметров
зарплаты RU/DE. Первый нативный тест границы показал, что валидаторы 2027
принимали ссылку на аванс, `correction_of` и строку с `item.kind = goods`, хотя
конфигурация ограничивает маршруты услугами и без аванса. В общий валидатор
добавлена защита для продаж и покупок: запрещены ссылки на аванс, корректировки
и явно указанная категория номенклатуры, отличная от услуги. Неуказанный вид
старой карточки остаётся допустимым при выбранном сервисном маршруте.
`year_boundary_test.py` проверяет положительные продажи и покупки с пустым и
явным видом `service`, а также 32 отказа для авансов, корректировок, товаров и
других явно несовместимых видов номенклатуры по обоим направлениям. Успешная
классификация связанной конфигурации сама по себе всё ещё не доказывает
юридическую актуальность или полное покрытие других случаев.
Статус `scoped_2027_successor` означает, что связаны ожидаемые коды, семейства,
диапазоны и источники; `successor_missing_or_outside_2027` требует ручного
разбора. Ни один статус не является юридическим заключением или подтверждением
готовности выпуска.

Дополнительные ссылки: [машинный реестр источников](../regulatory/sources.json),
[каталог ссылок](regulatory-sources.md),
[протокол снимка 26.12.2026](regulatory-review-2026-12-26.ru.md).
