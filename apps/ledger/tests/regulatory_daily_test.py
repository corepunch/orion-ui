"""Offline unit coverage for the unified regulatory daily report."""
import importlib.util
import json
from datetime import date
from pathlib import Path
import tempfile
import unittest
from unittest import mock

TOOL = Path(__file__).resolve().parents[1] / "tools" / "regulatory_daily.py"
spec = importlib.util.spec_from_file_location("regulatory_daily", TOOL)
daily = importlib.util.module_from_spec(spec)
spec.loader.exec_module(daily)
sources = daily.regulatory_sources
deadlines = daily.regulatory_deadlines
HOSTS = {"ru":"minfin.gov.ru", "de":"gesetze-im-internet.de", "gb":"gov.uk", "ie":"revenue.ie", "nz":"ird.govt.nz", "mt":"mtca.gov.mt"}


def fixtures():
    rows, countries = [], {}
    for country in sources.COUNTRIES:
        url = f"https://{HOSTS[country]}/regulation/1"
        rows.append({"id":f"{country}-reg-1", "countries":[country], "authority":country.upper(), "topics":sorted(sources.TOPICS), "title":f"Source {country}", "url":url, "watch":"Check effective dates and current forms."})
        countries[country] = {"regulations":[{"id":1,"url":url}], "workflow_reviews":[]}
    registry = {"version":1,"sources":rows}
    model = {"countries":countries}
    baseline = {"version":2,"snapshot_date":"2026-12-26","sources":{r["url"]:{"status":"available","http_status":200,"sha256":"a"*64,"html_semantic_sha256":"c"*64} for r in rows}}
    current = {r["url"]:{"status":"available","http_status":200,"sha256":"a"*64,"html_semantic_sha256":"c"*64} for r in rows}
    coverage = [{"country":c,"payroll_deadlines_checked":c in deadlines.PAYROLL_COUNTRIES,"payroll_rows_in_window":0,"workflow_reviews_checked":c not in deadlines.PAYROLL_COUNTRIES,"workflow_review_rows_in_window":0} for c in deadlines.COUNTRIES]
    due = {"as_of":"2027-01-01","days":90,"events":[],"coverage":coverage,"notice":"configured dates only"}
    return registry, model, baseline, current, due


def save(folder, value):
    path = Path(folder) / "baseline.json"
    path.write_text(json.dumps(value), encoding="utf-8")
    return path


class RegulatoryDailyTests(unittest.TestCase):
    def test_release_only_uses_real_scope_urls_and_filters_excluded_deadlines(self):
        registry = sources._load(sources.REGISTRY)
        baseline = sources._load(daily.DEFAULT_DIAGNOSTIC)
        release_countries = set(daily.RELEASE_COUNTRIES)
        all_urls = {row["url"] for row in registry["sources"]}
        release_urls = {row["url"] for row in registry["sources"]
                        if release_countries.intersection(row["countries"])}
        excluded_urls = all_urls - release_urls
        nz_only_urls = {row["url"] for row in registry["sources"]
                        if "nz" in row["countries"] and not release_countries.intersection(row["countries"])}
        shared_release_urls = {row["url"] for row in registry["sources"]
                               if len(row["countries"]) > 1 and
                               release_countries.intersection(row["countries"])}
        self.assertEqual(150, len(all_urls))
        self.assertEqual({"de", "gb", "ie", "mt"}, release_countries)
        self.assertTrue(shared_release_urls)
        self.assertTrue(shared_release_urls <= release_urls)

        requests = []

        def fake_collect(scan_registry, timeout, total_seconds, max_urls):
            requested = {row["url"] for row in scan_registry["sources"]}
            requests.append(requested)
            return {url: dict(baseline["sources"][url]) for url in requested}

        with mock.patch.object(daily.regulatory_sources, "collect", side_effect=fake_collect):
            full = daily.build_report(date(2026, 12, 26), 90)
            release = daily.build_report(date(2026, 12, 26), 90, release_only=True)

        self.assertEqual(all_urls, requests[0])
        self.assertEqual(release_urls, requests[1])
        self.assertEqual(116, len(requests[1]))
        self.assertTrue(requests[1].isdisjoint(excluded_urls))
        self.assertTrue(requests[1].isdisjoint(nz_only_urls))
        self.assertTrue(shared_release_urls <= requests[1])
        self.assertEqual(18, full["deadlines"]["count"])
        self.assertEqual(14, release["deadlines"]["count"])
        self.assertEqual({"ru", "de", "gb", "ie", "nz", "mt"},
                         {row["country"] for row in full["deadlines"]["coverage"]})
        self.assertEqual(release_countries,
                         {row["country"] for row in release["deadlines"]["coverage"]})
        self.assertTrue(all(row.get("country") in release_countries for row in release["deadlines"]["events"]))
        self.assertEqual(150, release["baseline"]["validated_unique_urls"])
        self.assertEqual(116, release["baseline"]["comparison_unique_urls"])
        self.assertEqual("release-only", release["registry"]["scope"])
        self.assertEqual(6, len(release["registry"]["full_catalog_country_profiles"]))

    def test_release_only_validates_full_baseline_before_any_source_scan(self):
        registry = sources._load(sources.REGISTRY)
        model = sources._workflow_model()
        baseline = sources._load(daily.DEFAULT_DIAGNOSTIC)
        all_urls = {row["url"] for row in registry["sources"]}
        release_urls = {row["url"] for row in registry["sources"]
                        if set(daily.RELEASE_COUNTRIES).intersection(row["countries"])}
        baseline["sources"].pop(next(iter(all_urls - release_urls)))
        with tempfile.TemporaryDirectory() as folder:
            path = save(folder, baseline)
            with mock.patch.object(daily.regulatory_sources, "collect") as collect:
                with self.assertRaisesRegex(daily.DailyCheckError, "baseline/registry mismatch"):
                    daily.build_report(date(2026, 12, 26), 90, baseline_path=path,
                                       baseline_explicit=True, release_only=True,
                                       registry=registry, workflow_model=model)
                collect.assert_not_called()

        invalid_registry = sources._load(sources.REGISTRY)
        ru_only_row = next(row for row in invalid_registry["sources"]
                           if row["countries"] == ["ru"])
        ru_only_row["url"] = "http://invalid.example/russian-only"
        with mock.patch.object(daily.regulatory_sources, "collect") as collect:
            with self.assertRaisesRegex(daily.DailyCheckError, "registry/profile validation failed"):
                daily.build_report(date(2026, 12, 26), 90, release_only=True,
                                   registry=invalid_registry, workflow_model=model)
            collect.assert_not_called()

    def test_categories_six_countries_and_all_deadline_rows(self):
        registry, model, baseline, current, due = fixtures()
        urls = [row["url"] for row in registry["sources"]]
        baseline["sources"][urls[1]]["status"] = "unavailable"
        current[urls[0]]["sha256"] = "b"*64
        current[urls[0]]["html_semantic_sha256"] = "d"*64
        current[urls[2]]["sha256"] = "c"*64
        current[urls[2]]["html_semantic_sha256"] = "c"*64
        current[urls[1]]["sha256"] = "d"*64
        current[urls[3]]["status"] = "unavailable"
        current[urls[4]]["status"] = "manual_review"
        due["events"] = [{"country":"ru","kind":"payroll_rule_validity","state":"within_window","code":f"rule-{i}","ends_on":"2027-03-01","days_remaining":59} for i in range(18)]
        with tempfile.TemporaryDirectory() as folder:
            path = save(folder, baseline)
            report = daily.build_report(date(2027,1,1), 90, registry=registry, workflow_model=model,
                                        source_results=current, deadline_report=due, baseline_path=path)
        self.assertEqual(6, len(report["registry"]["country_profiles"]))
        self.assertEqual(18, report["deadlines"]["count"])
        self.assertEqual(1, report["source_counts"]["visible_changes"])
        self.assertEqual(1, report["source_counts"]["technical_changes"])
        self.assertEqual(1, report["source_counts"]["returned"])
        self.assertEqual(1, report["source_counts"]["unavailable"])
        self.assertEqual(1, report["source_counts"]["manual_review"])
        self.assertEqual(2, report["exit_code"])

    def test_static_diagnostic_fallback_is_unapproved_and_nonzero(self):
        registry, model, baseline, current, due = fixtures()
        baseline["status"] = "diagnostic_unapproved"
        with tempfile.TemporaryDirectory() as folder:
            diagnostic = save(folder, baseline)
            report = daily.build_report(date(2027,1,1), 90, baseline_path=Path(folder)/"not-created.json",
                                        diagnostic_path=diagnostic, registry=registry, workflow_model=model,
                                        source_results=current, deadline_report=due, baseline_explicit=False)
        self.assertEqual("static_diagnostic", report["baseline"]["kind"])
        self.assertEqual("diagnostic_unapproved", report["baseline"]["status"])
        self.assertEqual(1, report["exit_code"])

    def test_explicit_missing_baseline_does_not_fall_back(self):
        registry, model, baseline, current, due = fixtures()
        with self.assertRaisesRegex(daily.DailyCheckError, "explicit local baseline does not exist"):
            daily.build_report(date(2027,1,1), baseline_path=Path("/absent"), baseline_explicit=True,
                               registry=registry, workflow_model=model, source_results=current, deadline_report=due)

    def test_v1_and_v2_local_snapshots_with_created_utc_are_supported(self):
        registry, model, baseline, current, due = fixtures()
        with tempfile.TemporaryDirectory() as folder:
            for version in (1, 2):
                local = dict(baseline, version=version, created_utc="2026-12-26T15:58:20+00:00")
                local.pop("snapshot_date", None)
                if version == 1:
                    local["sources"] = {url:{k:v for k,v in row.items() if k != "html_semantic_sha256"} for url,row in baseline["sources"].items()}
                path = Path(folder) / f"v{version}.json"
                path.write_text(json.dumps(local), encoding="utf-8")
                report = daily.build_report(date(2027,1,1), baseline_path=path, registry=registry,
                                            workflow_model=model, source_results=current, deadline_report=due)
                self.assertEqual("2026-12-26", report["baseline"]["snapshot_date"])
                self.assertEqual("local_snapshot_present", report["baseline"]["status"])

    def test_invalid_baseline_json_shapes_return_report_errors(self):
        registry, model, baseline, current, due = fixtures()
        with tempfile.TemporaryDirectory() as folder:
            for bad in ([], None, "text"):
                path = save(folder, bad)
                with self.assertRaisesRegex(daily.DailyCheckError, "baseline must be a JSON object"):
                    daily.build_report(date(2027,1,1), registry=registry, workflow_model=model,
                                       source_results=current, deadline_report=due, baseline_path=path)

    def test_unknown_status_invalid_available_hash_or_http_and_limits_fail_closed(self):
        registry, model, baseline, current, due = fixtures()
        with tempfile.TemporaryDirectory() as folder:
            path = save(folder, baseline)
            url = next(iter(current))
            for patch, message in (({"status":"unknown"}, "unknown status"),
                                   ({"status":"available","sha256":"bad"}, "valid SHA-256"),
                                   ({"status":"available","http_status":503}, "not HTTP 200")):
                current[url].update(patch)
                with self.assertRaisesRegex(daily.DailyCheckError, message):
                    daily.build_report(date(2027,1,1), registry=registry, workflow_model=model,
                                       source_results=current, deadline_report=due, baseline_path=path)
                current[url].update({"status":"available","http_status":200,"sha256":"a"*64})
            with self.assertRaisesRegex(daily.DailyCheckError, "limits"):
                daily.build_report(date(2027,1,1), timeout=0, registry=registry, workflow_model=model,
                                   source_results=current, deadline_report=due, baseline_path=path)
            due["days"] = 30
            with self.assertRaisesRegex(daily.DailyCheckError, "date/window"):
                daily.build_report(date(2027,1,1), registry=registry, workflow_model=model,
                                   source_results=current, deadline_report=due, baseline_path=path)

    def test_sanitizer_keeps_only_allowed_public_metadata(self):
        registry, model, baseline, current, due = fixtures()
        first_url = next(iter(baseline["sources"]))
        baseline["created_utc"] = "2026-12-26T15:58:20Z"
        baseline["request_headers"] = {"Cookie":"private"}
        baseline["sources"][first_url].update({"detail":"secret body text", "final_url":"https://outside.example/", "body":"private text", "headers":{"Set-Cookie":"secret"}})
        cleaned = daily.sanitize_snapshot(baseline, registry, "2026-12-26")
        self.assertEqual({"version","snapshot_date","status","sources"}, set(cleaned))
        self.assertEqual("diagnostic_unapproved", cleaned["status"])
        self.assertEqual({"status","sha256","html_semantic_sha256","http_status"}, set(cleaned["sources"][first_url]))
        serialized = json.dumps(cleaned)
        for secret in ("private", "outside.example", "Set-Cookie", "created_utc"):
            self.assertNotIn(secret, serialized)

    def test_explicit_diagnostic_input_mismatch_is_rejected(self):
        registry, model, baseline, current, due = fixtures()
        baseline["sources"].pop(next(iter(baseline["sources"])))
        with self.assertRaisesRegex(daily.DailyCheckError, "snapshot/registry mismatch"):
            daily.sanitize_snapshot(baseline, registry, "2026-12-26")

    def test_deadline_source_link_mismatch_fails_closed(self):
        registry, model, baseline, current, due = fixtures()
        due["events"] = [{"country":"ru","kind":"payroll_rule_validity","state":"within_window","code":"rule-1","ends_on":"2027-03-01","days_remaining":59,"sources":[{"type":"regulation","id":1,"url":"https://evil.example/law"}]}]
        with tempfile.TemporaryDirectory() as folder:
            path = save(folder, baseline)
            with self.assertRaisesRegex(daily.DailyCheckError, "deadline/source registry mismatch"):
                daily.build_report(date(2027,1,1), registry=registry, workflow_model=model,
                                   source_results=current, deadline_report=due, baseline_path=path)

    def test_transition_states_and_payroll_scope_appear_in_text_report(self):
        registry, model, baseline, current, due = fixtures()
        for country in ("gb", "ie", "nz", "mt"):
            model["countries"][country]["workflow_reviews"] = [{"code":f"{country}_legacy_2026","valid_from":"2026-01-01","reviewed_through":"2026-12-31"}]
            due["events"].append({"country":country,"kind":"vat_workflow_review","state":"review_overdue","code":f"{country}_legacy_2026","ends_on":"2026-12-31","days_remaining":-1,
                                  "transition":{"classification":"scoped_2027_successor","summary":"narrow 2027 successor","limits":"local service only","successors":[{"code":f"{country}_successor_2027","window_start":"2027-01-01","reviewed_through":"2027-12-31","scope":"scoped","sources":[]}],"related_reviews":[],"issues":[],"missing_successor_codes":[]}})
        with tempfile.TemporaryDirectory() as folder:
            path = save(folder, baseline)
            report = daily.build_report(date(2027,1,1), registry=registry, workflow_model=model,
                                        source_results=current, deadline_report=due, baseline_path=path)
        text = daily.render_text(report)
        for country in ("gb", "ie", "nz", "mt"):
            self.assertIn(f"{country}_successor_2027", text)
        self.assertIn("payroll validity-date checks cover RU/DE only", text)


if __name__ == "__main__":
    unittest.main()
