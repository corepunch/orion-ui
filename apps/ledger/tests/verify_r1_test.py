"""Offline R1 deployment verification and schema drift checks."""
import json
from pathlib import Path
import sys
import unittest
from urllib.parse import parse_qs, urlsplit

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "appwrite/normalized"))
from verify_r1 import OWNER_QA_DATABASE, specification, verify


class Readback(unittest.TestCase):
    def setUp(self):
        self.database = {"$id": OWNER_QA_DATABASE, "enabled": False}
        self.function = {"enabled": True, "execute": ["users"], "logging": False,
                         "scopes": ["rows.read", "rows.write"], "entrypoint": "main.py"}
        self.tables = [{"$id": spec["id"], "enabled": True, "rowSecurity": True, "$permissions": [],
                        "columns": [{**c, "array": False, "status": "available"} for c in spec["columns"]],
                        "indexes": [{**i, "status": "available", "columns": i["attributes"],
                                     "orders": i.get("orders", []), "lengths": [0]*len(i["attributes"])}
                                    for i in spec["indexes"]]} for spec in specification()]
        self.tables.append({"$id": "legacy"})

    def request(self, method, path, body):
        self.assertEqual((method, body), ("GET", None))
        db = "/tablesdb/" + OWNER_QA_DATABASE
        if path == db:
            return self.database
        if path.startswith(db + "/tables?"):
            queries = [json.loads(s) for s in parse_qs(urlsplit(path).query)["queries[]"]]
            after = [q["values"][0] for q in queries if q["method"] == "cursorAfter"]
            if after:
                self.assertEqual(after, [self.tables[14]["$id"]])
            return {"total": len(self.tables), "tables": self.tables[15:] if after else self.tables[:15]}
        self.assertIn(path, ("/functions/ledger-v5", "/functions/ledger-demo"))
        name = path.split("/")[-1]
        return {**self.function, "$id": name, "deploymentId": name + "-build"}

    def test_scoped_counts_and_active_roles(self):
        status = verify(self.request)
        self.assertEqual([status[k] for k in ("tables", "columns", "indexes")], [47, 580, 110])
        self.assertEqual(set(status["deployments"]), {"ledger-v5", "ledger-demo"})

    def test_permissions_schema_status_and_runtime_drift_fail(self):
        for fault in ("db", "table", "acl", "column", "index", "order", "duplicate", "scope",
                      "public", "disabled", "logging", "extra"):
            with self.subTest(fault=fault):
                self.setUp()
                table = self.tables[0]
                if fault == "db":
                    self.database["enabled"] = True
                elif fault == "table":
                    table["rowSecurity"] = False
                elif fault == "acl":
                    table["$permissions"] = ["read"]
                elif fault == "column":
                    table["columns"][0]["status"] = "processing"
                elif fault == "index":
                    table["indexes"][0]["columns"] = ["other"]
                elif fault == "order":
                    table["indexes"][0]["orders"] = ["DESC"]
                elif fault == "duplicate":
                    table["columns"].append(table["columns"][0])
                elif fault == "scope":
                    self.function["scopes"].append("users.write")
                elif fault == "public":
                    self.function["execute"] = ["any"]
                elif fault == "disabled":
                    self.function["enabled"] = False
                elif fault == "logging":
                    self.function["logging"] = True
                else:
                    self.tables.append({"$id": "r1_unexpected"})
                with self.assertRaises(ValueError):
                    verify(self.request)


if __name__ == "__main__":
    unittest.main()
