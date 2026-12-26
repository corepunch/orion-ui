"""Offline unit coverage for the regulatory source registry tooling."""
import importlib.util
import json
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

    def test_new_official_domains_are_scoped_to_their_country(self):
        self.assertTrue(reg._official("finance.ec.europa.eu", "ru"))
        self.assertFalse(reg._official("ec.europa.eu", "ru"))
        self.assertFalse(reg._official("taxation-customs.ec.europa.eu", "ru"))
        self.assertTrue(reg._official("www.bmas.de", "de"))
        self.assertFalse(reg._official("bmas.de", "de"))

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

    def test_fetch_accepts_complete_bounded_pdf_and_checks_full_digest(self):
        body = b"%PDF-1.7\n1 0 obj\n<< /Type /Catalog >>\nendobj\nstartxref\n9\n%%EOF\n"

        class Response:
            status = 200
            headers = {"Content-Type":"application/pdf", "Content-Length":str(len(body))}
            def __init__(self, content): self.body = content
            def __enter__(self): return self
            def __exit__(self, *args): return False
            def read(self, limit): return self.body[:limit]

        opener = mock.Mock()
        opener.open.return_value = Response(body)
        with mock.patch.object(reg.urllib.request, "build_opener", return_value=opener):
            result = reg.fetch("https://legislation.mt/eli/cap/386/eng/pdf", 1)
        self.assertEqual("available", result["status"])
        self.assertEqual("b8ff3526bba42ed5ca0c6854e986d02a2e7ea2ecdc2f1771bd52111e096bbd7f", result["sha256"])
        self.assertNotIn("body", result)

        large = b"%PDF-1.7\n" + b"x" * (reg.MAX_BODY + 4096) + b"\nstartxref\n9\n%%EOF\n"
        large_response = Response(large)
        large_response.headers = {"Content-Type":"application/pdf", "Content-Length":str(len(large))}
        opener.open.return_value = large_response
        with mock.patch.object(reg.urllib.request, "build_opener", return_value=opener):
            large_result = reg.fetch("https://legislation.mt/eli/cap/386/eng/pdf", 1)
        self.assertEqual("available", large_result["status"])
        self.assertEqual("de312af270356869e3b7fe72386a096a8b38aeeff768cb9c16bad9c7fdaf9253", large_result["sha256"])
        self.assertGreater(len(large), reg.MAX_BODY)
        self.assertLessEqual(len(large), reg.MAX_PDF_BODY)
        self.assertNotIn("body", large_result)

    def test_fetch_pdf_rejects_truncation_partial_range_fake_type_and_oversize(self):
        complete = b"%PDF-1.7\n1 0 obj\n<< /Type /Catalog >>\nendobj\nstartxref\n9\n%%EOF\n"

        class Response:
            def __init__(self, status, content_type, body, content_length=None):
                self.status = status
                self.headers = {"Content-Type":content_type}
                if content_length is not None:
                    self.headers["Content-Length"] = str(content_length)
                self.body = body
            def __enter__(self): return self
            def __exit__(self, *args): return False
            def read(self, limit): return self.body[:limit]

        cases = (
            ("https://legislation.mt/eli/cap/386/eng/pdf", 200, "application/pdf", complete[:-5], len(complete), "truncated body", "manual_review"),
            ("https://legislation.mt/eli/cap/386/eng/pdf", 200, "application/pdf", complete, len(complete) + 1, "wrong content length", "manual_review"),
            ("https://legislation.mt/eli/cap/386/eng/pdf", 206, "application/pdf", complete, len(complete), "partial status", "manual_review"),
            ("https://legislation.mt/eli/cap/386/eng/pdf", 200, "application/pdf", b"%PDF-1.7\nnot a completed pdf", None, "fake pdf", "manual_review"),
            ("https://legislation.mt/eli/cap/386/eng/pdf", 200, "text/html", complete, len(complete), "wrong MIME type", "manual_review"),
            ("https://legislation.mt/eli/cap/386/eng/pdf", 200, "application/pdf", b"%PDF-1.6\ninvalid\nstartxref\n99999999\n%%EOF", None, "xref beyond file", "manual_review"),
            ("https://legislation.mt/eli/cap/386/eng/pdf", 200, "application/pdf", b"%PDF-1.6\ninvalid\nstartxref\n0\n%%EOF", None, "zero xref", "manual_review"),
            ("https://legislation.mt/eli/cap/386/eng/pdf", 200, "application/pdf", b"%PDF-1.7\n" + b"x" * (reg.MAX_PDF_BODY + 1), reg.MAX_PDF_BODY + 10, "oversize PDF", "manual_review"),
            ("https://legislation.mt/eli/cap/386/eng/pdf/", 200, "text/html", b"Access denied", None, "HTML on explicit PDF path", "manual_review"),
            ("https://www.bmf-steuerrechner.de/lohnsteuer2026.pdf?form=official", 200, "text/html", b"Access denied", None, "HTML on PDF filename", "manual_review"),
            ("https://legislation.mt/eli/cap/386/eng/pdf", 403, "", b"", None, "forbidden PDF URL", "unavailable"),
            ("https://legislation.mt/eli/cap/386/eng/pdf/", 503, "", b"", None, "server error on PDF URL", "unavailable"),
        )
        for url, status, content_type, body, content_length, name, expected in cases:
            with self.subTest(case=name):
                opener = mock.Mock()
                opener.open.return_value = Response(status, content_type, body, content_length)
                with mock.patch.object(reg.urllib.request, "build_opener", return_value=opener):
                    result = reg.fetch(url, 1)
                self.assertEqual(expected, result["status"])
                if expected != "available":
                    self.assertIsNone(result["sha256"])
                self.assertNotIn("body", result)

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
        self.assertTrue(any(item["url"] == "https://gov.uk/a" for item in changed))
        self.assertTrue(any(item["kind"] == "recovered" and item["url"] == "https://gov.uk/b" for item in changed))
        self.assertFalse(any(item["url"] == "https://gov.uk/c" for item in changed))

    def test_html_digest_ignores_hidden_tokens_and_technical_attributes(self):
        first = """<html><head><title>private title</title></head><body>
        <p>Published 15.01.2027: rate 17,5 percent. Официальное уведомление о сроках и порядке заполнения действующей формы учёта.</p>
        <script>const token = 'secret-token-one';</script><style>.a { color: red }</style>
        <div hidden>person@example.test private hidden text</div><input type='hidden' name='token' value='secret-form-token-one'>
        <a class='layout-one' data-token='secret-attribute-one' href='/forms/v2'>Новая форма</a></body></html>""".encode("utf-8")
        second = first.replace(b"secret-token-one", b"secret-token-two").replace(b"secret-form-token-one", b"secret-form-token-two").replace(b"secret-attribute-one", b"secret-attribute-two").replace(b"color: red", b"color: blue")
        second = second.replace(b"hidden text", b"other hidden words").replace(b"layout-one", b"layout-two").replace(b"internal-1", b"internal-2")
        digest1 = reg.html_semantic_digest(first, "text/html; charset=utf-8", "https://gov.example.test/law/")
        digest2 = reg.html_semantic_digest(second, "text/html; charset=utf-8", "https://gov.example.test/law/")
        self.assertEqual(digest1, digest2)
        self.assertNotIn("secret-token", digest1)
        self.assertNotIn("person@example", digest1)

    def test_html_digest_tracks_link_text_dates_numbers_and_cyrillic_encoding(self):
        text = "<html><body><p>Ставка 17,5 процента с 15.01.2027. Новая форма опубликована.</p><a href='/forms/v1'>Форма для отчёта</a></body></html>"
        utf8 = text.encode("utf-8")
        cp1251_same = text.encode("windows-1251")
        cp1251_changed = text.replace("17,5", "17,6").encode("windows-1251")
        first = reg.html_semantic_digest(utf8, "text/html; charset=utf-8", "https://gov.example.test/law/")
        self.assertEqual(first, reg.html_semantic_digest(cp1251_same, "text/html; charset=windows-1251", "https://gov.example.test/law/"))
        amount_changed = reg.html_semantic_digest(cp1251_changed, "text/html; charset=windows-1251", "https://gov.example.test/law/")
        self.assertNotEqual(first, amount_changed)
        changed_link = text.replace("/forms/v1", "/forms/v2").encode("utf-8")
        changed_date = text.replace("15.01.2027", "16.01.2027").encode("utf-8")
        self.assertNotEqual(first, reg.html_semantic_digest(changed_link, "text/html; charset=utf-8", "https://gov.example.test/law/"))
        self.assertNotEqual(first, reg.html_semantic_digest(changed_date, "text/html; charset=utf-8", "https://gov.example.test/law/"))
        self.assertIsNone(reg.html_semantic_digest(utf8, "application/pdf", "https://gov.example.test/law/"))

    def test_snapshot_stores_only_digests_not_html_text_or_extracted_links(self):
        private_text = "Личный номер 123-45-6789"
        private_link = "https://gov.example.test/private-form-path"
        body = f"<html><body><p>{private_text}. Официальный текст этого документа содержит достаточное количество видимого содержимого.</p><a href='{private_link}'>Форма</a></body></html>".encode("utf-8")
        semantic = reg.html_semantic_digest(body, "text/html; charset=utf-8", "https://gov.example.test/")
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "baseline.json"
            result = {"https://gov.example.test/": {"status":"available", "http_status":200, "sha256":"a"*64, "html_semantic_sha256":semantic, "detail":"HTTP 200"}}
            reg._write_snapshot(path, result)
            saved = path.read_text()
            self.assertIn(semantic, saved)
            self.assertNotIn(private_text, saved)
            self.assertNotIn(private_link, saved)
            self.assertEqual(2, json.loads(saved)["version"])

    def test_monitor_classifies_markup_text_and_legacy_v1_changes(self):
        url = "https://gov.example.test/law"
        current = {url: {"status":"available", "sha256":"b"*64, "html_semantic_sha256":"x"*64}}
        same_text = {"version":2, "sources":{url:{"status":"available", "sha256":"a"*64, "html_semantic_sha256":"x"*64}}}
        changed_text = {"version":2, "sources":{url:{"status":"available", "sha256":"a"*64, "html_semantic_sha256":"y"*64}}}
        old_v1 = {"version":1, "sources":{url:{"status":"available", "sha256":"a"*64}}}
        self.assertIn("разметки", reg.compare_results(same_text, current)[0]["detail"])
        self.assertIn("видимый текст", reg.compare_results(changed_text, current)[0]["detail"])
        self.assertIn("v1", reg.compare_results(old_v1, current)[0]["detail"])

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
