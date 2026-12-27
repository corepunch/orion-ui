"""Read-only pre-reopen audit for a restored normalized R1 database.

The operator inventory is independently retained outside the backup. This
checks its listed erasures and held deletion requests; it cannot prove that
the inventory itself is complete or that other external data sources are
complete.
"""
import json
import os
import re
import sys
import time

from main import OWNER_QA_ENDPOINT, OWNER_QA_PROJECT, strict_loads, transport
import erase_reviewed_account as erasure
from account_lifecycle import PENDING, RECEIPTS
from deletion_review import _read_only, review_tables
from registry import ACCOUNTS
from store import digest

FORMAT = "ledger.r1-restore-audit.v1"
MAX_ENTRIES = 1000


def _inventory(value):
    if (type(value) is not dict or set(value) != {"format", "erased", "held"}
            or value.get("format") != FORMAT):
        raise ValueError("Invalid restore audit inventory")
    erased, held = value["erased"], value["held"]
    if (type(erased) is not list or type(held) is not list or not (erased or held)
            or len(erased) + len(held) > MAX_ENTRIES):
        raise ValueError("Restore audit inventory must contain bounded erasure and hold entries")
    requests, users, books = set(), set(), set()
    for entries, keys in ((erased, {"case", "result"}), (held, {"case"})):
        for entry in entries:
            if type(entry) is not dict or set(entry) != keys:
                raise ValueError("Invalid restore audit entry")
            case = entry["case"]
            if not erasure.reviewed_case(case):
                raise PermissionError("Invalid reviewed R1 case")
            if "result" in entry:
                result = entry["result"]
                if (not erasure.reviewed_result_for_case(case, result)
                        or not isinstance(result.get("source_review_digest"), str)
                        or not re.fullmatch(r"[a-f0-9]{64}", result["source_review_digest"])):
                    raise PermissionError("Missing or inconsistent removal evidence")
            if case["request_id"] in requests or case["uid"] in users or books.intersection(case["books"]):
                raise PermissionError("Conflicting reviewed R1 cases")
            requests.add(case["request_id"])
            users.add(case["uid"])
            books.update(case["books"])
    return erased, held


def _check_pending(request, held):
    """Refuse an unlisted pending request, an orphan fence or a lost hold."""
    db = review_tables(request)
    for table, state, field, key in ((RECEIPTS, "pending_review", "$id", "request_id"),
                                     (ACCOUNTS, PENDING, "generation", "generation")):
        remaining = {entry["case"][key] for entry in held}
        cursor = None
        while True:
            rows = db.page(table, {"state": state}, None, 24, cursor)
            if not rows:
                break
            for row in rows:
                if row.get(field) not in remaining:
                    raise PermissionError("Unexpected pending record in restored database")
                remaining.remove(row[field])
            cursor = rows[-1]["$id"]
        if remaining:
            raise PermissionError("Missing pending record in restored database")


def audit(request, inventory, *, now=None):
    """Check externally recorded erasures and pending holds without writes."""
    erased, held = _inventory(inventory)
    checked_at = int(time.time()) if now is None else now
    if type(checked_at) is not int or checked_at <= 0:
        raise ValueError("Invalid audit clock")
    readonly = _read_only(request)
    _check_pending(readonly, held)
    for entry in erased:
        erasure.check_restore(readonly, entry["case"], entry["result"])
    for entry in held:
        expected = entry["case"]
        current = erasure.prepare(readonly, expected["request_id"], now=checked_at)
        if current.get("case_digest") != digest(expected) or current.get("case") != expected:
            raise PermissionError("Held R1 inventory changed since review")
    return {"state": "r1_restore_audit_passed", "erased_checked": len(erased),
            "held_checked": len(held), "inventory_digest": digest(inventory), "checked_at": checked_at}


def cli():
    import fcntl
    if sys.argv[1:]:
        raise ValueError("Expected no arguments")
    if sys.stdout.isatty():
        raise PermissionError("Redirect the restricted audit result")
    request = transport(OWNER_QA_ENDPOINT, OWNER_QA_PROJECT, {"X-Appwrite-Key": os.environ["APPWRITE_API_KEY"]},
                        time.monotonic() + 1800)
    # Share the local lock with prepare/apply, including across CLI processes.
    with open(erasure.__file__, "rb") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        result = audit(request, strict_loads(sys.stdin.read()))
        print(json.dumps(result, sort_keys=True, separators=(",", ":")))


if __name__ == "__main__":
    try:
        cli()
    except Exception:
        sys.exit("Restore audit stopped. Reconcile the restricted inventory before reopening. No identifiers emitted.")
