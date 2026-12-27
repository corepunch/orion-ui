"""Offline continuity checks for private R1 retention registers."""
from copy import deepcopy
from io import StringIO
from pathlib import Path
import json
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "appwrite" / "normalized"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from retention_queue import FORMAT
from retention_transition import compare_registers, cli
from retention_queue_test import entry, prepared_case, NOW


def register(*entries):
    return {"format": FORMAT, "cases": list(entries)}


class RetentionTransition(unittest.TestCase):
    def test_detects_dropped_and_added_substituted_cases_without_identifiers(self):
        first = entry(prepared_case())
        other = deepcopy(first["case"])
        other["provider"] = "f" * 64
        replacement = entry(other)
        report = compare_registers(register(first), register(replacement), now=NOW)
        self.assertEqual(report["counts"]["dropped_cases"], 1)
        self.assertEqual(report["counts"]["added_cases"], 1)
        self.assertEqual(report["counts"]["matched_cases"], 0)
        self.assertNotIn(first["case_digest"], repr(report))
        self.assertFalse(report["approval_granted"] or report["automatic_action"])

    def test_flags_missing_hold_and_expired_review(self):
        before = entry(prepared_case(), states={"logs": "retained", "logs_at": NOW - 1})
        missing = entry(before["case"])
        report = compare_registers(register(before), register(missing), now=NOW)
        self.assertEqual(report["counts"]["missing_holds"], 1)
        self.assertEqual(report["counts"]["unreviewed_expiry"], 1)

    def test_expiry_requires_validated_new_evidence_and_future_review_date(self):
        before = entry(prepared_case(), states={"logs": "retained", "logs_at": NOW})
        reused = entry(before["case"], {"logs": "retained", "logs_at": NOW + 20})
        report = compare_registers(register(before), register(reused), now=NOW)
        self.assertEqual(report["counts"]["unreviewed_expiry"], 1)
        self.assertEqual(report["counts"]["reused_evidence"], 1)

        renewed = entry(before["case"], {"logs": "retained", "logs_at": NOW + 20,
                                          "logs_evidence": "fresh-private-evidence"})
        report = compare_registers(register(before), register(renewed), now=NOW)
        self.assertEqual(report["counts"]["unreviewed_expiry"], 0)
        self.assertEqual(report["counts"]["cases_with_new_evidence_for_rereview"], 1)

        self.assertFalse(report["review_required"])

    def test_changed_deadline_cannot_reuse_old_evidence(self):
        before = entry(prepared_case(), {"logs": "retained", "logs_at": NOW + 100})
        self.assertFalse(compare_registers(register(before), register(before), now=NOW)["review_required"])
        for ref in ("logs-private-ref ", "backups-private-ref"):
            after = entry(before["case"], {"logs": "retained", "logs_at": NOW + 200, "logs_evidence": ref})
            report = compare_registers(register(before), register(after), now=NOW)
            self.assertTrue(report["review_required"])
            self.assertEqual(report["counts"]["reused_evidence"], 1)
        removed = compare_registers(register(before), register(), now=NOW)
        self.assertEqual(removed["counts"]["missing_holds"], 1)

    def test_newly_due_hold_and_conflicting_register_are_not_overlooked(self):
        before = entry(prepared_case())
        after = entry(before["case"], {"logs": "retained", "logs_at": NOW})
        report = compare_registers(register(before), register(after), now=NOW)
        self.assertEqual(report["counts"]["successor_due_deadlines"], 1)
        self.assertTrue(report["review_required"])
        with self.assertRaises(PermissionError):
            compare_registers(register(before), register(after, after), now=NOW)

    def test_cli_returns_only_summary_and_rejects_bad_envelope(self):
        prior = register(entry(prepared_case()))
        output = StringIO()
        cli([], stdin=StringIO(json.dumps({"prior": prior, "successor": prior})), stdout=output)
        self.assertIn('"matched_cases":1', output.getvalue())
        self.assertNotIn(prior["cases"][0]["case_digest"], output.getvalue())
        with self.assertRaises(ValueError):
            cli([], stdin=StringIO("{}"), stdout=StringIO())


if __name__ == "__main__":
    unittest.main()
