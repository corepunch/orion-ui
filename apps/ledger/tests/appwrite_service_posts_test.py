"""Reopen native service postings through the v5 client and Function.

The default command is offline. The live option requires a disposable R1
identity and leaves four synthetic books in that account for operator review.
"""
import argparse
from copy import deepcopy
from datetime import date, datetime, timedelta
import os
from pathlib import Path
import re
import sys
import tempfile
import unittest
from unittest.mock import patch
from uuid import uuid4

sys.path.insert(0, str(Path(__file__).resolve().parent))
from appwrite_live_books import Appwrite, OWNER_PROJECT, require, verify_book, verify_commit
from native_service_post import PROFILES, service_snapshot, verify_tax_report
from schema import load_schema, schema_for, validate_row

ENDPOINT = "https://fra.cloud.appwrite.io/v1"
MASTER = ("organizations", "counterparties", "items")
CAPTURED = ("entries", "posting_revisions", "revision_entries", "revision_lines")


def creates(tables, names):
    return [[name, row["id"], "c", {"ord": n * 1024, **{k: v for k, v in row.items() if k != "id"}}]
            for name in names for n, row in enumerate(tables[name], start=1)]


def stages(posted):
    tables = posted["tables"]
    doc, = tables["documents"]
    require(doc["posted"] is True and doc["exact_money"] is True, "Expected native exact posting")
    require(all(tables[name] for name in (*MASTER, "doc_lines", *CAPTURED)), "Missing posting evidence")
    seed = {"root": posted["root"], "tables": {name: rows if name in MASTER else []
                                              for name, rows in tables.items()}}
    draft = deepcopy(seed)
    draft["tables"]["documents"] = [{**doc, "posted": False}]
    draft["tables"]["doc_lines"] = tables["doc_lines"]
    draft_patch = creates(draft["tables"], ("documents", "doc_lines"))
    post_patch = [["documents", doc["id"], "u", {"posted": True}], *creates(tables, CAPTURED)]
    return seed, draft, draft_patch, post_patch


def snapshots(checker, side):
    # Reproduce just the new service transaction in a fresh current-version
    # book. Never seed the older bundled demo's historical documents.
    schema = load_schema()
    version = schema["version"]
    targets = schema_for(version, schema)
    result = {}
    with tempfile.TemporaryDirectory(prefix="ledger-service-post-") as directory:
        for profile in PROFILES:
            source = service_snapshot(checker, Path(directory) / profile, profile, side=side)
            tables = {name: [] for name in targets}
            for name, rows in source["tables"].items():
                require(name in targets, "Unexpected native table")
                for row in rows:
                    validate_row(name, row, version, schema)
                tables[name] = rows
            result[profile] = {"root": {"orion-version": str(version)}, "tables": tables}
    return result


def exercise_posts(api, email, password, uid, run, fixtures, report=print, *, runner, side,
                   on_reopen=None, check_draft_lock=False):
    """Use independent sessions for drafting, posting and verifying immutable history."""
    require(set(fixtures) == set(PROFILES), "Incomplete country set")
    if api.project == OWNER_PROJECT:
        require(api.endpoint == ENDPOINT and api.function == "ledger-v5"
                and re.fullmatch(r"r1qa-[0-9a-f]{24}", uid) and email == uid + "@example.invalid",
                "Only a disposable R1 qualification identity is allowed")
    books = {}
    with api.session(email, password, uid) as first:
        if api.project == OWNER_PROJECT:
            preview = api.rpc("account_deletion_preview")
            require(preview.get("policy_version") == "synthetic-r1"
                    and preview.get("state") == "confirmation_required", "Unexpected account or deployment")
        for profile, posted in fixtures.items():
            name = f"{profile}:Service qualification {run}"
            seed, draft, draft_patch, post_patch = stages(posted)
            key = verify_commit(api.rpc("seed", name=name, t=uuid4().hex, snapshot=seed), None, 1)
            require(all(key != record[1] for record in books.values()), "Cross-book identity collision")
            verify_commit(api.rpc("save", b=key, r=1, t=uuid4().hex, p=draft_patch), key, 2)
            books[profile] = name, key, draft, post_patch
            report(f"{profile} draft committed")
    with api.session(email, password, uid) as second:
        require(second != first, "A fresh session is required")
        for profile, (name, key, draft, post_patch) in books.items():
            verify_book(api, name, key, 2, draft)
            if check_draft_lock:
                api.rpc("save", b=key, r=2, t=uuid4().hex, p=close_patch(1, "", boundaries(draft)[0]),
                        denial=(400, "invalid_or_unsupported_request"))
            # Corrupt the same amount in both copies. The GL still agrees
            # with its capture but differs from the invoice by one minor unit.
            wrong = deepcopy(post_patch)
            for table in ("entries", "revision_entries"):
                entry = next(row for row in wrong if row[0] == table)
                entry[3]["amount_minor"] += 1
                entry[3]["amount"] = entry[3]["amount_minor"] / 100
            api.rpc("save", b=key, r=2, t=uuid4().hex, p=wrong,
                    denial=(400, "invalid_or_unsupported_request"))
            token = uuid4().hex
            for _ in range(2):
                # An exact retry must return the original receipt without a second posting.
                verify_commit(api.rpc("save", b=key, r=2, t=token, p=post_patch), key, 3)
            api.rpc("save", b=key, r=2, t=uuid4().hex, p=post_patch,
                    denial=(409, "stale_or_conflicting_revision"))
            report(f"{profile} posting and retry verified, stale revision refused")
    reopened = {}
    with api.session(email, password, uid) as third:
        require(third not in (first, second), "A fresh session is required")
        for profile, (name, key, _, _) in books.items():
            doc, = fixtures[profile]["tables"]["documents"]
            api.rpc("save", b=key, r=3, t=uuid4().hex,
                    p=[["documents", doc["id"], "u", {"number": "INVALID-EDIT"}]],
                    denial=(400, "invalid_or_unsupported_request"))
            reopened[profile] = verify_book(api, name, key, 3, fixtures[profile])
            amounts = [doc[k] for k in ("amount_minor", "vat_minor", "total_minor")]
            report(f"{profile} reopened all native tables, protected posting, minor units {amounts}")
    for profile, snapshot in reopened.items():
        verify_tax_report(runner, profile, side, snapshot)
        report(f"{profile} {side} reopened VAT report reconciled twice")
    if on_reopen is not None:
        on_reopen(reopened)
    return {p: record[1] for p, record in books.items()}


def close_patch(step, previous, boundary):
    lock = {"closed_through": boundary}
    if step == 1:
        lock["ord"] = 1024
    return [["period_locks", 1, "c" if step == 1 else "u", lock],
            ["period_closures", step, "c", {"ord": step * 1024, "previous_through": previous,
              "closed_through": boundary, "actor": "", "recorded_utc": "2027-02-01T10:11:12Z"}]]


def boundaries(snapshot):
    document, = snapshot["tables"]["documents"]
    first = date.fromisoformat(document["date"])
    return first.isoformat(), (first + timedelta(days=1)).isoformat()


def exercise_closes(api, credentials, books, fixtures):
    with api.session(*credentials):
        for profile, key in books.items():
            first, second = boundaries(fixtures[profile])
            for step, previous, end in ((1, "", first), (2, first, second)):
                patch = close_patch(step, previous, end)
                token = uuid4().hex
                for _ in range(2):
                    verify_commit(api.rpc("save", b=key, r=step+2, t=token, p=patch), key, step+3)
                api.rpc("save", b=key, r=step+2, t=uuid4().hex, p=patch,
                        denial=(409, "stale_or_conflicting_revision"))


def verify_closes(api, credentials, run, books, fixtures, runner, side, report=print):
    """Check both native- and API-authored closures in an independent session."""
    reopened = {}
    with api.session(*credentials):
        for profile, key in books.items():
            name = f"{profile}:Service qualification {run}"
            expected = deepcopy(fixtures[profile])
            first, second = boundaries(expected)
            denied = (400, "invalid_or_unsupported_request")
            api.rpc("save", b=key, r=5, t=uuid4().hex, p=close_patch(3, second, first), denial=denied)
            draft = [["documents", 1002, "c", {"ord": 2048, "posted": False,
                       "exact_money": True, "doc_type_id": 2, "date": second}]]
            api.rpc("save", b=key, r=5, t=uuid4().hex, p=draft, denial=denied)
            opened = api.rpc("open", name=name)
            verify_commit(opened, key, 5)
            tables = expected["tables"]
            tables["period_locks"] = [{"id": 1, "closed_through": second}]
            closures = [entry["v"] for entry in opened["tables"]["period_closures"]]
            require(len(closures) == 2, "Expected exactly two closure records")
            for step, row in enumerate(closures, 1):
                require(row["id"] == step and row.get("previous_through", "") == ("" if step == 1 else first)
                        and row["closed_through"] == (first if step == 1 else second)
                        and not row.get("actor"), "Wrong closure history")
                datetime.strptime(row["recorded_utc"], "%Y-%m-%dT%H:%M:%SZ")
            tables["period_closures"] = closures
            reopened[profile] = verify_book(api, name, key, 5, expected)
            report(f"{profile} {side} inclusive lock and two closures reopened, writes into locked period refused")
    for profile, book in reopened.items():
        verify_tax_report(runner, profile, side, book)
    return reopened


def offline(checker, runner, side):
    from appwrite_live_books_test import ACCOUNT, EMAIL, LocalAppwrite, PROJECT, function
    client = Appwrite(ENDPOINT, PROJECT, "ledger-v5")
    client.http = local = LocalAppwrite(unittest.TestCase())
    env = {"APPWRITE_FUNCTION_API_ENDPOINT": ENDPOINT, "APPWRITE_FUNCTION_PROJECT_ID": PROJECT,
           "LEDGER_V5_PREVIEW_ENABLED": "isolated-qualification-only",
           "LEDGER_V5_ISOLATED_DATABASE": "ledger-normalized-test"}
    fixtures = snapshots(checker, side)
    with patch.dict(os.environ, env, clear=True), patch.object(function, "transport", local.transport):
        credentials = EMAIL, "discard-test-only", ACCOUNT["$id"]
        books = exercise_posts(client, *credentials, side, fixtures, runner=runner, side=side, check_draft_lock=True)
        exercise_closes(client, credentials, books, fixtures)
        verify_closes(client, credentials, side, books, fixtures, runner, side)
    require(len(local.revoked) == 5, "Missing logout")
    require(sum(table == "n_revisions" for table, _ in local.tables.rows) == 20, "Unexpected revision count")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--checker", type=Path, required=True)
    parser.add_argument("--runner", type=Path, required=True)
    parser.add_argument("--live-r1", choices=("sale", "purchase"), help="Write synthetic books on R1")
    parser.add_argument("--lock-periods", action="store_true", help="Also lock the new disposable R1 books twice")
    args = parser.parse_args()
    runner = args.runner.resolve(strict=True)
    if args.live_r1:
        email, password, uid = (os.environ["LEDGER_LIVE_" + k] for k in ("EMAIL", "PASSWORD", "USER_ID"))
        api = Appwrite(ENDPOINT, OWNER_PROJECT, "ledger-v5")
        run = uuid4().hex[:12]
        fixtures = snapshots(args.checker, args.live_r1)
        credentials = email, password, uid
        books = exercise_posts(api, *credentials, run, fixtures, runner=runner, side=args.live_r1,
                               check_draft_lock=args.lock_periods)
        if args.lock_periods:
            exercise_closes(api, credentials, books, fixtures)
            verify_closes(api, credentials, run, books, fixtures, runner, args.live_r1)
    else:
        for side in ("sale", "purchase"):
            offline(args.checker, runner, side)


if __name__ == "__main__":
    main()
