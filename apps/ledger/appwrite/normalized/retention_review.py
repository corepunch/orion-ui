"""Case-bound operator evidence for records outside the active R1 database.

All facts come from the restricted operator register. A deadline requests
another human review. Expiry alone cannot release a hold or remove anything.
"""
import re
import time

from store import digest


SOURCES = ("backups", "originals", "logs", "other_systems")
_COMMON = {"reviewed", "expiry_checked", "restore_checked", "evidence_reference", "state"}
_HELD = {"retention_reference", "review_at"}


def valid_reference(value):
    return (isinstance(value, str) and 1 <= len(value) <= 512 and bool(value.strip())
            and all(char.isprintable() for char in value))


def review_sources(case_digest, sources, *, now=None):
    """Validate all source decisions and return a redacted review status."""
    now = int(time.time()) if now is None else now
    if type(now) is not int or now <= 0:
        raise ValueError("Invalid review clock")
    if not isinstance(case_digest, str) or not re.fullmatch(r"[a-f0-9]{64}", case_digest):
        raise PermissionError("A reviewed case is required")
    if not isinstance(sources, dict) or set(sources) != set(SOURCES):
        raise PermissionError("Review evidence for all external sources required")
    deadlines = {}
    for name in SOURCES:
        source = sources[name]
        if (not isinstance(source, dict) or source.get("reviewed") is not True
                or source.get("expiry_checked") is not True
                or source.get("restore_checked") is not True
                or not valid_reference(source.get("evidence_reference"))):
            raise PermissionError("External source review evidence incomplete")
        if source.get("state") == "retained":
            deadline = source.get("review_at")
            if (set(source) != _COMMON | _HELD or type(deadline) is not int or deadline <= 0
                    or not valid_reference(source.get("retention_reference"))):
                raise PermissionError("Retained records require a decision and review date")
            deadlines[name] = deadline
        elif source.get("state") not in ("absent", "removed") or set(source) != _COMMON:
            raise PermissionError("Missing or inconsistent source disposition")

    return {
        "format": "ledger.r1-source-review.v1",
        "case_digest": case_digest,
        "source_review_digest": digest([case_digest, sources]),
        "retained": sorted(deadlines),
        "review_due": sorted(name for name, when in deadlines.items() if when <= now),
        "next_review_at": min(deadlines.values(), default=None),
    }
