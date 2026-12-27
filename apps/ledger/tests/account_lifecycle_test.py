"""Offline qualification of the packaged deletion intake and transaction fence."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import tempfile
import unittest

from account_lifecycle_preview_test import ACCOUNT, B, NOW, RECREATED, DurableREST, Gate, actor, commit, touch, txread
from account_lifecycle import ACCOUNTS, INTENT, PENDING, PREVIEW, RECEIPTS, LifecycleTables, lifecycle_dispatch
from registry import Registry
from rest import Tables
from store import Store, Unresolved
from appwrite_normalized_test import sample

DATABASE = "ledger-normalized-test"
POLICY = "isolated-test-policy-v1"


class LifecycleREST(DurableREST):
    def _transaction_row(self, table, row, txid):
        # The provider overlays its own staged writes onto the latest row.
        # The fixture separately checks its first-touch version at commit.
        result = super()._transaction_row(table, row, txid)
        live = self.rows.get((table, row))
        if table == ACCOUNTS and live is not None:
            result["state"] = live["state"]
        return result

    def _apply(self, data, op):
        if op["action"] == "delete":
            del data[self.key(op)]
        else:
            super()._apply(data, op)


class DeletionIntake(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name) / "rows.sqlite"
        self.transport = DurableREST(self.path)

    def db(self, account=ACCOUNT, transport=None):
        return LifecycleTables(transport or self.transport, DATABASE, account)

    def rpc(self, body, account=ACCOUNT, session=None, db=None, policy=POLICY):
        return lifecycle_dispatch(db or self.db(account), account, session or actor(account)[1], body, policy, NOW)

    def intent(self, account=ACCOUNT):
        status, preview = self.rpc({"o": PREVIEW}, account)
        self.assertEqual(status, 200)
        self.assertEqual(preview["state"], "confirmation_required")
        return {"o": INTENT, "confirmed": True, "policy_version": POLICY, "account_binding": preview["account_binding"]}

    def receipts(self):
        return [row for (table, _), row in self.transport.inspect()[0].items() if table == RECEIPTS]

    def test_explicit_intent_fresh_auth_and_exact_generation(self):
        intent = self.intent()
        for bad in ({**intent, "confirmed": 1}, {**intent, "account_id": ACCOUNT["$id"]}):
            self.assertEqual(self.rpc(bad)[0], 400)
        for bad in ({**intent, "policy_version": "obsolete"}, {**intent, "account_binding": "0"*64}):
            self.assertEqual(self.rpc(bad)[0], 409)
        for session in (actor(start=NOW-301)[1], actor(provider="anonymous")[1], actor(userId=B["$id"])[1]):
            with self.assertRaises(PermissionError):
                self.rpc(intent, session=session)
        for account in (B, RECREATED):
            self.assertEqual(self.rpc(intent, account)[0], 409)
            with self.assertRaises(PermissionError):
                self.rpc(intent, account, db=self.db())
        self.assertEqual(self.transport.inspect()[0], {})

        status, receipt = self.rpc(intent)
        self.assertEqual(status, 202)
        self.assertEqual(receipt["state"], "pending_review")
        self.assertEqual(self.rpc(intent, db=self.db(transport=DurableREST(self.path))), (202, receipt))
        self.assertEqual(self.rpc({"o": PREVIEW}, policy="replacement-policy"), (200, receipt))
        self.assertEqual(len(self.receipts()), 1)
        self.assertEqual(self.db().generation_row(require_active=False)["state"], PENDING)
        self.assertEqual(self.rpc({"o": PREVIEW}, RECREATED)[1]["state"], "confirmation_required")
        with self.assertRaises(PermissionError):
            self.db().generation_row()

    def test_migrated_generation_and_lost_commit_ack(self):
        old = Registry(Tables(self.transport, DATABASE)).register(ACCOUNT)
        intent = self.intent()
        self.assertNotIn("mutation_nonce", self.db().generation_row())
        self.transport.lost_commit = True
        status, receipt = self.rpc(intent)
        self.assertEqual(status, 202)
        self.assertEqual(self.receipts()[0]["generation"], old)
        self.assertEqual(self.rpc(intent), (202, receipt))
        self.assertEqual(len(self.receipts()), 1)

    def test_competing_exact_confirmation_returns_same_receipt(self):
        Registry(self.db()).register(ACCOUNT)
        intent = self.intent()
        blocked = DurableREST(self.path)
        gate = Gate(commit)
        blocked.before = gate
        with ThreadPoolExecutor(1) as pool:
            first = pool.submit(self.rpc, intent, db=self.db(transport=blocked))
            try:
                self.assertTrue(gate.entered.wait(5))
                second = self.rpc(intent)
            finally:
                gate.release.set()
            self.assertEqual(first.result(timeout=5), second)
        self.assertEqual(second[0], 202)
        self.assertEqual(len(self.receipts()), 1)

    def test_staged_read_failure_never_commits(self):
        intent = self.intent()
        self.transport.fail_tx_read = True
        with self.assertRaises(Unresolved):
            self.rpc(intent)
        self.assertEqual(self.receipts(), [])
        self.assertEqual(self.db().generation_row()["state"], "active")
        self.assertEqual({tx["status"] for tx in self.transport.inspect()[1].values()}, {"rolled_back"})

    def test_native_save_races_deletion_fence(self):
        for predicate, expected in ((touch, PermissionError), (txread, PermissionError), (commit, Unresolved)):
            with self.subTest(stage=predicate.__name__), tempfile.TemporaryDirectory() as tmp:
                self.path = Path(tmp) / "race.sqlite"
                self.transport = DurableREST(self.path)
                snapshot = sample()
                for table in snapshot["tables"]:
                    snapshot["tables"][table] = snapshot["tables"][table][:1] if table in (
                        "organizations", "counterparties") else []
                db = self.db()
                store = Store(db, Registry(db))
                book = store.seed(ACCOUNT, "ru-2026:Lifecycle", "seed", snapshot)["b"]
                intent = self.intent()
                blocked = LifecycleREST(self.path)
                gate = Gate(predicate)
                blocked.before = gate
                publishing = self.db(transport=blocked)
                writer = Store(publishing, Registry(publishing))
                with ThreadPoolExecutor(1) as pool:
                    write = pool.submit(writer.save, ACCOUNT, book, 1, "edit",
                                        [["counterparties", 1, "u", {"name": "Fenced mutation"}]])
                    try:
                        self.assertTrue(gate.entered.wait(5))
                        self.assertEqual(self.rpc(intent)[0], 202)
                    finally:
                        gate.release.set()
                    with self.assertRaises(expected):
                        write.result(timeout=5)
                rows = self.transport.inspect()[0].values()
                self.assertFalse(any(row.get("name") == "Fenced mutation" or row.get("revision") == 2 for row in rows))
                with self.assertRaises(PermissionError):
                    store.open(ACCOUNT, "ru-2026:Lifecycle")

    def test_supported_business_row_deletion_is_fenced(self):
        db = self.db(transport=LifecycleREST(self.path))
        Registry(db).register(ACCOUNT)
        db.create("example", "row", {"value": "business data"})
        db.atomic([("delete", "example", "row", None)])
        self.assertIsNone(db.get("example", "row"))
        db.create("example", "row", {"value": "business data"})
        self.assertEqual(self.rpc(self.intent())[0], 202)
        with self.assertRaises(PermissionError):
            db.atomic([("delete", "example", "row", None)])
        self.assertEqual(db.get("example", "row")["value"], "business data")

    def test_namespace_covers_bootstrap_and_all_transaction_operations(self):
        original = Registry(Tables(self.transport, DATABASE)).register(ACCOUNT)
        db = LifecycleTables(self.transport, DATABASE, ACCOUNT, prefix="r1_")
        self.assertIsNone(db.generation_row(allow_missing=True))
        scoped = Registry(db).register(ACCOUNT)
        self.assertNotEqual(scoped, original)
        status, preview = self.rpc({"o": PREVIEW}, db=db)
        self.assertEqual(status, 200)
        db.create("example", "row", {"value": "scoped data"})
        self.assertEqual(self.rpc({"o": INTENT, "confirmed": True, "policy_version": POLICY,
                                   "account_binding": preview["account_binding"]}, db=db)[0], 202)
        rows, txs = self.transport.inspect()
        self.assertEqual({table for table, _ in rows},
                         {ACCOUNTS, "r1_" + ACCOUNTS, "r1_example", "r1_" + RECEIPTS})
        self.assertEqual(rows[ACCOUNTS, db.account_row_id]["state"], "active")
        self.assertTrue(all(op["tableId"].startswith("r1_") for tx in txs.values() for op in tx["staged"]))

    def test_reserved_metadata_cannot_be_modified_as_business_data(self):
        db = self.db()
        Registry(db).register(ACCOUNT)
        for table in (ACCOUNTS, RECEIPTS):
            with self.assertRaises(PermissionError):
                db.atomic([("delete", table, db.account_row_id, None)])
            with self.assertRaises(PermissionError):
                db.delete(table, db.account_row_id)
        self.assertEqual(self.db().generation_row()["state"], "active")


if __name__ == "__main__":
    unittest.main()
