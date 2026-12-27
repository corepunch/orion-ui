"""Read-only, anonymized inventory for one pending account deletion request.

This module produces evidence for an operator review. It does not decide a
retention policy and cannot remove or change provider data.
"""
import json
import os
import re
import sys
import time

# Load the Function entrypoint first so its source-tree identity modules resolve.
from main import OWNER_QA_DATABASE, OWNER_QA_ENDPOINT, OWNER_QA_PROJECT, R1_POLICY, R1_PREFIX, transport
from account_lifecycle import INTENT, PENDING, RECEIPTS
from cleanup_qa_account import _owned_rows
from registry import ACCOUNTS, BOOKS, Registry, _hash, _key, _private_row, verified_identity
from schema import load_schema, schema_for
from account_auth import timestamp
from rest import Tables
from store import digest, rid

MAX_REVIEW_ROWS = 9000
_POLICY = re.compile(r"[A-Za-z0-9][A-Za-z0-9._-]{0,63}\Z")
_REQUEST_ID = re.compile(r"[a-f0-9]{36}\Z")
MAX_BOOKS = 100


def inventory_deletion_review(db, *, uid, created_at, generation, request_id,
                              policy_version, now, schema=None, observe=None):
    """Return an anonymized inventory, or fail closed on ambiguous evidence.

    `db` is an injected, read-only-use Tables adapter scoped to one isolated
    database and namespace. Identity and generation arguments must come from
    trusted operator intake; policy version is checked as receipt evidence,
    never used as an ownership signal.
    """
    _, created = verified_identity({"status": True, "$id": uid, "$createdAt": created_at})
    _key(generation)
    if request_id != rid([INTENT, generation]):
        raise PermissionError("Exact deletion request required")
    if not isinstance(policy_version, str) or not _POLICY.fullmatch(policy_version):
        raise ValueError("Invalid policy version")
    if type(now) is not int or now <= 0:
        raise ValueError("Invalid review clock")

    account_id = _hash(["account-generation", uid, created])[:32]
    generations = db.list(ACCOUNTS, {"account_id": uid}, limit=2)
    receipt = db.get(RECEIPTS, request_id)
    if len(generations) != 1 or receipt is None:
        raise PermissionError("Exact account generation and deletion request required")
    account = generations[0]
    _private_row(account)
    _private_row(receipt)
    _key(account.get("mutation_nonce"))
    requested = receipt.get("requested_at")
    if (account.get("$id") != account_id or account.get("account_created_at") != created
            or account.get("generation") != generation or account.get("state") != PENDING
            or receipt.get("$id") != request_id or receipt.get("generation") != generation
            or receipt.get("state") != "pending_review" or receipt.get("policy_version") != policy_version
            or receipt.get("request_hash") != digest([INTENT, generation, policy_version])
            or type(requested) is not int or requested <= 0 or requested > now):
        raise PermissionError("Deletion request does not match the fenced account generation")

    if observe is not None:
        observe(ACCOUNTS, account)
        observe(RECEIPTS, receipt)
    books = db.list(BOOKS, {"owner_generation": generation}, limit=MAX_BOOKS + 1)
    if len(books) > MAX_BOOKS:
        raise PermissionError("Account book inventory exceeds review bound")
    book_ids = set()
    for book in books:
        key = book.get("$id")
        if key in book_ids:
            raise PermissionError("Ambiguous account book ownership")
        Registry._book(book, key, generation)
        book_ids.add(key)
        if observe is not None:
            observe(BOOKS, book)

    schema = load_schema() if schema is None else schema
    schema_for(schema["version"], schema)
    counts = {"account_generations": 1, "account_deletion_requests": 1, "books": len(books)}
    total = 2 + len(books)
    for book_key in sorted(book_ids):
        numbers = []
        def capture(table, row):
            if table == "n_revisions":
                numbers.append(row["revision"])
            if observe is not None:
                observe(table, row)
        owned = _owned_rows(db, book_key, generation, schema, observe=capture,
                            limit=MAX_REVIEW_ROWS - total)
        if not owned or owned[-1][0] != "n_seed_intents":
            raise PermissionError("Book seed ownership evidence unavailable")
        for logical, _ in owned:
            counts[logical] = counts.get(logical, 0) + 1
        total += len(owned)
        if total > MAX_REVIEW_ROWS:
            raise PermissionError("Deletion review inventory exceeds bound")
        if sorted(numbers) != list(range(1, len(numbers) + 1)):
            raise PermissionError("Revision history is incomplete")
    orphan_revisions = db.all("n_revisions", {"actor_generation": generation})
    if any(row.get("book_key") not in book_ids for row in orphan_revisions):
        raise PermissionError("Orphan revision history found")
    orphan_intents = db.all("n_seed_intents", {"actor_generation": generation})
    if any(row.get("book_key") not in book_ids for row in orphan_intents):
        raise PermissionError("Orphan book seed evidence found")

    return {
        "format": "ledger.account-deletion-review.v1",
        "state": "inventory_only",
        "request_state": "pending_review",
        "policy_version": policy_version,
        "counts_by_table": dict(sorted(counts.items())),
        "row_count": total,
        "blockers": [
            "retention_policy_review_incomplete",
            "external_logs_and_backups_review_incomplete",
            "provider_identity_removal_not_performed",
            "deletion_confirmation_not_performed",
            "global_orphan_native_rows_not_certified",
            "other_data_sources_not_inventoried_or_certified",
        ],
        "erasure_performed": False,
    }


def _read_only(request):
    def get_only(method, path, body):
        if method != "GET" or body is not None:
            raise PermissionError("Deletion review transport is read-only")
        return request(method, path, body)
    return get_only


def _resolve_request(db, request_id):
    receipt = db.get(RECEIPTS, request_id)
    if not isinstance(receipt, dict) or receipt.get("$id") != request_id:
        raise PermissionError("Deletion request unavailable")
    _private_row(receipt)
    generation = _key(receipt.get("generation"))
    candidates = db.list(ACCOUNTS, {"generation": generation}, limit=2)
    if len(candidates) != 1:
        raise PermissionError("Deletion generation is ambiguous")
    account = candidates[0]
    _private_row(account)
    uid = account.get("account_id")
    created = account.get("account_created_at")
    user_id, canonical_created = verified_identity({"status": True, "$id": uid, "$createdAt": created})
    if (account.get("$id") != _hash(["account-generation", user_id, canonical_created])[:32]
            or account.get("state") != PENDING):
        raise PermissionError("Deletion generation is not fenced")
    return receipt, account, user_id, created, generation


def review_tables(request):
    db = Tables(request, OWNER_QA_DATABASE, prefix=R1_PREFIX)
    # A supervised inventory scans every typed table even for empty books.
    # Keep the interactive Function's much smaller page limit unchanged.
    db.budget = MAX_REVIEW_ROWS
    return db


def operator_review(request_id, request, *, now=None, schema=None):
    """Resolve one opaque request ID using only the pinned R1 read transport."""
    if not isinstance(request_id, str) or not _REQUEST_ID.fullmatch(request_id):
        raise ValueError("Invalid deletion request ID")
    request = _read_only(request)
    db = review_tables(request)
    receipt, account, uid, created_at, generation = _resolve_request(db, request_id)
    provider_id = request("GET", "/users/" + uid, None)
    if not isinstance(provider_id, dict):
        raise PermissionError("Provider identity unavailable")
    try:
        identity = verified_identity({**provider_id, "status": True})
    except PermissionError:
        raise PermissionError("Provider identity unavailable") from None
    if identity != (uid, verified_identity({"status": True, "$id": uid, "$createdAt": created_at})[1]):
        raise PermissionError("Provider identity generation mismatch")
    plan = inventory_deletion_review(db, uid=uid, created_at=created_at, generation=generation,
        request_id=request_id, policy_version=R1_POLICY,
        now=int(time.time()) if now is None else now, schema=schema)
    after_receipt = db.get(RECEIPTS, request_id)
    after_account = db.get(ACCOUNTS, account["$id"])
    if after_receipt != receipt or after_account != account:
        raise PermissionError("Deletion evidence changed during review")
    if int(timestamp(created_at)) > receipt.get("requested_at", 0):
        raise PermissionError("Deletion request predates account identity")
    return plan


def cli(argv=None, *, env=None, stdin=None, stdout=None):
    """CLI entry point. The request ID is read from stdin and never echoed."""
    argv = sys.argv[1:] if argv is None else argv
    if argv:
        raise ValueError("Pass the request ID through stdin")
    env = os.environ if env is None else env
    stdin = sys.stdin if stdin is None else stdin
    stdout = sys.stdout if stdout is None else stdout
    raw = stdin.readline()
    if not raw.endswith("\n") or stdin.readline() or not _REQUEST_ID.fullmatch(raw[:-1]):
        raise ValueError("Provide one 36-character lowercase hexadecimal request ID on stdin")
    key = env.get("APPWRITE_API_KEY")
    if not isinstance(key, str) or not key:
        raise ValueError("APPWRITE_API_KEY is required")
    deadline = time.monotonic() + 1200
    request = transport(OWNER_QA_ENDPOINT, OWNER_QA_PROJECT, {"X-Appwrite-Key": key}, deadline)
    plan = operator_review(raw[:-1], request)
    stdout.write(json.dumps(plan, sort_keys=True, separators=(",", ":")) + "\n")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(cli())
    except Exception:
        print("Deletion review failed closed; no details or identifiers emitted.", file=sys.stderr)
        raise SystemExit(2)
