#!/usr/bin/env python3
"""Run one bounded public-source, profile-coverage, and deadline review."""
import argparse
import json
import re
from collections import Counter
from datetime import date
from pathlib import Path
import sys

APP = Path(__file__).resolve().parents[1]
TOOLS = APP / "tools"
DEFAULT_DIAGNOSTIC = APP / "regulatory" / "diagnostic-baseline-v2.json"
DEFAULT_LOCAL_BASELINE = Path.home() / ".local" / "state" / "ledger" / "regulatory-baseline.json"
sys.path.insert(0, str(TOOLS))
import regulatory_deadlines
import regulatory_sources
from release_profiles import RELEASE_COUNTRIES


class DailyCheckError(ValueError):
    pass


def _deadline_source_errors(deadlines, registry):
    by_country_id = {(country, row["id"]): row for row in registry["sources"] for country in row["countries"]}
    errors = []
    for event in deadlines.get("events", []):
        country = event.get("country")
        source_groups = [event.get("sources", [])]
        transition = event.get("transition", {})
        for name in ("successors", "related_reviews"):
            source_groups.extend(review.get("sources", []) for review in transition.get(name, []))
        for group in source_groups:
            for source in group:
                source_id = source.get("id")
                row = by_country_id.get((country, f"{country}-reg-{source_id}"))
                if row is None:
                    errors.append(f"{country}: deadline source id {source_id} has no registry mapping")
                    continue
                if not source.get("url") or regulatory_sources.canonical_url(source["url"]) != regulatory_sources.canonical_url(row["url"]):
                    errors.append(f"{country}: deadline source URL differs from registry for id {source_id}")
    return errors


def _source_categories(registry, baseline, current):
    ids_by_url = {}
    for source in registry["sources"]:
        ids_by_url.setdefault(source["url"], []).append(source["id"])
    categories = {key: [] for key in ("visible_changes", "technical_changes", "indeterminate_changes", "returned", "unavailable", "manual_review")}
    for change in regulatory_sources.compare_results(baseline, current):
        item = {"url": change["url"], "ids": sorted(ids_by_url.get(change["url"], [])), "message": change["detail"]}
        target = {"recovered": "returned", "visible-change": "visible_changes",
                  "technical-change": "technical_changes", "unclassified-change": "indeterminate_changes"}.get(change["kind"])
        if target is None:
            raise DailyCheckError(f"unknown compare_results change kind: {change.get('kind')}")
        categories[target].append(item)
    for url, result in current.items():
        if result.get("status") in {"unavailable", "manual_review"}:
            item = {"url": url, "ids": sorted(ids_by_url.get(url, [])), "message": result.get("detail", result["status"])}
            categories[result["status"]].append(item)
    for items in categories.values():
        items.sort(key=lambda item: item["url"])
    return categories


def _scope_registry(registry, countries):
    """Keep every source shared with a requested country, including EU sources."""
    selected = set(countries)
    return {"version": registry["version"],
            "sources": [row for row in registry["sources"]
                        if selected.intersection(row["countries"])]}


def build_report(as_of, days=90, baseline_path=None, diagnostic_path=None,
                 timeout=5, total_seconds=60, max_urls=150, registry=None,
                 workflow_model=None, source_results=None, deadline_report=None,
                 baseline_explicit=False, release_only=False):
    """Build the report; dependency arguments allow deterministic offline tests."""
    if not isinstance(as_of, date):
        raise DailyCheckError("as_of must be a date")
    if isinstance(days, bool) or not isinstance(days, int) or days < 0:
        raise DailyCheckError("days must be a non-negative integer")
    if not (0 < timeout <= 30 and 0 < total_seconds <= 300 and 0 < max_urls <= 1000):
        raise DailyCheckError("limits must be timeout 0..30s, total-seconds 0..300s, max-urls 0..1000")
    registry = registry if registry is not None else regulatory_sources._load(regulatory_sources.REGISTRY)
    workflow_model = workflow_model if workflow_model is not None else regulatory_sources._workflow_model()
    errors = regulatory_sources.validate_catalog(registry, workflow_model)
    if errors:
        raise DailyCheckError("registry/profile validation failed: " + "; ".join(errors))
    full_urls = {row["url"] for row in registry["sources"]}
    local_path = Path(baseline_path).expanduser() if baseline_path is not None else DEFAULT_LOCAL_BASELINE
    diagnostic_path = Path(diagnostic_path) if diagnostic_path is not None else DEFAULT_DIAGNOSTIC
    if local_path.is_file():
        baseline = regulatory_sources._load(local_path)
        if not isinstance(baseline, dict):
            raise DailyCheckError("baseline must be a JSON object")
        baseline_kind = "static_diagnostic" if baseline.get("status") == "diagnostic_unapproved" else "local"
        baseline_status = "diagnostic_unapproved" if baseline_kind == "static_diagnostic" else "local_snapshot_present"
        snapshot_date = baseline.get("snapshot_date")
        if snapshot_date is None and isinstance(baseline.get("created_utc"), str):
            snapshot_date = baseline["created_utc"][:10]
    else:
        if baseline_explicit:
            raise DailyCheckError(f"explicit local baseline does not exist: {local_path}")
        if not diagnostic_path.is_file():
            raise DailyCheckError(f"no local or diagnostic baseline; expected {diagnostic_path}")
        baseline = regulatory_sources._load(diagnostic_path)
        if not isinstance(baseline, dict):
            raise DailyCheckError("diagnostic baseline must be a JSON object")
        if baseline.get("status") != "diagnostic_unapproved":
            raise DailyCheckError("repository diagnostic baseline is not explicitly marked unapproved")
        baseline_kind = "static_diagnostic"
        baseline_status = "diagnostic_unapproved"
        snapshot_date = baseline.get("snapshot_date")
    # Validate the repository's complete catalog and its complete comparison
    # point first. Release filtering must not hide a malformed RU row or URL.
    baseline_errors = regulatory_sources.validate_baseline(baseline, full_urls)
    if baseline_errors:
        raise DailyCheckError("baseline/registry mismatch: " + "; ".join(baseline_errors))
    try:
        if not isinstance(snapshot_date, str) or date.fromisoformat(snapshot_date).isoformat() != snapshot_date:
            raise ValueError
    except (ValueError, OverflowError):
        raise DailyCheckError("baseline has no valid snapshot_date")

    if deadline_report is None:
        country_data = regulatory_deadlines.load_country_data(APP / "share" / "configurations")
        deadline_report = regulatory_deadlines.build_report(country_data, as_of, days)
    coverage = deadline_report.get("coverage", [])
    if {row.get("country") for row in coverage} != set(regulatory_deadlines.COUNTRIES) or len(coverage) != len(regulatory_deadlines.COUNTRIES):
        raise DailyCheckError("deadline coverage does not contain exactly six countries")
    for row in coverage:
        expected_payroll = row["country"] in regulatory_deadlines.PAYROLL_COUNTRIES
        if row.get("payroll_deadlines_checked") is not expected_payroll:
            raise DailyCheckError(f"deadline payroll coverage is inconsistent for {row['country']}")
    if deadline_report.get("as_of") != as_of.isoformat() or deadline_report.get("days") != days:
        raise DailyCheckError("deadline report date/window differs from requested date/window")
    deadline_source_errors = _deadline_source_errors(deadline_report, registry)
    if deadline_source_errors:
        raise DailyCheckError("deadline/source registry mismatch: " + "; ".join(deadline_source_errors))
    transition_states = {}
    for event in deadline_report.get("events", []):
        transition = event.get("transition")
        if transition:
            transition_states[event["country"]] = transition.get("classification", "unknown")
    expected_transition_countries = set()
    horizon = as_of.toordinal() + days
    for country, profile in workflow_model.get("countries", {}).items():
        for workflow in profile.get("workflow_reviews", []):
            if workflow.get("code") not in regulatory_deadlines.VAT_LEGACY_TRANSITIONS:
                continue
            start_raw, end_raw = workflow.get("valid_from"), workflow.get("reviewed_through")
            if not start_raw or not end_raw:
                continue
            try:
                starts = date.fromisoformat(start_raw)
                ends = date.fromisoformat(end_raw)
            except (TypeError, ValueError):
                continue
            if starts <= as_of and ends.toordinal() <= horizon:
                expected_transition_countries.add(country)
    if set(transition_states) != expected_transition_countries:
        raise DailyCheckError("VAT successor transition coverage differs from profile data: expected " +
                              ", ".join(sorted(expected_transition_countries)) + "; got " +
                              ", ".join(sorted(transition_states)))
    transition_issues = []
    for event in deadline_report.get("events", []):
        transition = event.get("transition")
        if transition and (transition.get("classification") != "scoped_2027_successor" or transition.get("issues")):
            transition_issues.append({"country": event["country"], "code": event["code"],
                                      "classification": transition.get("classification", "unknown"),
                                      "issues": transition.get("issues", []),
                                      "missing_successor_codes": transition.get("missing_successor_codes", [])})

    country_scope = RELEASE_COUNTRIES if release_only else tuple(regulatory_sources.COUNTRIES)
    scan_registry = _scope_registry(registry, country_scope) if release_only else registry
    urls = {row["url"] for row in scan_registry["sources"]}
    scan_baseline = baseline
    if release_only:
        scan_baseline = dict(baseline)
        scan_baseline["sources"] = {url: baseline["sources"][url] for url in urls}

    if source_results is None:
        source_results = regulatory_sources.collect(scan_registry, timeout, total_seconds, max_urls)
    if set(source_results) != urls:
        raise DailyCheckError(f"source scan incomplete: got {len(source_results)} of {len(urls)} registry URLs")
    allowed_statuses = {"available", "unavailable", "manual_review"}
    for url, result in source_results.items():
        if not isinstance(result, dict) or result.get("status") not in allowed_statuses:
            raise DailyCheckError(f"source scan has unknown status for {url}")
        if result["status"] == "available":
            if not isinstance(result.get("sha256"), str) or not re.fullmatch(r"[a-f0-9]{64}", result["sha256"]):
                raise DailyCheckError(f"available source has no valid SHA-256 for {url}")
            if result.get("http_status") is not None and result["http_status"] != 200:
                raise DailyCheckError(f"available source is not HTTP 200 for {url}")
    categories = _source_categories(scan_registry, scan_baseline, source_results)
    counts = {key: len(rows) for key, rows in categories.items()}
    scoped_events = [event for event in deadline_report.get("events", [])
                     if event.get("country") in country_scope]
    scoped_coverage = [row for row in coverage if row.get("country") in country_scope]
    scoped_transition_states = {country: state for country, state in transition_states.items()
                                if country in country_scope}
    scoped_transition_issues = [issue for issue in transition_issues
                                if issue.get("country") in country_scope]
    deadline_states = Counter(event.get("state", "unknown") for event in scoped_events)
    review_needed = bool(any(counts.values()) or scoped_events or scoped_transition_issues or
                         baseline_status == "diagnostic_unapproved")
    incomplete = bool(counts["unavailable"] or counts["manual_review"] or scoped_transition_issues)
    topics_by_country = {
        country: sorted({topic for row in scan_registry["sources"]
                         if country in row["countries"] for topic in row["topics"]})
        for country in country_scope
    }
    exit_code = 2 if incomplete else (1 if review_needed else 0)
    return {
        "as_of": as_of.isoformat(),
        "window_days": days,
        "status": "incomplete" if incomplete else ("review_required" if review_needed else "clear"),
        "exit_code": exit_code,
        "registry": {"valid": True, "scope": "release-only" if release_only else "full",
                     "country_profiles": list(country_scope),
                     "full_catalog_country_profiles": list(regulatory_sources.COUNTRIES),
                     "source_records": len(scan_registry["sources"]), "unique_urls": len(urls),
                     "full_catalog_source_records": len(registry["sources"]),
                     "full_catalog_unique_urls": len(full_urls),
                     "topics_by_country": topics_by_country},
        "baseline": {"kind": baseline_kind, "status": baseline_status,
                     "snapshot_date": snapshot_date, "validated_unique_urls": len(full_urls),
                     "comparison_unique_urls": len(urls)},
        "source_counts": counts,
        "sources": categories,
        "deadlines": {"count": len(scoped_events),
                      "states": dict(sorted(deadline_states.items())),
                      "transition_states": dict(sorted(scoped_transition_states.items())),
                      "transition_issues": scoped_transition_issues,
                      "payroll_scope": ("Release-only scope covers DE/GB/IE/MT and excludes RU/NZ; configured payroll validity-date checks cover DE only. No payroll calculation is claimed for GB/IE/MT."
                                        if release_only else "Configured payroll validity-date checks cover RU/DE only; no payroll calculation is claimed for GB/IE/NZ/MT."),
                      "coverage": scoped_coverage, "events": scoped_events,
                      "notice": deadline_report.get("notice", "")},
        "notice": "Source changes are review signals; deadline rows are configured dates, not legal conclusions or release certification.",
    }


def render_text(report):
    registry = report["registry"]
    if registry.get("scope") == "release-only":
        registry_summary = (f"Registry: {registry['source_records']} release-scoped records / {registry['unique_urls']} unique URLs; "
                            f"full catalog and baseline validated ({registry['full_catalog_source_records']} records / "
                            f"{registry['full_catalog_unique_urls']} URLs).")
    else:
        registry_summary = (f"Registry: {registry['source_records']} scoped records / {registry['unique_urls']} unique URLs; "
                            "six profiles and topics validated.")
    lines = [f"Ledger regulatory daily review — {report['as_of']} (window {report['window_days']} days)",
             registry_summary,
             f"Baseline: {report['baseline']['kind']} ({report['baseline']['status']}, {report['baseline']['snapshot_date']})."]
    labels = (("visible_changes", "Visible text/link changes"), ("technical_changes", "Likely markup-only changes"),
              ("indeterminate_changes", "Raw changes without semantic comparison"), ("returned", "Returned sources"),
              ("unavailable", "Unavailable sources"), ("manual_review", "Manual review required"))
    for key, label in labels:
        items = report["sources"][key]
        lines.append(f"{label}: {len(items)}")
        for item in items:
            lines.append(f"  {item['url']} [{', '.join(item['ids'])}] — {item['message']}")
    lines.append(f"Deadline rows: {report['deadlines']['count']} ({report['deadlines']['states']})")
    lines.append(report["deadlines"]["payroll_scope"])
    for event in report["deadlines"]["events"]:
        lines.append(f"  {event['country'].upper()} {event['state']}: {event['code']} through {event['ends_on']} ({event['days_remaining']} days)")
        transition = event.get("transition")
        if transition:
            lines.append(f"    2027 successor state: {transition.get('classification', 'unknown')} — {transition.get('summary', '')}")
            lines.append(f"    Limits: {transition.get('limits', '')}")
            for group, title in (("successors", "Successor"), ("related_reviews", "Related review")):
                for successor in transition.get(group, []):
                    lines.append(f"    {title} {successor.get('code', '')}: {successor.get('window_start')} through {successor.get('reviewed_through')} — {successor.get('scope', '')}")
            if transition.get("issues"):
                lines.append("    Transition issues: " + ", ".join(transition["issues"]))
    for row in report["deadlines"]["coverage"]:
        lines.append(f"  {row['country'].upper()} coverage: payroll={row['payroll_rows_in_window']}, workflow review={row['workflow_review_rows_in_window']}")
    lines += [report["notice"], f"Result: {report['status']} (exit {report['exit_code']})."]
    return "\n".join(lines) + "\n"


def sanitize_snapshot(snapshot, registry, snapshot_date):
    """Return a metadata-only diagnostic baseline, never an approved baseline."""
    if not isinstance(snapshot, dict):
        raise DailyCheckError("input snapshot must be a JSON object")
    try:
        if not isinstance(snapshot_date, str) or date.fromisoformat(snapshot_date).isoformat() != snapshot_date:
            raise ValueError
    except (ValueError, OverflowError):
        raise DailyCheckError("snapshot date must be YYYY-MM-DD")
    urls = {row["url"] for row in registry["sources"]}
    errors = regulatory_sources.validate_baseline(snapshot, urls)
    if errors:
        raise DailyCheckError("snapshot/registry mismatch: " + "; ".join(errors))
    cleaned = {}
    for url, row in sorted(snapshot["sources"].items()):
        cleaned[url] = {key: row[key] for key in ("status", "http_status", "sha256", "html_semantic_sha256")
                        if key in row and row[key] is not None}
    return {"version": 2, "snapshot_date": snapshot_date,
            "status": "diagnostic_unapproved", "sources": cleaned}


def write_diagnostic_snapshot(input_path, output_path, snapshot_date, replace=False):
    input_path, output_path = Path(input_path).expanduser().resolve(), Path(output_path).expanduser().resolve()
    if input_path == output_path:
        raise DailyCheckError("input and output snapshot paths must differ")
    registry = regulatory_sources._load(regulatory_sources.REGISTRY)
    model = regulatory_sources._workflow_model()
    errors = regulatory_sources.validate_catalog(registry, model)
    if errors:
        raise DailyCheckError("registry/profile validation failed: " + "; ".join(errors))
    snapshot = regulatory_sources._load(input_path)
    cleaned = sanitize_snapshot(snapshot, registry, snapshot_date)
    if output_path.exists() and not replace:
        raise DailyCheckError(f"output exists: {output_path} (use --replace only after review)")
    output_path.parent.mkdir(parents=True, exist_ok=True)
    temp = output_path.with_name(output_path.name + ".tmp")
    temp.write_text(json.dumps(cleaned, ensure_ascii=False, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    temp.replace(output_path)
    return cleaned


def sanitize_main(argv):
    parser = argparse.ArgumentParser(description="Create a metadata-only, explicitly unapproved diagnostic baseline.")
    parser.add_argument("--input", type=Path, required=True, help="local regulatory_sources snapshot v1 or v2")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--snapshot-date", required=True, help="observation date, YYYY-MM-DD; time is discarded")
    parser.add_argument("--replace", action="store_true", help="replace output only after review")
    args = parser.parse_args(argv)
    try:
        result = write_diagnostic_snapshot(args.input, args.output, args.snapshot_date, args.replace)
    except (ValueError, OSError, json.JSONDecodeError) as exc:
        print("ERROR: " + str(exc), file=sys.stderr)
        return 3
    print(f"Wrote explicitly unapproved diagnostic baseline with {len(result['sources'])} public registry URLs: {args.output}")
    return 0


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    if argv and argv[0] == "sanitize-snapshot":
        return sanitize_main(argv[1:])
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--as-of", required=True, help="fixed report date, YYYY-MM-DD")
    parser.add_argument("--days", type=int, default=90, help="deadline look-ahead window")
    parser.add_argument("--baseline", type=Path,
                        help="existing local baseline; if omitted and the default file is absent, use the unapproved repository diagnostic baseline")
    parser.add_argument("--diagnostic-baseline", type=Path, default=DEFAULT_DIAGNOSTIC, help=argparse.SUPPRESS)
    parser.add_argument("--timeout", type=float, default=5)
    parser.add_argument("--total-seconds", type=float, default=60)
    parser.add_argument("--max-urls", type=int, default=150)
    parser.add_argument("--release-only", action="store_true",
                        help="scan release profiles DE/GB/IE/MT only; validate the full six-country catalog and baseline first")
    parser.add_argument("--json", action="store_true", help="emit machine-readable JSON")
    args = parser.parse_args(argv)
    try:
        as_of = regulatory_deadlines.parse_as_of(args.as_of)
        report = build_report(as_of, args.days, args.baseline, args.diagnostic_baseline,
                              args.timeout, args.total_seconds, args.max_urls,
                              baseline_explicit=args.baseline is not None,
                              release_only=args.release_only)
    except (ValueError, OSError, TimeoutError) as exc:
        error = {"status": "error", "exit_code": 3, "error": str(exc)}
        print(json.dumps(error, ensure_ascii=False, indent=2, sort_keys=True) if args.json else "ERROR: " + str(exc), file=sys.stderr)
        return 3
    print(json.dumps(report, ensure_ascii=False, indent=2, sort_keys=True) if args.json else render_text(report))
    return report["exit_code"]


if __name__ == "__main__":
    raise SystemExit(main())
