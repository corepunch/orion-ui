"""No network/real accounts; test independent registry against fake backend."""
from concurrent.futures import ThreadPoolExecutor
from copy import deepcopy
from pathlib import Path
import sys
from threading import RLock
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "appwrite" / "identity"))
from registry import Registry, Conflict, ACCOUNTS, BOOKS


class FakeBackend:
    def __init__(self):
        self.rows = {ACCOUNTS:{}, BOOKS:{}}
        self.lock = RLock()
        self.fail_once = False

    def get(self, table, rid):
        with self.lock:
            return deepcopy(self.rows[table].get(rid))

    def list(self, table, filters, limit=2):
        with self.lock:
            return [deepcopy(row) for row in self.rows[table].values()
                    if all(row.get(key) == value for key, value in filters.items())][:limit]

    def create(self, table, rid, data):
        with self.lock:
            if rid in self.rows[table]:
                raise Conflict("Duplicate row ID")
            keys = ("generation",) if table == ACCOUNTS else ("owner_generation", "name_hash")
            if any(all(row[k] == data[k] for k in keys) for row in self.rows[table].values()):
                raise Conflict("Duplicate unique index")
            row = {"$id":rid, "$permissions":[], **deepcopy(data)}
            self.rows[table][rid] = row
            if self.fail_once:
                self.fail_once = False
                raise ConnectionError("Lost acknowledgement")
            return deepcopy(row)


def account(uid="account-a", created="2026-01-01T00:00:00.001Z"):
    return {"$id":uid, "$createdAt":created, "status":True, "email":"same@example.invalid"}


class IdentityTests(unittest.TestCase):
    def setUp(self):
        self.store = FakeBackend()
        self.registry = Registry(self.store)
        self.a, self.b = account(), account("account-b")
        self.owner = self.registry.register(self.a)
        self.book = self.registry.create_book(self.a, "ru-2026:Company")

    def test_account_recreation_does_not_inherit_grants(self):
        recreated = account(created="2026-01-01T00:00:00.002Z")
        self.assertNotEqual(self.registry.register(recreated), self.owner)
        self.assertIsNone(self.registry.find_book(recreated, "ru-2026:Company"))
        for action in ("read", "export", "publish"):
            with self.assertRaises(PermissionError):
                self.registry.resolve_book(recreated,self.book,action)
        alternate = account(created="2026-01-01T00:00:00.001000+00:00")
        self.assertEqual(self.registry.register(alternate),self.owner)
        newbook = self.registry.create_book(recreated,"ru-2026:Company")
        self.assertNotEqual(newbook,self.book)
        self.assertEqual(len(self.store.rows[BOOKS]),2)

    def test_invalid_or_unverified_identity_fail_closed(self):
        for value in (None, {}, {"$id":"account-a","status":True},
                      {**self.a,"$createdAt":"invalid"}, {**self.a,"status":False}):
            with self.assertRaises(PermissionError): self.registry.register(value)
        self.assertEqual(len(self.store.rows[ACCOUNTS]),1)

    def test_no_caller_role_and_export_is_book_scoped(self):
        self.registry.register(self.b)
        other = self.registry.create_book(self.b,"ru-2026:Company")
        spoofed = {**self.b,"role":"owner","owner_generation":self.owner}
        for action in ("read","export","publish"):
            with self.assertRaises(PermissionError): self.registry.resolve_book(spoofed,self.book,action)
            self.assertEqual(self.registry.resolve_book(self.b,other,action)["$id"],other)
        with self.assertRaises(PermissionError): self.registry.resolve_book(self.a,self.book,"manage")
        self.assertEqual(self.registry.find_book(self.a,"ru-2026:Company"),self.book)
        with self.assertRaises(Conflict): self.registry.create_book(self.a,"ru-2026:Company")
        self.assertEqual(len(self.store.rows[BOOKS]),2)

    def test_fenced_or_unsafe_rows_fail_closed(self):
        row = next(iter(self.store.rows[ACCOUNTS].values()))
        row["state"] = "pending_deletion"
        with self.assertRaises(PermissionError): self.registry.resolve_book(self.a,self.book,"publish")
        self.assertEqual(len(self.store.rows[ACCOUNTS]),1)
        row["state"] = "active"
        self.store.rows[BOOKS][self.book]["state"] = "retained"
        with self.assertRaises(PermissionError): self.registry.resolve_book(self.a,self.book,"export")
        self.store.rows[BOOKS][self.book]["state"] = "active"
        self.store.rows[BOOKS][self.book]["$permissions"] = ["read(any)"]
        with self.assertRaises(PermissionError): self.registry.resolve_book(self.a,self.book,"read")

    def test_registration_concurrent_is_single_generation(self):
        recreated = account(created="2026-01-01T00:00:00.002Z")
        with ThreadPoolExecutor(max_workers=8) as pool:
            values = list(pool.map(self.registry.register,[recreated]*32))
        self.assertEqual(len(set(values)),1)
        self.assertEqual(len(self.store.rows[ACCOUNTS]),2)

    def test_book_create_concurrent_unique_and_wrong_name_read_only(self):
        self.assertIsNone(self.registry.find_book(self.a,"ru-2026:Not found"))
        self.assertIsNone(self.registry.find_book(self.b,"ru-2026:Company"))
        self.assertEqual(len(self.store.rows[ACCOUNTS]),1)
        with self.assertRaises(PermissionError): self.registry.resolve_book(self.b,self.book,"read")
        self.assertEqual(len(self.store.rows[ACCOUNTS]),1)
        self.assertEqual(len(self.store.rows[BOOKS]),1)
        def create(_):
            try: return self.registry.create_book(self.a,"ru-2026:Another")
            except Conflict: return None
        with ThreadPoolExecutor(max_workers=8) as pool:
            results=list(pool.map(create,range(32)))
        result=[r for r in results if r]
        self.assertEqual(len(result),1)
        self.assertEqual(self.registry.find_book(self.a,"ru-2026:Another"),result[0])
        self.assertEqual(len(self.store.rows[BOOKS]),2)

    def test_ambiguous_reply_does_not_reset_identity_or_clone_book(self):
        self.store.fail_once=True
        with self.assertRaises(ConnectionError): self.registry.register(self.b)
        generation=self.registry.register(self.b)
        self.assertEqual(self.registry.register(self.b),generation)
        self.assertEqual(len(self.store.rows[ACCOUNTS]),2)
        self.store.fail_once=True
        with self.assertRaises(ConnectionError): self.registry.create_book(self.b,"ru-2026:Lost reply")
        found=self.registry.find_book(self.b,"ru-2026:Lost reply")
        self.assertIsNotNone(found)
        with self.assertRaises(Conflict): self.registry.create_book(self.b,"ru-2026:Lost reply")
        self.assertEqual(len(self.store.rows[BOOKS]),2)


if __name__ == "__main__": unittest.main()
