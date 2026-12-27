"""Supervised R1 erasure, fail-closed ownership and interrupted commits."""
from copy import deepcopy
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from cleanup_qa_account_test import (BOOK, GENERATION, GENER_ID, NOW, OperatorREST,
                                     RECEIPT_ID, UID, USER_PATH, iso)
from erase_reviewed_account import check_restore, erase, prepare
from registry import ACCOUNTS, DEMO_BOOK_HASH
from store import Unresolved, rid
from retention_review import SOURCES, review_sources


class ReviewedErasure(unittest.TestCase):
    def setUp(self):
        self.rest = OperatorREST()
        self.rest.user["email"] = "regular@example.invalid"
        self.seed = "a" * 64
        self.book = {"$id": BOOK, "$permissions": [], "owner_generation": GENERATION,
                     "profile": "gb-2026", "name_hash": "e" * 64, "state": "active"}
        self.rest.rows["r1_books", BOOK] = self.book
        self.add("seed_intents", ["seed-intent", BOOK], actor_generation=GENERATION)
        self.add("revisions", ["revision", BOOK, 1], actor_generation=GENERATION, revision=1)
        self.row = self.add("counterparties", ["row", BOOK, self.seed, "counterparties", 1], id=1)

    def add(self, table, key, **values):
        key = rid(key)
        row = {"$id": key, "$permissions": [], "book_key": BOOK, "seed_key": self.seed, **values}
        self.rest.rows["r1_n_" + table, key] = row
        return row

    def review(self):
        result = prepare(self.rest, RECEIPT_ID, now=int(NOW))
        self.case = result["case"]
        sources = {name: {"reviewed": True, "expiry_checked": True, "restore_checked": True,
                          "state": "absent", "evidence_reference": name + "-review-3"}
                   for name in SOURCES}
        review = review_sources(result["case_digest"], sources, now=int(NOW))
        self.approval = {"external_sources": sources, "source_review_digest": review["source_review_digest"],
                         "case_digest": result["case_digest"], "decision": "erase",
                         "no_retention_holds": True, "external_sources_reviewed": True,
                         "review_reference": "R1-test-01"}
        self.assertEqual(self.rest.mutations, [])
        self.assertNotIn(self.rest.user["email"], repr(result))

    def apply(self, request=None):
        return erase(request or self.rest, self.case, self.approval, now=int(NOW))

    def test_retention_deadline_never_authorizes_automatic_removal(self):
        self.review()
        sources = self.approval["external_sources"]
        for name in SOURCES:
            with self.subTest(source=name):
                prior = sources[name]
                sources[name] = dict(prior, state="retained", retention_reference="hold-private", review_at=int(NOW))
                for delta, due in [(-1, []), (0, [name]), (1, [name])]:
                    review = review_sources(self.approval["case_digest"], sources, now=int(NOW) + delta)
                    self.assertEqual(review["retained"], [name])
                    self.assertEqual(review["review_due"], due)
                    self.assertNotIn("hold-private", repr(review))
                    self.approval["source_review_digest"] = review["source_review_digest"]
                    with self.assertRaises(PermissionError):
                        self.apply()
                sources[name] = prior
        with self.assertRaises(PermissionError):
            self.apply()  # prior hold approval cannot be reused after a change
        self.assertEqual(self.rest.mutations, [])
        sources["backups"].update(state="removed", evidence_reference="backup-rechecked")
        review = review_sources(self.approval["case_digest"], sources)
        self.approval["source_review_digest"] = review["source_review_digest"]
        self.assertEqual(self.apply()["source_review_digest"], review["source_review_digest"])

    def test_missing_ambiguous_or_unreviewed_external_inventory_fails_before_writes(self):
        self.review()
        sources = self.approval["external_sources"]
        prior = sources["logs"]
        for changes in ({"state": "unknown"}, {"state": "retained"}, {"review_at": 1},
                        {"restore_checked": False}, {"evidence_reference": " "},
                        {"state": "retained", "retention_reference": "hold", "review_at": True}):
            sources["logs"] = dict(prior, **changes)
            with self.subTest(changes=changes), self.assertRaises(PermissionError):
                self.apply()
        del sources["logs"]
        with self.assertRaises(PermissionError):
            self.apply()
        self.assertEqual(self.rest.mutations, [])

    def test_scoped_removal_and_acknowledged_retry(self):
        other = ("r1_n_counterparties", "other")
        self.rest.rows[other] = {"$id": "other", "book_key": "f" * 32}
        self.review()
        self.assertEqual(self.case["counts"]["n_counterparties"], 1)
        result = self.apply()
        self.assertTrue(result["customer_notification_pending"])
        self.assertEqual(result["reviewed_rows"], 6)
        self.assertNotIn(UID, repr(result))
        self.assertEqual(set(self.rest.rows), {other})
        self.assertIsNone(self.rest.user)
        self.assertEqual(self.rest.sessions, [])
        self.assertEqual(self.rest.mutations[:2], [
            ("DELETE", USER_PATH + "/sessions", None), ("DELETE", USER_PATH, None)])
        before = len(self.rest.mutations)
        self.assertEqual(self.apply()["state"], "r1_identity_and_rows_absent")
        self.assertEqual(len(self.rest.mutations), before)

    def test_approval_is_specific_and_requires_external_review(self):
        self.review()
        for field, value in (("case_digest", "x"), ("decision", "hold"), ("no_retention_holds", False),
                             ("external_sources_reviewed", False), ("review_reference", "")):
            with self.subTest(field=field):
                old = self.approval[field]
                self.approval[field] = value
                with self.assertRaises(PermissionError):
                    self.apply()
                self.approval[field] = old
        self.case["books"].clear()
        with self.assertRaises(PermissionError):
            self.apply()
        self.assertEqual(self.rest.mutations, [])

    def test_changed_rows_or_identity_legacy_membership_and_demo_block_before_writes(self):
        for fault in ("same_count", "reused", "email", "legacy", "team", "profile", "demo", "nonce"):
            with self.subTest(fault=fault):
                self.setUp()
                self.review()
                if fault == "same_count":
                    self.row["name"] = "changed"
                elif fault == "reused":
                    self.rest.user["$createdAt"] = iso(NOW - 12)
                elif fault == "email":
                    self.rest.user["email"] = "other@example.invalid"
                elif fault == "legacy":
                    self.rest.rows[ACCOUNTS, GENER_ID] = deepcopy(self.rest.rows["r1_" + ACCOUNTS, GENER_ID])
                elif fault == "team":
                    self.rest.memberships = [{"teamId": "foreign"}]
                elif fault == "profile":
                    self.book["profile"] = "nz-2026"
                elif fault == "demo":
                    self.book["name_hash"] = DEMO_BOOK_HASH
                else:
                    self.rest.rows["r1_" + ACCOUNTS, GENER_ID]["mutation_nonce"] = "e" * 32
                with self.assertRaises(PermissionError):
                    self.apply()
                self.assertEqual(self.rest.mutations, [])

    def test_changed_identity_during_session_revoke_is_never_deleted(self):
        self.review()
        def intercept(method, path, body):
            result = self.rest(method, path, body)
            if method == "DELETE" and path.endswith("/sessions"):
                self.rest.user["$createdAt"] = iso(NOW - 10)
            return result
        with self.assertRaises(PermissionError):
            self.apply(intercept)
        self.assertEqual(self.rest.mutations, [("DELETE", USER_PATH + "/sessions", None)])
        self.assertEqual(len(self.rest.rows), 6)

    def test_lost_commit_rechecks_complete_absence_and_refuses_reuse(self):
        self.review()
        user = deepcopy(self.rest.user)
        self.rest.lost_commit = True
        with self.assertRaises(Unresolved):
            self.apply()
        self.assertEqual(self.rest.rows, {})
        self.assertEqual(self.apply()["state"], "r1_identity_and_rows_absent")
        self.rest.user = {**user, "$createdAt": iso(NOW)}
        with self.assertRaises(PermissionError):
            self.apply()
        self.assertIsNotNone(self.rest.user)

    def test_interrupted_batch_keeps_anchors_and_only_resumes_reviewed_rows(self):
        for n in range(2, 108):
            self.add("revisions", ["revision", BOOK, n], actor_generation=GENERATION, revision=n)
        self.review()
        self.rest.lost_commit = True
        with self.assertRaises(Unresolved):
            self.apply()
        self.assertIsNone(self.rest.user)
        self.assertIn(("r1_" + ACCOUNTS, GENER_ID), self.rest.rows)
        extra = self.add("counterparties", ["row", BOOK, self.seed, "counterparties", 2], id=2)
        with self.assertRaises(PermissionError):
            self.apply()
        del self.rest.rows["r1_n_counterparties", extra["$id"]]
        self.assertEqual(self.apply()["reviewed_rows"], 112)
        self.assertEqual(self.rest.rows, {})

    def test_recheck_restored_identity_or_any_row_stops_reopening_without_writes(self):
        self.review()
        rows, user = deepcopy(self.rest.rows), deepcopy(self.rest.user)
        proof = self.apply()
        before = len(self.rest.mutations)
        self.assertEqual(check_restore(self.rest, self.case, proof)["state"], "previous_erasure_verified")
        for field, value in (("bindings", self.case["bindings"][:-1]), ("books", []),
                             ("counts", {**self.case["counts"], "books": 0})):
            with self.subTest(case_field=field), self.assertRaises(PermissionError):
                check_restore(self.rest, {**self.case, field: value}, proof)
        with self.assertRaises(PermissionError):
            check_restore(self.rest, self.case, dict(proof, case_digest="a" * 64))
        with self.assertRaises(PermissionError):
            check_restore(self.rest, self.case, dict(proof, review_reference=""))
        for key, row in rows.items():
            with self.subTest(table=key[0]):
                self.rest.rows[key] = row
                with self.assertRaises(RuntimeError):
                    check_restore(self.rest, self.case, proof)
                self.assertEqual(self.rest.rows.pop(key), row)
        self.rest.user = user
        with self.assertRaises(RuntimeError):
            check_restore(self.rest, self.case, proof)
        self.assertEqual(len(self.rest.mutations), before)

    def test_restore_check_also_covers_owner_without_books(self):
        self.rest.rows = {k: v for k, v in self.rest.rows.items()
                          if k[0] in ("r1_account_generations", "r1_account_deletion_requests")}
        self.review()
        self.assertEqual(self.case["books"], [])
        proof = self.apply()
        self.assertEqual(check_restore(self.rest, self.case, proof)["state"], "previous_erasure_verified")

    def test_missing_receipt_with_lingering_data_is_not_success(self):
        self.review()
        self.rest.rows = {k:v for k,v in self.rest.rows.items() if k[0] == "r1_n_counterparties"}
        self.rest.user = None
        with self.assertRaises(RuntimeError):
            self.apply()
        self.assertEqual(self.rest.mutations, [])


if __name__ == "__main__":
    unittest.main()
