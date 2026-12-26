#!/usr/bin/env python3
"""Offline reminders for dated payroll rules and VAT workflow reviews.

Dates are read from the six active country configurations. They are configured
review or validity boundaries, not legal conclusions or release certification.
Exit status 1 means at least one configured period is past its end or ends
within the requested window; status 2 means invalid input or unreadable data.
"""
import argparse
from datetime import date, timedelta
import json
from pathlib import Path
import re
import sys

APP = Path(__file__).resolve().parents[1]
TOOLS = APP / "tools"
sys.path.insert(0, str(TOOLS))
import country_data
from country_workflows import active_profiles

COUNTRIES = ("ru", "de", "gb", "ie", "nz", "mt")
PAYROLL_COUNTRIES = {"ru", "de"}
DE_HISTORIC_2025 = frozenset({
    "kv_an_2025", "pv_an_2025", "rv_an_2025", "av_an_2025", "lst_2025",
    "kv_ag_2025", "pv_ag_2025", "rv_ag_2025", "av_ag_2025", "u3_2025",
})


def payroll_family(country, code):
    """Normalize known RU/DE replacements; preserve legacy year-code overlap checks elsewhere."""
    if country == "de" and code in DE_HISTORIC_2025:
        return code[:-5]
    if country == "ru" and code == "contributions_2":
        return "contributions"
    if country not in {"ru", "de"}:
        return re.sub(r"_\d{4}$", "", code)
    return code


def _continuous_successor(old_end, next_start):
    return bool(old_end and next_start and
                (next_start <= old_end or
                 (old_end < date.max and next_start == old_end + timedelta(days=1))))


def _date(value, label):
    if not value:
        return None
    if not isinstance(value, str) or not re.fullmatch(r"\d{4}-\d{2}-\d{2}", value):
        raise ValueError(f"{label}: expected YYYY-MM-DD, got {value!r}")
    try:
        return date.fromisoformat(value)
    except (TypeError, ValueError, OverflowError) as exc:
        raise ValueError(f"{label}: expected YYYY-MM-DD, got {value!r}") from exc


def _by_id(rows):
    return {str(row.get("id")): row for row in rows if row.get("id") is not None}


def _source(regulation):
    return {"type": "regulation", "id": regulation.get("id"), "title": regulation.get("title", ""),
            "reference": regulation.get("reference", ""), "url": regulation.get("url", "")}


def _workflow_sources(workflow, data):
    groups = ("rate_source_id", "form_source_id", "period_source_id")
    reg_by_id = _by_id(data.get("regulations", []))
    sources, seen = [], set()
    for key in groups:
        source_id = workflow.get(key)
        if source_id is None:
            continue
        marker = str(source_id)
        record = reg_by_id.get(marker)
        if marker in seen:
            next(source for source in sources if str(source["id"]) == marker)["roles"].append(key)
            continue
        seen.add(marker)
        if record is None:
            sources.append({"type": "regulation", "id": source_id,
                            "title": "referenced regulation source not found", "roles": [key]})
        else:
            source = _source(record)
            source["roles"] = [key]
            sources.append(source)
    return sources


def _payroll_rows(country, data):
    rows = data.get("payroll_taxes", [])
    if country == "de":
        by_code = {r.get("code"): r for r in rows}
        kept = []
        for row in rows:
            code = row.get("code")
            if code not in DE_HISTORIC_2025:
                kept.append(row)
                continue
            successor = by_code.get(payroll_family(country, code))
            old_end = _date(row.get("valid_to", ""), f"de payroll_tax {code}.valid_to")
            next_start = (_date(successor.get("valid_from", ""),
                                f"de payroll_tax {code[:-5]}.valid_from") if successor else None)
            continuous = _continuous_successor(old_end, next_start)
            if not continuous:
                kept.append(row)
        return kept
    if country == "ru":
        prior = next((r for r in rows if r.get("code") == "contributions_2"), None)
        family = payroll_family(country, "contributions_2")
        current = next((r for r in rows if r is not prior and
                        payroll_family(country, r.get("code", "")) == family), None)
        if prior and current:
            old_end = _date(prior.get("valid_to", ""), "ru payroll_tax contributions_2.valid_to")
            next_start = _date(current.get("valid_from", ""), "ru payroll_tax contributions.valid_from")
            if _continuous_successor(old_end, next_start):
                return [r for r in rows if r is not prior]
    return rows if country == "ru" else []


def build_report(country_data_by_code, as_of, days):
    """Build a deterministic report from six decoded country_data records."""
    if not isinstance(as_of, date):
        raise ValueError("as_of must be a datetime.date")
    if isinstance(days, bool) or not isinstance(days, int) or days < 0:
        raise ValueError("days must be a non-negative integer")
    if set(country_data_by_code) != set(COUNTRIES):
        raise ValueError("country data must contain exactly ru, de, gb, ie, nz and mt")

    try:
        horizon = as_of + timedelta(days=days)
    except OverflowError as exc:
        raise ValueError("as_of plus days exceeds the supported date range") from exc
    events = []
    coverage = []
    for country in COUNTRIES:
        data = country_data_by_code[country]
        regulations = data.get("regulations", [])
        payroll_sources = [_source(r) for r in regulations if r.get("area") == "payroll" and r.get("url")]
        payroll_count = 0
        for tax in _payroll_rows(country, data):
            end = _date(tax.get("valid_to", ""), f"{country} payroll_tax {tax.get('code')}.valid_to")
            if end is None or end > horizon:
                continue
            start = _date(tax.get("valid_from", ""), f"{country} payroll_tax {tax.get('code')}.valid_from")
            # A future rule is not a current expiry reminder.
            if start is not None and start > as_of:
                continue
            events.append({
                "country": country,
                "kind": "payroll_rule_validity",
                "label": "configured payroll rule validity (authored date)",
                "code": tax.get("code", ""),
                "name": tax.get("name", ""),
                "window_start": tax.get("valid_from", "") or None,
                "ends_on": end.isoformat(),
                "days_remaining": (end - as_of).days,
                "state": "past_end" if end < as_of else "within_window",
                "sources": payroll_sources,
            })
            payroll_count += 1

        workflow_rows = data.get("workflow_reviews", [])
        workflow_count = 0
        for workflow in workflow_rows:
            end = _date(workflow.get("reviewed_through", ""),
                        f"{country} workflow_review {workflow.get('code')}.reviewed_through")
            if end is None or end > horizon:
                continue
            start = _date(workflow.get("valid_from", ""),
                          f"{country} workflow_review {workflow.get('code')}.valid_from")
            if start is not None and start > as_of:
                continue
            sources = _workflow_sources(workflow, data)
            events.append({
                "country": country,
                "kind": "vat_workflow_review",
                "label": "VAT workflow review window (not statutory validity)",
                "code": workflow.get("code", ""),
                "name": workflow.get("scope", ""),
                "window_start": workflow.get("valid_from", "") or None,
                "ends_on": end.isoformat(),
                "days_remaining": (end - as_of).days,
                "state": "review_overdue" if end < as_of else "review_due",
                "reviewed_on": workflow.get("reviewed_on", "") or None,
                "source_ids": {key: workflow.get(key) for key in
                               ("rate_source_id", "form_source_id", "period_source_id")
                               if workflow.get(key) is not None},
                "sources": sources,
            })
            workflow_count += 1
        coverage.append({
            "country": country,
            "payroll_deadlines_checked": country in PAYROLL_COUNTRIES,
            "payroll_rows_in_window": payroll_count,
            "workflow_reviews_checked": bool(workflow_rows),
            "workflow_review_rows_in_window": workflow_count,
            "note": "No rows in this report do not certify legal validity or review coverage.",
        })

    events.sort(key=lambda e: (e["country"], e["ends_on"], e["kind"], e["code"]))
    return {"as_of": as_of.isoformat(), "days": days, "events": events, "coverage": coverage,
            "notice": "Configured date reminders only. They are not legal-status findings, statutory advice or release certification."}


def load_country_data(config_dir):
    config_dir = Path(config_dir)
    profiles = active_profiles(config_dir)
    result = {}
    for country in COUNTRIES:
        profile = profiles[country]
        result[country] = country_data.read_country(config_dir / profile / "configuration.lua")
    return result


def parse_as_of(value):
    if not isinstance(value, str) or not re.fullmatch(r"\d{4}-\d{2}-\d{2}", value):
        raise ValueError("--as-of must use YYYY-MM-DD")
    try:
        return date.fromisoformat(value)
    except (ValueError, OverflowError) as exc:
        raise ValueError("--as-of must be a real calendar date in YYYY-MM-DD format") from exc


def render_text(report):
    lines = [f"Regulatory date reminders as of {report['as_of']} (window: {report['days']} days)",
             report["notice"], ""]
    if report["events"]:
        for event in report["events"]:
            days = event["days_remaining"]
            timing = f"{abs(days)} day(s) overdue" if days < 0 else ("today" if days == 0 else f"in {days} day(s)")
            lines.append(f"{event['country'].upper()} {event['label']}: {event['code']} — through {event['ends_on']} ({timing})")
            if event.get("name"):
                lines.append(f"  {event['name']}")
            if event["kind"] != "payroll_rule_validity":
                for source in event.get("sources", []):
                    label = source.get("title") or source.get("reference") or f"source {source.get('id')}"
                    roles = ", ".join(source.get("roles", []))
                    role_text = f" ({roles})" if roles else ""
                    detail = source.get("url") or source.get("basis") or source.get("template", "")
                    lines.append(f"  Related source {source['type']} {source['id']}{role_text}: {label}" +
                                 (f" — {detail}" if detail else ""))
    else:
        lines.append("No configured end dates are past or inside this window.")
    payroll_by_country = {}
    for event in report["events"]:
        if event["kind"] == "payroll_rule_validity":
            payroll_by_country.setdefault(event["country"], event.get("sources", []))
    for country, sources in payroll_by_country.items():
        if sources:
            lines.append(f"{country.upper()} связанные источники по зарплате:")
            seen = set()
            for source in sources:
                marker = (source.get("id"), source.get("url"))
                if marker in seen:
                    continue
                seen.add(marker)
                label = source.get("title") or source.get("reference") or f"source {source.get('id')}"
                lines.append(f"  {label} — {source.get('url')}")
    lines += ["", "Coverage is limited to the configured rows listed below; an empty count is not evidence that no review is needed."]
    for row in report["coverage"]:
        lines.append(f"{row['country'].upper()}: payroll rows checked={row['payroll_deadlines_checked']} ({row['payroll_rows_in_window']} due); "
                     f"workflow review rows checked={row['workflow_reviews_checked']} ({row['workflow_review_rows_in_window']} due)")
    return "\n".join(lines) + "\n"


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--as-of", required=True, help="fixed report date, YYYY-MM-DD")
    parser.add_argument("--days", type=int, default=90, help="look-ahead window; default 90")
    parser.add_argument("--json", action="store_true", help="emit deterministic JSON")
    parser.add_argument("--config-dir", type=Path, default=APP / "share" / "configurations",
                        help=argparse.SUPPRESS)
    args = parser.parse_args(argv)
    try:
        as_of = parse_as_of(args.as_of)
        if args.days < 0:
            raise ValueError("--days must be non-negative")
        report = build_report(load_country_data(args.config_dir), as_of, args.days)
    except (ValueError, OSError, TimeoutError) as exc:
        print(f"regulatory_deadlines: {exc}", file=sys.stderr)
        return 2
    sys.stdout.write(json.dumps(report, ensure_ascii=False, indent=2, sort_keys=True) + "\n"
                     if args.json else render_text(report))
    return 1 if report["events"] else 0


if __name__ == "__main__":
    raise SystemExit(main())
