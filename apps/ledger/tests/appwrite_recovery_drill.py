"""Rehearse logical recovery of four known synthetic v11 service fixtures.

Run offline by default. A live run needs two distinct disposable R1 email
accounts. It leaves four books in each for reviewed erasure. No route accepts
a user-supplied historical seed, external file or customer book.
"""
import argparse
import json
import os
from pathlib import Path
import re
import sys
import tempfile
from uuid import uuid4

sys.path.insert(0, str(Path(__file__).resolve().parent))
from appwrite_live_books import Appwrite, OWNER_PROJECT, require, verify_book
from appwrite_service_posts_test import ENDPOINT, PROFILES, exercise_posts, snapshots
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


def drill(api, owner, recovery, run, checker, runner, side, *, report=print, evidence=None):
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
                                  runner=runner, side=side, on_reopen=result.update)
        require(not set(original.values()).intersection(restored.values()), "Book identity reused")
        require(digest(result) == digest(fixtures), "Restored book differs")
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
        @contextmanager
        def session(self, email, password, uid):
            with patch.object(local, "ACCOUNT", {**base, "$id": uid, "email": email}), \
                    patch.object(local, "EMAIL", email), super().session(email, password, uid) as session:
                yield session

    client = TestClient(ENDPOINT, local.PROJECT, "ledger-v5")
    client.http = local.LocalAppwrite(unittest.TestCase())
    env = {"PATH": os.environ["PATH"], "APPWRITE_FUNCTION_API_ENDPOINT": ENDPOINT, "APPWRITE_FUNCTION_PROJECT_ID": local.PROJECT,
           "LEDGER_V5_PREVIEW_ENABLED": "isolated-qualification-only",
           "LEDGER_V5_ISOLATED_DATABASE": "ledger-normalized-test"}
    with patch.dict(os.environ, env, clear=True), patch.object(function, "transport", client.http.transport):
        drill(client, first, second, side, checker, runner, side, evidence=evidence)
    require(len(client.http.revoked) == 8, "Unexpected session count")
    require(sum(table == "n_revisions" for table, _ in client.http.tables.rows) == 24,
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
