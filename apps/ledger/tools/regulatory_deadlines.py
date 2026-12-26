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

# These are product workflow transitions, kept distinct from payroll validity
# events. A configured successor is evidence of a scoped product review only.
VAT_LEGACY_TRANSITIONS = {
    "gb_legacy_2026": {
        "primary": ("gb_domestic_b2b_service", "gb_oneoff_sent"),
        "families": {"gb_domestic_b2b_service": "gb_domestic_vat",
                     "gb_oneoff_sent": "gb_completed_service"},
        "related": (),
        "limits": "2027 ordinary registered domestic services only: GBP, standard rate, invoice basis; same-day supply/issue/tax point unless the separate outgoing completed-service route applies; no advances or discounts.",
    },
    "ie_legacy_2026": {
        "primary": ("ie_mgmt_2027",),
        "families": {"ie_mgmt_2027": "ie_domestic_vat"},
        "related": ("ie_food_table_sale",),
        "limits": "The general 2027 continuation is management consultancy only, private Irish VAT-registered B2B in EUR, same-day supply and issue, with no discounts or advances. The separately reviewed table-meal workflow is sale-only and excludes drinks, takeaway, tips, bundles, lodging and input VAT claims.",
    },
    "nz_legacy_2026": {
        "primary": ("nz_service_tsi",),
        "families": {"nz_service_tsi": "nz_tsi"},
        "related": (),
        "limits": "2027 ordinary domestic taxable services in NZD, supplier-issued taxable supply information for registered private B2B parties, invoice basis, same-day dates, no advance or discount; GST-inclusive thresholds affect supplier/recipient details.",
    },
    "mt_legacy_2026": {
        "primary": ("mt_art10_2027",),
        "families": {"mt_art10_2027": "mt_domestic_vat"},
        "related": (),
        "limits": "2027 private domestic on-site hourly software support between identified Article 10 businesses, in EUR, full invoice and same-day dates; no advances or discounts. Article 11, fiscal receipts and other service classes are outside this workflow.",
    },
}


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


def _transition_workflow(workflow, data):
    return {
        "code": workflow.get("code", ""),
        "scope": workflow.get("scope", ""),
        "window_start": workflow.get("valid_from", "") or None,
        "reviewed_through": workflow.get("reviewed_through", "") or None,
        "source_ids": {key: workflow.get(key) for key in
                       ("rate_source_id", "form_source_id", "period_source_id")
                       if workflow.get(key) is not None},
        "sources": _workflow_sources(workflow, data),
    }


def _vat_transition(workflow, data):
    spec = VAT_LEGACY_TRANSITIONS.get(workflow.get("code"))
    if spec is None:
        return None
    rows = data.get("workflow_reviews", [])
    codes = {}
    for row in rows:
        codes.setdefault(row.get("code"), []).append(row)
    by_id = {}
    for row in data.get("regulations", []):
        by_id.setdefault(str(row.get("id")), []).append(row)
    issues = []
    primary = []
    for code in spec["primary"]:
        matches = codes.get(code, [])
        if not matches:
            issues.append(f"successor_missing:{code}")
            continue
        if len(matches) != 1:
            issues.append(f"successor_duplicate:{code}")
            continue
        row = matches[0]
        primary.append(row)
        if row.get("family") != spec["families"][code]:
            issues.append(f"family_mismatch:{code}")
        valid_from = _date(row.get("valid_from", ""), f"workflow_review {code}.valid_from")
        reviewed_through = _date(row.get("reviewed_through", ""), f"workflow_review {code}.reviewed_through")
        if valid_from != date(2027, 1, 1) or reviewed_through != date(2027, 12, 31):
            issues.append(f"review_window_mismatch:{code}")
        try:
            reviewed_on = _date(row.get("reviewed_on", ""), f"workflow_review {code}.reviewed_on")
        except ValueError:
            reviewed_on = None
        if reviewed_on is None:
            issues.append(f"reviewed_on_missing_or_invalid:{code}")
        legacy_end = _date(workflow.get("reviewed_through", ""),
                           f"workflow_review {workflow.get('code')}.reviewed_through")
        if legacy_end is not None and legacy_end < date.max and valid_from != legacy_end + timedelta(days=1):
            issues.append(f"legacy_boundary_discontinuous:{code}")
        if valid_from is not None and reviewed_through is not None:
            for other in rows:
                if other is row or other.get("family") != spec["families"][code]:
                    continue
                other_start = _date(other.get("valid_from", ""),
                                    f"workflow_review {other.get('code')}.valid_from")
                other_end = _date(other.get("reviewed_through", ""),
                                  f"workflow_review {other.get('code')}.reviewed_through")
                if other_start is not None and other_end is not None and \
                        other_start <= reviewed_through and valid_from <= other_end:
                    issues.append(f"overlapping_workflow:{code}:{other.get('code', '')}")
        for key in ("rate_source_id", "form_source_id", "period_source_id"):
            source_id = row.get(key)
            if source_id is None:
                issues.append(f"source_id_missing:{code}:{key}")
                continue
            refs = by_id.get(str(source_id), [])
            if len(refs) != 1:
                issues.append(f"source_missing_or_ambiguous:{code}:{source_id}")
            elif not refs[0].get("url"):
                issues.append(f"source_url_missing:{code}:{source_id}")
    related = [codes[code][0] for code in spec["related"] if len(codes.get(code, [])) == 1]
    complete = not issues and len(primary) == len(spec["primary"])
    return {
        "classification": "scoped_2027_successor" if complete else "successor_missing_or_outside_2027",
        "summary": "Narrow reviewed product workflows are configured for 2027; they do not carry forward the broad 2026 workflow." if complete
                   else "The configured 2027 successor set is incomplete or outside its expected review window; manual review is required.",
        "limits": spec["limits"],
        "successors": [_transition_workflow(row, data) for row in primary],
        "related_reviews": [_transition_workflow(row, data) for row in related],
        "missing_successor_codes": [code for code in spec["primary"] if not codes.get(code)],
        "issues": issues,
    }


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
                **({"transition": transition} if
                   (transition := _vat_transition(workflow, data)) is not None else {}),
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
                transition = event.get("transition")
                if transition:
                    lines.append(f"  VAT product transition: {transition['classification']} — {transition['summary']}")
                    lines.append(f"  Scoped limits: {transition['limits']}")
                    for group, title in (("successors", "2027 successor"),
                                         ("related_reviews", "Related separate review")):
                        for successor in transition[group]:
                            lines.append(f"  {title} {successor['code']} ({successor['window_start']}–{successor['reviewed_through']}): {successor['scope']}")
                            for source in successor["sources"]:
                                label = source.get("title") or source.get("reference") or f"source {source.get('id')}"
                                lines.append(f"    Source {source['type']} {source['id']}: {label} — {source.get('url', '')}")
                    if transition["missing_successor_codes"]:
                        lines.append("  Missing configured successor codes: " + ", ".join(transition["missing_successor_codes"]))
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
