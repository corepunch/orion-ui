#!/usr/bin/env python3
"""Authenticated R1 accounting period lock contract; FakeREST only."""
import datetime
import sys
import time
import unittest
from copy import deepcopy
from pathlib import Path

HERE = Path(__file__).resolve().parent
APP = HERE.parent
sys.path.insert(0, str(APP / "appwrite/normalized"))
sys.path.insert(0, str(HERE))
from store import Store, Unresolved, Conflict, digest
from rest import Tables
from registry import Registry, DEMO_BOOK_NAME
from appwrite_normalized_test import FakeREST, ACCOUNT
from appwrite_own_bank_test import PROFILES, snapshot


class TestPeriodLockR1(unittest.TestCase):
    def book(self, profile="de-2026", demo=False):
        self.rest = FakeREST()
        source = snapshot(profile)
        db = Tables(self.rest, "ledger-normalized-test")
        if demo:
            now = time.time()
            self.rest.row_created_at = datetime.datetime.fromtimestamp(
                now - 30, datetime.timezone.utc).isoformat()
            store = Store(db, Registry(db), approved_seeds={digest(source)},
                          demo_expires_at=now + 120, demo_profile=profile)
            name = DEMO_BOOK_NAME
        else:
            store = Store(db, Registry(db))
            name = profile + ":Synthetic period QA"
        result = store.seed(ACCOUNT, name, "period-seed", source)
        self.store, self.name, self.book_id = store, name, result["b"]

    @staticmethod
    def lock_create(boundary):
        return [
            ["period_locks", 1, "c", {"ord": 1024, "closed_through": boundary}],
            ["period_closures", 1, "c", {"ord": 1024, "previous_through": "",
             "closed_through": boundary, "recorded_utc": "2027-02-01T10:11:12Z", "actor": ""}],
        ]

    @staticmethod
    def lock_advance(old, boundary):
        number = 2
        return [
            ["period_locks", 1, "u", {"closed_through": boundary}],
            ["period_closures", number, "c", {"ord": number * 1024,
             "previous_through": old, "closed_through": boundary,
             "recorded_utc": "2027-03-01T10:11:12Z", "actor": ""}],
        ]

    def test_create_advance_retry_and_reopen_all_four_profiles(self):
        for profile, _ in PROFILES:
            with self.subTest(profile=profile):
                self.book(profile)
                first = self.lock_create("2027-01-31")
                reply = self.store.save(ACCOUNT, self.book_id, 1, "close-jan", first)
                self.assertEqual(reply["r"], 2)
                self.assertEqual(self.store.save(ACCOUNT, self.book_id, 1, "close-jan", first), reply)
                second = self.lock_advance("2027-01-31", "2027-02-28")
                reply2 = self.store.save(ACCOUNT, self.book_id, 2, "close-feb", second)
                self.assertEqual(reply2["r"], 3)
                self.assertEqual(self.store.save(ACCOUNT, self.book_id, 2, "close-feb", second), reply2)
                opened = self.store.open(ACCOUNT, self.name)
                self.assertEqual(opened["r"], 3)
                self.assertEqual(opened["tables"]["period_locks"][0]["v"]["closed_through"], "2027-02-28")
                closures = [row["v"] for row in opened["tables"]["period_closures"]]
                self.assertEqual([(x["id"], row["o"], x["previous_through"], x["closed_through"])
                                  for x, row in zip(closures, opened["tables"]["period_closures"])],
                                 [(1, 1024, "", "2027-01-31"), (2, 2048, "2027-01-31", "2027-02-28")])
                for closure in closures:
                    self.assertRegex(closure["recorded_utc"], r"^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ$")
                    self.assertEqual(closure["actor"], "")
                with self.assertRaises(Conflict):
                    self.store.save(ACCOUNT, self.book_id, 1, "stale-lock", self.lock_create("2027-01-31"))

    def test_partial_stage_rolls_back_lock_and_closure_together(self):
        self.book()
        patch = self.lock_create("2027-01-31")
        self.rest.partial_stage = True
        with self.assertRaises(Unresolved):
            self.store.save(ACCOUNT, self.book_id, 1, "atomic-close", patch)
        opened = self.store.open(ACCOUNT, self.name)
        self.assertEqual(opened["r"], 1)
        self.assertEqual(opened["tables"]["period_locks"], [])
        self.assertEqual(opened["tables"]["period_closures"], [])
        self.assertEqual(self.store.save(ACCOUNT, self.book_id, 1, "atomic-close", patch)["r"], 2)

    def test_rejects_bad_pairs_dates_actor_and_non_advance_without_writes(self):
        self.book()
        good = self.lock_create("2027-01-31")
        bad = [
            good[:1], good[1:],
            self.lock_create("2027-02-30"), self.lock_create("2027-1-31"),
        ]
        for change in ({"closed_through": "2027-01-30"}, {"recorded_utc": "2027-02-29T10:11:12Z"},
                       {"recorded_utc": "2027-01-31"}, {"actor": "unexpected"}, {"ord": 17}):
            candidate = deepcopy(good)
            candidate[1][3].update(change)
            bad.append(candidate)
        for i, patch in enumerate(bad):
            with self.subTest(index=i):
                before = deepcopy(self.rest.rows)
                with self.assertRaises((ValueError, PermissionError, Conflict)):
                    self.store.save(ACCOUNT, self.book_id, 1, f"bad-pair-{i}", patch)
                self.assertEqual(self.rest.rows, before)
        self.store.save(ACCOUNT, self.book_id, 1, "first-close", good)
        for patch in (self.lock_advance("2027-01-31", "2027-01-15"),
                      self.lock_advance("2027-01-30", "2027-02-28"),
                      [["period_locks", 1, "d", {}]],
                      [["period_closures", 1, "d", {}]]):
            before = deepcopy(self.rest.rows)
            with self.assertRaises((ValueError, PermissionError, Conflict)):
                self.store.save(ACCOUNT, self.book_id, 2, "bad-advance", patch)
            self.assertEqual(self.rest.rows, before)

    def test_rejects_mixed_operations_and_demo_writes(self):
        self.book()
        patch = self.lock_create("2027-01-31")
        for mixed in (patch + [["organizations", 1, "u", {"name": "mixed"}]],
                      patch + [["documents", 1, "c", {"ord": 1024, "date": "2027-02-01"}]]):
            with self.assertRaises((ValueError, PermissionError)):
                self.store.save(ACCOUNT, self.book_id, 1, "mixed-close", mixed)
        self.book(demo=True)
        with self.assertRaises((ValueError, PermissionError)):
            self.store.save(ACCOUNT, self.book_id, 1, "demo-close", patch)

    def test_unposted_draft_blocks_cutoff_but_later_draft_is_allowed(self):
        self.book()
        draft = [["documents", 1, "c", {"ord": 1024, "doc_type_id": 2, "date": "2027-01-15",
                                           "exact_money": True, "posted": False}]]
        self.store.save(ACCOUNT, self.book_id, 1, "create-draft", draft)
        for day in ("2027-01-15", "2027-01-31"):
            with self.assertRaisesRegex(ValueError, "Unposted document"):
                self.store.save(ACCOUNT, self.book_id, 2, "close-over-draft", self.lock_create(day))
        self.assertEqual(self.store.open(ACCOUNT, self.name)["r"], 2)
        self.assertEqual(self.store.save(ACCOUNT, self.book_id, 2, "close-before-draft",
                                         self.lock_create("2027-01-14"))["r"], 3)
        for date in ("2027-01-14", "2027-01-13", "", None):
            with self.assertRaises(ValueError):
                self.store.save(ACCOUNT, self.book_id, 3, "backdate-draft",
                                [["documents", 1, "u", {"date": date}]])
        self.assertEqual(self.store.save(ACCOUNT, self.book_id, 3, "open-date",
                                         [["documents", 1, "u", {"date": "2027-01-16"}]])["r"], 4)

    def test_imported_boundary_without_closure_is_not_a_valid_book(self):
        source = snapshot("de-2026")
        source["tables"]["period_locks"].append({"id": 1, "closed_through": "2027-01-02"})
        db = Tables(FakeREST(), "ledger-normalized-test")
        store = Store(db, Registry(db), approved_seeds={digest(source)})
        name = "de-2026:Incomplete closure"
        book = store.seed(ACCOUNT, name, "test-fixture", source)["b"]
        with self.assertRaisesRegex(ValueError, "Ambiguous period"):
            store.open(ACCOUNT, name)
        with self.assertRaisesRegex(ValueError, "Ambiguous period"):
            store.save(ACCOUNT, book, 1, "new-draft", [["documents", 1, "c", {"ord": 1024, "date": "2027-01-03"}]])

    def test_incomplete_or_corrupt_history_refuses_extension(self):
        for fault in ("missing", "inconsistent", "owner"):
            self.book()
            self.store.save(ACCOUNT, self.book_id, 1, "first", self.lock_create("2027-01-31"))
            key, = [k for k in self.rest.rows if k[0] == "n_period_closures"]
            if fault == "missing":
                del self.rest.rows[key]
            elif fault == "inconsistent":
                self.rest.rows[key]["closed_through"] = "2027-01-30"
            else:
                self.rest.rows[key]["$permissions"] = ['read("any")']
            for limit in (256, 1):
                self.store.max_open_rows = limit
                with self.assertRaises((ValueError, PermissionError)):
                    self.store.open(ACCOUNT, self.name)
            before = deepcopy(self.rest.rows)
            with self.assertRaises((ValueError, PermissionError)):
                self.store.save(ACCOUNT, self.book_id, 2, "second", self.lock_advance("2027-01-31", "2027-02-28"))
            self.assertEqual(self.rest.rows, before)


if __name__ == "__main__":
    unittest.main()
