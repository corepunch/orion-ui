"""Read-only comparison of the deployed Ledger R1 schema and access settings."""
import json
import os
import sys
import time
from urllib.parse import urlencode

from main import OWNER_QA_DATABASE, OWNER_QA_ENDPOINT, OWNER_QA_PROJECT, R1_PREFIX, transport
from provision_plan import HERE, capacity, expected_tables
from schema import load_schema
from store import canonical


def specification():
    registry = json.loads((HERE.parent / "identity/schema.json").read_text(encoding="utf-8"))
    return expected_tables(load_schema(), registry, r1=True)


def require(ok, message):
    if not ok:
        raise ValueError(message)


def keyed(items, key):
    result = {item[key]: item for item in items}
    require(len(items) == len(result), "Duplicate metadata")
    return result


def compare(actual, expected):
    live = keyed([t for t in actual if t["$id"].startswith(R1_PREFIX)], "$id")
    require(set(live) == {t["id"] for t in expected}, "R1 table inventory mismatch")
    for spec in expected:
        name = spec["id"]
        table = live[name]
        require(table["enabled"] is True and table["rowSecurity"] is True and table["$permissions"] == [],
                f"Unexpected table access on {name}")
        for group in ("columns", "indexes"):
            rows = keyed(table[group], "key")
            require(set(rows) == {x["key"] for x in spec[group]}, f"Unexpected {group} on {name}")
            for item in spec[group]:
                row = rows[item["key"]]
                tag = name + "." + item["key"]
                require(row["status"] == "available" and not row.get("error")
                        and row["type"] == item["type"], f"Unavailable or changed {tag}")
                if group == "columns":
                    require(row["required"] is item["required"] and row["array"] is False
                            and row.get("size") == item.get("size") and row.get("default") is None
                            and not row.get("encrypt") and not row.get("format"), f"Column drift on {tag}")
                else:
                    require(row["columns"] == item["attributes"] and row["orders"] == item.get("orders", [])
                            and not any(row["lengths"]), f"Index drift on {tag}")
    sizes = capacity(expected)
    return {"tables": len(sizes), "columns": sum(t["columns"] for t in sizes),
            "indexes": sum(t["indexes"] for t in sizes),
            "largest_estimated_inline_bytes": max(t["inline_estimate"] for t in sizes)}


def verify(request):
    def get(path):
        return request("GET", path, None)

    path = "/tablesdb/" + OWNER_QA_DATABASE
    database = get(path)
    require(database["$id"] == OWNER_QA_DATABASE and database["enabled"] is False,
            "Direct client database access must be disabled")
    tables = []
    # Bound readback even if the collection changes while enumerating.
    for _ in range(10):
        queries = [{"method": "limit", "values": [100]}]
        if tables:
            queries.append({"method": "cursorAfter", "values": [tables[-1]["$id"]]})
        page = get(path + "/tables?" + urlencode([("queries[]", canonical(q).decode()) for q in queries]))
        tables.extend(page["tables"])
        if len(tables) == page["total"]:
            break
        require(page["tables"] and len(tables) < page["total"], "Incomplete table inventory")
    else:
        raise ValueError("Table inventory exceeds operator bound")
    keyed(tables, "$id")
    result = compare(tables, specification())
    result["deployments"] = {}
    for name in ("ledger-v5", "ledger-demo"):
        function = get("/functions/" + name)
        require(function["$id"] == name and function["enabled"] is True and function["execute"] == ["users"]
                and function["logging"] is False and set(function["scopes"]) == {"rows.read", "rows.write"}
                and function["deploymentId"] and function["entrypoint"] == "main.py",
                f"Unexpected runtime or permissions on {name}")
        result["deployments"][name] = function["deploymentId"]
    return result


if __name__ == "__main__":
    try:
        rpc = transport(OWNER_QA_ENDPOINT, OWNER_QA_PROJECT, {"X-Appwrite-Key": os.environ["APPWRITE_API_KEY"]},
                        time.monotonic() + 90)
        print(json.dumps(verify(rpc), sort_keys=True))
    except ValueError as error:
        sys.exit(str(error))
    except Exception:
        sys.exit("R1 metadata could not be verified. Check the operator credential and network.")
