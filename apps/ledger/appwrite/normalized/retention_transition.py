"""Offline comparison of two private R1 retention registers.

This check reports continuity and review gaps only. It never approves a case
or acts on retained records.
"""
import json
import sys
import time

from main import strict_loads
from retention_queue import MAX_INPUT, build_queue
from retention_review import SOURCES


def compare_registers(prior, successor, *, now=None):
    """Compare pending cases and source evidence, returning counts only."""
    now = int(time.time()) if now is None else now
    if type(now) is not int or now <= 0:
        raise ValueError("Invalid review clock")
    # Validate both full registers with the canonical queue validator first.
    prior_queue = build_queue(prior, now=now)
    next_queue = build_queue(successor, now=now)
    old = {entry["case_digest"]: entry for entry in prior["cases"]}
    new = {entry["case_digest"]: entry for entry in successor["cases"]}
    old_keys, new_keys = set(old), set(new)
    common = old_keys & new_keys

    # A successor may retain the same evidence for an unchanged future hold.
    # A changed decision or a due review needs a fresh reference. Whitespace
    # changes and copying another source's reference do not count as new.
    references = {item["evidence_reference"].strip()
                  for entry in prior["cases"] for item in entry["external_sources"].values()}
    missing_holds = unreviewed_expiry = reused_evidence = re_reviewed = 0
    for key, entry in old.items():
        before = entry["external_sources"]
        after = new[key]["external_sources"] if key in common else {}
        renewed = False
        for source in SOURCES:
            original = before[source]
            current = after.get(source)
            if original["state"] != "retained":
                continue
            due = original["review_at"] <= now
            if current is None or current["state"] != "retained":
                missing_holds += 1
                unreviewed_expiry += int(due)
                continue
            changed = (current["review_at"] != original["review_at"]
                       or current["retention_reference"] != original["retention_reference"])
            reused = current["evidence_reference"].strip() in references
            if reused and (due or changed):
                reused_evidence += 1
            if due:
                if reused or current["review_at"] <= now:
                    unreviewed_expiry += 1
                else:
                    renewed = True
        re_reviewed += int(renewed)

    due_in_successor = next_queue["counts"]["due_deadlines"]
    return {
        "format": "ledger.r1-retention-transition.v1",
        "as_of": now,
        "counts": {
            "prior_pending_cases": prior_queue["counts"]["pending_cases"],
            "successor_pending_cases": next_queue["counts"]["pending_cases"],
            "matched_cases": len(common),
            "successor_due_deadlines": due_in_successor,
            "dropped_cases": len(old_keys - new_keys),
            "added_cases": len(new_keys - old_keys),
            "missing_holds": missing_holds,
            "unreviewed_expiry": unreviewed_expiry,
            "reused_evidence": reused_evidence,
            "cases_with_new_evidence_for_rereview": re_reviewed,
        },
        "review_required": bool(old_keys != new_keys or missing_holds or unreviewed_expiry or reused_evidence
                                or due_in_successor),
        "automatic_action": False,
        "approval_granted": False,
    }


def cli(argv=None, *, stdin=None, stdout=None):
    """Read one JSON object with prior/successor registers from stdin."""
    argv = sys.argv[1:] if argv is None else argv
    if argv:
        raise ValueError("No arguments accepted")
    stdin = sys.stdin if stdin is None else stdin
    stdout = sys.stdout if stdout is None else stdout
    if getattr(stdout, "isatty", lambda: False)():
        raise PermissionError("Redirect the anonymized transition report to restricted operator storage")
    raw = stdin.read(MAX_INPUT * 2 + 1)
    if len(raw) > MAX_INPUT * 2:
        raise ValueError("Registers exceed input bound")
    request = strict_loads(raw)
    if not isinstance(request, dict) or set(request) != {"prior", "successor"}:
        raise ValueError("Expected prior and successor registers")
    stdout.write(json.dumps(compare_registers(request["prior"], request["successor"]),
                            sort_keys=True, separators=(",", ":")) + "\n")
    return 0


if __name__ == "__main__":
    try:
        cli()
    except Exception:
        print("Retention transition check failed closed; no details or identifiers emitted.", file=sys.stderr)
        raise SystemExit(2)
