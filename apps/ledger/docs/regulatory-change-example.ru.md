# Как провести одно изменение от публикации до выпуска

Это рабочий порядок для проверки изменений в профилях Ledger. Он не подтверждает юридическую актуальность профиля и не заменяет проверку специалистом. Не меняйте ставку, срок или область применения только потому, что страница ведомства изменилась: сначала найдите опубликованный первичный материал, дату публикации, дату вступления в силу и переходные положения.

Справочные материалы: [каталог источников](regulatory-sources.md) и [руководство по обновлению источников](regulatory-updates.ru.md).

## Пример на GB: поля счета-фактуры

В профиле `apps/ledger/share/configurations/gb-2026/configuration.lua` запись `regulations` с `id = 3` (`gb-reg-3`) называется `Full VAT invoice: required fields` и ссылается на [HMRC Notice 700/21](https://www.gov.uk/guidance/record-keeping-for-vat-notice-70021). В `workflow_reviews` запись `gb_domestic_b2b_service` указывает `form_source_id = 3` и период проверки 2027-01-01–2027-12-31. Это свидетельство для ограниченного рабочего процесса, а не утверждение о всех счетах GB.

Связанные декларации вывода находятся рядом: `print_forms` с `id = 1` задаёт `template = "invoice.html"`, `validate_script = "validate_invoice"` и основание VAT Regulations 1995 reg.14 / Notice 700/21 §4.1. Сам шаблон — `apps/ledger/share/configurations/gb-2026/print/invoice.html`; проверки — `validate_invoice` и `validate_domestic_service` в `apps/ledger/share/configurations/gb-2026/rules.lua`. Перед выпуском изменения проверьте, что обязательное поле действительно выводится в шаблоне и проверяется валидатором, включая тестовые fixtures. Ссылка `regulations[3]` сама по себе не изменяет ни шаблон, ни поведение.

Из корня репозитория подготовьте проверяющую программу (с установленными зависимостями сборки), затем зафиксируйте копию описания рабочих процессов и проверьте исходное состояние:

```sh
make build/bin/ledger-fixture-check
python3 -IB apps/ledger/tools/country_workflows.py --json > /tmp/ledger-workflows-before.json
python3 -B apps/ledger/tests/country_data_test.py
python3 -IB apps/ledger/tests/country_workflows_test.py
python3 -B apps/ledger/tests/gb_completed_service_test.py --checker build/bin/ledger-fixture-check
```

Если найдено новое требование к полям, внесите только подтверждённое изменение: справочную запись в `regulations` (не переиспользуйте ID для другой нормы), декларацию формы в `print_forms`, а код валидатора или шаблон — только если требование меняет их содержимое. Сохраните прежние границы и исторические записи. Добавьте/уточните fixture тест, который показывает и допустимый документ, и отказ при пропущенном поле. Затем сравните состояние:

```sh
python3 -IB apps/ledger/tools/country_workflows.py --json > /tmp/ledger-workflows-after.json
python3 -IB apps/ledger/tools/country_workflows.py --compare /tmp/ledger-workflows-before.json
python3 -IB apps/ledger/tests/country_workflows_test.py
python3 -B apps/ledger/tests/country_data_test.py
python3 -B apps/ledger/tests/gb_completed_service_test.py --checker build/bin/ledger-fixture-check
```

`--compare` показывает различия в данных и контрольных отпечатках; ожидаемое изменение должно совпадать с карточкой обновления и изменёнными файлами. Матрица проверяется `country_workflows_test.py`; обновляйте её штатным генератором только если реально изменился подтверждённый статус или граница рабочего процесса. Контрольные значения в `tests/fixtures/country_data_parity.json` фиксируют число строк и SHA-256 типизированных канонических таблиц. Если конфигурация менялась намеренно, сначала разберите нормализованное различие, затем пересчитайте контрольные значения; не переписывайте их лишь для зелёного теста. Для источников дополнительно выполните `make ledger-regulatory-check`; он проверяет локальный реестр и сформированный каталог, а не применимость нормы.

## Годовые payroll-таблицы RU и DE

Годовые параметры хранятся в `payroll_taxes` и связанных таблицах `tax_scales` профилей `apps/ledger/share/configurations/ru-2026/configuration.lua` и `.../de-2026/configuration.lua`. В строках важны `code`, `rate`, `rate_above`, `cap_month`, `cap_year`, `allowance_limit`, `scale`, `rounding`, `valid_from` и `valid_to`; ступени шкалы связаны через `tax_id` и `base_from`. Новые годовые значения требуют первичного источника на каждый параметр и дат действия. Не продлевайте значения 2026 на 2027 автоматически и не меняйте старые 2025/2026 строки, нужные для исторических расчётов.

Для изменения годовых диапазонов проверьте тесты и конфигурацию до и после правки:

```sh
python3 -IB apps/ledger/tools/check_configuration.py --all apps/ledger/share/configurations
python3 -B apps/ledger/tests/country_data_test.py
make build/bin/ledger-fixture-check
make build/bin/test_ledger_payroll_window_test
build/bin/test_ledger_payroll_window_test
```

`ledger_payroll_window_test.c` проверяет реальные native расчёты и границы поддерживаемых периодов. Дополнительно посмотрите соответствующие RU/DE `COVERAGE.md`, workflow `--compare` и профильный parity. Изменение таблицы без первичного подтверждения не является основанием менять ожидаемые суммы теста.

## Карточка изменения

```text
ID / профиль:
Официальный источник и точная ссылка:
Название документа / номер / редакция:
Дата публикации:
Дата вступления в силу; переходные даты:
Область применения и исключения:
Затрагиваемые таблицы, записи и файлы:
Изменение (старое → новое) и основание каждого поля:
Тесты до / после и результат:
Сверка workflow --compare, матрицы и parity:
Откат (файлы/записи и проверка восстановления):
Проверил / дата проверки:
```
