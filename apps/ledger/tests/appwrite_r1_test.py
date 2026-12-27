#!/usr/bin/env python3
"""Exercise both built R1 entrypoints with a local provider and synthetic actors."""
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest
from xml.etree import ElementTree

APP = Path(__file__).resolve().parents[1]
SOURCE = APP / "appwrite/normalized"


class PackagedR1(unittest.TestCase):
    def test_isolated_role_packages(self):
        sys.path.insert(0, str(SOURCE))
        try:
            from schema import parse_native, schema_for
            from store import digest
        finally:
            sys.path.remove(str(SOURCE))
        with tempfile.TemporaryDirectory() as working:
            work = Path(working)
            fixture = work / "synthetic-demo.xml"
            root = ElementTree.Element("ib", {"orion-version": "11"})
            for table in schema_for(11):
                section = ElementTree.SubElement(root, table)
                if table == "organizations":
                    ElementTree.SubElement(section, "organization", {
                        "id": "1", "country_code": "DE", "name": "Musterfirma GmbH (DEMO)"
                    })
            fixture.write_bytes(ElementTree.tostring(root, encoding="utf-8"))
            approved = digest(parse_native(fixture.read_bytes()))
            for role in ("accounts", "demo"):
                with self.subTest(role=role):
                    package = work / role
                    options = [] if role == "accounts" else [
                        "--reviewed-example", str(fixture), "--reviewed-profile", "de-2026",
                        "--reviewed-digest", approved,
                    ]
                    self.run_command(work, "-B", str(SOURCE / "package_function.py"), str(package),
                                     "--r1-role", role, *options)
                    self.run_command(work, "-IB", str(Path(__file__).resolve()), "--probe",
                                     str(package / "main.py"), role, str(fixture))

    def run_command(self, cwd, *args):
        process = subprocess.run([sys.executable, *args], cwd=cwd, capture_output=True, text=True, timeout=15)
        self.assertEqual(process.returncode, 0, process.stdout + process.stderr)


def probe(entry, role, fixture):
    entry = entry.resolve()

    import json
    from types import SimpleNamespace
    from unittest.mock import patch

    # Load the runtime entrypoint before making the test fixture importable.
    assert str(entry.parent) not in sys.path and entry.parent != Path.cwd()
    module = runpy.run_path(str(entry))
    for name in ("rest", "store", "registry", "schema", "account_lifecycle", "public_demo"):
        assert Path(sys.modules[name].__file__).resolve().parent == entry.parent, name

    sys.path.append(str(Path(__file__).resolve().parent))
    from account_lifecycle_preview_test import ACCOUNT, NOW, DurableREST, actor, iso
    from schema import parse_native

    class R1REST(DurableREST):
        def __call__(self, method, path, body):
            path = path.replace(module["OWNER_QA_DATABASE"], "ledger-normalized-test")
            return super().__call__(method, path, body)

    database = R1REST(entry.parent.parent / f"{role}.sqlite")
    guest = {**ACCOUNT, "$id": "synthetic-guest", "$createdAt": iso(NOW-45), "email": "", "phone": ""}
    actors = {
        "regular": actor(),
        "stale": actor(start=NOW-301),
        "guest": actor(guest, provider="anonymous", factors=[]),
    }
    transport_calls = []

    def transport(endpoint, project, authorization, deadline):
        assert (endpoint, project) == (module["OWNER_QA_ENDPOINT"], module["OWNER_QA_PROJECT"])
        transport_calls.append(authorization)
        if authorization == {"X-Appwrite-Key": "local-runtime-provider"}:
            return database
        account, session, _ = actors[authorization["X-Appwrite-JWT"]]
        assert set(authorization) == {"X-Appwrite-JWT"}

        def auth(method, path, body):
            assert method == "GET" and body is None
            return {"/account": account, "/account/sessions/current": session}[path]

        return auth

    entrypoint = module["main"]
    entrypoint.__globals__["transport"] = transport
    env = {
        "APPWRITE_FUNCTION_API_ENDPOINT": module["OWNER_QA_ENDPOINT"],
        "APPWRITE_FUNCTION_PROJECT_ID": module["OWNER_QA_PROJECT"],
        "APPWRITE_FUNCTION_ID": {"accounts": "ledger-v5", "demo": "ledger-demo"}[role],
    }

    def rpc(token, body, **overrides):
        req = SimpleNamespace(headers={"x-appwrite-user-jwt": token, "x-appwrite-key": "local-runtime-provider"},
                              body_text=json.dumps(body))
        res = SimpleNamespace(json=lambda body, status, headers: (status, body, headers))
        with patch.dict("os.environ", {**env, **overrides}, clear=True), patch("time.time", return_value=NOW):
            status, payload, headers = entrypoint(SimpleNamespace(req=req, res=res))
        assert headers == {"Cache-Control": "no-store"}, headers
        return status, payload

    assert module["release_target"](env)["role"] == role
    invalid = {"APPWRITE_FUNCTION_ID": "ledger-demo" if role == "accounts" else "ledger-v5"}
    for mismatch in (invalid, {"APPWRITE_FUNCTION_PROJECT_ID": "wrong-project"},
                     {"APPWRITE_FUNCTION_API_ENDPOINT": "https://example.invalid/v1"}):
        assert rpc("regular", {"o": "account_deletion_preview"}, **mismatch) == (
            503, {"error": "invalid_qualification_configuration"})
    assert not transport_calls
    if role == "accounts":
        assert rpc("guest", {"o": "account_deletion_preview"})[0] == 403
        assert rpc("regular", {"o": "demo_open", "config": "de-2026"})[0] == 403
        snapshot = parse_native(fixture.read_bytes())
        snapshot["tables"]["organizations"][0]["name"] = "Synthetic private Ledger"
        book = "de-2026:Private"
        status, seeded = rpc("regular", {"o": "seed", "name": book, "t": "seed", "snapshot": snapshot})
        assert status == 200, seeded
        assert rpc("regular", {"o": "open", "name": book})[0] == 200
        account_row = {"organization_id": 1, "number": "DE36000000000000000000", "ord": 1024}
        create = {"o": "save", "b": seeded["result"]["b"], "r": 1, "t": "iban",
                  "p": [["bank_accounts", 1, "c", account_row]]}
        status, saved = rpc("regular", create)
        assert status == 200 and saved["result"]["r"] == 2, saved
        assert rpc("regular", create) == (200, saved)
        status, reopened = rpc("regular", {"o": "open", "name": book})
        assert status == 200 and reopened["result"]["tables"]["bank_accounts"][0]["v"]["number"] == account_row["number"]
        assert rpc("regular", {**create, "r": 2, "t": "another"})[0] == 400
        snapshot["tables"]["organizations"][0]["country_code"] = "NZ"
        assert rpc("regular", {"o": "seed", "name": "nz-2026:Outside", "t": "nz", "snapshot": snapshot})[0] == 403
        status, preview = rpc("regular", {"o": "account_deletion_preview"})
        assert status == 200, preview
        intent = {"o": "request_account_deletion", "confirmed": True,
                  "policy_version": preview["result"]["policy_version"],
                  "account_binding": preview["result"]["account_binding"]}
        assert rpc("stale", intent)[0] == 403
        status, pending = rpc("regular", intent)
        assert status == 202 and pending["result"]["state"] == "pending_review", pending
        assert rpc("regular", intent) == (202, pending)
        assert rpc("regular", {"o": "open", "name": book})[0] == 403
        assert rpc("regular", {"o": "save", "b": seeded["result"]["b"], "r": 2, "t": "late",
                               "p": [["organizations", 1, "u", {"name": "Late change"}]]})[0] == 403
        assert rpc("regular", {"o": "account_deletion_preview"}) == (200, pending)
    else:
        assert rpc("regular", {"o": "demo_open", "config": "de-2026"})[0] == 403
        assert rpc("guest", {"o": "account_deletion_preview"})[0] == 403
        assert rpc("guest", {"o": "demo_open", "config": "ru-2026"})[0] == 404
        status, result = rpc("guest", {"o": "demo_open", "config": "de-2026"})
        assert status == 200 and result["result"]["r"] == 1, (status, result)
    rows, _ = database.inspect()
    assert rows and all(table.startswith("r1_") for table, _ in rows), rows.keys()
    assert ("r1_account_deletion_requests" if role == "accounts" else "r1_demo_slots") in {
        table for table, _ in rows}


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "--probe":
        probe(Path(sys.argv[2]), sys.argv[3], Path(sys.argv[4]))
    else:
        unittest.main()
