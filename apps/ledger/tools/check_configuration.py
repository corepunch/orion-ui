#!/usr/bin/env python3
"""Checks a Ledger configuration directory without building Orion.

    python3 -I apps/ledger/tools/check_configuration.py apps/ledger/share/configurations/ru-2026
    python3 -I apps/ledger/tools/check_configuration.py --all apps/ledger/share/configurations

Run it after a compliance refresh (see apps/ledger/COMPLIANCE.md). It reports:
  - account ids referenced by settings, document types, tax rates, payroll
    taxes, closing and balance rules that name no account;
  - print forms whose template file is missing, or whose report names no
    report table of ledger.orion or a registered exact evidence renderer;
  - print templates with unbalanced {{#block}} ... {{/block}} tags;
  - payroll taxes whose validity range is inverted, whose scale has no zones
    (or zones without a scale), zones out of order, overlapping logical-family
    ranges, internal dated gaps, or an incomplete RU/DE refresh for this year;
  - regulations without a reference or date, and a configuration whose
    version does not name the year it covers;
  - script= names (document types, payroll taxes, closing rules) that
    rules.lua and plugins/*.lua do not define as functions.
Exit status 1 when anything is wrong.
"""
import datetime
from pathlib import Path
import os
import re
import sys
import xml.etree.ElementTree as ET
# Also works under python -I and the importlib-based fixture suite.
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
import country_data
from regulatory_deadlines import payroll_family


REPORT_TABLES = {"balances", "card", "analysis_rows", "vat_book", "vat_summary", "journal_rows",
                 "cash_book", "asset_rows", "payroll_rows"}
EXACT_REPORTS = {"exact_balances": "trial-balance.html", "exact_journal": "general-journal.html", "exact_bank": "bank-ledger.html"}
ACCOUNT_FIELDS = {
    "setting": ["cash_account_id", "bank_account_id", "payroll_account_id", "opening_account_id"],
    "doc_type": ["debit_id", "credit_id", "vat_debit_id", "vat_credit_id", "cost_debit_id", "cost_credit_id"],
    "vat_rate": ["revenue_id", "expense_id", "output_tax_id", "input_tax_id"],
    "payroll_tax": ["debit_id", "credit_id"],
    "closing_rule": ["account_id", "target_id", "via_id", "gain_id", "loss_id"],
    "balance_rule": ["account_id", "currency_account_id"],
}
PAYROLL_SUPPORT_WINDOWS = {
    "ru": {
        "ndfl": ("2025-01-01", "2026-12-31"),
        "contributions": ("2025-01-01", "2026-12-31"),
        "injury": ("2025-01-01", "2026-12-31"),
    },
    "de": {
        "kv_an": ("2025-01-01", "2026-12-31"),
        "pv_an": ("2025-01-01", "2026-12-31"),
        "rv_an": ("2025-01-01", "2026-12-31"),
        "av_an": ("2025-01-01", "2026-12-31"),
        "lst": ("2025-01-01", "2026-12-31"),
        "kv_ag": ("2025-01-01", "2026-12-31"),
        "pv_ag": ("2025-01-01", "2026-12-31"),
        "rv_ag": ("2025-01-01", "2026-12-31"),
        "av_ag": ("2025-01-01", "2026-12-31"),
        "u3": ("2025-01-01", "2026-12-31"),
        "soli": ("2026-01-01", "2026-12-31"),
    },
}
def _payroll_interval(row):
    start_text, end_text = row.get("valid_from", ""), row.get("valid_to", "")
    try:
        if start_text and not re.fullmatch(r"\d{4}-\d{2}-\d{2}", start_text):
            raise ValueError("valid_from is not YYYY-MM-DD")
        if end_text and not re.fullmatch(r"\d{4}-\d{2}-\d{2}", end_text):
            raise ValueError("valid_to is not YYYY-MM-DD")
        start = datetime.date.fromisoformat(start_text) if start_text else datetime.date.min
        end = datetime.date.fromisoformat(end_text) if end_text else datetime.date.max
    except (TypeError, ValueError, OverflowError) as exc:
        raise ValueError(str(exc)) from exc
    if start > end:
        return None
    return start, end


def check_payroll_families(family_rows, today, country):
    """Check overlaps everywhere and the explicit RU/DE supported tax families."""
    problems = []
    target = datetime.date(today.year, 1, 1)
    expected = PAYROLL_SUPPORT_WINDOWS.get(country, {})
    for family in sorted(expected.keys() - family_rows.keys()):
        problems.append(f"payroll family {family}: expected logical tax family has no configured rows")
    for family, rows in sorted(family_rows.items()):
        intervals = []
        dated_intervals = []
        for row in rows:
            code = row.get("code", "")
            try:
                interval = _payroll_interval(row)
            except ValueError as exc:
                problems.append(f"payroll family {family}: {code} has an invalid calendar date ({exc})")
                continue
            if interval is None:
                continue
            start, end = interval
            has_dates = bool(row.get("valid_from")) and bool(row.get("valid_to"))
            intervals.append((start, end, code, has_dates))
            if has_dates:
                dated_intervals.append((start, end, code))
            elif family in expected:
                problems.append(f"payroll family {family}: {code} requires explicit valid_from and valid_to dates")

        ordered = sorted(intervals, key=lambda item: (item[0], item[1], item[2]))
        for index, left in enumerate(ordered):
            for right in ordered[index + 1:]:
                if right[0] <= left[1]:
                    problems.append(
                        f"payroll family {family}: {left[2]} and {right[2]} validity ranges overlap "
                        f"({right[0].isoformat()} <= {left[1].isoformat()})")

        if family not in expected:
            continue

        supported_start, supported_end = map(datetime.date.fromisoformat, expected[family])
        for start, end, code in dated_intervals:
            if start < supported_start or end > supported_end:
                problems.append(f"payroll family {family}: {code} interval "
                                f"{start.isoformat()} through {end.isoformat()} exceeds configured support "
                                f"{supported_start.isoformat()} through {supported_end.isoformat()}")
        merged = []
        for start, end, code in sorted(dated_intervals, key=lambda item: (item[0], item[1], item[2])):
            next_day = merged[-1][1] + datetime.timedelta(days=1) if merged and merged[-1][1] < datetime.date.max else None
            if not merged or (next_day is not None and start > next_day):
                merged.append([start, end, code])
            elif end > merged[-1][1]:
                merged[-1][1], merged[-1][2] = end, code

        cursor = supported_start
        gap_reported = False
        for start, end, code in merged:
            if end < cursor or start > supported_end:
                continue
            if start > cursor:
                problems.append(f"payroll family {family}: internal validity gap before {code} "
                                f"({cursor.isoformat()} to {start.isoformat()})")
                gap_reported = True
            if end >= cursor:
                cursor = end + datetime.timedelta(days=1) if end < datetime.date.max else datetime.date.max
            if cursor > supported_end:
                break
        if cursor <= supported_end and not gap_reported:
            problems.append(f"payroll family {family}: configured periods do not cover the full supported interval "
                            f"{supported_start.isoformat()} through {supported_end.isoformat()}")
        if target >= supported_start and not any(start <= target <= end for start, end, _ in dated_intervals):
            problems.append(f"payroll family {family}: no configured rule is in force on "
                            f"{target.isoformat()} (refresh or review required)")
    return problems


def check(directory, today=None):
    today = today or datetime.date.today()
    problems = []
    path = os.path.join(directory, "configuration.lua")
    try:
        root = country_data.element(path)
    except (ValueError, ET.ParseError, OSError) as e:
        return [f"{path}: {e}"]
    # Import policy belongs to the read-only country profile, not the book schema.
    opts = root.findall("./import_options/import_option")
    keys = set(country_data.schema()["import_options"]) - {"id"}
    if (len(root.findall("./import_options")) != 1 or len(opts) != 1 or opts[0].get("id") != "1" or
            set(opts[0].attrib) != keys | {"id"} or any(opts[0].get(k) not in ("0", "1") for k in keys)):
        problems.append("import_options requires exactly one row (id=1) and explicit 0/1 for every supported import format")
    accounts = {a.get("id") for a in root.iter("account")}
    codes = [a.get("code") for a in root.iter("account")]
    for code in {c for c in codes if codes.count(c) > 1}:
        problems.append(f"account code {code} appears more than once")
    for tag, fields in ACCOUNT_FIELDS.items():
        for row in root.iter(tag):
            for f in fields:
                v = row.get(f, "0")
                if v not in ("", "0") and v not in accounts:
                    problems.append(f"{tag} id={row.get('id')}: {f}={v} names no account")
    setting = root.find("settings/setting")
    bank_forms = [f for f in root.iter("print_form") if f.get("report") == "exact_bank"]
    if bank_forms:
        profile = setting.get("code", "") if setting is not None else ""
        expected = "1200" if profile == "de-2026" else "1000" if profile in {"gb-2026", "ie-2026", "nz-2026", "mt-2026"} else None
        bank_id = setting.get("bank_account_id", "0") if setting is not None else "0"
        matches = [a for a in root.iter("account") if a.get("id") == bank_id]
        if len(bank_forms) != 1 or not expected or len(matches) != 1 or matches[0].get("code") != expected or matches[0].get("currency", "0") not in ("", "0") or (profile == "de-2026" and setting.get("cash_account_id") == bank_id):
            problems.append("exact bank report requires one reviewed domestic bank account role (not FX or cash)")
    for form in root.iter("print_form"):
        template = os.path.join(directory, "print", form.get("template", ""))
        if not os.path.isfile(template):
            problems.append(f"print_form id={form.get('id')}: template {form.get('template')} missing")
        else:
            problems.extend(check_template(template))
        report = form.get("report", "")
        if report in EXACT_REPORTS:
            expected=EXACT_REPORTS[report]
            if setting is not None and setting.get("code")=="de-2026":
                expected={"exact_balances":"summen-und-saldenliste.html",
                          "exact_journal":"buchungsjournal.html"}.get(report,expected)
            if form.get("doc_type_id","0") not in ("","0") or form.get("template")!=expected:
                problems.append(f"print_form id={form.get('id')}: exact report requires its registered standalone HTML template")
        elif report and report not in REPORT_TABLES:
            problems.append(f"print_form id={form.get('id')}: report table {report} unknown")
        if form.get("doc_type_id", "0") not in ("", "0") and form.get("doc_type_id") not in {d.get("id") for d in root.iter("doc_type")}:
            problems.append(f"print_form id={form.get('id')}: doc_type_id names no document type")
    for rate in root.iter("vat_rate"):
        start, end = rate.get("valid_from", ""), rate.get("valid_to", "")
        if start and end and start > end:
            problems.append(f"vat_rate id={rate.get('id')}: inverted validity range")
        if rate.get("treatment", "") not in ("", "standard", "reduced", "zero", "exempt", "outside_scope", "reverse_charge"):
            problems.append(f"vat_rate id={rate.get('id')}: unknown treatment")
    zones = {}
    for z in root.iter("tax_scale"):
        zones.setdefault(z.get("tax_id"), []).append(float(z.get("base_from", "0")))
    setting = root.find("settings/setting")
    country = (setting.get("code", "").split("-", 1)[0] if setting is not None else "")
    payroll_rows = list(root.iter("payroll_tax"))
    family_rows = {}
    covered = False
    for tax in root.iter("payroll_tax"):
        tid, code = tax.get("id"), tax.get("code", "")
        valid_from, valid_to = tax.get("valid_from", ""), tax.get("valid_to", "")
        if valid_from and valid_to and valid_from > valid_to:
            problems.append(f"payroll_tax {code}: valid_from after valid_to")
        scaled, n = bool(tax.get("scale", "")), len(zones.get(tid, []))
        if scaled != (n > 0):
            problems.append(f"payroll_tax {code}: scale='{tax.get('scale', '')}' with {n} zones")
        if n and zones[tid] != sorted(zones[tid]):
            problems.append(f"payroll_tax {code}: scale zones are not in ascending order")
        if n and zones[tid][0] != 0:
            problems.append(f"payroll_tax {code}: the first zone must start at 0")
        family = payroll_family(country, code)
        family_rows.setdefault(family, []).append(tax)
        year = f"{today.year}-01-01"
        if (valid_from or "0000") <= year and (valid_to or "9999") >= year:
            covered = True
    problems.extend(check_payroll_families(family_rows, today, country))
    if payroll_rows and country not in {"ru", "de"} and not covered:
        problems.append(f"no payroll tax row is in force on {today.year}-01-01: the yearly refresh is due")
    for rule in root.iter("regulation"):
        if rule.get("evidence_only") == "1":
            if not (rule.get("reference") and rule.get("checked_on") and
                    re.fullmatch(r"https://[A-Za-z0-9.-]+/[^\s]+",rule.get("url",""))):
                problems.append(f"regulation id={rule.get('id')}: a citation needs its source, HTTPS URL and checked date")
        elif not rule.get("reference") or not rule.get("valid_from"):
            problems.append(f"regulation id={rule.get('id')}: needs a reference and valid_from")
    functions = lua_functions(directory)
    for tag in ("doc_type", "payroll_tax", "closing_rule", "print_form"):
        for row in root.iter(tag):
            validator = row.get("validate_script", "")
            if validator and validator not in functions:
                problems.append(f"{tag} id={row.get('id')}: validate_script={validator} is not defined")
            name = row.get("script", "")
            if name and name not in functions:
                problems.append(f"{tag} id={row.get('id')}: script={name} is not a function of rules.lua or plugins/*.lua")
            if tag == "closing_rule" and row.get("kind") == "script" and not name:
                problems.append(f"closing_rule id={row.get('id')}: kind=script needs script=")
    if setting is not None:
        version, code = setting.get("version", ""), setting.get("code", "")
        year = code[-4:]
        if year.isdigit() and year not in version:
            problems.append(f"settings: version '{version}' does not name the year {year} of '{code}'")
        if not setting.get("currency_code"):
            problems.append("settings: currency_code (ISO 4217) missing")
    return problems


def lua_functions(directory):
    """Names defined as `function name(` in rules.lua and plugins/*.lua."""
    names = set()
    files = [os.path.join(directory, "rules.lua")]
    plugins = os.path.join(directory, "plugins")
    if os.path.isdir(plugins):
        files += [os.path.join(plugins, f) for f in sorted(os.listdir(plugins)) if f.endswith(".lua")]
    for path in files:
        if os.path.isfile(path):
            with open(path, encoding="utf-8") as f:
                names.update(re.findall(r"^\s*function\s+([A-Za-z_][A-Za-z0-9_]*)\s*\(", f.read(), re.M))
    return names


def check_template(path):
    problems = []
    with open(path, encoding="utf-8") as f:
        text = f.read()
    opened = re.findall(r"\{\{#([a-z_]+)", text)
    closed = re.findall(r"\{\{/([a-z_]+)\}\}", text)
    if sorted(opened) != sorted(closed):
        problems.append(f"{os.path.basename(path)}: blocks opened {opened} but closed {closed}")
    for name in opened:
        if name not in REPORT_TABLES and name not in {"lines", "source_lines", "bank_rows", "doc_lines", "payroll_lines", "asset_lines", "entries", "tax_totals", "if"}:
            problems.append(f"{os.path.basename(path)}: unknown block table {name}")
    return problems


def main(argv):
    args = [a for a in argv[1:] if not a.startswith("--")]
    if not args:
        print(__doc__)
        return 2
    dirs = [args[0]]
    if "--all" in argv:
        dirs = sorted(os.path.join(args[0], d) for d in os.listdir(args[0]) if os.path.isdir(os.path.join(args[0], d)))
    status = 0
    for d in dirs:
        problems = check(d)
        print(f"{d}: {'ok' if not problems else str(len(problems)) + ' problem(s)'}")
        for p in problems:
            print("  " + p)
            status = 1
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv))
