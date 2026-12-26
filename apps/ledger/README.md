# Ledger

![Ledger document journal](../../docs/screenshots/ledger_journal.jpg)

Double-entry bookkeeping in the spirit of the early-2000s desktop accounting
suites (1C:Accounting 7.7, its German contemporaries), with six country
configurations for 2026: **Russia** (internal reference for 1C exchange),
**Germany (SKR 03)**, and four development profiles (**United Kingdom, Ireland,
New Zealand, Malta**). The current release target covers the five non-Russian
profiles. Russia is outside this release scope. These are not complete statutory accounting solutions; see the [country workflow and
evidence matrix](docs/country-workflow-matrix.md), [the readiness audit](docs/compliance-readiness.md)
and each new profile's `COVERAGE.md` before using real company data. Each is usable in Russian, German and
English. [COMPLIANCE.md](COMPLIANCE.md) records the legal basis of the 2026
configurations and the yearly process of refreshing them.

Package-manager release archives and standalone desktop downloads contain DE, GB, IE, NZ and MT,
with DE selected for a clean launch. Internal source builds retain all six profiles, including
`ru-2026` for 1C workflows. The interface language is independent of the selected country profile.

```bash
make build/bin/ledger share
build/bin/ledger                       # Sign in, Create account, or Work offline
build/bin/ledger --config de-2026 --lang de --data /tmp/books
python3 -I apps/ledger/tools/check_configuration.py --all apps/ledger/share/configurations
```

[Welcome screen](docs/images/storage-welcome.png) ·
[Russian cloud book](docs/images/storage-cloud-ru.png) · [German cloud book](docs/images/storage-cloud-de.png) ·
[Russian offline book](docs/images/storage-offline-ru.png) · [German offline book](docs/images/storage-offline-de.png).
These are actual native dialogs. In a Russian configuration, select **Import from 1C after opening this book** or use File → Import from 1C later.

**Help → Help Topics** (F1) opens the illustrated Ledger guide in English,
Russian, or German according to the app language. The Help tab
also offers **Review the Journal** and **Read the Trial Balance** as guided
tutorials. See [Orion Help](../../docs/help.md) for the book format.

See [Ledger backlog integration and acceptance](docs/issue-integration.md) for
operator entry points, verification and outstanding pilot requirements.

## Storage and 1C import

A normal launch welcomes you with **Sign in**, **Create account** or **Work offline**.
Next choose the country configuration and open an existing book, create a new
book or copy a teaching example. Explicit CLI flags bypass the welcome for automation.

In a [sandboxed macOS build](https://developer.apple.com/documentation/security/accessing-files-from-the-macos-app-sandbox), select the book's folder when asked after choosing
its filename. Ledger keeps the editable file, writer lock and backup together.
Choose that exact folder to authorize writes; cancelling leaves the book
unopened. A dedicated folder per book works well. Ledger does not remember the
folder permission across launches. Protected exports and offline book copies also ask for
their chosen output folder so that a complete file can be published atomically
without replacing an existing file.

Only Russian configurations expose **File → Import from 1C**. Select a local or Appwrite destination, then the
exchange XML, 1CD or staging file. The same importer and accounting rules run
against the selected book. The existing [1C OData v3 connector](docs/unf-odata.md)
is available directly from the Russian **File → Import from 1C → Read catalogs**
flow, without a staging file: enter the trusted HTTPS URL and a dedicated
read-only service account, then review the fetched count before uploading anything
to the selected book. It reads catalogs, not all accounting documents. The
existing CLI can also produce a supported catalog stage.
1C network write-back is not implemented. Raw 1CD conversion still needs the
existing Python reader; Appwrite storage itself does not. Cloud raw conversion
uses a private temporary directory and removes its intermediates on normal exit.

CLI: `--storage local`, `--storage appwrite`, `--storage 1c` (asks for its
destination) or `--storage appwrite --import-1c`. **File → Import from 1C** is
available after opening a Russian book.

## Recover an existing retired book

Only current profiles can be opened for normal work, chosen as a country, or used to create an example.
The old Russian and German profile IDs are never aliases for current tax and posting rules.
Local books and existing private cloud revisions are not deleted or migrated.

For a **previously existing** book, use the same original profile and a **new, unused directory**:

    Ledger --recover-local ru-2003 /path/to/old/infobase.xml /new/recovery-ru
    Ledger --recover-cloud de-2003 "Exact original private book name" /new/recovery-de

The private route prompts for the original user's sign-in, and only opens the existing private key.
The output contains the original portable `infobase.xml` data and `account-chart.xml`, with the frozen
original base accounts/analytic kinds as well as that book’s private chart extensions. It does not run
a posting rule, save to the private account, overwrite a directory or reinterpret an account under 2026.
Legacy local files may not record their profile ID. Supply its original ID, not today’s profile. The program does not infer a fiscal chart from a company’s address. The local input is copied byte-for-byte; the cloud XML reconstructs every stored typed field. The
files contain unencrypted financial data. Keep the directory private. External attachment volumes are
not copied. For an editable statutory migration, reconcile separately before using a new book.

## Optional Appwrite storage

On macOS or Linux, launch `build/bin/ledger --appwrite --config de-2026`.
Choose a private book name and sign in or create an account.
**Create example book** copies the published Musterfirma GmbH teaching book
into a new private book and runs the normal native posting rules.
It refuses to replace an existing book. To reopen it, use the same account,
configuration and book name, then **Open existing book**. An incorrect name or
configuration never silently creates a book. **Create empty book** creates a
separate book; **New account + empty book** registers and creates in one step.

For independent offline recovery, choose **File → Export Offline Book Copy** and
save as `infobase.xml` in a new private directory. Reopen offline with
`build/bin/ledger --config <same-configuration> --data <that-directory>`; keep
the explicit `--config` when reopening an existing book. The
export includes every persistent native table, including attachments, posting
history and period locks. It is an unencrypted snapshot of the current in-memory
book, not another active provider or a replacement for tested backups.

The default remains local and offline. Appwrite is a separate authoritative
provider, not background replication. It does not open or upload an existing
local book. A network error is surfaced rather than falling back to local disk.
`--remote` selects the separate Orion service. The existing 1C/1CD support is
an import workflow, not a live 1C storage provider.

Cloud archiving of issued originals is tracked in
[#415](https://github.com/corepunch/orion-ui/issues/415) and uses the optional
Appwrite v3 schema described in [issued-original archiving](docs/issued-originals.md).
Local books and ordinary Appwrite v2 books do not depend on that archive migration.

[Appwrite setup, permissions, storage model, limitations and tests](appwrite/README.md).

## Demo data

Launch the Russian or German demo:

```sh
make run-ledger-ru
make run-ledger-de
```

Each target builds Ledger and its shared assets and opens a fresh temporary
infobase with the configuration’s separately authored March 2026 example. **ООО «Ромашка»** (Russia) contains 16 documents, 5 counterparties and 7 products; **Musterfirma GmbH** (Germany) has 10 documents, 4 counterparties and 6 products. Native reference posting produces 58 and 48 entries respectively. These numbers describe synthetic teaching fixtures, not a statutory certification. The target prints the data directory,
which remains available after closing Ledger so you can reopen your edits with
`--data`.

## Infobase migration and recovery

Local Ledger books use schema version 9 for bank-payment evidence. First explicit
[issued-original archiving](docs/issued-originals.md) advances the book to version 10
with two retained tables. Ordinary private Appwrite books continue using native v8
and manifest v2. Opening a local version 1 through 8 infobase adds period-lock and posting-history
tables, integer trade amounts and the declared posting actor (version 6), second and
third subkonto and per-side tax amounts on entries (version 7), and the infobase's own
accounts and analytics kinds beyond its configuration (version 8), and local bank allocation
evidence (version 9), while keeping the prior file as
`infobase.xml.bak`. Existing records remain marked legacy and are not silently
converted. An older version-aware reader rejects snapshots newer than its supported version. Back up the whole data directory before an upgrade.

When a primary already exists, a successful save retains its previous committed
file as `infobase.xml.bak`.
To explicitly replace a damaged primary with that backup, first preserve both
files elsewhere, close all Ledger processes, then run:

```sh
build/bin/ledger --config de-2026 --data /path/to/books --restore-backup
```

The option requires an explicit `--data` directory and replaces its primary
with the backup, so ordinary changes since that backup are lost. The current client refuses a backup that drops or changes issued originals or
retained bank evidence. Recover such an earlier backup separately. If the primary
cannot be parsed, its exact bytes are retained in a non-replacing
`infobase.xml.pre-restore` recovery file first. Do not use an older client's
restore override against a v10 book. Recovery does not run automatically.
A restored version 1 backup is migrated on opening. This is not a substitute
for independent backups.

## Features

| Area | What Ledger does |
|---|---|
| Home | The start page (Главное): what needs attention with the command that settles it (drafts, an unclosed or stale month, cash or stock below zero, input tax to deduct, unoffset advances), money and settlements as of the period's end, the most used document types and the latest documents |
| Documents | Journal of typed documents with numbering by prefix, lines, totals with VAT, post / unpost / delete; posting rules come from the configuration |
| Goods | Receipts and sales by item; a sale writes the goods off at average cost (Dt 90.02 Kt 41.01) |
| Manual operations | `Documents > New Manual Operation` (Ctrl+M): entries typed by the accountant; opening balances are an operation of that kind |
| Analytics | Each account has up to three analytics kinds, and entries keep up to three objects per side. Account card, account analysis and the Lua turnover query can select a slot. Imported movements preserve amounts for tax accounting, quantities and currencies per side. Native posting rules keep their configured defaults |
| Contracts, bank accounts, warehouses | Contracts and bank accounts appear on the Counterparties page, and warehouses appear on the Items page. Document choices follow the counterparty, with the company's own bank accounts also available. Goods entries with item and warehouse identify physical warehouse stock. Ledger still values goods by pooled average cost |
| Payroll | Employees with salary, allowance and expense account; accrual with withheld income tax and employer contributions from the configuration's payroll taxes: flat rates with monthly or annual caps, progressive scales (cumulative as НДФЛ or annualized as Lohnsteuer), allowances with an income limit, all effective-dated by document date; payout of what is owed; payroll statement |
| Fixed assets | Asset register; putting assets into service; straight-line depreciation in month-end closing |
| Currencies | Currencies and exchange rates; documents in a currency post at the day's rate and keep both amounts; currency accounts are revalued at month end |
| Month-end closing | `Documents > Close Month...` (Ctrl+E) runs the configuration's closing rules: depreciation, revaluation, closing expense accounts and the month's result |
| Reports | For a period set in `Reports > Settings...` (Ctrl+R): trial balance (opening, turnovers, closing, roll-up to parent accounts), account card, analysis by analytics object, sales and purchase VAT books per document and rate, tax summary per rate (the VAT return's lines), journal of the period, cash book, fixed assets, payroll statement |
| Print forms | HTML templates with amounts in words. ru-2026: счет-фактура and УПД per Decree 1137, invoice for payment, КО-1/КО-2/КО-4, payment order 0401060 (762-П), расчетная ведомость Т-51, books of sales and purchases, VAT summary for the return, trial balance, journal. de-2026: Rechnung per § 14 UStG, Quittung, Lohnjournal, Kassenbuch, Summen- und Saldenliste, UStVA Kennzahlen, Buchungsjournal and a **DATEV Buchungsstapel** CSV export |
| Legal basis | `Setup > Legal Basis` lists the acts each configuration implements with the date they took effect and where to re-check them |
| Storage | One XML infobase per configuration, saved on `File > Save` or on exit |
| Import from 1C | Catalogs and opening balances from a 1C:Enterprise 8 exchange file (EnterpriseData), or the accounts, catalogs, documents and postings of a 1CD staging file, see below |

`Reports > Recalculate` (F5) reposts legacy documents outside the closed period
in date order and rebuilds the reports; posted exact trading documents are
preserved. The public single-document recalculation call leaves an exact
posting or a legacy document with stored journal entries or posting history
unchanged. Saving and posting an eligible local legacy document through its
ordinary document form recalculates its lines and totals inside the posting
transaction. Preview on a posted legacy document validates the candidate in a
rollback-only transaction. It leaves the journal, totals and history unchanged,
so the journal view continues to show stored entries rather than proposed
changes. F5 uses the internal recalculation path only as part of its
transactional repost. A posted fixture with no materialized entries or history
can still receive its initial calculation and posting. `Reports > Print Report Forms` writes the cash
book. To protect a period from further changes, choose **Documents > Close
Accounting Period**, review the date and confirm. The dialog saves the close;
this is separate from posting the month-end closing document. A trusted
writable Lua script can advance the close boundary with
`ledger.transaction(function() ledger.close_through("2026-12-31") end)`;
save the infobase afterward. There is no reopening command. In the document
journal, select a posted document and choose **Reverse** to create a linked
accounting reversal in an open period. The dialog saves it and selects the new
operation. A trusted writable Lua script can also use
`ledger.transaction(function() return ledger.reverse(7, "2027-01-01", "Correction") end)`
and save. Both create a linked manual operation; neither generates a
corrected invoice or tax return. New exact postings reject ordinary edits,
deletion, reposting and unposting. Posts and unposts append snapshots of the
posting and entries, but these are not a complete audit trail. The journal shows
the source number for a reversal and the selected document’s posting snapshots
on the Posting History tab. Select a snapshot to inspect its stored entries;
account IDs are preserved as recorded. Actions are stored as `post` or `unpost`; a blank
actor means no actor was authenticated. Snapshots created before this feature
are unavailable. Deleting a document leaves its snapshots stored: use Reports >
All Posting History to inspect snapshots for current and deleted documents.
New document IDs skip IDs retained by posting
snapshots, including after reopening and when using editing contexts. Existing
files may already contain a reused ID from before this protection; the stored
ID alone cannot distinguish such histories and requires independent review.
The boundary and history limitations are described in the
[readiness audit](docs/compliance-readiness.md).

The headless `ledger-run --request` [business module service](docs/business-modules.md) accepts data-only JSON requests for
the `ru-2026` and `de-2026` configurations. An optional local `--business-profile`
lock selects the standard seven-module service or read-only stock desk; the
[profile guide](docs/business-modules.md#selecting-a-pinned-service-profile)
covers exact source/version pins and safe activation. It supports catalog listing and
counterparty/item setup; draft goods receipt and sale creation, date and party
edits, posting, and linked accounting reversal; document, journal and period
close history listing; and advancing the close date. The Reports page and the
shared client also show close history. In the shared client, select a document
and choose **Show posting history**, then open the Posting History tab. To
find snapshots of a deleted document, enter its ID on that tab and choose
**Find history**. The heading identifies the selected document and the page buttons navigate its
snapshots. Select a snapshot and choose **Show snapshot entries** to inspect
its recorded entries. The documents list shows the original document ID for a reversal. It begins with closes recorded after the
history feature was installed; a blank actor means none was authenticated.
Catalog and document writes require an accountant
or admin role, and closing requires admin. The host must authenticate the actor
and supply the role; a request file alone is not authentication. Local and
service-created domestic trade documents store checked minor-unit amounts and
thousandth-unit quantities; foreign-currency trade, historical stock and
reports have the limits described in the readiness audit. Service list commands
accept `offset` and `limit` (default 0 and 200; maximum limit 500), ordered by
record ID. Exact `_minor` and `_milli` values are returned as decimal strings
so clients do not lose precision when parsing JSON. The service accepts only
positive VAT rates; choosing a legally applicable rate remains the operator's
responsibility.

## Look and feel

Tally appears in the bottom-right corner on first launch. Right-click the assistant
and select **Choose Assistant…** or click **Gallery…** in the balloon. Use **Back**
and **Next** to preview Tally, Quill, Pip and Dot. **OK** saves your choice for
future sessions and **Cancel** keeps the current character. The speech bubble accepts
commands such as `show debtors` or `покажи должников`, and questions about
the books in plain words: `проверь учет`, `кому мы должны`, `сколько денег`,
`закрыт ли месяц`, `акт сверки с Альфой`. The suggestions are the Home page's
checks, and choosing one settles it. Click the character to
collapse or reopen the bubble; **Help > Show Office Assistant** (Ctrl+Shift+A) restores it
after closing or hiding. Dialogue context and unfinished input survive both.
Use `--no-assistant` to start without the character, or `--assistant` to focus the input
immediately. See the [assistant guide](share/addons/assistant/README.md).

Ledger is built for people who keep books in 1C all day, so its layout is the
one they expect: a section panel, a journal over the document's lines, and a
default button that posts. Its look is Porcelain (`THEME_ledger=porcelain`, the
default here): cool white surfaces, white tables and fields, and indigo for the
current row, the current section and the default button (`OK and Post`).
Porcelain follows the system appearance: when macOS or Windows switches to dark
mode, Ledger switches to Porcelain Dark, and back. `--appearance light|dark`
pins one.

- **Section panel.** Every section has an icon and a caption (`labels="right"`
  on the ActivityBar, `label=` on each page). The panel runs from the window's
  top to its status bar in its own colour. `View > Show or Hide Sidebar`
  (Ctrl+B) or the button at its top collapses it to an icon rail.
- **Title row.** One row holds back and forward (Alt+Left, Alt+Right), the
  page's title over the organization's name, the page's buttons and the window
  controls, as Finder and Mail do. The host's toolbar declares the sidebar
  toggle, a `<sidebar-separator />`, back, forward and `<title />`; the active
  page adds its buttons (`flags="toolbar,titletoolbar"`). Tooltips name each
  command.
- **Status icons.** Posted documents show a green seal and drafts a dashed
  sheet. Catalogs, the chart of accounts and the entry journal have their
  own row icons, and an asset not yet in service shows a clock (`<RowIcon>`).
- **Totals.** Document lines, entries and every report end in a pinned
  `Totals` row (`total="sum"`). The trial balance totals count top-level
  accounts only, so debit and credit agree (`totals-skip="subaccount"`).
- **Document captions.** A document dialog is titled like the document,
  e.g. «Реализация товаров РТ-0001 от 10.03.2026».

![Trial balance with totals](../../docs/screenshots/ledger_balance.jpg)

## Platform and configuration

Ledger separates the **platform** from the **configuration**, the way 1C:Enterprise
separates its engine from a country's typical configuration.

| Layer | Where | What it holds |
|---|---|---|
| Platform | `ledger.orion`, `*.c` | Schemas, screens, menus, posting engine, print engine |
| Configuration | `share/configurations/<code>/` | Chart of accounts with analytics kinds, units, tax rates (with optional automatic accounts), document types with posting rules, effective-dated payroll taxes and tax scales, closing rules, print forms, the regulations behind them |
| Infobase | `<settings>/ledger/<code>/infobase.xml` | The organization's counterparties, items, contracts, bank accounts, warehouses, documents, entries and totals |

The platform never names an account, a tax rate or a national form. A document
type in the configuration says which accounts it debits and credits, whether
amounts include tax, and which print forms it has. Country rules belong in configuration directories. Extend the generic schema or engine when a jurisdiction needs a missing accounting primitive; do not add country branches in C.

`File > Select Configuration...` lists `share/configurations/index.xml`; each
configuration opens its own infobase on the next start. Both country pickers
show the selected profile’s dated workflow reviews directly from its canonical
configuration. Review periods and stated limitations describe product coverage,
not statutory certification. For gaps beyond those reviews, see the
[country workflow matrix](docs/country-workflow-matrix.md). A new infobase starts
from the configuration's `demo.xml` and is posted on first open.

## Large synthetic test infobases

For deterministic 1,000 / 10,000 / 50,000-document RU-2026 and DE-2026
workloads, engine materialization, persistence/report checks and performance
commands, see [Synthetic workloads](docs/synthetic-workloads.md). The small
first-start demos remain unchanged. These synthetic Ledger-native fixtures
are separate from the real Russian EnterpriseData importer sample below.
## Audited invoice forms

The [six-country form audit](docs/invoice-forms-audit.md) records official
requirements, corrected RU/DE forms, the four new national service invoices
and DE core EN16931 UBL output. The Print action selects an individual form, each with its own validation.
The document editor has **Invoice Details**
and **References** tabs; line metadata has origin and traceability tabs.
Enter actual supply/tax-point dates, registrations and references before printing.
Mandatory fields and reconciled totals are checked before a form is emitted.
Tax books use an explicit tax-point date when present; general-ledger entries
retain the document date. This does not automatically infer every national
time-of-supply rule or complete the remaining statutory workflows.

## Languages

The interface is written in English and translated by string catalogs
([docs/localization.md](../../docs/localization.md)). Three layers stack:

1. the framework's catalog (`share/locale/` → message boxes, file picker);
2. Ledger's own, `share/locale/ru.xml` — every menu, form, column and message;
3. the configuration's, `configurations/<code>/locale/` — national terms. The
   platform says "Tax ID" and "Tax"; `ru-2026` turns them into "ИНН" and "НДС"
   in Russian and "INN" and "VAT" in English.

The language is the one chosen in `File > Language...`, otherwise the
configuration's (`ru` for `ru-2026`), otherwise the system's (`LANG`).
`--lang ru|de|en|qps-ploc` overrides it for one run; `qps-ploc` is the
pseudo-locale for checking layouts. Numbers and dates follow the catalog:
`16 656,00` and `10.03.2026` in Russian.

![Ledger in Russian](../../docs/screenshots/ledger_document.jpg)

After changing texts in `ledger.orion`, refresh the catalog and translate the
new entries:

```bash
build/bin/orionc --input apps/ledger/ledger.orion --strings apps/ledger/share/locale/ru.xml
```

## Local inventory and fulfillment documents

- [Print item labels](docs/item-labels.md) from the Items page: a single
  Code 128 label, a batch, or one exact-size page per roll label.
- [Preview product cards](docs/product-card.md): catalog article/name plus
  optional local photo, size, variant, and a dated quantity reference.
- [Prepare a pick list and internal packing labels](docs/fulfillment.md) from
  explicitly exported local order JSON; no carrier or marketplace connection.
- [Read seller orders and availability from Ozon and eBay](docs/marketplaces.md)
  from **File → Marketplaces** (macOS/Linux) or with the local CLI. Prepare a
  pick list without updating listings,
  stock, order status or Ledger.
- [Review a ClientBank statement](docs/bank-statement-preview.md) locally
  before reconciliation; no automatic posting or EDI.
- [User feedback and validation gaps](docs/unf-workflows.md) link the workflows
  to their practical limitations and the remaining checks.

## Import from 1C

### Country profile source

Maintain official regulatory source references with the [Russian review instructions](docs/regulatory-updates.ru.md) and the [generated clickable source catalogue](docs/regulatory-sources.md). See the [worked change example](docs/regulatory-change-example.ru.md) and the [dated source snapshot review](docs/regulatory-review-2026-12-26.ru.md) for practical review records. The offline registry check is part of `make ledger-regulatory-check`; public URL monitoring is optional and never updates country rules.

Only `configuration.lua` is authored or shipped for each country. It returns literal data, **not executable business logic**. Use named tables containing ordered lists of records: `settings = { { id = 1, … } }`. Record fields are validated against the generated `cfg` schema: exact integer/boolean/number types, valid dates, UTF-8 byte widths, positive unique IDs and known field names. Expressions, function calls, globals and trailing code are not accepted. The app reads these files directly into its immutable typed in-memory configuration; there is no intermediate configuration XML or external Lua process. Posting behavior stays in each configuration’s separate `rules.lua` and plugins.

Existing user books, 1C exchange/staging documents, print templates and example books retain their original formats. For an older **external country profile**, use `python3 -I apps/ledger/tools/migrate_country_config.py /path/to/old/country.xml --output /new/path/configuration.lua`. This offline developer tool requires Lua 5.4+ on PATH, validates before writing, and never overwrites the original or an existing destination. For a legacy profile with no import policy, the new file gets four explicit `false` flags; no country or locale is used to infer permissions.

### Where each country declares support

The authoritative settings are in `apps/ledger/share/configurations/<profile>/configuration.lua`, in the single `import_options` row with `id = 1`. Every flag must explicitly be `true` or `false`. This describes the built-in **1C import** sources, not generic plugin file formats or a writable 1C provider.

| Accounting profiles | `enterprise_data_xml` | `onecd_file` | `onecd_stage_xml` | `unf_odata_catalogs` |
|---|---:|---:|---:|---:|
| Russia 2026 | 1 | 1 | 1 | 1 |
| Germany 2026 | 0 | 0 | 0 | 0 |
| United Kingdom, Ireland, New Zealand, Malta 2026 | 0 | 0 | 0 | 0 |

- **EnterpriseData XML** imports a 1C exchange document.
- **Offline .1CD** reads a consistent offline database copy, converts to staging, and imports to the selected book. The converter needs its existing Python tooling; native Appwrite itself does not.
- **Staged XML** reads the existing `orion-1cd-stage-v1` format.
- **1C:UNF OData catalogs** only reads the supported item, counterparty and warehouse catalogs over HTTPS. It does not write back to 1C or import a remote accounting journal.

The welcome checkbox, menu, source picker, CLI and import APIs all read the same typed declaration. Only enabled choices appear; an unconfigured or disabled source fails closed before it can modify a book. UI language and choice of local/Appwrite storage do not determine the policy. To edit a profile, change the declaration and run `python3 -I apps/ledger/tools/check_configuration.py --all apps/ledger/share/configurations`. The native startup test exercises all eight profiles and custom single-format policies.


For read-only 1С:УНФ online catalog export and warehouse quantity previews,
see [the OData connector](docs/unf-odata.md).

An experimental, read-only tool can resolve a catalog from metadata and extract it from
an offline `1Cv8.1CD` copy without 1C and prepare XML for this importer. It
reads formats 8.3.8.0 and 8.2.14.0. The latter is covered by a synthetic fixture.
See the [1CD research and instructions](docs/1c-accounting-replacement-plan.md#эксперимент-чтение-1cd-без-платформы)
before using it.

`python3 apps/ledger/tools/inspect_1cd.py SOURCE.1CD export-stage --output stage.xml` (add
`--overwrite` to replace an existing file) exports the business data of a 1CD copy,
read-only, into one self-contained staging XML file for a later importer: chart of
accounts, subkonto kinds, catalogs, documents with tabular sections and the accounting
register movements, with every non-exported table listed. The format is described in
[the 1CD verification notes](docs/1cd-verification-without-1c.md#выгрузка-в-staging-xml).

`File > Import from 1C...` reads either an EnterpriseData exchange file or a 1CD
staging file (see below). For the exchange file it reads the file that
1C:Enterprise 8 writes in the EnterpriseData format (Администрирование →
Синхронизация данных → Выгрузка данных в файл, or the «Выгрузка загрузка
EnterpriseData» processor). Catalogs come from any configuration that speaks
the format. Opening balances come from those that send them in it: Trade
Management 11, Integrated Automation, ERP and Small Business. Accounting 3.0
exchanges catalogs only. Ledger takes:

| 1C object | Ledger |
|---|---|
| Справочник.Контрагенты | Counterparties: name, INN, KPP, legal address and phone |
| Справочник.Номенклатура | Items: name, code; unit by its OKEI code, VAT rate by value |
| Справочник.ФизическиеЛица, Сотрудники | Employees: full name, INN; the expense account of the others |
| Справочник.ОсновныеСредства | Fixed assets: name, inventory number; accounts and life of the others |
| Справочник.Валюты | Currencies by ISO code; the national one is left out |
| Документ.Остатки… | One posted «Ввод начальных остатков» operation against the opening account (000) |

The balance documents name what they hold, not an account:
ОстаткиРасчетовСПоставщикамиДолги, ОстаткиСобственныхТМЦ,
ОстаткиБезналичныхДенежныхСредств and so on. The configuration's
`balance_rules` give each one its account and side, plus a currency account
for rows in a foreign currency. In ru-2026 these are 50.01, 51/52, 62.01,
62.02, 60.01/60.21, 60.02, 71, 41.01 and 66. A row's `СуммаРегл` is the entry
amount and its `Сумма` the currency amount. Rows of goods may carry only a
`Количество`, as Trade Management sends them without cost.

A row's counterparty, item or employee becomes the entry's analytics. It is
read from the row or from its `ДанныеНоменклатуры` / `ДанныеВзаиморасчетов`,
and added to its catalog if new. Records already kept are matched by INN,
code or name. Balances with the same exchange-body SHA-256 identifier are not entered twice,
even if the file is renamed or the UI language changes. Different exchanges
for the same date are imported separately; overlapping exports are additive,
so use disjoint exports rather than snapshots of the same balances. The
identifier is stored on the opening document, independently of its comment.
Older imports without an identifier cannot be recognized automatically. A
matching legacy date/type/comment is refused explicitly; check existing opening
balances before importing legacy files, especially if their comments were edited
or created in another UI language. The
whole file is one change: a file that fails leaves the infobase as it was.
A summary lists what was added and the balance documents the configuration
has no account for.

### Real EnterpriseData export for validation

The original large validation file is inside a public RAR archive, not a
standalone XML download:

- Repository: [Nekitosha-IT/ostatki](https://github.com/Nekitosha-IT/ostatki).
- Archive: [Остатки- 15-10-2026.rar](https://github.com/Nekitosha-IT/ostatki/blob/main/%D0%9E%D1%81%D1%82%D0%B0%D1%82%D0%BA%D0%B8-%2015-10-2026.rar), about 352 KB.
- Contents: `Остатки.xml`, about 26 MB unpacked; EnterpriseData 1.24 from
  1C:Trade Management, created 2026-10-14.
- Verified archive SHA-256:
  `7ce45bdce2d45b24e5212f083b52f6abab7bfb3c7cac1a449994b009961e1076`
  (351,848 bytes compressed; XML: 26,577,727 bytes).

From the repository root, download and unpack outside the checkout:

```sh
mkdir -p /tmp/orion-ledger-1c-validation
curl -fL 'https://github.com/Nekitosha-IT/ostatki/raw/main/%D0%9E%D1%81%D1%82%D0%B0%D1%82%D0%BA%D0%B8-%2015-10-2026.rar' \
  -o /tmp/orion-ledger-1c-validation/opening-balances.rar
bsdtar -xf /tmp/orion-ledger-1c-validation/opening-balances.rar \
  -C /tmp/orion-ledger-1c-validation
```

`7z x` or `unrar x` can replace `bsdtar -xf`. Import
`/tmp/orion-ledger-1c-validation/Остатки.xml` through
`File > Import from 1C (EnterpriseData)...` in a disposable ru-2026 infobase.
Do not commit the archive, XML or resulting infobase: the public export
contains a real company's data.

The original validation recorded 10,153 entries, 5,747 items and 67
counterparties, with supplier debts totalling 31,265,821.36. These are prior
reference results, not a claim that a later revision has been checked.
Catalog counts depend on the starting infobase; record that baseline when
comparing results. Goods rows in this export carry quantities without cost.
Check posting accounts, analytics and totals against the XML, then repeat
import and verify that no opening entries are added. Use
`apps/ledger/tests/enterprisedata_sample.xml` for the small synthetic fixture
and automated regression tests.

### Staging file from a 1CD database

**File > Import from 1C** accepts a consistent offline `.1CD` copy or the XML
produced by `inspect_1cd.py export-stage`. For a `.1CD`, Ledger runs its bundled
reader with Python 3 on the system PATH, then displays extracted counts for
review. The reader opens the source read-only. You can also prepare the XML
on the machine holding the snapshot and open only the XML in Ledger.

The import transaction brings in accounts, analytics, catalogs, and historical
documents using the 1C movements. Configured types open in their corresponding
Ledger classifications. In a Russian configuration, **File > Import from 1C**
lets you choose an EnterpriseData XML exchange, a staged 1CD XML file or a
converted 1CD source. The desktop preview identifies the selected file, its
format and counts, the destination organization, country configuration and
whether this is an offline or Appwrite book. A stage's source filename is
declared by the export, not independent proof of provenance. **Cancel** is the
default; it does not start a financial transaction. **Import** uses the exact
parsed contents reviewed, even if the original path changes while you decide.

Open a migrated document to review its original posting
status, entries, lines, and source details. Payment breakdowns, counterparty and
tax settlements, and accounting notes appear under **Source Details**.
Imported drafts stay in the journal. The Home posting reminder counts Ledger
drafts that can still be posted.

**Catalogs > Imported Catalogs** shows imported banks, departments and catalog
folders with their source hierarchy.
Bank accounts retain their local details and link to a bank when the importer can
resolve it. Units match the configuration by code before name. New units and
account extensions are stored in the destination infobase. An incoming
organization with a different INN is held back. Departments and bank accounts
owned by that organization require a matching destination organization.

Repeat imports retain source GUIDs and refresh imported records and document
details. The report lists catalog records marked for deletion that remain
available to historical references. Ledger saves the report as
`import-1cd-report.txt` beside the infobase.

For selective inspection, `inspect_1cd.py` accepts an immutable HTTPS snapshot
with a strong ETag and byte ranges. Full staging takes a local path and hashes
the complete source. Selected information and accumulation register rows are
available for review in the staging XML. Exchange rates have a Ledger mapping.
Details: [the 1CD verification notes](docs/1cd-verification-without-1c.md).

## Research on 1C programmer tasks

[50 real forum and Stack Overflow cases](docs/1c-programmer-tasks-research.md)
(in Russian) map everyday 1C work to assistant scenarios, required checks and
Ledger's existing APIs and gaps. The study includes implementation priorities
and a pilot method for measuring task coverage and human time saved.

## Local automation recipes and nodes

[Local Lua automation](AUTOMATION.md) adds **File → Automation Recipes** with 18 ready-made recipes, 16 typed node
operations, tag/task search, change previews and transactional catalog writes.
Business logic is Lua. API signatures, registration/argument guards and reference
are generated from XML; record metadata comes from `ledger.orion`. A headless
`ledger-run` host defaults to read-only execution. See the
[generated catalog](docs/automation-catalog.md), [API reference](docs/lua-api.md)
and [roadmap](ROADMAP.md) for 1C/online work planned separately.

## Scripting rules and plugins (`rules.lua`)

Tables cover the rules that have a shape the platform knows: rates, caps,
scales, accounts, forms. Rules of another shape go into the configuration's
**`rules.lua`**, the way a 1C configuration carries its modules, so a change
in the law is a change to the configuration directory, never to C:

| Hook | Declared by | The function receives |
|---|---|---|
| Pre-post validation | `doc_types … validate_script="validate_document"` | the posting context; return normally to allow, throw an error to reject posting/preview atomically |
| Posting of a document type (1C: ОбработкаПроведения) | `doc_types … script="post_writeoff"` | `ctx.document`, `ctx.type`, `ctx.rate`; writes entries with `ledger.entry{}` |
| A payroll tax or contribution | `payroll_taxes … script="soli"` | the above plus `ctx.tax`, `ctx.line`, `ctx.employee`, `ctx.ytd` (the year's pay before this document), `ctx.accruals`, `ctx.withheld`, `ctx.taxes[code]` (rows computed before); returns the amount |
| A month-end closing step | `closing_rules kind="script" script="…"` | the posting context plus `ctx.rule` |
| An event subscription (plugins) | `ledger.on("post", fn)` | `fn(ctx)` after every posting |

The `ledger` module offers `find(db, table, id)`, `fetch(db, table[, field, value])`,
`field(db, table, id, "counterparty.name")`, `account(code)`,
`entry{debit=, credit=, amount=, quantity=, item=, counterparty=, employee=, asset=, currency=, currency_amount=, content=}`
(accounts by code or id), `turnover(account[, subconto[, currency]])` with
the same semantics as the C engine (everything posted before this document
plus its own entries so far), `rate(currency_id, date)`, `round2(x)` and
`log(text)`. Records arrive as plain tables of their fields; scripts read the
databases and write entries, nothing else, so a faulty script cannot corrupt
the infobase. A failing hook is logged with `[ledger] script …` and the
posting is rolled back, including failures in taxes, closing hooks and post-event hooks. A scripted tax must return a finite number; missing or invalid results reject the entire posting.

Loading order, one Lua state per configuration: `<configuration>/rules.lua`,
then shared `stdplugs/*.lua`, then `<configuration>/plugins/*.lua`, then `<infobase dir>/plugins/*.lua` (the
organization's own plugins), each directory in name order. Shipped examples:

- `ru-2026/rules.lua`: `post_writeoff` (списание товаров at average cost,
  ФСБУ 5/2019) and `contributions_sme` (the reduced tariff for SMEs in
  priority industries, 15 % above 1.5 МРОТ); `plugins/10-cash-limit.lua`
  warns when a cash settlement exceeds 100 000 ₽ (указание № 5348-У).
- `de-2026/rules.lua`: `soli` (Solidaritätszuschlag with Freigrenze and
  Milderungszone, active) and `pv_an_kinderlos` (the childless surcharge in
  the Pflegeversicherung, opt-in); `plugins/10-kleinbetrag.lua` flags
  Kleinbetragsrechnungen (§ 33 UStDV).

`check_configuration.py` verifies that every `script=` names a function the
scripts define; `test_configuration_integrity` does the same with the real
Lua state.

## Add-ons (external processings)

**File → Open Add-on** runs an add-on, the way 1C opens an external processing
(`.epf`): a `.orion` form and a Lua script beside it, with no C and no
rebuild ([Lua Add-ons](../../docs/scripting.md)). Add-ons read and write the
infobase through `orion.model`, so `ledger_ib` numbers and recalculates what
they create, and they see a `ledger` module for what only Ledger knows:

| Call | Returns |
|---|---|
| `ledger.configuration` | the open configuration's code (`"ru-2026"`) |
| `ledger.account(code or id)` | `{id, code, name, analytics}` or `nil` |
| `ledger.movements(account, {from, to, subconto})` | each side of a posted entry on the account and its subaccounts, by date: `{date, document, number, account, corr, subconto, debit, credit, content}` |
| `ledger.turnover(account, {from, to, subconto})` | `{debit, credit, balance}` |
| `ledger.period()` | the report period's first and last date |
| `ledger.post(id)`, `ledger.unpost(id)` | `true`, or `nil` and a message |

This module is declared in `ledger_addons.cgen`; its Lua bindings are
generated by `tools/cgen.c`. It is not the `ledger` global of `rules.lua` and
plugins ([API reference](docs/lua-api.md)): add-ons run sandboxed, in a state
of their own.

`share/addons/penalties` is the first add-on: **penalties on overdue
receivables**. Payments settle a customer's oldest debt first; what is still
unpaid a payment term after its document is overdue, and the penalty is a
percentage of it per day. **Post Penalties** writes one manual operation with
an entry per overdue debt (ru: Дт 76 Кт 91.01 by counterparty; de: Soll 1400
Haben 2650, Sonstige Zinsen und ähnliche Erträge) and refuses a second run
on the same date. Its texts are in `share/addons/penalties/locale/`.

## Adding a configuration

1. Copy `share/configurations/ru-2026` to `share/configurations/<code>`.
2. Edit `configuration.lua`: `settings` (currency names for amounts in
   words, the national currency's ISO code, cash, payroll and opening-balance
   accounts), `subconto_kinds`, `accounts`, `units`, `vat_rates` (a rate
   may name its own revenue, expense and tax accounts, used by document
   types with `auto_accounts="1"`), `doc_types` (posting rules reference
   account ids; `form` picks the dialog and the posting), `payroll_taxes`
   with `valid_from`/`valid_to`, caps and scales, `tax_scales` for
   progressive taxes, `closing_rules`, `balance_rules` (1C import),
   `print_forms` and `regulations`.
3. Write the print templates in `print/` (HTML or CSV, see below) and a
   `demo.xml` infobase, or leave the demo empty.
4. Add a `<configuration>` row to `index.xml`.
5. Set `language` in `settings` and, if the country has its own terms, add
   `locale/<language>.xml` catalogs that rename the platform's neutral ones.
6. Run `python3 -I apps/ledger/tools/check_configuration.py share/configurations/<code>`
   and add the configuration to `test_configuration_integrity` coverage by
   listing it in `index.xml`; see [COMPLIANCE.md](COMPLIANCE.md) for the
   yearly refresh.

Print templates are HTML files filled from the document:

| Tag | Value |
|---|---|
| `{{number}}`, `{{total}}`, `{{counterparty.name}}` | Document fields and join paths |
| `{{doc_type.debit.code}}` | Joins across databases (infobase → configuration) |
| `{{org.tax_id}}`, `{{cfg.currency}}` | Organization details, configuration settings |
| `{{#lines}} {{n}} {{item.unit.code}} {{/lines}}` | One block per document line; any table works: `{{#payroll_lines}}` |
| `{{#cash_book}} ... {{/cash_book}}`, `{{period.date_from}}` | Report forms (`print_forms.report`) repeat a report's rows |
| `{{#vat_book book=1}}`, `{{#vat_summary book=1 vat_rate.rate=19}}` | Only the rows whose fields (or join paths) read the values |
| `{{date\|dmy}}`, `{{date\|ymd}}`, `{{date\|ddmm}}` | A date as DD.MM.YYYY, YYYYMMDD or DDMM (exports) |
| `{{amount\|comma}}`, `{{amount\|dot}}` | A number as 1234,50 or 1234.50 without grouping (exports) |
| `{{total\|words}}` | Amount in words in the configuration's language |
| `{{counterparty.name\|dat}}` | A person's name in a case: `gen`, `dat`, `acc`, `ins`, `pre` ("Выдать Петрову Петру Петровичу"); organizations stay as they are |

A template's extension picks the escaping: `.html` escapes markup, `.csv`
doubles quotes inside quoted fields (the DATEV export), anything else writes
values as they are. `Documents > Print Forms` writes every form of the
document's type to `<infobase dir>/print/` for printing from a browser;
`Reports > Print Report Forms` writes the report forms and exports.

HTML template filenames use descriptive English names in lowercase ASCII with
hyphens between words, consistently across configurations. The file contents
and the form's display name remain in the configuration's language. For
example, `invoice.html` is the Russian payment invoice or German Rechnung;
`vat-invoice.html` is the separate Russian счет-фактура. Country-specific legal
forms keep distinct English names rather than sharing a filename solely
because they concern the same transaction.

| Template | Russian form | German form |
|---|---|---|
| `invoice.html` | Счет на оплату | Rechnung |
| `vat-invoice.html` | Счет-фактура | — |
| `goods-delivery-note.html` | Товарная накладная ТОРГ-12 | — |
| `universal-transfer-document.html` | Универсальный передаточный документ (УПД) | — |
| `cash-receipt-order.html` | Приходный кассовый ордер КО-1 | — |
| `cash-payment-order.html` | Расходный кассовый ордер КО-2 | — |
| `payment-order.html` | Платежное поручение 0401060 | — |
| `receipt.html` | — | Quittung |
| `cash-book.html` | Кассовая книга КО-4 | Kassenbuch |
| `payroll-payment-statement.html` | Расчетно-платежная ведомость Т-49 | — |
| `payroll-statement.html` | Расчетная ведомость Т-51 | — |
| `payroll-journal.html` | — | Lohnjournal |
| `purchase-book.html` | Книга покупок | — |
| `sales-book.html` | Книга продаж | — |
| `vat-summary.html` | НДС: расчет по ставкам | — |
| `vat-return.html` | — | Umsatzsteuer-Voranmeldung (Kennzahlen) |
| `trial-balance.html` | Оборотно-сальдовая ведомость | Summen- und Saldenliste |
| `general-journal.html` | Журнал операций | Buchungsjournal |

These names give automation and future assistant template commands a stable
English vocabulary. Resolve files through the active configuration's
`cfg.print_forms` records and their explicit `template` field; the existing Lua
API exposes them through `ledger.fetch("cfg", "print_forms")`. Document types
can have multiple forms, and forms can share a template. Updating a filename
requires updating the configuration's `template` references. Existing generated
files are not renamed or removed; subsequent printing writes the new filenames.

HTML forms are self-contained and declare A4 paper with 12 mm page margins.
Invoices, receipts, payment orders and VAT summaries use portrait; wide
registers, cash books, payroll lists, trial balances and goods/tax forms use
landscape. Use the template's paper size and orientation in the browser's print
dialog and disable browser-added headers and footers.

Tabular headings use `<thead>` so they repeat on continuation pages, including
multi-row column headings. Data stays in a breakable `<tbody>`; ordinary rows,
totals and signature blocks stay together when they fit on a page. Totals use a
separate `<tbody class="totals">` or `<table class="totals">`, rather than a
repeating `<tfoot>`, so they print once at the end. Keep these groups when
customizing a template, and check both short and multi-page documents in print
preview.

## Shared Orion plugins

Ledger consumes portable [Lua plugins](../../docs/plugins.md) rather than
keeping private copies of generic engines:

- Print forms use `template`, `template_filters` and `text_escape` for parsing,
  nested/repeated/conditional blocks, formatting and escaping. `print.c` supplies
  document/report data, tax grouping, country-specific formatters and native
  file publication through `script_template_render()`.
- The assistant delegates dictionary compilation and UTF-8 normalization to
  `lexicon` and `text_normalize`. Its vocabulary, role schema, grammar and
  accounting actions stay in Ledger.
- The penalties add-on uses `calendar` and `money`.

Lodge uses the same template engine for booking confirmations; it does not
carry a separate renderer. Lua plugins ship in Orion's shared resource folder.

## How it is built

Almost everything is declared in `ledger.orion`:

- Three schema databases — `cfg` (configuration), `catalog` (installed
  configurations) and `ib` (infobase, class `ledger_ib`). `cfg` holds the
  rules as data, including their validity dates and scales, so a change in
  the law is a new row, not a new build. The schema-driven class needs no
  adaptor code: CRUD, filtering, persistence and join paths such as
  `item.unit.name` come from the generated schema. Relations may cross
  databases (`relation="cfg.accounts.id"`).
- A page host with ten pages; master–detail tables (documents → lines and
  entries, currencies → rates) are linked by `relation=` alone.
- Entry analytics are polymorphic relations: `relation="ib.{debit.subconto_kind.table}.id"`
  names the catalog through the account, so `debit_subconto.name` shows a
  counterparty, an item, an employee or an asset.
- Database dialogs for documents, lines, operations, entries, payroll,
  assets put into service, month-end closing, counterparties, items,
  employees, fixed assets, currencies, rates, the organization and report
  settings. Numeric and date fields bind
  through typed DDX; ComboBoxes bind by id, and a ComboBox may filter its
  source (`filter-field="manual" filter-value="0"`).
- Reports are `transient` tables: the posting engine fills them, the
  `.orion` declares their columns, they are never saved. The two VAT books are
  one table shown by two TableViews with different static filters; the tax
  summary and the journal are the same rows regrouped for the return and for
  export.

- Records live like EOF enterprise objects: `default=` values, `on-delete`
  rules (a document takes its lines and entries along; a counterparty in use
  cannot be deleted), document dialogs that are editing contexts (Cancel
  undoes the new document and its lines), and detail tables with `form=` and
  declarative Add / Edit / Delete buttons.
- The `ledger_ib` datasource (`ledger_ib.c`) subclasses `db_schema_xml`:
  it numbers documents and recalculates them whenever they or their lines
  change, so no dialog has to.

The C code holds what declarations cannot express: posting rules and report
building (`posting.c`), the datasource rules (`ledger_ib.c`), the print engine
(`print.c`), the Lua rule engine (`ledger_script.c`), and command routing
plus the payroll Fill button (`controller.c`).
Configuration data drives all of it: taxes, closing steps, analytics kinds
and print forms are rows, not code. The payroll engine reads the
`payroll_taxes` rows in force on the document date: a flat rate with a monthly
or annual cap and a rate above it, a cumulative scale over the year's pay so
far, or an annualized scale on twelve monthly bases, with allowances and
their income limit, so one engine computes НДФЛ and Lohnsteuer alike.

## Russia, 2026

`ru-2026` keeps books under the rules in force in 2026 (verified October
2026; the legal basis of every figure is in [COMPLIANCE.md](COMPLIANCE.md)):

- Chart of accounts per Order No. 94n with the subaccounts of today's 1C
  configurations: 19.04, 44.01, 68.90 (единый налоговый счет), 69.09
  (страховые взносы по единому тарифу), 69.11, 90.07–90.09, 99.01–99.02.
- VAT 22 % from 1 January 2026 (Federal Law No. 425-FZ of 28.11.2025), 10 %,
  0 %, «Без НДС»; 20 % stays for documents dated before 2026; 5 % and 7 % for
  УСН payers. Books of sales and purchases per Decree No. 1137 list one row
  per document and rate, and the tax summary gives the lines of раздел 3.
- Payroll: НДФЛ on the progressive scale 13/15/18/20/22 % computed on the
  year's income so far, rounded to roubles, with the standard child deduction
  until income passes 450 000 ₽; insurance contributions 30 % up to the
  annual base of 2 979 000 ₽ and 15.1 % above it (Government Decree No. 1705
  of 31.10.2025); injury insurance 0.2 %. The 2025 base (2 759 000 ₽) is a
  closed row, so 2025 documents repost correctly.
- Forms: счет-фактура and УПД with the 2024 column set, КО-1/КО-2/КО-4 per
  Bank of Russia Instruction 3210-U, payment order 0401060 per Regulation
  762-P (with an ЕНП payment type), расчетная ведомость Т-51, оборотно-
  сальдовая ведомость and журнал операций.
- Fixed assets per ФСБУ 6/2020 (straight-line from the next month); goods at
  average cost per ФСБУ 5/2019.

## Germany, 2026

`de-2026` follows SKR 03 as DATEV publishes it for 2026:

- Automatic accounts per rate: a 19 % line posts to 8400/1776 (3400/1576 on
  purchases), a 7 % line to 8300/1771 (3300/1571); a service invoice keeps
  its own expense account (4210 Miete).
- Umsatzsteuer 19 % / 7 % with the Umsatzsteuer-Voranmeldung Kennzahlen 81,
  86 and 66 from the tax summary; Rechnung with the § 14 Abs. 4 UStG
  Pflichtangaben and the GmbH footer (§ 35a GmbHG).
- Payroll 2026: KV 7.3 % + 1.45 % Zusatzbeitrag, PV 1.8 %, RV 9.3 %, AV
  1.3 % for each side, capped at the Beitragsbemessungsgrenzen 5 812.50 €
  and 8 450 € per month; Insolvenzgeldumlage 0.15 %; Lohnsteuer (Steuerklasse
  I) from the § 32a EStG tariff 2026 on twelve monthly bases after the
  Vorsorgepauschale and the Pauschbeträge. The 2025 rows and the 2025 tariff
  stay in force for 2025 documents.
- AfA linear and monatsgenau (§ 7 Abs. 1 EStG); Kassenbuch per § 146 AO;
  Summen- und Saldenliste, Buchungsjournal and a DATEV Buchungsstapel export
  (EXTF 700) for the Steuerberater.

## Current coverage is not the same as release readiness

The current Russian profile is the feature benchmark (83 base accounts, 25 document types,
15 print-form declarations). Germany has 34 / 14 / 9; the UK, Ireland, Malta and New
Zealand development profiles each have 9 / 5 / 2. A template count is not evidence that
a filing, payroll outcome or jurisdiction-specific workflow is correct. The acceptance
records in [#367](https://github.com/corepunch/orion-ui/issues/367) and [#371](https://github.com/corepunch/orion-ui/issues/371)
track outstanding independent reconciliation and country work. Do not use a historical rate or a new
country label as a substitute for checking the rule's effective period and applicability.

## Documents and assistant

Document editors use the Office 97 / Excel 2003 MDI model: multiple modeless
documents inside one frame, with independent Save/Cancel state. The Window menu
cycles, arranges and closes them; Ctrl+S saves the active document without closing
it. The assistant starts in an owned tool window with a conversation bubble. See
[the window architecture](../../docs/ledger-office-windows.md) for lifecycle,
modality and editing-context details.

## Application icon

Ledger uses the approved A6 identity: an ivory folded **L** on crimson.
`share/icon.png` is the opaque, square 1024×1024 master for every platform;
`share/icon.ico` and `share/icon.icns` are matching native desktop assets.
The source and generation prompt are recorded in `share/icon-prompt.txt`.

- macOS: `make mac-deploy APP=ledger` generates the bundle icon from the master.
- Windows: the normal Ledger executable build embeds `icon.ico` using windres.
- Linux: `make install` installs the Ledger desktop launcher and hicolor icon.
- iPad/iPhone: the SDK bundler accepts `--app ledger` and generates its asset
  catalog from the same master. `make ipad APP=ledger` targets iPad; the bundler
  also supports `--family iphone`. Building/signing requires the Apple SDK.

The master has no baked-in rounded corners so native icon masks can be applied.

## Lua application controller

`share/controller.lua` owns command routing, document-type selection, month-end
dates, deletion confirmation, catalog/navigation policy and status summaries.
`controller.cgen` generates its typed native capability API; `controller.c` keeps
window adapters, document editing hooks and calls into the native accounting engine.
The large native command switch and private month-end calendar are removed.
Trusted assistant windows use the same application runtime with package-local
module scopes and independent controllers. Arbitrary external add-ons and the
accounting configuration evaluator retain separate trust-domain VMs.
See [the application architecture](../../docs/declarative-applications.md).

## External developers

See the [developer SDK](../../docs/developer-sdk.md) for application/plugin
scaffolding, dependency checks and source packaging, and the
[platform readiness plan](../../docs/business-platform-readiness.md) for
production acceptance criteria shared by Ledger and Lodge.

### Shared company desktop mode

Start Ledger with `--remote` after setting `ORION_SERVER_URL` and
`ORION_SERVER_TOKEN` in its environment. This mode opens the shared-company
workspace without opening a local infobase; `--lang` may also be supplied.
The server controls the authenticated role and company. Draft lines are staged
locally until submitted, and an uncertain request must be retried before making
further changes. A revision conflict requires refreshing the company first.
Before closing a period, **Review period close** checks the server for unposted
documents in the period and documents with invalid dates. If any block closing,
it shows their count and the first document ID; resolve them and review again.
The confirmation is tied to the checked revision and must be repeated after a
change. The final close repeats the validation on the server.
To change a draft's date or counterparty, select it and choose **Edit draft
details**. The editing label identifies the draft whose fields will be saved;
refreshing or changing the revision requires selecting it again.
To discard an exact, unposted trading draft, select it and choose **Review
deleting draft**, then **Confirm deletion**. The review identifies the document
and its lines; a changed revision requires a new review. Posted documents and
historical approximate drafts cannot be deleted through the shared workspace.
Select a document and choose **Show document lines** to inspect its saved lines
on the Document lines tab. This view is separate from the locally staged lines
used to create a document or replace a draft's lines. Values prefixed with `~`
come from legacy floating-point storage.
Posting history also records source lines for newly posted exact documents.
Choose a posting snapshot and **Show snapshot source lines** to inspect them.
Older snapshots explicitly report that their source lines were not captured;
they cannot be reconstructed from the current document.
For a document with at most 100 exact lines, **Review copying lines** previews
the replacement of the staged lines, and **Replace staged lines** confirms it.
The copied lines can then be removed or supplemented before replacing a draft's
saved lines. Legacy approximate lines cannot be copied into the exact workflow.
To edit an item or counterparty, open its catalog, select a row and choose
**Edit selected**. The editing label identifies the record; save its displayed
fields with **Save changes**. Other fields are preserved. After a refresh or
revision change, select the record again before saving.
The shared workspace is an initial implementation and still needs integration,
localization, and visual verification before it is considered ready for use.
