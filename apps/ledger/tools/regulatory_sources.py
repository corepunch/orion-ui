#!/usr/bin/env python3
"""Validate and monitor the curated public regulatory source catalogue.

Offline commands are the default. Live monitoring performs bounded, anonymous
HTTP GET requests and never updates country configuration or accounting data.
"""
import argparse
import concurrent.futures
import codecs
import hashlib
import json
import re
import sys
import time
import unicodedata
import urllib.error
import urllib.parse
import urllib.request
from urllib.parse import urljoin
from datetime import datetime, timezone
from email.message import Message
from html.parser import HTMLParser
from pathlib import Path

APP = Path(__file__).resolve().parents[1]
REGISTRY = APP / "regulatory" / "sources.json"
GENERATED = APP / "docs" / "regulatory-sources.md"
COUNTRIES = ("ru", "de", "gb", "ie", "nz", "mt")
TOPICS = {"law", "vat", "payroll", "forms", "invoicing", "updates", "reporting", "accounting"}
FIELDS = {"id", "countries", "authority", "topics", "title", "url", "watch"}
MAX_BODY = 2 * 1024 * 1024
MAX_PDF_BODY = 8 * 1024 * 1024
DOMAINS = {
    "ru": {"nalog.gov.ru", "nalog.ru", "publication.pravo.gov.ru", "pravo.gov.ru", "minfin.gov.ru", "sfr.gov.ru", "cbr.ru", "eur-lex.europa.eu", "finance.ec.europa.eu"},
    "de": {"ec.europa.eu", "eur-lex.europa.eu", "taxation-customs.ec.europa.eu", "gesetze-im-internet.de", "bundesfinanzministerium.de", "bundesregierung.de", "elster.de", "datev.de", "gkv-spitzenverband.de", "minijob-zentrale.de", "bundesanzeiger.de", "unternehmensregister.de", "recht.bund.de", "formulare-bfinv.de", "www.bmf-steuerrechner.de", "www.bmas.de"},
    "gb": {"frc.org.uk", "gov.uk", "legislation.gov.uk", "hmrc.gov.uk"},
    "ie": {"ec.europa.eu", "eur-lex.europa.eu", "taxation-customs.ec.europa.eu", "revenue.ie", "cro.ie", "irishstatutebook.ie", "data.oireachtas.ie", "president.ie", "revisedacts.lawreform.ie", "gov.ie"},
    "nz": {"xrb.govt.nz", "ird.govt.nz", "companiesoffice.govt.nz", "legislation.govt.nz", "treasury.govt.nz", "taxtechnical.ird.govt.nz"},
    "mt": {"ec.europa.eu", "eur-lex.europa.eu", "taxation-customs.ec.europa.eu", "mtca.gov.mt", "mbr.mt", "legislation.mt", "gov.mt", "finance.gov.mt", "servizz.gov.mt"},
}
UA = "OrionLedger-RegulatorySourceMonitor/1.0 (public-source availability check)"


def canonical_url(value):
    p = urllib.parse.urlsplit(value.strip())
    # Match historic HTTP-only configuration pointers, preserving all other URL components.
    return urllib.parse.urlunsplit(("https" if p.scheme == "http" else p.scheme, p.netloc.lower(), p.path, p.query, ""))


def _workflow_model():
    sys.path.insert(0, str(APP / "tools"))
    import country_workflows
    return country_workflows.snapshot()


def _official(host, country):
    return any(host == d or host.endswith("." + d) for d in DOMAINS[country])


def validate_catalog(doc, model=None):
    errors = []
    if not isinstance(doc, dict) or set(doc) != {"version", "sources"} or doc.get("version") != 1 or not isinstance(doc.get("sources"), list):
        return ["registry must be a version 1 object with only version and sources"]
    entries = doc["sources"]
    ids = set()
    by_id = {}
    topic_coverage = {country: set() for country in COUNTRIES}
    for i, row in enumerate(entries):
        where = f"sources[{i}]"
        if not isinstance(row, dict) or set(row) != FIELDS:
            errors.append(f"{where}: fields must be exactly {', '.join(sorted(FIELDS))}")
            continue
        sid = row.get("id")
        if not isinstance(sid, str) or not re.fullmatch(r"[a-z]{2}-[a-z0-9][a-z0-9-]*", sid):
            errors.append(f"{where}: invalid stable id")
        elif sid in ids:
            errors.append(f"duplicate source id: {sid}")
        else:
            ids.add(sid)
            by_id[sid] = row
        countries = row.get("countries")
        if not isinstance(countries, list) or not countries or any(not isinstance(c, str) or c not in COUNTRIES for c in countries) or len(set(countries)) != len(countries):
            errors.append(f"{where}: countries must be a non-empty unique subset of {', '.join(COUNTRIES)}")
            countries = []
        topics = row.get("topics")
        if not isinstance(topics, list) or not topics or any(not isinstance(t, str) or t not in TOPICS for t in topics) or len(set(topics)) != len(topics):
            errors.append(f"{where}: invalid or empty topics")
        elif isinstance(countries, list):
            for c in countries:
                topic_coverage[c].update(topics)
        for field in ("authority", "title", "watch"):
            if not isinstance(row.get(field), str) or not row[field].strip():
                errors.append(f"{where}: {field} must be non-empty text")
        try:
            p = urllib.parse.urlsplit(row.get("url", ""))
            host = (p.hostname or "").lower()
            if p.scheme != "https" or not host or p.username or p.password or p.fragment:
                errors.append(f"{where}: URL must be HTTPS, public, and have no fragment")
            if p.port not in (None, 443):
                errors.append(f"{where}: non-standard URL port")
            if any(k.lower() in {"token", "key", "secret", "password", "auth", "session"} for k, _ in urllib.parse.parse_qsl(p.query)):
                errors.append(f"{where}: URL query must not contain credentials")
            for c in countries:
                if not _official(host, c):
                    errors.append(f"{where}: {host} is not allowlisted as an official {c} domain")
            if sid and countries and not sid.startswith(countries[0] + "-"):
                errors.append(f"{where}: stable id prefix must match its first country")
        except (ValueError, TypeError, AttributeError):
            errors.append(f"{where}: malformed URL")
    present_countries = set()
    for row in entries:
        row_countries = row.get("countries") if isinstance(row, dict) else None
        if isinstance(row_countries, list):
            present_countries.update(c for c in row_countries if isinstance(c, str) and c in COUNTRIES)
    for country in COUNTRIES:
        if country not in present_countries:
            errors.append(f"no source coverage for country: {country}")
        missing_topics = TOPICS - topic_coverage[country]
        if missing_topics:
            errors.append(f"{country}: missing topic coverage: {', '.join(sorted(missing_topics))}")
    if model is not None:
        profiles = model.get("countries", {})
        for c in COUNTRIES:
            if c not in profiles:
                errors.append(f"country workflow snapshot missing {c}")
                continue
            regs = profiles[c].get("regulations", [])
            for reg in regs:
                sid = f"{c}-reg-{reg.get('id')}"
                row = by_id.get(sid)
                if row is None:
                    errors.append(f"missing registry mapping for {c} regulation {reg.get('id')}")
                    continue
                if c not in row.get("countries", []):
                    errors.append(f"{sid}: country does not match workflow regulation")
                try:
                    if canonical_url(row.get("url", "")) != canonical_url(reg.get("url", "")):
                        errors.append(f"{sid}: URL differs from country_workflows regulation")
                except (ValueError, TypeError, AttributeError):
                    errors.append(f"{sid}: invalid workflow URL")
        # Every stable regulation source row must correspond to an active record.
        expected = {f"{c}-reg-{r.get('id')}" for c, p in profiles.items() for r in p.get("regulations", [])}
        for sid in ids:
            if re.fullmatch(r"(?:ru|de|gb|ie|nz|mt)-reg-[0-9]+", sid) and sid not in expected:
                errors.append(f"orphan workflow source id: {sid}")
    return errors


def render(doc):
    out = ["# Каталог официальных регуляторных источников", "", "Сгенерировано из `regulatory/sources.json`. Ссылки открывают ровно тот HTTPS-адрес, который записан в реестре. Наличие ссылки не подтверждает изменение содержания или применимость нормы к продукту.", ""]
    topic_ru = {"law":"законодательство", "vat":"НДС/GST", "payroll":"зарплата", "forms":"формы", "invoicing":"счета", "updates":"обновления", "reporting":"отчётность", "accounting":"бухучёт"}
    for country in COUNTRIES:
        out += [f"## {country.upper()}", "", "| Орган | Полное название источника | Темы | Что проверять | ID реестра |", "|---|---|---|---|---|"]
        grouped = {}
        for source in doc["sources"]:
            if country not in source["countries"]:
                continue
            grouped.setdefault(source["url"], []).append(source)
        for url, records in sorted(grouped.items(), key=lambda item: (min(x["title"].casefold() for x in item[1]), item[0])):
            authorities = sorted({x["authority"] for x in records})
            titles = sorted({x["title"] for x in records}, key=str.casefold)
            topics = sorted({t for x in records for t in x["topics"]})
            watches = sorted({x["watch"] for x in records}, key=str.casefold)
            ids = sorted({x["id"] for x in records})
            linked_titles = "[" + " / ".join(title.replace("|", "\\|") for title in titles) + "](" + url + ")"
            out.append("| " + ", ".join(x.replace("|", "\\|") for x in authorities) + " | " + linked_titles + " | " + ", ".join(topic_ru.get(t, t) for t in topics) + " | " + "<br>".join(x.replace("|", "\\|") for x in watches) + " | " + ", ".join(ids) + " |")
        out.append("")
    out += [f"Всего: {len(doc['sources'])} записей по областям; {len({r['url'] for r in doc['sources']})} точных URL. Совпадающие URL не удаляются из реестра: у них могут быть разные названия, устойчивые ID и указания.", ""]
    return "\n".join(out)


class VisibleHTML(HTMLParser):
    """Collect only visible text and navigable href values for a digest."""
    VOID = {"area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "param", "source", "track", "wbr"}
    SUPPRESS = {"head", "script", "style", "noscript", "template", "title"}

    def __init__(self, base_url):
        super().__init__(convert_charrefs=True)
        self.base_url = base_url
        self.stack = []
        self.suppressed = 0
        self.text_parts = []
        self.hrefs = set()
        self.script_count = 0

    @staticmethod
    def hidden(attrs):
        if "hidden" in attrs or attrs.get("aria-hidden", "").strip().lower() == "true":
            return True
        style = attrs.get("style", "")
        return bool(re.search(r"(?:^|;)\s*(?:display\s*:\s*none|visibility\s*:\s*hidden)\b", style, re.I))

    def handle_starttag(self, tag, raw_attrs):
        tag = tag.lower()
        attrs = {k.lower(): (v or "") for k, v in raw_attrs}
        if tag == "base" and attrs.get("href"):
            self.base_url = urljoin(self.base_url, attrs["href"].strip())
        is_hidden = self.hidden(attrs)
        if tag == "script":
            self.script_count += 1
        if tag in {"a", "area"} and not self.suppressed and not is_hidden and attrs.get("href", "").strip():
            self.hrefs.add(urljoin(self.base_url, attrs["href"].strip()))
        root_suppressed = self.suppressed == 0 and (tag in self.SUPPRESS or is_hidden)
        if tag not in self.VOID:
            self.stack.append((tag, root_suppressed))
            if root_suppressed:
                self.suppressed += 1

    def handle_startendtag(self, tag, attrs):
        self.handle_starttag(tag, attrs)
        if tag.lower() not in self.VOID:
            self.handle_endtag(tag)

    def handle_endtag(self, tag):
        tag = tag.lower()
        for i in range(len(self.stack) - 1, -1, -1):
            if self.stack[i][0] == tag:
                removed = self.stack[i:]
                self.stack = self.stack[:i]
                self.suppressed -= sum(1 for _, root in removed if root)
                break

    def handle_data(self, data):
        if not self.suppressed:
            self.text_parts.append(data)


def _html_text(body, content_type):
    message = Message()
    message["content-type"] = content_type
    charset = message.get_content_charset()
    if not charset:
        prefix = body[:8192].decode("ascii", errors="ignore")
        match = re.search(r"<meta\b[^>]*?charset\s*=\s*[\"']?\s*([a-z0-9._-]+)", prefix, re.I)
        if match:
            charset = match.group(1)
    if charset:
        try:
            codecs.lookup(charset)
            return body.decode(charset, errors="replace")
        except (LookupError, UnicodeError):
            pass
    return body.decode("utf-8-sig", errors="replace")


def html_semantic_digest(body, content_type, base_url):
    """Return a digest for substantial static HTML, or None when unsuitable."""
    media_type = content_type.split(";", 1)[0].strip().lower()
    if media_type not in {"text/html", "application/xhtml+xml"}:
        return None
    parser = VisibleHTML(base_url)
    try:
        parser.feed(_html_text(body, content_type))
        parser.close()
    except Exception:
        return None
    visible = unicodedata.normalize("NFC", re.sub(r"\s+", " ", " ".join(parser.text_parts))).strip()
    # Small script shells are often single page applications with no source text.
    if len(visible) < 24 or parser.script_count and len(visible) < 96:
        return None
    links = sorted(unicodedata.normalize("NFC", href.strip()) for href in parser.hrefs if href.strip())
    material = "visible-text\0" + visible + "\0hrefs\0" + "\n".join(links)
    return hashlib.sha256(material.encode("utf-8")).hexdigest()


class LimitedRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        # Do not follow Location: it may leave approved official domains or
        # contain a secret query. The caller records only the HTTP status.
        return None


def _complete_pdf(body, content_length):
    """Accept only a bounded PDF with a signature and a final xref/EOF trailer."""
    if not body.startswith(b"%PDF-"):
        return False
    tail = body[-1024:].rstrip()
    match = re.search(rb"startxref\s+(\d+)\s+%%EOF\s*$", tail)
    if not match:
        return False
    xref_offset = int(match.group(1))
    final_startxref = body.rfind(b"startxref")
    if not 0 < xref_offset < final_startxref:
        return False
    if content_length not in (None, ""):
        try:
            if not re.fullmatch(r"\d+", str(content_length).strip()) or int(content_length) != len(body):
                return False
        except (TypeError, ValueError):
            return False
    return True


def fetch(url, timeout):
    request = urllib.request.Request(url, headers={"User-Agent": UA, "Accept": "text/html,application/pdf,application/json;q=0.8,*/*;q=0.1"}, method="GET")
    start = time.monotonic()
    try:
        opener = urllib.request.build_opener(LimitedRedirect())
        with opener.open(request, timeout=timeout) as response:
            status = response.status
            ctype = response.headers.get("Content-Type", "")
            content_length = response.headers.get("Content-Length")
            media_type = ctype.split(";", 1)[0].strip().lower()
            limit = MAX_PDF_BODY if media_type == "application/pdf" else MAX_BODY
            body = response.read(limit + 1)
    except urllib.error.HTTPError as ex:
        status, body, ctype, content_length = ex.code, b"", "", None
    except Exception as ex:
        return {"status": "unavailable", "detail": type(ex).__name__, "elapsed_ms": int((time.monotonic()-start)*1000)}
    detail = f"HTTP {status}; {len(body)} bytes; {ctype or 'content type unknown'}"
    media_type = ctype.split(";", 1)[0].strip().lower()
    is_pdf_type = media_type == "application/pdf"
    path = urllib.parse.urlsplit(url).path.rstrip("/").lower()
    explicit_pdf_url = path.endswith(".pdf") or path.rsplit("/", 1)[-1] == "pdf"
    pdf_claim = is_pdf_type or body.startswith(b"%PDF-") or explicit_pdf_url
    if 300 <= status < 400:
        state = "manual_review"
        detail += "; redirect blocked; inspect destination manually (Location not stored)"
    elif status in (202, 204, 206):
        state = "manual_review"
        detail += "; response does not establish a comparable source body"
    elif status >= 400:
        state = "unavailable"
    elif status == 200 and pdf_claim:
        valid_pdf = is_pdf_type and len(body) <= MAX_PDF_BODY and _complete_pdf(body, content_length)
        state = "available" if body and valid_pdf else "manual_review"
        if not valid_pdf:
            detail += "; PDF signature, length, or completion check failed"
        if len(body) > MAX_PDF_BODY:
            detail += "; PDF exceeds 8 MiB limit"
    elif status == 200:
        state = "available" if body and len(body) <= MAX_BODY else "unavailable"
        if not body or len(body) > MAX_BODY:
            state = "manual_review"
            detail += "; response does not establish a comparable source body"
    else:
        state = "unavailable"
    result = {"status": state, "http_status": status, "detail": detail, "sha256": hashlib.sha256(body).hexdigest() if state == "available" else None, "elapsed_ms": int((time.monotonic()-start)*1000)}
    if state == "available":
        semantic = html_semantic_digest(body, ctype, url)
        if semantic:
            result["html_semantic_sha256"] = semantic
    return result


def collect(doc, timeout=5, total_seconds=60, max_urls=150):
    urls = sorted({r["url"] for r in doc["sources"]})
    if len(urls) > max_urls:
        raise ValueError(f"{len(urls)} unique URLs exceeds --max-urls {max_urls}")
    results = {}
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        jobs = {pool.submit(fetch, url, timeout): url for url in urls}
        try:
            for job in concurrent.futures.as_completed(jobs, timeout=total_seconds):
                results[jobs[job]] = job.result()
        except concurrent.futures.TimeoutError:
            pass
        for job, url in jobs.items():
            if url not in results:
                job.cancel()
                results[url] = {"status": "unavailable", "detail": "overall time limit reached", "final_url": None}
    return results


def _load(path):
    return json.loads(path.read_text(encoding="utf-8"))


def _write_snapshot(path, results, replace=False):
    record = {"version": 2, "created_utc": datetime.now(timezone.utc).isoformat(), "sources": {u: {k: v for k, v in r.items() if k in ("status", "http_status", "sha256", "html_semantic_sha256", "detail")} for u, r in sorted(results.items())}}
    if path.exists() and not replace:
        raise ValueError(f"baseline already exists: {path} (use --replace only after review)")
    path.parent.mkdir(parents=True, exist_ok=True)
    temp = path.with_name(path.name + ".tmp")
    temp.write_text(json.dumps(record, ensure_ascii=False, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    temp.replace(path)


def validate_baseline(baseline, urls):
    if not isinstance(baseline, dict) or baseline.get("version") not in {1, 2} or not isinstance(baseline.get("sources"), dict):
        return ["baseline must be a version 1 or 2 object with a sources map"]
    errors = []
    entries = baseline["sources"]
    for url, row in entries.items():
        if not isinstance(url, str) or not isinstance(row, dict) or row.get("status") not in {"available", "manual_review", "unavailable"}:
            errors.append("baseline contains an invalid source entry")
            continue
        status_number = row.get("http_status")
        if status_number is not None and (isinstance(status_number, bool) or not isinstance(status_number, int) or not 100 <= status_number <= 599):
            errors.append(f"baseline has an invalid HTTP status number: {url}")
        if row.get("status") == "available":
            if not re.fullmatch(r"[a-f0-9]{64}", str(row.get("sha256", ""))):
                errors.append(f"baseline available entry has no valid hash: {url}")
            if status_number is not None and status_number != 200:
                errors.append(f"baseline available entry does not have HTTP 200: {url}")
        semantic = row.get("html_semantic_sha256")
        if semantic is not None and not re.fullmatch(r"[a-f0-9]{64}", str(semantic)):
            errors.append(f"baseline has an invalid HTML diagnostic hash: {url}")
    for url in sorted(urls - set(entries), key=str):
        errors.append(f"baseline missing current URL: {url}")
    for url in sorted(set(entries) - urls, key=str):
        errors.append(f"baseline has removed URL: {url}")
    return errors


def compare_results(baseline, results):
    old = baseline.get("sources", {})
    changed = []
    for url, now in results.items():
        before = old.get(url)
        if now["status"] == "available" and before and before.get("status") == "available" and now.get("sha256") != before.get("sha256"):
            old_semantic = before.get("html_semantic_sha256")
            new_semantic = now.get("html_semantic_sha256")
            if old_semantic and new_semantic:
                if old_semantic != new_semantic:
                    kind = "visible-change"
                    detail = "видимый текст или адреса ссылок изменились; требуется ручная проверка"
                else:
                    kind = "technical-change"
                    detail = "байты изменились, но видимый текст и адреса ссылок совпадают; вероятна только смена разметки"
            elif baseline.get("version") == 1:
                kind = "unclassified-change"
                detail = "raw-ответ изменился; в старом baseline v1 нет метки для сравнения HTML"
            else:
                kind = "unclassified-change"
                detail = "raw-ответ изменился; сравнение видимого текста недоступно (например, PDF или SPA)"
            changed.append({"url": url, "kind": kind, "detail": detail})
        elif now["status"] == "available" and before and before.get("status") != "available":
            changed.append({"url": url, "kind": "recovered", "detail": "доступность восстановилась; содержимое нужно проверить вручную"})
    return sorted(changed, key=lambda item: item["url"])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    sub.add_parser("validate", help="offline schema, official domain, coverage, and traceability checks")
    render_parser = sub.add_parser("render", help="generate or check the clickable source catalogue")
    render_parser.add_argument("--check", action="store_true")
    for name in ("snapshot", "monitor"):
        p = sub.add_parser(name, help="bounded public GET checks with raw and visible-HTML digests; no credentials or data writes")
        p.add_argument("--baseline", type=Path, required=True)
        p.add_argument("--timeout", type=float, default=5)
        p.add_argument("--total-seconds", type=float, default=60)
        p.add_argument("--max-urls", type=int, default=150)
        if name == "snapshot": p.add_argument("--replace", action="store_true")
    args = parser.parse_args(argv)
    try:
        doc = _load(REGISTRY)
        model = _workflow_model()
        errors = validate_catalog(doc, model)
        if errors:
            print("\n".join("ERROR: " + e for e in errors), file=sys.stderr)
            return 1
        if args.command == "validate":
            print(f"Validated {len(doc['sources'])} scoped source records for all six country profiles.")
            return 0
        if args.command == "render":
            expected = render(doc)
            if args.check:
                if not GENERATED.exists() or GENERATED.read_text(encoding="utf-8") != expected:
                    print(f"stale generated catalogue: run python3 -I apps/ledger/tools/regulatory_sources.py render", file=sys.stderr)
                    return 1
                print("Generated source catalogue is current.")
            else:
                GENERATED.parent.mkdir(parents=True, exist_ok=True)
                GENERATED.write_text(expected, encoding="utf-8")
                print(f"Wrote {GENERATED.relative_to(APP)}")
            return 0
        if not (0 < args.timeout <= 30 and 0 < args.total_seconds <= 300 and 0 < args.max_urls <= 1000):
            raise ValueError("limits must be timeout 0..30s, total-seconds 0..300s, max-urls 0..1000")
        urls = {r["url"] for r in doc["sources"]}
        if args.command == "snapshot" and args.baseline.exists() and not args.replace:
            raise ValueError(f"baseline already exists: {args.baseline} (use --replace only after review)")
        baseline = None
        if args.command == "monitor":
            baseline = _load(args.baseline)
            baseline_errors = validate_baseline(baseline, urls)
            if baseline_errors:
                print("\n".join("ERROR: " + e for e in baseline_errors), file=sys.stderr)
                return 1
        results = collect(doc, args.timeout, args.total_seconds, args.max_urls)
        counts = {s: sum(r["status"] == s for r in results.values()) for s in ("available", "manual_review", "unavailable")}
        for url, result in sorted(results.items()): print(f"{result['status']:13} {url} — {result.get('detail','')}")
        print("Counts: " + ", ".join(f"{k}={v}" for k, v in counts.items()))
        if args.command == "snapshot":
            _write_snapshot(args.baseline, results, args.replace)
            print(f"Created local baseline {args.baseline}; failures and manual-review responses remain recorded as such.")
            return 0
        baseline = _load(args.baseline)
        changed = compare_results(baseline, results)
        for change in changed:
            print("WARNING: " + change["url"] + " — " + change["detail"])
        return 1 if changed else (2 if counts["manual_review"] or counts["unavailable"] else 0)
    except (OSError, ValueError, json.JSONDecodeError) as ex:
        print("ERROR: " + str(ex), file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
