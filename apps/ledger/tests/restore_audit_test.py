"""Rehearse the operator audit on an independent, synthetic R1 image."""
from copy import deepcopy
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import erase_reviewed_account_test as fixture
from cleanup_qa_account_test import (CREATED, GENER_ID, NOW, OperatorREST, RECEIPT_ID,
                                     UID, USER_PATH)
from account_lifecycle import INTENT, RECEIPTS
from erase_reviewed_account import prepare
from main import R1_POLICY
from registry import ACCOUNTS, _hash
from rest import HTTPFailure
from restore_audit import audit, FORMAT
from store import digest, rid

HELD_UID = "r1qa-" + "f" * 24
HELD_GENERATION = "9" * 32
HELD_REQUEST = rid([INTENT, HELD_GENERATION])
HELD_ID = _hash(["account-generation", HELD_UID, CREATED])[:32]
FENCE = ("r1_" + ACCOUNTS, HELD_ID)
RECEIPT = ("r1_" + RECEIPTS, HELD_REQUEST)


class RestoredImage(OperatorREST):
    """Use the existing provider model with a second identity for the hold."""
    def __init__(self, rows, erased_user=None):
        super().__init__()
        self.rows = deepcopy(rows)
        self.user["$id"] = HELD_UID
        self.sessions[0]["userId"] = HELD_UID
        self.erased_user = deepcopy(erased_user)

    def __call__(self, method, path, body):
        if method != "GET" or body is not None:
            self.mutations.append((method, path))
            raise AssertionError("restore audit attempted a write")
        if path == USER_PATH:
            if self.erased_user is None:
                raise HTTPFailure(404)
            return deepcopy(self.erased_user)
        return super().__call__(method, path.replace("/users/" + HELD_UID, USER_PATH, 1), body)


class RestoreAuditTest(unittest.TestCase):
    def setUp(self):
        erased = fixture.ReviewedErasure()
        erased.setUp()
        erased.review()
        self.before = deepcopy(erased.rest.rows)
        self.user = deepcopy(erased.rest.user)
        result = erased.apply()
        self.rows = deepcopy(erased.rest.rows)
        self.rows[FENCE] = {**self.before["r1_" + ACCOUNTS, GENER_ID], "$id": HELD_ID,
                            "account_id": HELD_UID, "generation": HELD_GENERATION}
        self.rows[RECEIPT] = {**self.before["r1_" + RECEIPTS, RECEIPT_ID], "$id": HELD_REQUEST,
                              "generation": HELD_GENERATION,
                              "request_hash": digest([INTENT, HELD_GENERATION, R1_POLICY])}
        held = prepare(RestoredImage(self.rows), HELD_REQUEST, now=int(NOW))
        self.inventory = {"format": FORMAT, "erased": [{"case": erased.case, "result": result}],
                          "held": [{"case": held["case"]}]}

        # Preserve a separate active generation, book and normalized data.
        uid, generation, book, seed = "r1qa-" + "e" * 24, "6" * 32, "7" * 32, "8" * 64
        account = _hash(["account-generation", uid, CREATED])[:32]
        self.rows["r1_account_generations", account] = {
            **self.rows[FENCE], "$id": account, "account_id": uid, "generation": generation, "state": "active"}
        self.rows["r1_books", book] = {**erased.book, "$id": book, "owner_generation": generation}
        for table, key, fields in (
            ("seed_intents", ["seed-intent", book], {"actor_generation": generation}),
            ("revisions", ["revision", book, 1], {"revision": 1, "actor_generation": generation}),
            ("counterparties", ["row", book, seed, "counterparties", 1], {"id": 1, "name": "unrelated"}),
        ):
            self.rows["r1_n_" + table, rid(key)] = {
                "$id": rid(key), "$permissions": [], "book_key": book, "seed_key": seed, **fields}

    def test_independent_image_preserves_other_books_and_returns_no_identifiers(self):
        restored = RestoredImage(self.rows)
        result = audit(restored, self.inventory, now=int(NOW))
        self.assertEqual(result, {"state": "r1_restore_audit_passed", "erased_checked": 1,
                                  "held_checked": 1, "inventory_digest": digest(self.inventory),
                                  "checked_at": int(NOW)})
        self.assertEqual(restored.rows, self.rows)
        self.assertEqual(restored.mutations, [])

    def test_either_kind_can_be_explicitly_empty(self):
        held = audit(RestoredImage(self.rows), {**self.inventory, "erased": []})
        self.assertEqual(held["erased_checked"], 0)
        rows = {k: v for k, v in self.rows.items() if k not in (FENCE, RECEIPT)}
        removed = audit(RestoredImage(rows), {**self.inventory, "held": []})
        self.assertEqual(removed["held_checked"], 0)

    def test_refuses_stale_backup_even_if_only_a_user_or_detail_returns(self):
        detail = next(k for k in self.before if k[0] == "r1_n_counterparties")
        for restored in (RestoredImage({**self.rows, **self.before}),
                         RestoredImage(self.rows, self.user),
                         RestoredImage({**self.rows, detail: self.before[detail]})):
            with self.assertRaises((PermissionError, RuntimeError)):
                audit(restored, self.inventory)
            self.assertEqual(restored.mutations, [])

    def test_rejects_duplicate_or_incomplete_inventory_before_reads(self):
        erased = self.inventory["erased"][0]
        for bad in (
            {**self.inventory, "erased": [], "held": []},
            {**self.inventory, "held": self.inventory["held"] * 2},
            {**self.inventory, "held": [{"case": erased["case"]}]},
            {**self.inventory, "erased": [{**erased, "result": {**erased["result"], "source_review_digest": ""}}]},
            {"format": FORMAT, "erased": [erased]},
        ):
            with self.assertRaises((ValueError, PermissionError)):
                audit(lambda *_: self.fail("malformed inventory reached transport"), bad)

    def test_held_case_must_match_provider_and_fence(self):
        for key, update in ((FENCE, {"state": "active"}), (RECEIPT, {"policy_version": "changed"}),
                            (FENCE, {"mutation_nonce": "a" * 32}), (RECEIPT, None)):
            rows = deepcopy(self.rows)
            if update is None:
                del rows[key]
            else:
                rows[key].update(update)
            with self.assertRaises(PermissionError):
                audit(RestoredImage(rows), self.inventory)
        restored = RestoredImage(self.rows)
        restored.user["email"] = "changed@example.invalid"
        with self.assertRaises(PermissionError):
            audit(restored, self.inventory)

    def test_unlisted_receipt_or_fence_stops_reopening(self):
        for key in (FENCE, RECEIPT):
            rows = {k: v for k, v in self.rows.items() if k != key}
            with self.assertRaises(PermissionError):
                audit(RestoredImage(rows), {**self.inventory, "held": []})


if __name__ == "__main__":
    unittest.main()
