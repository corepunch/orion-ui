"""Private, serialized operator for one reviewed R1 erasure. Never a Function RPC.

The case file is sensitive. Keep it in restricted operator storage. Approval
belongs to the operator's external review system. A digest binds that decision
to a snapshot, it does not authenticate the reviewer or decide a retention rule.
"""
import json
import os
import re
import sys
import time

# Load the Function entrypoint first so its source-tree identity modules resolve.
from main import OWNER_QA_DATABASE, OWNER_QA_ENDPOINT, OWNER_QA_PROJECT, R1_POLICY, strict_loads, transport
from account_auth import timestamp
from account_lifecycle import INTENT, RECEIPTS
from cleanup_qa_account import _verified_auth_inventory
from deletion_review import (_REQUEST_ID, _read_only, _resolve_request, inventory_deletion_review,
                             review_tables)
from public_demo import SLOTS
from registry import ACCOUNTS, BOOKS, DEMO_BOOK_HASH, _hash, _key, verified_identity
from rest import HTTPFailure, Tables
from schema import load_schema, schema_for
from store import MAX_DATA_OPS, digest, rid

PROFILES = {"de-2026", "gb-2026", "ie-2026", "mt-2026"}
FORMAT = "ledger.r1-reviewed-erasure.v1"
ANCHORS = {ACCOUNTS, RECEIPTS, BOOKS, "n_seed_intents"}


def _provider(request, uid, created):
    try:
        user = request("GET", "/users/" + uid, None)
    except HTTPFailure as error:
        if error.status != 404:
            raise
        return None
    if (verified_identity({**user, "status": True}) != (uid, created)
            or not isinstance(user.get("email"), str) or not user["email"]
            or user.get("phone") != "" or user.get("labels") != [] or user.get("mfa") is not False):
        raise PermissionError("Changed identity or unsupported authentication")
    return digest([uid, created, user["email"], user.get("emailVerification")])


def _snapshot(request, request_id, now):
    if not isinstance(request_id, str) or not _REQUEST_ID.fullmatch(request_id):
        raise ValueError("Invalid request")
    db = review_tables(request)
    receipt, account, uid, created, generation = _resolve_request(db, request_id)
    if int(timestamp(created)) > receipt["requested_at"]:
        raise PermissionError("Request predates provider identity")
    old = Tables(request, OWNER_QA_DATABASE)
    identity = digest(["public-demo-v11", uid, created])
    if (old.list(ACCOUNTS, {"account_id": uid}, limit=1)
            or old.list(BOOKS, {"owner_generation": generation}, limit=1)
            or any(t.list(SLOTS, {"identity": identity}, limit=1) for t in (old, db))):
        raise PermissionError("Legacy or guest identity requires separate review")
    provider = _provider(request, uid, created)
    if provider is not None:
        _verified_auth_inventory(request, uid)
    books, bindings, targets = [], [], []

    def capture(table, row):
        if table == BOOKS:
            if row["profile"] not in PROFILES or row["name_hash"] == DEMO_BOOK_HASH:
                raise PermissionError("Unsupported book")
            books.append(row["$id"])
        bindings.append(digest([table, row]))
        # Retain every ownership marker through the last transaction. Delete
        # revisions newest first so a retry still has a contiguous history.
        targets.append((table in ANCHORS, table, -row.get("revision", 0) if table == "n_revisions" else 0,
                        row["$id"]))

    review = inventory_deletion_review(db, uid=uid, created_at=created, generation=generation,
        request_id=request_id, policy_version=R1_POLICY, now=now, observe=capture)
    if (len(bindings) != review["row_count"] or len(set(bindings)) != len(bindings)
            or 2 * len(books) + 2 > MAX_DATA_OPS + 1):
        raise PermissionError("Ambiguous inventory or too many anchors for one commit")
    if (db.get(ACCOUNTS, account["$id"]) != account or db.get(RECEIPTS, request_id) != receipt
            or _provider(request, uid, created) != provider):
        raise PermissionError("Identity or request changed during inventory")
    case = {"format": FORMAT, "request_id": request_id, "uid": uid, "created": created,
            "generation": generation, "policy": R1_POLICY, "provider": provider,
            "books": sorted(books), "bindings": sorted(bindings), "counts": review["counts_by_table"]}
    return case, sorted(targets), account, receipt


def prepare(request, request_id, *, now=None):
    """Return a private review case. No provider writes are possible."""
    case, _, _, _ = _snapshot(_read_only(request), request_id, int(time.time()) if now is None else now)
    if case["provider"] is None:
        raise PermissionError("Missing identity at initial review")
    return {"case": case, "case_digest": digest(case)}


def _verify_absent(request, case):
    db = review_tables(request)
    uid, generation = case["uid"], case["generation"]
    if (_provider(request, uid, case["created"]) is not None
            or db.get(RECEIPTS, case["request_id"]) is not None
            or db.list(ACCOUNTS, {"account_id": uid}, limit=1)
            or db.list(ACCOUNTS, {"generation": generation}, limit=1)
            or db.list(BOOKS, {"owner_generation": generation}, limit=1)
            or any(db.list(t, {"actor_generation": generation}, limit=1)
                   for t in ("n_seed_intents", "n_revisions"))):
        raise RuntimeError("Account removal unconfirmed")
    schema = load_schema()
    tables = ["n_" + name for name in schema_for(schema["version"], schema)]
    for book in case["books"]:
        if (db.get(BOOKS, book) is not None
                or any(db.list(t, {"book_key": book}, limit=1)
                       for t in [*tables, "n_seed_intents", "n_revisions"])):
            raise RuntimeError("Book removal unconfirmed")


def verified_result(result):
    """Validate the shape of the restricted operator record, without making provider calls."""
    return (isinstance(result, dict) and result.get("state") == "r1_identity_and_rows_absent"
            and result.get("customer_notification_pending") is True
            and type(result.get("verified_at")) is int and result["verified_at"] > 0
            and type(result.get("reviewed_rows")) is int and result["reviewed_rows"] > 0
            and isinstance(result.get("review_reference"), str)
            and re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9._-]{0,95}", result["review_reference"]) is not None
            and isinstance(result.get("case_digest"), str)
            and re.fullmatch(r"[0-9a-f]{64}", result["case_digest"]) is not None)


def check_restore(request, case, result):
    """Recheck a previously erased generation before reopening a restored R1 database.

    The private case and result must come from the independent operator record,
    outside the backup being checked. No restored rows or users are modified.
    """
    if (case.get("format") != FORMAT or case.get("policy") != R1_POLICY
            or not verified_result(result)
            or result.get("case_digest") != digest(case)
            or result.get("reviewed_rows") != len(case["bindings"])
            or case["request_id"] != rid([INTENT, _key(case["generation"])])
            or len(case["books"]) != case["counts"].get(BOOKS, 0)
            or len(set(case["books"])) != len(case["books"])):
        raise PermissionError("Expected the original reviewed case and verified removal result")
    verified_identity({"status": True, "$id": case["uid"], "$createdAt": case["created"]})
    for book in case["books"]:
        _key(book)
    _verify_absent(_read_only(request), case)
    return {"state": "previous_erasure_verified", "case_digest": result["case_digest"],
            "checked_at": int(time.time())}


def erase(request, case, approval, *, now=None):
    """Apply a specific external decision under exclusive operator control.

    Never use user-supplied row IDs for writes. A restart can only remove
    remaining verified members of the originally approved snapshot.
    """
    now = int(time.time()) if now is None else now
    if (case.get("format") != FORMAT or case.get("policy") != R1_POLICY or not case.get("provider")
            or approval.get("case_digest") != digest(case) or approval.get("decision") != "erase"
            or approval.get("no_retention_holds") is not True
            or approval.get("external_sources_reviewed") is not True
            or not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9._-]{0,95}", approval.get("review_reference", ""))):
        raise PermissionError("Explicit scoped erasure review required")
    uid, created = verified_identity({"status": True, "$id": case["uid"], "$createdAt": case["created"]})
    request_id = case["request_id"]
    if (request_id != rid([INTENT, _key(case["generation"])]) or created != case["created"]
            or any(_key(b) != b for b in case["books"])):
        raise PermissionError("Invalid case identity")
    db = review_tables(request)
    if db.get(RECEIPTS, request_id) is not None:
        current, targets, account, receipt = _snapshot(_read_only(request), request_id, now)
        if current["provider"] is not None:
            if current != case:
                raise PermissionError("Inventory changed since review")
            path = "/users/" + uid
            request("DELETE", path + "/sessions", None)
            if (_verified_auth_inventory(request, uid) or _provider(request, uid, created) != case["provider"]
                    or db.get(ACCOUNTS, account["$id"]) != account or db.get(RECEIPTS, request_id) != receipt):
                raise PermissionError("Session revocation or account fence unconfirmed")
            request("DELETE", path, None)
        elif (any(current[k] != case[k] for k in current if k not in ("bindings", "counts", "provider"))
              or not set(current["bindings"]).issubset(case["bindings"])):
            raise PermissionError("Remaining data outside original review")
        while targets:
            if (_provider(request, uid, created) is not None or db.get(ACCOUNTS, account["$id"]) != account
                    or db.get(RECEIPTS, request_id) != receipt):
                raise PermissionError("Identity or pending request changed")
            count = MAX_DATA_OPS + 1
            if len(targets) > count:
                count = min(count, sum(not item[0] for item in targets))
            batch, targets = targets[:count], targets[count:]
            db.atomic([("delete", table, key, None) for _, table, _, key in batch])
    _verify_absent(_read_only(request), case)
    return {"state": "r1_identity_and_rows_absent", "case_digest": digest(case),
            "review_reference": approval["review_reference"], "reviewed_rows": len(case["bindings"]),
            "verified_at": int(time.time()), "customer_notification_pending": True}


def cli():
    import fcntl
    if sys.argv[1:] not in (["prepare"], ["apply"], ["check-restore"]):
        raise ValueError("Expected prepare, apply or check-restore")
    request = transport(OWNER_QA_ENDPOINT, OWNER_QA_PROJECT, {"X-Appwrite-Key": os.environ["APPWRITE_API_KEY"]},
                        time.monotonic() + 1800)
    # Operators must also serialize provisioning and deletion across hosts.
    with open(__file__, "rb") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        if sys.argv[1] == "prepare":
            if sys.stdout.isatty():
                raise PermissionError("Redirect the case into restricted storage")
            result = prepare(request, sys.stdin.read().strip())
        else:
            data = strict_loads(sys.stdin.read())
            if sys.argv[1] == "check-restore":
                result = check_restore(request, data["case"], data["result"])
            else:
                result = erase(request, data["case"], data["approval"])
        print(json.dumps(result, sort_keys=True, separators=(",", ":")))


if __name__ == "__main__":
    try:
        cli()
    except Exception:
        sys.exit("Operator stopped. Reconcile this case before retrying. No identifiers emitted.")
