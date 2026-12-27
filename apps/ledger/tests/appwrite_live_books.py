#!/usr/bin/env python3
"""Qualify ordinary Ledger v5 books in a disposable Appwrite Cloud project.

Set LEDGER_LIVE_EMAIL, LEDGER_LIVE_PASSWORD and LEDGER_LIVE_USER_ID for an
already-provisioned disposable email user. The run leaves four synthetic books
in that user's namespace and revokes each session it creates.
"""

import argparse
from contextlib import contextmanager
from http.cookiejar import CookieJar
import json
import os
from pathlib import Path
import re
import sys
from urllib.error import HTTPError, URLError
from urllib.request import (
    HTTPCookieProcessor, HTTPRedirectHandler, ProxyHandler, Request, build_opener,
)
from uuid import uuid4


SCHEMA_PATH = Path(__file__).resolve().parents[1] / "appwrite/normalized/schema.json"
SYNTHETIC_TAX = {"de-2026": 19, "gb-2026": 20, "ie-2026": 23, "mt-2026": 18}
OWNER_PROJECT = "6b2eb951002b271cdaaa"
ID = re.compile(r"[a-zA-Z0-9][a-zA-Z0-9._-]{0,35}")
ENDPOINT = re.compile(r"https://[a-z0-9-]+\.cloud\.appwrite\.io/v1")
NZ_DENIAL = (403, "storage_authorization_unverified")
ERRORS = {
    "authentication_required", "permission_denied", "storage_authorization_unverified",
    "stale_or_conflicting_revision", "private_record_or_config_unavailable",
    "invalid_or_unsupported_request", "provider_unavailable", "not_enabled",
    "invalid_qualification_configuration", "unresolved_publication_reopen_or_retry_exact",
    "request_too_large", "invalid_seed_configuration",
}


class QualificationError(Exception):
    pass


def require(condition, message):
    if not condition:
        raise QualificationError(message)


def encode(value):
    return json.dumps(value, ensure_ascii=False, separators=(",", ":"), allow_nan=False)


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


class Appwrite:
    def __init__(self, endpoint, project, function):
        self.endpoint = endpoint
        self.project = project
        self.function = function
        self.cookies = CookieJar()
        self.http = build_opener(ProxyHandler({}), NoRedirect(), HTTPCookieProcessor(self.cookies))
        self.session_headers = {}

    def request(self, method, path, body=None, *, status=200):
        headers = {
            "X-Appwrite-Project": self.project,
            "Content-Type": "application/json",
            "Accept": "application/json",
            **self.session_headers,
        }
        request = Request(self.endpoint + path, method=method, headers=headers,
                          data=encode(body).encode("utf-8") if body is not None else None)
        try:
            with self.http.open(request, timeout=45) as response:
                require(response.status == status, f"{method} {path}: unexpected HTTP {response.status}")
                if status == 204:
                    return {}, response.headers
                result = json.load(response)
                require(type(result) is dict, f"{method} {path}: invalid response envelope")
                return result, response.headers
        except HTTPError as error:
            error.close()
            raise QualificationError(f"{method} {path}: HTTP {error.code}") from None
        except (URLError, TimeoutError, OSError):
            raise QualificationError(f"{method} {path}: transport failed") from None
        except (ValueError, UnicodeError):
            raise QualificationError(f"{method} {path}: response was not valid JSON") from None

    @contextmanager
    def session(self, email, password, uid):
        self.cookies.clear()
        created, headers = self.request("POST", "/account/sessions/email",
                                        {"email": email, "password": password}, status=201)
        try:
            name = "a_session_" + self.project
            if not any(cookie.name in (name, name + "_legacy") for cookie in self.cookies):
                fallback = headers.get("X-Fallback-Cookies", "")
                try:
                    values = json.loads(fallback) if fallback else {}
                except ValueError:
                    values = {}
                selected = {k: values[k] for k in (name, name + "_legacy")
                            if isinstance(values, dict) and isinstance(values.get(k), str) and values[k]}
                if selected:
                    self.session_headers["X-Fallback-Cookies"] = encode(selected)
                elif isinstance(created.get("secret"), str) and created["secret"]:
                    self.session_headers["X-Appwrite-Session"] = created["secret"]
            session_id = created.get("$id")
            require(isinstance(session_id, str) and ID.fullmatch(session_id),
                    "Appwrite did not return a valid session ID")
            require(created.get("userId") == uid and created.get("provider") == "email",
                    "Email login returned an unexpected user or provider")
            account, _ = self.request("GET", "/account")
            address = account.get("email")
            require(account.get("$id") == uid and isinstance(address, str) and address.casefold() == email.casefold(),
                    "Signed-in Appwrite account does not match the disposable identity")
            current, _ = self.request("GET", "/account/sessions/current")
            require(current.get("$id") == session_id and current.get("userId") == uid,
                    "Appwrite did not authenticate the newly created session")
            yield session_id
        finally:
            failed = sys.exc_info()[0] is not None
            try:
                self.request("DELETE", "/account/sessions/current", status=204)
            except QualificationError:
                if not failed:
                    raise
                print("Session revocation failed. Check the disposable account's sessions.", file=sys.stderr)
            finally:
                self.session_headers.clear()
                self.cookies.clear()

    def rpc(self, operation, *, denial=None, **fields):
        execution, _ = self.request("POST", f"/functions/{self.function}/executions",
                                    {"async": False, "method": "POST",
                                     "body": encode({"o": operation, **fields})},
                                    status=201)
        require(execution.get("status") == "completed", f"{operation}: Function execution did not complete")
        code = execution.get("responseStatusCode")
        require(type(code) is int, f"{operation}: missing Function response status")
        try:
            envelope = json.loads(execution.get("responseBody", ""))
        except (TypeError, ValueError):
            raise QualificationError(f"{operation}: Function response was not valid JSON (HTTP {code})") from None
        require(type(envelope) is dict, f"{operation}: invalid Function envelope")
        if denial is not None:
            require(code == denial[0] and envelope == {"error": denial[1]},
                    f"{operation}: expected {denial[1]} (HTTP {denial[0]}), got HTTP {code}")
            return
        if code != 200:
            reason = envelope.get("error")
            detail = f" ({reason})" if isinstance(reason, str) and reason in ERRORS else ""
            raise QualificationError(f"{operation}: Function returned HTTP {code}{detail}")
        result = envelope.get("result")
        require(type(result) is dict, f"{operation}: missing Function result")
        return result


def snapshot(profile, native_root, table_names):
    country = profile[:2].upper()
    tables = {name: [] for name in table_names}
    tables["organizations"] = [{"id": 1, "name": f"Synthetic {country} Company", "country_code": country}]
    tables["counterparties"] = [{"id": 1, "name": f"Synthetic {country} Customer", "country_code": country}]
    tables["items"] = [{"id": 1, "name": "Synthetic consulting", "kind": "service"}]
    return {"root": native_root, "tables": tables}


def draft_document(run, tax):
    amounts = {"amount": 100, "vat": tax, "total": 100 + tax,
               "amount_minor": 10000, "vat_minor": tax * 100, "total_minor": (100 + tax) * 100}
    date = "2026-10-01"
    document = {"id": 1, "doc_type_id": 2, "counterparty_id": 1,
                "date": date, "supply_date": date, "tax_date": date, "number": f"QA-{run}",
                "posted": False, "exact_money": True, "supply_kind": "services",
                "tax_scheme": "ordinary", **amounts}
    line = {"id": 1, "document_id": 1, "item_id": 1, "quantity": 1,
            "quantity_milli": 1000, "price": 100, "price_minor": 10000, **amounts}
    return document, line


def verify_commit(result, book, revision):
    require(type(result.get("r")) is int and result["r"] == revision, f"Expected committed revision {revision}")
    key = result.get("b")
    require(isinstance(key, str) and bool(key) and (book is None or key == book), "Unexpected book identity")
    return key


def verify_book(api, name, key, revision, expected):
    opened = api.rpc("open", name=name)
    verify_commit(opened, key, revision)
    require(opened.get("root") == expected["root"], "Wrong native root")
    tables = opened.get("tables")
    require(type(tables) is dict and tables.keys() == expected["tables"].keys(), "Wrong book table inventory")
    for table, rows in expected["tables"].items():
        wrapped = tables[table]
        require(isinstance(wrapped, list) and len(wrapped) == len(rows), f"Wrong row count for {table}")
        for index, (entry, row) in enumerate(zip(wrapped, rows), start=1):
            require(isinstance(entry, dict) and entry.get("o") == index * 1024,
                    f"Wrong native order for {table}")
            value = entry.get("v")
            require(value == row, f"Reopened {table} values differ from the saved book")
    return {"root": opened["root"],
            "tables": {name: [entry["v"] for entry in rows] for name, rows in tables.items()}}


def exercise(api, email, password, uid, run, schema, report=print):
    root = {"orion-version": str(schema["version"])}
    table_names = [name for name, info in schema["tables"].items() if info["since"] <= schema["version"]]
    nz_name = f"nz-2026:Live qualification {run}"
    books = {}
    with api.session(email, password, uid) as first:
        if api.project == OWNER_PROJECT:
            require(api.endpoint == "https://fra.cloud.appwrite.io/v1" and api.function == "ledger-v5"
                    and re.fullmatch(r"r1qa-[0-9a-f]{24}", uid) and email == uid + "@example.invalid",
                    "R1 requires a dedicated disposable qualification account")
            preview = api.rpc("account_deletion_preview")
            require(preview.get("policy_version") == "synthetic-r1"
                    and preview.get("state") == "confirmation_required", "R1 deployment unavailable")
        api.rpc("seed", name=nz_name, t=uuid4().hex, snapshot=snapshot("nz-2026", root, table_names), denial=NZ_DENIAL)
        api.rpc("open", name=nz_name, denial=NZ_DENIAL)
        report("NZ: seed and open refused by storage authorization policy.")
        for profile, tax in SYNTHETIC_TAX.items():
            name = f"{profile}:Live qualification {run}"
            expected = snapshot(profile, root, table_names)
            original = expected["tables"]["organizations"][0]["name"]
            report(f"{profile}: creating {name}.")
            key = verify_commit(api.rpc("seed", name=name, t=uuid4().hex, snapshot=expected), None, 1)
            require(all(key != book[1] for book in books.values()), "Countries share an unexpected book key")
            verify_book(api, name, key, 1, expected)
            changes = [["organizations", 1, "u", {"name": original + " Edited"}]]
            for table, row in zip(("documents", "doc_lines"), draft_document(run, tax)):
                values = {k: v for k, v in row.items() if k != "id"}
                changes.append([table, row["id"], "c", {"ord": 1024, **values}])
                expected["tables"][table] = [row]
            verify_commit(api.rpc("save", b=key, r=1, t=uuid4().hex, p=changes), key, 2)
            expected["tables"]["organizations"][0]["name"] = original + " Edited"
            books[profile] = (name, key, original, expected)
    with api.session(email, password, uid) as second:
        require(second != first, "First login session was reused")
        for profile, (name, key, original, expected) in books.items():
            report(f"{profile}: checking the edited name and draft in a fresh session.")
            verify_book(api, name, key, 2, expected)
            result = api.rpc("save", b=key, r=2, t=uuid4().hex,
                             p=[["organizations", 1, "u", {"name": original}]])
            verify_commit(result, key, 3)
            expected["tables"]["organizations"][0]["name"] = original
    with api.session(email, password, uid) as third:
        require(third not in (first, second), "An earlier login session was reused")
        for profile, (name, key, _, expected) in books.items():
            verify_book(api, name, key, 3, expected)
            report(f"{profile}: original name restored and draft retained after a third login.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--endpoint", required=True, help="regional Appwrite Cloud HTTPS endpoint ending in /v1")
    parser.add_argument("--project", required=True, help="disposable Appwrite project ID")
    parser.add_argument("--function", required=True, help="ordinary Ledger v5 Function ID")
    args = parser.parse_args()
    email, password, uid = (os.environ.get(f"LEDGER_LIVE_{name}", "") for name in ("EMAIL", "PASSWORD", "USER_ID"))
    if not (email and password and ID.fullmatch(uid)):
        parser.error("set LEDGER_LIVE_EMAIL, LEDGER_LIVE_PASSWORD and LEDGER_LIVE_USER_ID")
    if not ENDPOINT.fullmatch(args.endpoint):
        parser.error("use a regional Appwrite Cloud HTTPS endpoint ending in /v1")
    if not ID.fullmatch(args.project) or not ID.fullmatch(args.function):
        parser.error("use a valid project and Function ID")
    if args.project == OWNER_PROJECT and (args.endpoint != "https://fra.cloud.appwrite.io/v1"
            or args.function != "ledger-v5" or not re.fullmatch(r"r1qa-[0-9a-f]{24}", uid)
            or email != uid + "@example.invalid"):
        parser.error("owner project requires the exact R1 endpoint and a disposable test identity")
    try:
        schema = json.loads(SCHEMA_PATH.read_text(encoding="utf-8"))
        exercise(Appwrite(args.endpoint, args.project, args.function), email, password, uid,
                 uuid4().hex[:12], schema, lambda message: print(message, flush=True))
    except QualificationError as error:
        print(f"Qualification failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
