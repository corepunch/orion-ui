#!/usr/bin/env python3
"""Read-only contract tests for the anonymized deletion inventory."""
from copy import deepcopy
from io import StringIO
from pathlib import Path
import subprocess
import sys
import unittest
from unittest.mock import patch

APP = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(APP / "appwrite/normalized"))
sys.path.insert(0, str(APP / "appwrite/identity"))

from account_lifecycle import INTENT, PENDING, RECEIPTS
import deletion_review
from deletion_review import inventory_deletion_review
from registry import ACCOUNTS, BOOKS, _hash, verified_identity
from schema import load_schema
from store import digest, rid

UID = "review-user"
CREATED_AT = "2026-12-01T10:00:00Z"
CREATED = verified_identity({"status": True, "$id": UID, "$createdAt": CREATED_AT})[1]
GENERATION = "a" * 32
REQUEST = rid([INTENT, GENERATION])
BOOK = "b" * 32
SEED = "c" * 64
POLICY = "commercial-review-v1"
NOW = 1798243200


class ReadOnlyDB:
    def __init__(self):
        account_id = _hash(["account-generation", UID, CREATED])[:32]
        self.rows = {
            (ACCOUNTS, account_id): {"$id": account_id, "$permissions": [], "account_id": UID,
                "account_created_at": CREATED, "generation": GENERATION, "state": PENDING,
                "mutation_nonce": "d" * 32},
            (RECEIPTS, REQUEST): {"$id": REQUEST, "$permissions": [], "generation": GENERATION,
                "policy_version": POLICY, "requested_at": NOW - 20, "state": "pending_review",
                "request_hash": digest([INTENT, GENERATION, POLICY])},
            (BOOKS, BOOK): {"$id": BOOK, "$permissions": [], "owner_generation": GENERATION,
                "profile": "de-2026", "name_hash": "e" * 64, "state": "active"},
            ("n_seed_intents", rid(["seed-intent", BOOK])): {"$id": rid(["seed-intent", BOOK]),
                "$permissions": [], "book_key": BOOK, "seed_key": SEED, "actor_generation": GENERATION},
            ("n_counterparties", rid(["row", BOOK, SEED, "counterparties", 1])): {
                "$id": rid(["row", BOOK, SEED, "counterparties", 1]), "$permissions": [],
                "book_key": BOOK, "seed_key": SEED, "id": 1},
            ("n_revisions", rid(["revision", BOOK, 1])): {"$id": rid(["revision", BOOK, 1]),
                "$permissions": [], "book_key": BOOK, "seed_key": SEED, "revision": 1,
                "actor_generation": GENERATION},
        }
        self.writes = []

    def get(self, table, row):
        return deepcopy(self.rows.get((table, row)))

    def list(self, table, filters, limit=1):
        found = [deepcopy(row) for (t, _), row in self.rows.items()
                 if t == table and all(row.get(k) == v for k, v in filters.items())]
        return found[:limit]

    def all(self, table, filters, order=None):
        return [deepcopy(row) for (t, _), row in self.rows.items()
                if t == table and all(row.get(k) == v for k, v in filters.items())]


class DeletionReview(unittest.TestCase):
    def test_operator_entrypoints_start_without_a_developer_pythonpath(self):
        for name, args in (("deletion_review", []), ("erase_reviewed_account", ["prepare"])):
            with self.subTest(script=name):
                tool = APP / "appwrite/normalized" / (name + ".py")
                result = subprocess.run([sys.executable, "-EB", str(tool), *args],
                    input=REQUEST + "\n", text=True, capture_output=True, env={}, timeout=5)
                self.assertNotEqual(result.returncode, 0)
                self.assertEqual(result.stdout, "")
                self.assertNotIn("Traceback", result.stderr)
                self.assertNotIn(REQUEST, result.stderr)

    def setUp(self):
        self.db = ReadOnlyDB()

    def review(self, **kw):
        return inventory_deletion_review(self.db, uid=UID, created_at=CREATED_AT,
            generation=GENERATION, request_id=REQUEST, policy_version=POLICY, now=NOW,
            schema=load_schema(), **kw)

    def test_inventory_is_anonymized_and_covers_owned_tables_and_history(self):
        plan = self.review()
        self.assertEqual(plan["state"], "inventory_only")
        self.assertFalse(plan["erasure_performed"])
        self.assertIn("retention_policy_review_incomplete", plan["blockers"])
        self.assertIn("other_data_sources_not_inventoried_or_certified", plan["blockers"])
        self.assertEqual(plan["counts_by_table"]["n_counterparties"], 1)
        self.assertEqual(plan["counts_by_table"]["n_revisions"], 1)
        self.assertEqual(plan["counts_by_table"]["n_seed_intents"], 1)
        self.assertEqual(plan["counts_by_table"]["books"], 1)
        rendered = repr(plan)
        for secret in (UID, CREATED_AT, GENERATION, REQUEST, BOOK, SEED):
            self.assertNotIn(secret, rendered)
        self.assertEqual(self.db.writes, [])

    def test_policy_match_cannot_substitute_for_owner_generation(self):
        row = self.db.rows[(BOOKS, BOOK)]
        row["owner_generation"] = "f" * 32
        original_list = self.db.list
        def malformed_list(table, filters, limit=1):
            if table == BOOKS:
                return [deepcopy(row)]
            return original_list(table, filters, limit)
        self.db.list = malformed_list
        with self.assertRaises(PermissionError):
            self.review()
        self.assertEqual(self.db.writes, [])

    def test_receipt_must_match_exact_fenced_generation(self):
        self.db.rows[(RECEIPTS, REQUEST)]["generation"] = "f" * 32
        with self.assertRaises(PermissionError):
            self.review()

    def test_unowned_native_row_blocks_inventory(self):
        row_id = rid(["row", BOOK, SEED, "counterparties", 2])
        self.db.rows[("n_counterparties", row_id)] = {"$id": row_id, "$permissions": [],
            "book_key": BOOK, "seed_key": "f" * 64, "id": 2}
        with self.assertRaises(PermissionError):
            self.review()

    def test_revision_history_must_be_contiguous(self):
        row_id = rid(["revision", BOOK, 3])
        self.db.rows[("n_revisions", row_id)] = {"$id": row_id, "$permissions": [],
            "book_key": BOOK, "seed_key": SEED, "revision": 3, "actor_generation": GENERATION}
        with self.assertRaises(PermissionError):
            self.review()

    def test_orphan_revision_blocks_inventory(self):
        row_id = rid(["revision", "f" * 32, 1])
        self.db.rows[("n_revisions", row_id)] = {"$id": row_id, "$permissions": [],
            "book_key": "f" * 32, "seed_key": SEED, "revision": 1,
            "actor_generation": GENERATION}
        with self.assertRaises(PermissionError):
            self.review()

    def test_cli_uses_pinned_transport_without_echoing_request_or_key(self):
        plan = {"state": "inventory_only", "blockers": ["review_pending"]}
        request = lambda method, path, body: {"ok": True}
        with patch.object(deletion_review, "transport", return_value=request) as transport_mock, \
                patch.object(deletion_review, "operator_review", return_value=plan):
            out = StringIO()
            result = deletion_review.cli(env={"APPWRITE_API_KEY": "secret-marker"},
                stdin=StringIO(REQUEST + "\n"), stdout=out)
        self.assertEqual(result, 0)
        self.assertEqual(transport_mock.call_args.args[:3], (deletion_review.OWNER_QA_ENDPOINT,
            deletion_review.OWNER_QA_PROJECT, {"X-Appwrite-Key": "secret-marker"}))
        self.assertNotIn(REQUEST, out.getvalue())
        self.assertNotIn("secret-marker", out.getvalue())

    def test_cli_rejects_bad_stdin_before_creating_transport(self):
        with patch.object(deletion_review, "transport") as transport_mock:
            with self.assertRaises(ValueError):
                deletion_review.cli(env={"APPWRITE_API_KEY": "secret"},
                    stdin=StringIO("A" * 36 + "\n"), stdout=StringIO())
        transport_mock.assert_not_called()

    def test_review_transport_rejects_non_get(self):
        request = deletion_review._read_only(lambda *args: self.fail("transport called"))
        with self.assertRaises(PermissionError):
            request("DELETE", "/users/x", None)

    def test_operator_review_verifies_provider_identity_and_rechecks_evidence(self):
        receipt = self.db.rows[(RECEIPTS, REQUEST)]
        receipt["policy_version"] = deletion_review.R1_POLICY
        receipt["request_hash"] = digest([INTENT, GENERATION, deletion_review.R1_POLICY])
        identity = {"$id": UID, "$createdAt": CREATED_AT}
        calls = []
        def request(method, path, body):
            calls.append((method, path, body))
            return identity
        with patch.object(deletion_review, "Tables", return_value=self.db):
            plan = deletion_review.operator_review(REQUEST, request, now=NOW, schema=load_schema())
        self.assertEqual(plan["state"], "inventory_only")
        self.assertEqual(calls, [("GET", "/users/" + UID, None)])

    def test_operator_review_rejects_wrong_provider_created_at(self):
        receipt = self.db.rows[(RECEIPTS, REQUEST)]
        receipt["policy_version"] = deletion_review.R1_POLICY
        receipt["request_hash"] = digest([INTENT, GENERATION, deletion_review.R1_POLICY])
        request = lambda method, path, body: {"$id": UID, "$createdAt": "2026-11-30T10:00:00Z"}
        with patch.object(deletion_review, "Tables", return_value=self.db):
            with self.assertRaises(PermissionError):
                deletion_review.operator_review(REQUEST, request, now=NOW, schema=load_schema())

    def test_operator_review_rejects_request_before_account_creation(self):
        receipt = self.db.rows[(RECEIPTS, REQUEST)]
        receipt["policy_version"] = deletion_review.R1_POLICY
        receipt["request_hash"] = digest([INTENT, GENERATION, deletion_review.R1_POLICY])
        receipt["requested_at"] = 1
        request = lambda method, path, body: {"$id": UID, "$createdAt": CREATED_AT}
        with patch.object(deletion_review, "Tables", return_value=self.db):
            with self.assertRaises(PermissionError):
                deletion_review.operator_review(REQUEST, request, now=NOW, schema=load_schema())

    def test_operator_review_rechecks_receipt_after_inventory(self):
        receipt = self.db.rows[(RECEIPTS, REQUEST)]
        receipt["policy_version"] = deletion_review.R1_POLICY
        receipt["request_hash"] = digest([INTENT, GENERATION, deletion_review.R1_POLICY])
        request = lambda method, path, body: {"$id": UID, "$createdAt": CREATED_AT}
        def mutate_during_review(*args, **kwargs):
            self.db.rows[(RECEIPTS, REQUEST)]["requested_at"] += 1
            return {"state": "inventory_only"}
        with patch.object(deletion_review, "Tables", return_value=self.db), \
                patch.object(deletion_review, "inventory_deletion_review", side_effect=mutate_during_review):
            with self.assertRaises(PermissionError):
                deletion_review.operator_review(REQUEST, request, now=NOW, schema=load_schema())


if __name__ == "__main__":
    unittest.main()
