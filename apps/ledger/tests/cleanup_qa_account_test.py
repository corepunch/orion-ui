"""Offline destructive-operator tests with transport and deletion assertions."""
from copy import deepcopy
import unittest

from account_lifecycle_preview_test import NOW, iso
from appwrite_normalized_test import FakeREST
from account_lifecycle import INTENT, PENDING, RECEIPTS
from cleanup_public_demo import sweep
from cleanup_qa_account import cleanup_qa_account
from main import OWNER_QA_DATABASE, R1_POLICY
from registry import ACCOUNTS, _hash, verified_identity
from rest import HTTPFailure
from store import Unresolved, digest, rid

UID = "r1qa-" + "a" * 24
CREATED_AT = iso(NOW - 90)
CREATED = verified_identity({"status": True, "$id": UID, "$createdAt": CREATED_AT})[1]
GENERATION = "b" * 32
GENER_ID = _hash(["account-generation", UID, CREATED])[:32]
RECEIPT_ID = rid([INTENT, GENERATION])
BOOK = "c" * 32
USER_PATH = "/users/" + UID
GENERATION_ROW = {"$id": GENER_ID, "$permissions": [], "account_id": UID, "account_created_at": CREATED,
                  "generation": GENERATION, "state": PENDING, "mutation_nonce": "d" * 32}
RECEIPT_ROW = {"$id": RECEIPT_ID, "$permissions": [], "generation": GENERATION, "policy_version": R1_POLICY,
               "requested_at": int(NOW-30), "state": "pending_review",
               "request_hash": digest([INTENT, GENERATION, R1_POLICY])}


class OperatorREST(FakeREST):
    def __init__(self):
        super().__init__()
        self.user = {"$id": UID, "$createdAt": CREATED_AT, "email": UID + "@example.invalid",
                     "phone": "", "labels": [], "mfa": False}
        self.sessions = [{"provider": "email", "userId": UID, "factors": ["password"]}]
        self.memberships = []
        self.mutations = []
        self.rows["r1_" + ACCOUNTS, GENER_ID] = deepcopy(GENERATION_ROW)
        self.rows["r1_" + RECEIPTS, RECEIPT_ID] = deepcopy(RECEIPT_ROW)

    def __call__(self, method, path, body):
        if method != "GET":
            self.mutations.append((method, path, body))
        if path.startswith("/tablesdb/"):
            return super().__call__(method, path.replace(OWNER_QA_DATABASE, "ledger-normalized-test"), body)
        if path.startswith("/users/identities?"):
            return {"total": 0, "identities": []}
        if path == USER_PATH + "/passkeys":
            return {"total": 0, "passkeys": []}
        if path == USER_PATH + "/memberships":
            return {"total": len(self.memberships), "memberships": self.memberships}
        if path == USER_PATH + "/sessions":
            if method == "DELETE":
                self.sessions.clear()
            return {"total": len(self.sessions), "sessions": self.sessions}
        if path == USER_PATH:
            if self.user is None:
                raise HTTPFailure(404)
            if method == "DELETE":
                self.user = None
                return {}
            return deepcopy(self.user)
        raise AssertionError(path)


class Cleanup(unittest.TestCase):
    def setUp(self):
        self.rest = OperatorREST()

    def run_cleanup(self, **options):
        inputs = {"uid": UID, "created_at": CREATED_AT, "generation": GENERATION, "request_id": RECEIPT_ID,
                  "now": NOW, **options}
        return cleanup_qa_account(self.rest, **inputs)

    def test_dry_run_apply_and_retry(self):
        self.assertEqual(self.run_cleanup(), {"state": "planned", "rows": 2, "sessions": 1, "user": True})
        self.assertEqual(self.rest.mutations, [])
        self.assertEqual(self.run_cleanup(apply=True), {"state": "deleted", "rows": 2})
        self.assertEqual(self.rest.mutations[:2], [
            ("DELETE", USER_PATH+"/sessions", None), ("DELETE", USER_PATH, None)])
        self.assertEqual(self.rest.rows, {})
        mutations = len(self.rest.mutations)
        self.assertEqual(self.run_cleanup(apply=True), {"state": "absent", "rows": 0})
        self.assertEqual(len(self.rest.mutations), mutations)

    def test_refuses_untrusted_user_linked_membership_or_legacy_rows(self):
        for fault in ("wrong_user", "membership", "legacy", "generation", "policy", "reuse"):
            with self.subTest(fault=fault):
                self.rest = OperatorREST()
                if fault == "wrong_user":
                    self.rest.user["email"] = "regular@example.invalid"
                elif fault == "membership":
                    self.rest.memberships = [{"teamId": "foreign"}]
                elif fault == "legacy":
                    self.rest.rows[ACCOUNTS, GENER_ID] = deepcopy(GENERATION_ROW)
                elif fault == "generation":
                    self.rest.rows["r1_" + ACCOUNTS, "old"] = {**GENERATION_ROW, "$id": "old"}
                elif fault == "policy":
                    self.rest.rows["r1_" + RECEIPTS, RECEIPT_ID]["policy_version"] = "unknown"
                else:
                    self.rest.user["$createdAt"] = iso(NOW-10)
                with self.assertRaises(PermissionError):
                    self.run_cleanup(apply=True)
                self.assertEqual(self.rest.mutations, [])

    def test_explicit_book_and_validated_native_rows(self):
        seed = "d" * 64
        seed_id = rid(["seed-intent", BOOK])
        nested_id = rid(["row", BOOK, seed, "counterparties", 1])
        self.rest.rows["r1_books", BOOK] = {"$id": BOOK, "$permissions": [], "owner_generation": GENERATION,
                                          "profile": "ru-2026", "name_hash": "e"*64, "state": "active"}
        self.rest.rows["r1_n_seed_intents", seed_id] = {"$id": seed_id, "$permissions": [], "book_key": BOOK,
                                                      "seed_key": seed, "actor_generation": GENERATION}
        self.rest.rows["r1_n_counterparties", nested_id] = {"$id": nested_id, "$permissions": [], "book_key": BOOK,
                                                           "seed_key": seed, "id": 1}
        with self.assertRaises(PermissionError):
            self.run_cleanup(apply=True)
        self.assertEqual(self.rest.mutations, [])
        self.assertEqual(self.run_cleanup(book_keys=[BOOK], apply=True), {"state": "deleted", "rows": 5})
        self.assertEqual(self.rest.rows, {})

    def test_lost_final_ack_uses_absence_on_repeat(self):
        self.rest.lost_commit = True
        with self.assertRaises(Unresolved):
            self.run_cleanup(apply=True)
        self.assertEqual(self.run_cleanup(apply=True), {"state": "absent", "rows": 0})

    def test_r1_demo_mode_does_not_read_or_remove_legacy_slots(self):
        self.rest.rows["demo_slots", "demo-0"] = {"untrusted": True}
        expected = {"active": 0, "expired": 0, "planned_rows": 0, "cleaned": 0}
        self.assertEqual(sweep(self.rest, NOW, apply=True, r1=True), expected)
        self.assertEqual(self.rest.mutations, [])
        self.assertTrue(all("/tables/r1_demo_slots/" in path for _, path, _ in self.rest.requests))


if __name__ == "__main__":
    unittest.main()
