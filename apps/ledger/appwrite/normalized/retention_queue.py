"""Offline, anonymized queue for prepared R1 retention reviews.

Input is a restricted operator register. Deadlines request human review only;
this module cannot approve a case or remove records.
"""
import json
import sys
import time

from erase_reviewed_account import reviewed_case
from main import strict_loads
from retention_review import SOURCES, review_sources
from store import digest

FORMAT = "ledger.r1-retention-register.v1"
MAX_CASES = 1000
MAX_INPUT = 8 * 1024 * 1024


def build_queue(register, *, now=None):
    """Validate the complete private register and return a redacted deadline queue."""
    now = int(time.time()) if now is None else now
    if type(now) is not int or now <= 0:
        raise ValueError("Invalid review clock")
    if not isinstance(register, dict) or set(register) != {"format", "cases"} or register["format"] != FORMAT:
        raise ValueError("Invalid register")
    cases = register["cases"]
    if not isinstance(cases, list) or len(cases) > MAX_CASES:
        raise ValueError("Invalid register")
    requests, users, books = set(), set(), set()
    rows = []
    for position, entry in enumerate(cases, 1):
        if not isinstance(entry, dict) or set(entry) != {"case", "case_digest", "external_sources", "source_review_digest"}:
            raise ValueError("Invalid register")
        case, case_digest = entry["case"], entry["case_digest"]
        if (not reviewed_case(case) or case_digest != digest(case)
                or case["request_id"] in requests or case["uid"] in users
                or books.intersection(case["books"])):
            raise PermissionError("Invalid or conflicting register entries")
        requests.add(case["request_id"])
        users.add(case["uid"])
        books.update(case["books"])
        review = review_sources(case_digest, entry["external_sources"], now=now)
        if entry["source_review_digest"] != review["source_review_digest"]:
            raise PermissionError("Invalid register")
        deadlines = []
        sources = entry["external_sources"]
        for source in SOURCES:
            item = sources[source]
            if item["state"] == "retained":
                deadlines.append({"source": source, "review_at": item["review_at"],
                                  "state": "due" if item["review_at"] <= now else "upcoming"})
        deadlines.sort(key=lambda item: (item["review_at"], item["source"]))
        rows.append({"register_position": position, "retained_source_count": len(deadlines), "deadlines": deadlines,
                     "next_review_at": review["next_review_at"],
                     "state": "retention_review_due" if review["review_due"]
                              else "retention_review_upcoming" if deadlines
                              else "pending_other_review"})
    rows.sort(key=lambda row: (row["next_review_at"] is None,
                               row["next_review_at"] if row["next_review_at"] is not None else 0,
                               row["state"]))
    due = sum(row["state"] == "retention_review_due" for row in rows)
    upcoming = sum(row["state"] == "retention_review_upcoming" for row in rows)
    pending_other = sum(row["retained_source_count"] == 0 for row in rows)
    next_review = rows[0]["next_review_at"] if rows else None
    return {"format": "ledger.r1-retention-queue.v1", "as_of": now,
            "counts": {"pending_cases": len(rows), "due_cases": due,
                       "upcoming_cases": upcoming, "pending_other_review": pending_other,
                       "due_deadlines": sum(d["state"] == "due" for r in rows for d in r["deadlines"]),
                       "upcoming_deadlines": sum(d["state"] == "upcoming" for r in rows for d in r["deadlines"])},
            "next_review_at": next_review, "cases": rows,
            "automatic_action": False, "approval_granted": False}


def cli(argv=None, *, stdin=None, stdout=None):
    argv = sys.argv[1:] if argv is None else argv
    if argv:
        raise ValueError("No arguments accepted")
    stdin = sys.stdin if stdin is None else stdin
    stdout = sys.stdout if stdout is None else stdout
    if getattr(stdout, "isatty", lambda: False)():
        raise PermissionError("Redirect the anonymized queue to restricted operator storage")
    raw = stdin.read(MAX_INPUT + 1)
    if len(raw) > MAX_INPUT:
        raise ValueError("Register exceeds input bound")
    result = build_queue(strict_loads(raw))
    stdout.write(json.dumps(result, sort_keys=True, separators=(",", ":")) + "\n")
    return 0


if __name__ == "__main__":
    try:
        cli()
    except Exception:
        print("Retention queue failed closed; no details or identifiers emitted.", file=sys.stderr)
        raise SystemExit(2)
