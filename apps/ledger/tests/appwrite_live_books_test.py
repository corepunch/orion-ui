#!/usr/bin/env python3
"""Exercise the live harness against the real Function with a local REST fake."""

from email.message import Message
import io
import json
from unittest.mock import patch
import unittest

from appwrite_live_books import Appwrite, QualificationError, encode, exercise
from appwrite_normalized_test import ACCOUNT, FakeREST
import main as function
from schema import load_schema


EMAIL = "qualification@example.invalid"
ACCOUNT = {**ACCOUNT, "email": EMAIL}
ENDPOINT = "https://fra.cloud.appwrite.io/v1"
PROJECT = "synthetic-project"


class Res:
    @staticmethod
    def json(body, status, headers):
        return body, status


class Response(io.BytesIO):
    def __init__(self, value, status=200, **headers):
        super().__init__(encode(value).encode("utf-8"))
        self.status = status
        self.headers = Message()
        for name, value in headers.items():
            self.headers[name] = value


class LocalAppwrite:
    def __init__(self, test):
        self.test = test
        self.tables = FakeREST()
        self.session = None
        self.count = 0
        self.revoked = []
        self.requests = []

    def transport(self, endpoint, project, authorization, deadline):
        self.test.assertEqual((endpoint, project), (ENDPOINT, PROJECT))
        if "X-Appwrite-JWT" in authorization:
            self.test.assertEqual(authorization, {"X-Appwrite-JWT": f"jwt-{self.session}"})
            return lambda method, path, body: ACCOUNT if (method, path) == ("GET", "/account") else None
        self.test.assertEqual(authorization, {"X-Appwrite-Key": "Function-only-dynamic-key"})
        return self.tables

    def open(self, request, timeout):
        path = request.full_url.removeprefix(ENDPOINT)
        method = request.get_method()
        headers = {k.lower(): v for k, v in request.header_items()}
        body = json.loads(request.data) if request.data else None
        self.test.assertEqual(headers["x-appwrite-project"], PROJECT)
        self.test.assertNotIn("x-appwrite-key", headers)
        if path == "/account/sessions/email":
            self.test.assertIsNone(self.session)
            self.test.assertNotIn("x-fallback-cookies", headers)
            self.test.assertEqual((method, body), ("POST", {"email": EMAIL, "password": "discard-test-only"}))
            self.count += 1
            self.session = f"session-{self.count}"
            fallback = encode({"a_session_" + PROJECT: self.session})
            return Response({"$id": self.session, "userId": ACCOUNT["$id"], "provider": "email"},
                            201, **{"X-Fallback-Cookies": fallback})
        self.test.assertIsNotNone(self.session)
        self.test.assertEqual(json.loads(headers["x-fallback-cookies"]), {"a_session_" + PROJECT: self.session})
        if path == "/account/sessions/current" and method == "DELETE":
            self.revoked.append(self.session)
            self.session = None
            return Response(None, 204)
        if path == "/account/sessions/current" and method == "GET":
            return Response({"$id": self.session, "userId": ACCOUNT["$id"]})
        if path == "/account" and method == "GET":
            return Response(ACCOUNT)
        self.test.assertEqual((method, path), ("POST", "/functions/ledger-v5/executions"))
        self.test.assertEqual(set(body), {"body", "async", "method"})
        self.test.assertIs(body["async"], False)
        self.test.assertEqual(body["method"], "POST")
        self.test.assertNotIn("x-appwrite-jwt", headers)
        jwt = f"jwt-{self.session}"  # injected by Appwrite for a cookie-authenticated execution
        self.requests.append(json.loads(body["body"]))
        req = type("Request", (), {"headers": {"x-appwrite-user-jwt": jwt,
                                                "x-appwrite-key": "Function-only-dynamic-key"},
                                   "body_text": body["body"]})
        result, status = function.main(type("Context", (), {"req": req, "res": Res()}))
        return Response({"status": "completed", "responseStatusCode": status,
                         "responseBody": encode(result)}, 201)


class LiveBooksTest(unittest.TestCase):
    def setUp(self):
        self.api = Appwrite(ENDPOINT, PROJECT, "ledger-v5")
        self.appwrite = LocalAppwrite(self)
        self.api.http = self.appwrite

    def test_four_books_and_nz_denial_through_function(self):
        env = {"APPWRITE_FUNCTION_API_ENDPOINT": ENDPOINT, "APPWRITE_FUNCTION_PROJECT_ID": PROJECT,
               "LEDGER_V5_PREVIEW_ENABLED": "isolated-qualification-only",
               "LEDGER_V5_ISOLATED_DATABASE": "ledger-normalized-test"}
        with patch.dict(function.os.environ, env, clear=True), patch.object(function, "transport", self.appwrite.transport):
            exercise(self.api, EMAIL, "discard-test-only", ACCOUNT["$id"], "fixed-test",
                     load_schema(), report=lambda message: None)
        self.assertEqual(self.appwrite.revoked, ["session-1", "session-2", "session-3"])
        for table, count in (("books", 4), ("n_revisions", 12), ("n_documents", 4), ("n_doc_lines", 4)):
            self.assertEqual(sum(name == table for name, _ in self.appwrite.tables.rows), count, table)
        nz = [call["o"] for call in self.appwrite.requests if call.get("name", "").startswith("nz-2026:")]
        self.assertEqual(nz, ["seed", "open"])

    def test_unexpected_identity_revokes_session(self):
        with self.assertRaisesRegex(QualificationError, "unexpected user"):
            with self.api.session(EMAIL, "discard-test-only", "wrong-user"):
                self.fail("An unexpected account must never reach the Function")
        self.assertEqual(self.appwrite.revoked, ["session-1"])
        self.assertEqual(self.appwrite.requests, [])


if __name__ == "__main__":
    unittest.main()
