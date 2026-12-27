"""Rehearse logical recovery of four known synthetic v11 service fixtures.

Run offline by default. A live run needs two distinct disposable R1 email
accounts. It leaves four books in each for reviewed erasure. No route accepts
a user-supplied historical seed, external file or customer book.
"""
import argparse
from copy import deepcopy
import json
import os
from pathlib import Path
import re
import sys
import tempfile
from uuid import uuid4

sys.path.insert(0, str(Path(__file__).resolve().parent))
from appwrite_live_books import Appwrite, OWNER_PROJECT, require, verify_book
from appwrite_service_posts_test import ENDPOINT, PROFILES, exercise_posts, exercise_closes, verify_closes, snapshots
from store import canonical, digest


def read_copy(path, expected, side):
    data = json.loads(path.read_bytes())
    # Compare against an independently generated, known synthetic fixture.
    require(digest(data) == digest({"side": side, "books": expected}),
            "Recovery copy differs from the original synthetic records")
    return data["books"]


def check_other_owner(api, keys):
    for key in keys.values():
        api.rpc("page", b=key, r=3, t="entries", denial=(403, "permission_denied"))
        api.rpc("save", b=key, r=3, t=uuid4().hex,
                p=[["organizations", 1, "u", {"name": "Cross-owner change must fail"}]],
                denial=(403, "permission_denied"))


def drill(api, owner, recovery, run, checker, runner, side, *, report=print, evidence=None, lock_restored=False):
    require(owner[2] != recovery[2] and owner[0] != recovery[0], "Separate accounts required")
    if api.project == OWNER_PROJECT:
        for email, _, uid in (owner, recovery):
            require(api.endpoint == ENDPOINT and api.function == "ledger-v5"
                    and re.fullmatch(r"r1qa-[0-9a-f]{24}", uid) and email == uid + "@example.invalid",
                    "Expected disposable R1 accounts")
    fixtures = snapshots(checker, side)
    with tempfile.TemporaryDirectory(prefix="ledger-logical-copy-") as work:
        path = Path(work) / "copy.json"

        def capture(records):
            path.write_bytes(canonical({"side": side, "books": records}))

        original = exercise_posts(api, *owner, run, fixtures, report,
                                  runner=runner, side=side, on_reopen=capture)
        recovered = read_copy(path, fixtures, side)
        with api.session(*recovery):
            for profile in PROFILES:
                api.rpc("open", name=profile + ":Service qualification " + run,
                        denial=(404, "private_record_or_config_unavailable"))
            check_other_owner(api, original)
        # Rebuild through seed -> draft -> post. The new book gets its own
        # revision history and the source never changes.
        result = {}
        restored = exercise_posts(api, *recovery, run, recovered, report,
                                  runner=runner, side=side, on_reopen=result.update, check_draft_lock=lock_restored)
        require(not set(original.values()).intersection(restored.values()), "Book identity reused")
        require(digest(result) == digest(fixtures), "Restored book differs")
        if lock_restored:
            # Exercise the restored copy after proving the original three
            # revisions. Keep the source unlocked and independently readable.
            exercise_closes(api, recovery, restored, result)
            result = verify_closes(api, recovery, run, restored, result, runner, side, report)
        with api.session(*owner):
            check_other_owner(api, restored)
            for profile, key in original.items():
                verify_book(api, profile + ":Service qualification " + run, key, 3, fixtures[profile])
        from service_export_evidence import verify_service_export
        directory = evidence if evidence is not None else Path(work) / "evidence"
        for profile, snapshot in result.items():
            verify_service_export(checker, runner, profile, side, snapshot, directory / side / profile)
        report(f"{side}: verified {len(result)} fresh restores, source unchanged, "
               f"both owners isolated, copy digest {digest(recovered)}")
        return original, restored


def offline(checker, runner, side, evidence):
    from contextlib import contextmanager
    import unittest
    from unittest.mock import patch
    import appwrite_live_books_test as local
    from appwrite_live_books import QualificationError
    import main as function

    first = (local.EMAIL, "discard-test-only", local.ACCOUNT["$id"])
    second = ("restore@example.invalid", first[1], "recovery-user")
    base = local.ACCOUNT

    class TestClient(Appwrite):
        def __init__(self, *args):
            super().__init__(*args)
            self.active_uid = None
            self.recovery_books = {}
            self.partial_faults = set()
            self.lost_ack_faults = set()
            self.recovery_retry_tokens = {}

        @contextmanager
        def session(self, email, password, uid):
            with patch.object(local, "ACCOUNT", {**base, "$id": uid, "email": email}), \
                    patch.object(local, "EMAIL", email), super().session(email, password, uid) as session:
                self.active_uid = uid
                try:
                    yield session
                finally:
                    self.active_uid = None

        def rpc(self, operation, *, denial=None, **fields):
            recovering = self.active_uid == second[2]
            if not recovering:
                return super().rpc(operation, denial=denial, **fields)
            if operation == "seed":
                result = super().rpc(operation, denial=denial, **fields)
                self.recovery_books[result["b"]] = fields["name"]
                return result
            if operation != "save":
                return super().rpc(operation, denial=denial, **fields)

            book = fields["b"]
            if book not in self.recovery_books:
                return super().rpc(operation, denial=denial, **fields)
            profile = self.recovery_books[book].split(":", 1)[0]
            fake = self.http.tables
            if fields["r"] == 1 and profile not in self.partial_faults:
                rows_before = deepcopy(fake.rows)
                transactions_before = set(fake.txs)
                fake.partial_stage = True
                super().rpc(operation, denial=(503, "unresolved_publication_reopen_or_retry_exact"), **fields)
                require(fake.rows == rows_before, "Partial recovery stage changed published rows")
                rolled_back = [tx for key, tx in fake.txs.items()
                               if key not in transactions_before and tx["status"] == "rolled_back"]
                require(len(rolled_back) == 1, "Partial recovery stage did not explicitly roll back")
                require(not fake.partial_stage, "Partial-stage fault was never reached")
                self.partial_faults.add(profile)
                # Retry the exact request, retaining its original token.
                result = super().rpc(operation, denial=denial, **fields)
                require(result == {"b": book, "r": 2}, "Same-token recovery retry did not publish revision 2")
                return result

            if fields["r"] == 2 and denial is None and profile not in self.lost_ack_faults:
                revisions_before = sum(table == "n_revisions" and row.get("book_key") == book
                                       for (table, _), row in fake.rows.items())
                fake.lost_commit = True
                result = super().rpc(operation, denial=denial, **fields)
                require(not fake.lost_commit, "Lost-ack fault did not reach a committed transaction")
                revisions_after = sum(table == "n_revisions" and row.get("book_key") == book
                                      for (table, _), row in fake.rows.items())
                require(revisions_after == revisions_before + 1,
                        "Lost acknowledgement did not leave exactly one committed posting")
                self.lost_ack_faults.add(profile)
                self.recovery_retry_tokens[fields["t"]] = (book, deepcopy(fake.rows))
                return result

            if fields.get("t") in self.recovery_retry_tokens:
                retry_book, committed_rows = self.recovery_retry_tokens.pop(fields["t"])
                require(retry_book == book, "Recovery token was reused for another book")
                result = super().rpc(operation, denial=denial, **fields)
                require(fake.rows == committed_rows, "Exact lost-ack retry changed committed data")
                require(result == {"b": book, "r": 3}, "Exact lost-ack retry changed its receipt")
                return result
            return super().rpc(operation, denial=denial, **fields)

    client = TestClient(ENDPOINT, local.PROJECT, "ledger-v5")
    client.http = local.LocalAppwrite(unittest.TestCase())
    env = {"PATH": os.environ["PATH"], "APPWRITE_FUNCTION_API_ENDPOINT": ENDPOINT, "APPWRITE_FUNCTION_PROJECT_ID": local.PROJECT,
           "LEDGER_V5_PREVIEW_ENABLED": "isolated-qualification-only",
           "LEDGER_V5_ISOLATED_DATABASE": "ledger-normalized-test"}
    with patch.dict(os.environ, env, clear=True), patch.object(function, "transport", client.http.transport):
        drill(client, first, second, side, checker, runner, side, evidence=evidence, lock_restored=True)
    require(len(client.http.revoked) == 10, "Unexpected session count")
    require(client.partial_faults == set(PROFILES), "Did not rehearse partial stage for every recovery profile")
    require(client.lost_ack_faults == set(PROFILES), "Did not rehearse lost acknowledgement for every recovery profile")
    require(not client.recovery_retry_tokens, "A lost-ack retry was not observed")
    require(sum(table == "n_revisions" for table, _ in client.http.tables.rows) == 32,
            "Unexpected revision count across the two owners")
    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / "damaged.json"
        path.write_text('{"side":"sale","books":{}}', encoding="utf-8")
        with unittest.TestCase().assertRaises(QualificationError):
            read_copy(path, {"de-2026": {"rows": [1]}}, side)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--checker", type=Path, required=True)
    parser.add_argument("--runner", type=Path, required=True)
    parser.add_argument("--evidence", type=Path)
    parser.add_argument("--live-r1", choices=("sale", "purchase"))
    args = parser.parse_args()
    checker, runner = (path.resolve(strict=True) for path in (args.checker, args.runner))
    if args.evidence:
        args.evidence.mkdir(exist_ok=False)
    if args.live_r1:
        def credentials(prefix):
            return tuple(os.environ[prefix + name] for name in ("EMAIL", "PASSWORD", "USER_ID"))
        drill(Appwrite(ENDPOINT, OWNER_PROJECT, "ledger-v5"),
              credentials("LEDGER_LIVE_"), credentials("LEDGER_RECOVERY_"),
              uuid4().hex[:12], checker, runner, args.live_r1, evidence=args.evidence)
    else:
        for side in ("sale", "purchase"):
            offline(checker, runner, side, args.evidence)


if __name__ == "__main__":
    main()
