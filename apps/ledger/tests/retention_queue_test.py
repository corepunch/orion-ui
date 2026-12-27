"""Offline validation and redaction tests for the R1 retention queue."""
from copy import deepcopy
from io import StringIO
from pathlib import Path
import json
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "appwrite" / "normalized"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import erase_reviewed_account_test as fixture
from account_lifecycle import INTENT
from retention_queue import FORMAT, build_queue, cli
from retention_review import SOURCES, review_sources
from store import digest, rid

NOW = 1_800_000_000


def prepared_case():
    case = fixture.ReviewedErasure()
    case.setUp()
    case.review()
    return case.case


def entry(case, states=None):
    states = states or {}
    sources = {}
    for source in SOURCES:
        state = states.get(source, "absent")
        record = {"reviewed": True, "expiry_checked": True, "restore_checked": True,
                  "evidence_reference": states.get(source + "_evidence", source + "-private-ref"), "state": state}
        if state == "retained":
            record.update(retention_reference=states.get(source + "_hold", source + "-private-hold"),
                          review_at=states[source + "_at"])
        sources[source] = record
    case_digest = digest(case)
    review = review_sources(case_digest, sources, now=NOW)
    return {"case": case, "case_digest": case_digest, "external_sources": sources,
            "source_review_digest": review["source_review_digest"]}


class RetentionQueue(unittest.TestCase):
    def test_deadlines_sorted_and_other_pending_cases_present(self):
        first = entry(prepared_case(), {"logs": "retained", "logs_at": NOW - 5,
                                        "backups": "retained", "backups_at": NOW + 20})
        other_case = deepcopy(prepared_case())
        other_case.update(uid="qa-other", generation="9" * 32, books=["1" * 32])
        other_case["request_id"] = rid([INTENT, other_case["generation"]])
        second = entry(other_case)
        result = build_queue({"format": FORMAT, "cases": [second, first]}, now=NOW)
        self.assertEqual(result["counts"], {"pending_cases": 2, "due_cases": 1,
            "upcoming_cases": 0, "pending_other_review": 1, "due_deadlines": 1, "upcoming_deadlines": 1})
        self.assertEqual(result["cases"][0]["deadlines"], [
            {"source": "logs", "review_at": NOW - 5, "state": "due"},
            {"source": "backups", "review_at": NOW + 20, "state": "upcoming"}])
        self.assertEqual([r["register_position"] for r in result["cases"]], [2, 1])
        self.assertEqual(result["cases"][1]["state"], "pending_other_review")
        self.assertEqual(result["next_review_at"], NOW - 5)
        self.assertNotIn(first["case_digest"], repr(result))
        self.assertNotIn("private-ref", repr(result))
        self.assertNotIn("private-hold", repr(result))
        self.assertFalse(result["automatic_action"])
        self.assertFalse(result["approval_granted"])

    def test_rejects_duplicate_case_bad_binding_bad_source_digest_and_partial_record(self):
        base = entry(prepared_case())
        changed = entry({**base["case"], "provider": "f" * 64})
        for records in ([base, deepcopy(base)], [base, changed],
                        [{**base, "case_digest": "0" * 64}],
                        [{**base, "source_review_digest": "0" * 64}],
                        [{k: v for k, v in base.items() if k != "external_sources"}]):
            with self.subTest(count=len(records)), self.assertRaises((ValueError, PermissionError)):
                build_queue({"format": FORMAT, "cases": records}, now=NOW)
        broken = deepcopy(base)
        del broken["external_sources"]["logs"]
        with self.assertRaises(PermissionError):
            build_queue({"format": FORMAT, "cases": [broken]}, now=NOW)

    def test_expiry_requests_review_and_never_grants_approval(self):
        register = {"format": FORMAT, "cases": [entry(prepared_case(), {"logs": "retained", "logs_at": NOW})]}
        for when, due in ((NOW-1, 0), (NOW, 1), (NOW+1, 1)):
            queue = build_queue(register, now=when)
            self.assertEqual(queue["counts"]["due_cases"], due)
            self.assertEqual(queue["counts"]["upcoming_cases"], 1-due)
            self.assertEqual(queue["next_review_at"], NOW)
            self.assertFalse(queue["approval_granted"] or queue["automatic_action"])

    def test_cli_is_strict_and_emits_only_redacted_summary(self):
        case_entry = entry(prepared_case())
        payload = json.dumps({"format": FORMAT, "cases": [case_entry]})
        output = StringIO()
        cli([], stdin=StringIO(payload), stdout=output)
        self.assertIn('"pending_other_review":1', output.getvalue())
        self.assertNotIn(case_entry["case_digest"], output.getvalue())
        with self.assertRaises(ValueError):
            cli([], stdin=StringIO(payload + " {}"), stdout=StringIO())
        with self.assertRaises(ValueError):
            cli(["--help"], stdin=StringIO(payload), stdout=StringIO())


if __name__ == "__main__":
    unittest.main()
