"""Offline unit coverage for the regulatory source registry tooling."""
import importlib.util
import unittest
import tempfile
from unittest import mock
from pathlib import Path

TOOL = Path(__file__).resolve().parents[1] / "tools" / "regulatory_sources.py"
spec = importlib.util.spec_from_file_location("regulatory_sources", TOOL)
reg = importlib.util.module_from_spec(spec)
spec.loader.exec_module(reg)

HOSTS = {"ru":"minfin.gov.ru", "de":"gesetze-im-internet.de", "gb":"gov.uk", "ie":"revenue.ie", "nz":"ird.govt.nz", "mt":"mtca.gov.mt"}


def fixture():
    rows = []
    countries = {}
    for country in reg.COUNTRIES:
        url = f"https://{HOSTS[country]}/regulation/1"
        rows.append({"id": f"{country}-reg-1", "countries": [country], "authority": country.upper(), "topics": sorted(reg.TOPICS), "title": f"Source {country}", "url": url, "watch": f"Check {country} publication and effective date."})
        countries[country] = {"regulations": [{"id": 1, "url": url}]}
    return {"version": 1, "sources": rows}, {"countries": countries}


class RegulatorySourcesTests(unittest.TestCase):
    def test_six_country_traceability_and_render(self):
        doc, model = fixture()
        self.assertEqual([], reg.validate_catalog(doc, model))
        output = reg.render(doc)
        self.assertIn("ru-reg-1", output)
        self.assertIn("mt-reg-1", output)
        self.assertIn("Source de", output)

    def test_duplicate_url_is_retained_and_rendered_once_per_country(self):
        doc, model = fixture()
        twin = dict(doc["sources"][0], id="ru-reg-2", title="Additional source note")
        doc["sources"].append(twin)
        model["countries"]["ru"]["regulations"].append({"id": 2, "url": twin["url"]})
        self.assertEqual([], reg.validate_catalog(doc, model))
        output = reg.render(doc)
        self.assertEqual(1, output.count("https://minfin.gov.ru/regulation/1"))
        self.assertIn("ru-reg-1, ru-reg-2", output)

    def test_http_config_pointer_matches_https_registry_only(self):
        self.assertEqual(reg.canonical_url("http://publication.pravo.gov.ru/"), reg.canonical_url("https://publication.pravo.gov.ru/"))
        self.assertNotEqual(reg.canonical_url("https://example.test/x"), reg.canonical_url("https://example.test/x/"))

    def test_missing_country_topic_fails(self):
        doc, _ = fixture()
        doc["sources"][0]["topics"].remove("accounting")
        self.assertTrue(any("ru: missing topic coverage: accounting" in e for e in reg.validate_catalog(doc)))

    def test_missing_regulation_mapping_fails(self):
        doc, model = fixture()
        doc["sources"] = [r for r in doc["sources"] if r["id"] != "ie-reg-1"]
        self.assertTrue(any("missing registry mapping for ie regulation 1" in e for e in reg.validate_catalog(doc, model)))

    def test_unofficial_http_url_fails(self):
        doc, model = fixture()
        doc["sources"][0]["url"] = "http://example.org/law"
        self.assertTrue(any("must be HTTPS" in e or "not allowlisted" in e for e in reg.validate_catalog(doc, model)))

    def test_duplicate_ids_and_bad_topic_fail(self):
        doc, model = fixture()
        duplicate = dict(doc["sources"][0], topics=["not-a-topic"])
        doc["sources"].append(duplicate)
        errors = reg.validate_catalog(doc, model)
        self.assertTrue(any("duplicate source id" in e for e in errors))
        self.assertTrue(any("invalid or empty topics" in e for e in errors))

    def test_baseline_requires_exact_current_url_set_and_valid_hash(self):
        doc, _ = fixture()
        urls = {row["url"] for row in doc["sources"]}
        baseline = {"version": 1, "sources": {u: {"status":"available", "sha256":"a"*64} for u in urls}}
        self.assertEqual([], reg.validate_baseline(baseline, urls))
        broken = dict(baseline, sources=dict(baseline["sources"]))
        broken["sources"].pop(next(iter(urls)))
        self.assertTrue(reg.validate_baseline(broken, urls))

    def test_fetch_distinguishes_body_empty_accepted_forbidden_and_timeout(self):
        class Response:
            status = 200
            headers = {"Content-Type":"text/html"}
            def __init__(self, body): self.body = body
            def __enter__(self): return self
            def __exit__(self, *args): return False
            def read(self, limit): return self.body
        opener = mock.Mock()
        opener.open.return_value = Response(b"official content")
        with mock.patch.object(reg.urllib.request, "build_opener", return_value=opener):
            good = reg.fetch("https://gov.uk/a", 1)
        self.assertEqual("available", good["status"])
        self.assertEqual(64, len(good["sha256"]))

        for status, body, expected in ((202, b"", "manual_review"), (403, b"", "unavailable")):
            response = Response(body)
            response.status = status
            opener.open.return_value = response
            with mock.patch.object(reg.urllib.request, "build_opener", return_value=opener):
                result = reg.fetch("https://gov.uk/a", 1)
            self.assertEqual(expected, result["status"])

        with mock.patch.object(reg.urllib.request, "build_opener", side_effect=TimeoutError("late")):
            result = reg.fetch("https://gov.uk/a", 1)
        self.assertEqual("unavailable", result["status"])

    def test_redirect_is_blocked_without_persisting_location(self):
        error = reg.urllib.error.HTTPError("https://gov.uk/a", 301, "Moved", {"Location":"https://evil.example/?token=private"}, None)
        opener = mock.Mock()
        opener.open.side_effect = error
        with mock.patch.object(reg.urllib.request, "build_opener", return_value=opener):
            result = reg.fetch("https://gov.uk/a", 1)
        self.assertEqual("manual_review", result["status"])
        self.assertNotIn("evil.example", str(result))
        self.assertNotIn("private", str(result))

    def test_monitor_reports_changed_body_and_recovery_for_review(self):
        baseline = {"sources": {
            "https://gov.uk/a": {"status":"available", "sha256":"a"*64},
            "https://gov.uk/b": {"status":"unavailable"},
            "https://gov.uk/c": {"status":"manual_review"},
        }}
        current = {
            "https://gov.uk/a": {"status":"available", "sha256":"b"*64},
            "https://gov.uk/b": {"status":"available", "sha256":"c"*64},
            "https://gov.uk/c": {"status":"unavailable"},
        }
        changed = reg.compare_results(baseline, current)
        self.assertIn("https://gov.uk/a", changed)
        self.assertTrue(any("https://gov.uk/b (availability recovered" in item for item in changed))
        self.assertFalse(any("https://gov.uk/c" in item for item in changed))

    def test_baseline_replace_is_atomic_and_refuses_unrequested_overwrite(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "baseline.json"
            result = {"https://gov.uk/a":{"status":"available", "http_status":200, "sha256":"a"*64, "detail":"HTTP 200"}}
            reg._write_snapshot(path, result)
            first = path.read_text()
            with self.assertRaises(ValueError):
                reg._write_snapshot(path, result)
            self.assertEqual(first, path.read_text())
            changed = {"https://gov.uk/a":{"status":"unavailable", "detail":"timeout"}}
            reg._write_snapshot(path, changed, replace=True)
            self.assertIn("unavailable", path.read_text())
            self.assertFalse(path.with_name(path.name + ".tmp").exists())


if __name__ == "__main__":
    unittest.main()
