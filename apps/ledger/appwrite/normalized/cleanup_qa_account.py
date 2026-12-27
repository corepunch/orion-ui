"""Serialized operator cleanup for one confirmed disposable R1 account."""
from re import fullmatch
from urllib.parse import urlencode

from account_auth import timestamp
from account_lifecycle import INTENT, PENDING, RECEIPTS
from main import OWNER_QA_DATABASE, R1_POLICY, R1_PREFIX
from public_demo import SLOTS
from registry import ACCOUNTS, BOOKS, Registry, _hash, _key, _private_row, verified_identity
from rest import HTTPFailure, Tables
from schema import load_schema, schema_for
from store import canonical, digest, integer, rid

MAX_QA_ROWS = 1000
MAX_REQUEST_AGE_AT_CREATION = 3600


def _user(request, uid, created):
    try:
        user = request("GET", "/users/" + uid, None)
    except HTTPFailure as error:
        if error.status == 404:
            return None
        raise
    if (verified_identity({**user, "status": True}) != (uid, created)
            or user.get("email") != uid + "@example.invalid" or user.get("phone") != ""
            or user.get("mfa") is not False or user.get("labels") != []):
        raise PermissionError("User no longer matches the disposable QA identity")
    return user


def _verified_auth_inventory(request, uid):
    query = urlencode([("queries[]", canonical(
        {"method": "equal", "attribute": "userId", "values": [uid]}).decode()),
        ("queries[]", canonical({"method": "limit", "values": [1]}).decode())])
    path = "/users/" + uid
    for route, field in (("/users/identities?" + query, "identities"),
                         (path + "/passkeys", "passkeys"), (path + "/memberships", "memberships")):
        result = request("GET", route, None)
        if type(result.get("total")) is not int or result["total"] != 0 or result.get(field) != []:
            raise PermissionError("Unexpected QA account authentication or membership")
    result = request("GET", path + "/sessions", None)
    sessions = result.get("sessions")
    if (not isinstance(sessions, list) or type(result.get("total")) is not int or result["total"] != len(sessions)
            or any(session.get("userId") != uid or session.get("provider") != "email"
                   or session.get("factors") != ["password"] for session in sessions)):
        raise PermissionError("Unexpected QA account session")
    return len(sessions)


def _owned_rows(db, book, generation, schema, *, observe=None, limit=MAX_QA_ROWS):
    seed_id = rid(["seed-intent", book])
    intent = db.get("n_seed_intents", seed_id)
    if intent is not None:
        _private_row(intent)
        seed = intent.get("seed_key")
        if (intent.get("$id") != seed_id or intent.get("book_key") != book
                or intent.get("actor_generation") != generation or not isinstance(seed, str)
                or not fullmatch(r"[a-f0-9]{64}", seed)):
            raise PermissionError("Unexpected QA book seed")
    else:
        seed = None
    rows = []
    for table in schema_for(schema["version"], schema):
        logical = "n_" + table
        for row in db.all(logical, {"book_key": book}):
            _private_row(row)
            native = integer(row.get("id"))
            if (seed is None or row.get("book_key") != book or row.get("seed_key") != seed
                    or row.get("$id") != rid(["row", book, seed, table, native])):
                raise PermissionError("Unexpected QA native row")
            rows.append((logical, row["$id"]))
            if observe is not None:
                observe(logical, row)
            if len(rows) > limit:
                raise PermissionError("QA cleanup row cap exceeded")
    for row in db.all("n_revisions", {"book_key": book}):
        _private_row(row)
        if (seed is None or row.get("book_key") != book or row.get("seed_key") != seed or row.get("actor_generation") != generation
                or row.get("$id") != rid(["revision", book, integer(row.get("revision"))])):
            raise PermissionError("Unexpected QA revision")
        rows.append(("n_revisions", row["$id"]))
        if observe is not None:
            observe("n_revisions", row)
        if len(rows) > limit:
            raise PermissionError("QA cleanup row cap exceeded")
    if intent is not None:
        rows.append(("n_seed_intents", seed_id))
        if observe is not None:
            observe("n_seed_intents", intent)
    return rows


def cleanup_qa_account(request, *, uid, created_at, generation, request_id, now, book_keys=(), apply=False):
    """Use a dedicated admin transport and an exclusive operator lock.

    The caller must own the freshly provisioned account and its supplied book
    IDs, and serialize provisioning/cleanup so these identifiers are never
    reused. There is no conditional compare-and-delete on provider users.
    """
    if not isinstance(uid, str) or not fullmatch(r"r1qa-[a-f0-9]{24}", uid):
        raise PermissionError("Exact R1 QA user ID required")
    _, created = verified_identity({"status": True, "$id": uid, "$createdAt": created_at})
    _key(generation)
    if request_id != rid([INTENT, generation]):
        raise PermissionError("Exact deletion receipt ID required")
    if type(apply) is not bool or not isinstance(book_keys, (tuple, list)) or len(book_keys) > 4:
        raise ValueError("Invalid QA cleanup options")
    approved_books = {_key(book) for book in book_keys}
    if len(approved_books) != len(book_keys):
        raise ValueError("Duplicate approved QA book")
    old = Tables(request, OWNER_QA_DATABASE)
    db = Tables(request, OWNER_QA_DATABASE, prefix=R1_PREFIX)
    row_id = _hash(["account-generation", uid, created])[:32]
    slot_id = digest(["public-demo-v11", uid, created])
    if (old.list(ACCOUNTS, {"account_id": uid}, limit=1)
            or old.list(BOOKS, {"owner_generation": generation}, limit=1)
            or any(tables.list(SLOTS, {"identity": slot_id}, limit=1) for tables in (old, db))):
        raise PermissionError("Legacy or demo records associated with the QA account")
    user = _user(request, uid, created)
    generations = db.list(ACCOUNTS, {"account_id": uid}, limit=2)
    receipt = db.get(RECEIPTS, request_id)
    books = db.list(BOOKS, {"owner_generation": generation}, limit=len(approved_books) + 1)
    if any(row.get("$id") not in approved_books for row in books):
        raise PermissionError("Account owns an unapproved QA book")
    found_books = set()
    for book in books:
        key = book["$id"]
        Registry._book(book, key, generation)
        found_books.add(key)
    schema = load_schema()
    delete_rows = []
    for book in sorted(approved_books):
        rows = _owned_rows(db, book, generation, schema)
        if rows and book not in found_books:
            raise PermissionError("QA book ownership metadata unavailable")
        delete_rows.extend(rows)
        if book in found_books:
            delete_rows.append((BOOKS, book))
    if user is None and not generations and receipt is None and not delete_rows:
        return {"state": "absent", "rows": 0}
    if len(generations) != 1 or receipt is None:
        raise PermissionError("Exact fenced generation and pending receipt required")
    generation_row = generations[0]
    _private_row(generation_row)
    _private_row(receipt)
    _key(generation_row.get("mutation_nonce"))
    requested = receipt.get("requested_at")
    account_started = timestamp(created)
    if (generation_row.get("$id") != row_id or generation_row.get("account_created_at") != created
            or generation_row.get("generation") != generation or generation_row.get("state") != PENDING
            or receipt.get("$id") != request_id or receipt.get("generation") != generation
            or receipt.get("policy_version") != R1_POLICY or receipt.get("state") != "pending_review"
            or receipt.get("request_hash") != digest([INTENT, generation, R1_POLICY])
            or type(requested) is not int or not int(account_started) <= requested <= now
            or requested > account_started + MAX_REQUEST_AGE_AT_CREATION):
        raise PermissionError("QA account deletion evidence does not match")
    sessions = _verified_auth_inventory(request, uid) if user is not None else 0
    if not apply:
        return {"state": "planned", "rows": len(delete_rows) + 2, "sessions": sessions, "user": user is not None}
    if user is not None:
        path = "/users/" + uid
        request("DELETE", path + "/sessions", None)
        if _verified_auth_inventory(request, uid) or _user(request, uid, created) is None:
            raise PermissionError("QA session revocation or identity unconfirmed")
        request("DELETE", path, None)
        if _user(request, uid, created) is not None:
            raise RuntimeError("QA user deletion unconfirmed")
    for table, row in delete_rows:
        db.delete(table, row)
        if db.get(table, row) is not None:
            raise RuntimeError("QA row deletion unconfirmed")
    # Keep both durable anchors until all other removals are acknowledged.
    db.atomic([("delete", RECEIPTS, request_id, None), ("delete", ACCOUNTS, row_id, None)])
    if db.get(RECEIPTS, request_id) is not None or db.get(ACCOUNTS, row_id) is not None:
        raise RuntimeError("QA deletion evidence removal unconfirmed")
    return {"state": "deleted", "rows": len(delete_rows) + 2}
