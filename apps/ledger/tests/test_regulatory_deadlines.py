#!/usr/bin/env python3
"""Fixed-date tests for the offline regulatory deadline report."""
from datetime import date
from pathlib import Path
import shutil
import sys
import unittest

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import regulatory_deadlines as deadlines


def tax(code, start, end):
    return {"id": code, "code": code, "name": code, "valid_from": start, "valid_to": end}


def profile(country):
    return {"payroll_taxes": [], "workflow_reviews": [], "regulations": []}


def data(**changes):
    result = {country: profile(country) for country in deadlines.COUNTRIES}
    for country, value in changes.items():
        result[country] = value
    return result


class RegulatoryDeadlinesTest(unittest.TestCase):
    def test_inclusive_expiry_and_past_end_boundary(self):
        records = data(ru={"payroll_taxes": [tax("ndfl", "2026-01-01", "2026-12-31")],
                           "workflow_reviews": [], "regulations": []})
        today = deadlines.build_report(records, date(2026, 12, 31), 0)
        self.assertEqual(len(today["events"]), 1)
        self.assertEqual(today["events"][0]["days_remaining"], 0)
        self.assertEqual(today["events"][0]["state"], "within_window")
        after = deadlines.build_report(records, date(2027, 1, 1), 0)
        self.assertEqual(after["events"][0]["state"], "past_end")
        self.assertEqual(after["events"][0]["days_remaining"], -1)

    def test_known_replacements_and_explicit_ru_exception(self):
        de_rows = [tax("kv_an", "2026-01-01", "2026-10-04"),
                   tax("kv_an_2025", "2025-01-01", "2025-12-31"),
                   tax("soli", "2026-01-01", "2026-10-04")]
        ru_rows = [tax("contributions_2", "2025-01-01", "2025-12-31"),
                   tax("contributions", "2026-01-01", "2026-10-04"),
                   tax("special_2", "2026-01-01", "2026-10-04")]
        report = deadlines.build_report(data(
            de={"payroll_taxes": de_rows, "workflow_reviews": [], "regulations": []},
            ru={"payroll_taxes": ru_rows, "workflow_reviews": [], "regulations": []}),
            date(2026, 10, 3), 1)
        codes = {(event["country"], event["code"]) for event in report["events"]}
        self.assertEqual(codes, {("de", "kv_an"), ("de", "soli"),
                                 ("ru", "contributions"), ("ru", "special_2")})
        self.assertNotIn(("de", "kv_an_2025"), codes)
        self.assertNotIn(("ru", "contributions_2"), codes)

    def test_workflow_review_window_and_future_window(self):
        gb = profile("gb")
        gb["workflow_reviews"] = [
            {"id": 1, "code": "gb_legacy_2026", "valid_from": "2026-01-01",
             "reviewed_through": "2026-12-31", "reviewed_on": "2026-10-01",
             "scope": "legacy scope", "rate_source_id": 9,
             "form_source_id": 9, "period_source_id": 9},
            {"id": 2, "code": "gb_next", "valid_from": "2027-01-01",
             "reviewed_through": "2027-12-31", "reviewed_on": "2026-10-01",
             "scope": "future scope", "period_source_id": 10},
        ]
        gb["regulations"] = [{"id": 9, "title": "Review basis", "reference": "Act",
                              "url": "https://example.test/act"}]
        report = deadlines.build_report(data(gb=gb), date(2026, 12, 31), 0)
        self.assertEqual([x["code"] for x in report["events"]], ["gb_legacy_2026"])
        source = report["events"][0]["sources"][0]
        self.assertEqual(source["url"], "https://example.test/act")
        self.assertEqual(source["roles"], ["rate_source_id", "form_source_id", "period_source_id"])
        self.assertIn("not statutory validity", report["events"][0]["label"])

    def test_source_roles_are_deduplicated_in_synthetic_records(self):
        gb = profile("gb")
        gb["regulations"] = [{"id": 2, "title": "GB rate", "url": "https://example.test/gb-rate"},
                             {"id": 3, "title": "GB invoice", "url": "https://example.test/gb-form"},
                             {"id": 4, "title": "GB period", "url": "https://example.test/gb-period"}]
        gb["workflow_reviews"] = [{"code": "gb_domestic_b2b_service", "valid_from": "2027-01-01",
                                   "reviewed_through": "2027-12-31", "rate_source_id": 2,
                                   "form_source_id": 3, "period_source_id": 4}]
        de = profile("de")
        de["regulations"] = [{"id": 2, "title": "DE rate", "url": "https://example.test/de-rate"},
                             {"id": 3, "title": "DE invoice", "url": "https://example.test/de-form"},
                             {"id": 17, "title": "DE period", "url": "https://example.test/de-period"}]
        de["workflow_reviews"] = [{"code": "de_b2b_structured_2027", "valid_from": "2027-01-01",
                                   "reviewed_through": "2027-12-31", "rate_source_id": 2,
                                   "form_source_id": 3, "period_source_id": 17}]
        report = deadlines.build_report(data(gb=gb, de=de), date(2027, 12, 31), 0)
        found = {(event["country"], event["code"]): event for event in report["events"]}
        for key in (("gb", "gb_domestic_b2b_service"), ("de", "de_b2b_structured_2027")):
            self.assertIn(key, found)
            self.assertEqual([source["url"] for source in found[key]["sources"]],
                             [f"https://example.test/{key[0]}-rate",
                              f"https://example.test/{key[0]}-form",
                              f"https://example.test/{key[0]}-period"])

    def test_active_country_workflows_resolve_real_regulation_sources(self):
        if not any(shutil.which(name) for name in ("lua5.4", "lua5.5", "lua")):
            self.skipTest("country_data requires Lua 5.4+")
        actual = deadlines.load_country_data(deadlines.APP / "share" / "configurations")
        for country, country_data in actual.items():
            regulations = {str(r["id"]): r for r in country_data.get("regulations", [])}
            for workflow in country_data.get("workflow_reviews", []):
                expected_ids = {str(workflow[key]) for key in
                                ("rate_source_id", "form_source_id", "period_source_id")
                                if workflow.get(key) is not None}
                resolved = deadlines._workflow_sources(workflow, country_data)
                self.assertEqual({str(source["id"]) for source in resolved}, expected_ids,
                                 f"{country}:{workflow.get('code')} source IDs")
                for source in resolved:
                    regulation = regulations[str(source["id"])]
                    self.assertEqual(source["url"], regulation.get("url", ""),
                                     f"{country}:{workflow.get('code')} regulation URL")

    def test_historic_de_row_without_continuous_successor_is_retained(self):
        de = {"payroll_taxes": [tax("lst_2025", "2025-01-01", "2025-12-31")],
              "workflow_reviews": [], "regulations": []}
        report = deadlines.build_report(data(de=de), date(2025, 12, 31), 0)
        self.assertEqual([e["code"] for e in report["events"]], ["lst_2025"])

    def test_ru_contributions_history_is_kept_across_a_gap(self):
        ru = {"payroll_taxes": [tax("contributions_2", "2025-01-01", "2025-12-31"),
                                tax("contributions", "2026-01-02", "2026-12-31")],
              "workflow_reviews": [], "regulations": []}
        report = deadlines.build_report(data(ru=ru), date(2025, 12, 31), 0)
        self.assertEqual([e["code"] for e in report["events"]], ["contributions_2"])

    def test_no_2025_false_positive_or_implied_certificate(self):
        ru = {"payroll_taxes": [tax("ndfl", "2026-01-01", "2026-12-31"),
                                tax("contributions_2", "2025-01-01", "2025-12-31")],
              "workflow_reviews": [], "regulations": []}
        gb = {"payroll_taxes": [], "workflow_reviews": [
            {"id": 1, "code": "gb_legacy_2026", "valid_from": "2026-01-01",
             "reviewed_through": "2026-12-31", "scope": "scope"}], "regulations": []}
        report = deadlines.build_report(data(ru=ru, gb=gb), date(2025, 1, 1), 90)
        self.assertEqual(report["events"], [])
        ru_coverage = next(c for c in report["coverage"] if c["country"] == "ru")
        self.assertIn("do not certify", ru_coverage["note"])

    def test_bad_configured_dates_fail_closed(self):
        ru = {"payroll_taxes": [tax("ndfl", "2026-01-01", "2026-02-31")],
              "workflow_reviews": [], "regulations": []}
        with self.assertRaisesRegex(ValueError, "valid_to"):
            deadlines.build_report(data(ru=ru), date(2026, 1, 1), 90)
        with self.assertRaisesRegex(ValueError, "non-negative"):
            deadlines.build_report(data(), date(2026, 1, 1), -1)
        with self.assertRaisesRegex(ValueError, "supported date range"):
            deadlines.build_report(data(), date(9999, 12, 31), 1)
        with self.assertRaisesRegex(ValueError, "YYYY-MM-DD"):
            deadlines.parse_as_of("20261231")
        with self.assertRaisesRegex(ValueError, "real calendar"):
            deadlines.parse_as_of("2026-02-31")


if __name__ == "__main__":
    unittest.main()
