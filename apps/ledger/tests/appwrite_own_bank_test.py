#!/usr/bin/env python3
"""Narrow authenticated R1 own-bank-account contract; FakeREST only."""
import sys
import datetime
import time
import unittest
from copy import deepcopy
from pathlib import Path

HERE = Path(__file__).resolve().parent
APP = HERE.parent
sys.path.insert(0, str(APP / "appwrite/normalized"))
sys.path.insert(0, str(HERE))
from store import Store, Unresolved, Conflict, require_statement_account, digest
from rest import Tables
from registry import Registry, DEMO_BOOK_NAME
from schema import schema_for
from appwrite_normalized_test import FakeREST, ACCOUNT


PROFILES = (
    ("de-2026", "DE36" + "0" * 18),
    ("gb-2026", "GB56ZZZZ00000000000000"),
    ("ie-2026", "IE29ZZZZ00000000000000"),
    ("mt-2026", "MT91ZZZZ000000000000000000000AZ"),
)


def snapshot(profile):
    tables = {name: [] for name in schema_for(11)}
    tables["organizations"] = [{"id": 1, "name": "Synthetic QA", "country_code": profile[:2].upper()}]
    return {"root": {"orion-version": "11"}, "tables": tables}


class TestOwnBankR1(unittest.TestCase):
    def book(self, profile):
        self.rest = FakeREST()
        self.source = snapshot(profile)
        db = Tables(self.rest, "ledger-normalized-test")
        self.store = Store(db, Registry(db))
        self.name = profile + ":Synthetic own account QA"
        result = self.store.seed(ACCOUNT, self.name, "seed", self.source)
        self.book_id = result["b"]
        self.assertEqual(self.store.open(ACCOUNT, self.name)["tables"]["bank_accounts"], [])

    @staticmethod
    def own_patch(iban, **overrides):
        row = {"ord": 1024, "organization_id": 1, "counterparty_id": 0,
               "currency_id": 0, "name": "Synthetic own account", "number": iban}
        row.update(overrides)
        return [["bank_accounts", 1, "c", row]]

    def test_one_domestic_own_account_create_retry_and_reopen(self):
        for profile, iban in PROFILES:
            with self.subTest(profile=profile):
                self.book(profile)
                patch = self.own_patch(iban)
                reply = self.store.save(ACCOUNT, self.book_id, 1, "own-account", patch)
                self.assertEqual(reply["r"], 2)
                self.assertEqual(self.store.save(ACCOUNT, self.book_id, 1, "own-account", patch), reply)
                rows = self.store.open(ACCOUNT, self.name)["tables"]["bank_accounts"]
                self.assertEqual(len(rows), 1)
                self.assertEqual(rows[0]["v"]["number"], iban)
                self.assertEqual(rows[0]["v"]["organization_id"], 1)
                self.assertEqual(rows[0]["v"]["currency_id"], 0)
                self.assertEqual(self.store.open(ACCOUNT, self.name)["r"], 2)
                with self.assertRaises(Conflict):
                    self.store.save(ACCOUNT, self.book_id, 1, "own-account", self.own_patch(iban, name="changed"))
                with self.assertRaises(Conflict):
                    self.store.save(ACCOUNT, self.book_id, 1, "stale", patch)
                for bad in (iban[:2]+"00"+iban[4:], iban[:-1], iban+"0", iban.lower()):
                    with self.assertRaises(ValueError):
                        require_statement_account(profile, {"organization_id": 1, "number": bad})

    def test_demo_cannot_add_an_own_account_and_seed_cannot_import_one(self):
        profile, iban = PROFILES[0]
        self.book(profile)
        source = snapshot(profile)
        source["tables"]["bank_accounts"] = [{"id": 1, "organization_id": 1, "number": iban}]
        with self.assertRaises(ValueError):
            self.store.seed(ACCOUNT, profile+":Unreviewed", "unreviewed", source)
        source = snapshot(profile)
        now = time.time()
        self.rest.row_created_at = datetime.datetime.fromtimestamp(now-30, datetime.timezone.utc).isoformat()
        db = Tables(self.rest, "ledger-normalized-test")
        demo = Store(db, Registry(db), approved_seeds={digest(source)}, demo_expires_at=now+120, demo_profile=profile)
        result = demo.seed(ACCOUNT, DEMO_BOOK_NAME, "demo", source)
        with self.assertRaisesRegex(ValueError, "initial own account"):
            demo.save(ACCOUNT, result["b"], 1, "demo-iban", self.own_patch(iban))

    def test_staged_failure_rolls_back_without_publishing_account(self):
        profile, iban = PROFILES[0]
        self.book(profile)
        self.rest.partial_stage = True
        with self.assertRaises(Unresolved):
            self.store.save(ACCOUNT, self.book_id, 1, "rollback-account", self.own_patch(iban))
        self.assertEqual(self.store.open(ACCOUNT, self.name)["r"], 1)
        self.assertEqual(self.store.open(ACCOUNT, self.name)["tables"]["bank_accounts"], [])
        self.assertEqual(self.store.save(ACCOUNT, self.book_id, 1, "rollback-account", self.own_patch(iban))["r"], 2)

    def test_rejects_non_own_second_tampered_and_mutating_account(self):
        profile, iban = PROFILES[0]
        self.book(profile)
        good = self.own_patch(iban)
        invalid = [
            self.own_patch("DE00" + "0" * 18),
            self.own_patch("GB56ZZZZ00000000000000"),
            self.own_patch(iban, organization_id=2),
            self.own_patch(iban, counterparty_id=1),
            self.own_patch(iban, currency_id=2),
            self.own_patch(iban, bank="Synthetic bank"),
            self.own_patch(iban, swift="QADETEST"),
            self.own_patch(iban, corr_account="123"),
            self.own_patch(iban, bank_id=1),
            [["bank_accounts", 2, "c", {**good[0][3], "ord": 2048}]],
            good + [["organizations", 1, "u", {"name": "mixed write"}]],
            [["bank_allocations", 1, "c", {"ord": 1024, "amount": "1.00"}]],
            [["bank_accounts", 1, "u", {"number": iban}]],
            [["bank_accounts", 1, "d", {}]],
            [["bank_accounts", 1, "c", {**good[0][3], "id": 9}]],
        ]
        for i, patch in enumerate(invalid):
            with self.subTest(patch=patch):
                before = deepcopy(self.rest.rows)
                request_count = len(self.rest.requests)
                with self.assertRaises((ValueError, PermissionError)):
                    self.store.save(ACCOUNT, self.book_id, 1, f"deny-{i}", patch)
                self.assertEqual(self.rest.rows, before)
                self.assertFalse(any(method == "POST" for method, _, _ in self.rest.requests[request_count:]))
        self.store.save(ACCOUNT, self.book_id, 1, "valid-once", good)
        for patch in (self.own_patch(iban, name="tampered"), self.own_patch("DE00" + "0" * 18)):
            with self.assertRaises((ValueError, PermissionError)):
                self.store.save(ACCOUNT, self.book_id, 2, "tamper-existing", patch)
        for change in ([["bank_accounts", 1, "u", {"name": "updated"}]],
                       [["bank_accounts", 1, "d", {}]],
                       [["bank_accounts", 2, "c", {**good[0][3], "ord": 2048}]]):
            with self.assertRaises(ValueError):
                self.store.save(ACCOUNT, self.book_id, 2, "blocked", change)
        self.assertEqual(self.store.open(ACCOUNT, self.name)["r"], 2)


if __name__ == "__main__":
    unittest.main()
