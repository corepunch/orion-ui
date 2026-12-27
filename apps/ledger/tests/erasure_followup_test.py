"""Offline, case-bound erasure follow-up attestations."""
from copy import deepcopy
import json
from pathlib import Path
import subprocess
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "appwrite" / "normalized"))
from erasure_followup import record_delivery, record_handoff
from store import digest


class ErasureFollowup(unittest.TestCase):
    def setUp(self):
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        from erase_reviewed_account_test import ReviewedErasure
        self.review = ReviewedErasure()
        self.review.setUp()
        self.review.review()
        self.prepared = {"case": self.review.case, "case_digest": digest(self.review.case)}
        self.erasure = {"case": self.review.case, "result": self.review.apply()}
        self.attestation = {
            "case_digest": self.erasure["result"]["case_digest"], "operator_reference": "op-17", "audit_receipt": "audit-42",
            "operator_attested": True, "outcome": "completion", "pending_holds": False,
            "external_sources": deepcopy(self.review.approval["external_sources"]),
            "notice_handoff": {"attested": True, "reference": "notice-queue-9"},
        }

    def test_handoff_then_separately_attested_delivery(self):
        handoff = record_handoff(self.erasure, self.attestation)
        self.assertEqual(handoff["case_digest"], self.erasure["result"]["case_digest"])
        self.assertTrue(handoff["delivery_pending"])
        self.assertNotIn("private-id", repr(handoff))
        self.assertNotIn("audit-42", repr(handoff))
        self.assertNotIn("notice-queue-9", repr(handoff))
        delivered = record_delivery(handoff, {
            "case_digest": handoff["case_digest"], "receipt_digest": handoff["receipt_digest"],
            "delivery_attested": True, "outcome": "delivered", "operator_reference": "op-18",
            "audit_receipt": "audit-43", "evidence_reference": "delivery-proof-2",
        })
        self.assertEqual(delivered["handoff_receipt_digest"], handoff["receipt_digest"])
        self.assertNotIn("private-id", repr(delivered))
        self.assertFalse(delivered["delivery_pending"])
        self.assertEqual(delivered["notice_outcome"], "completion")
        self.assertEqual(delivered["attestation_status"], "operator_attested_unverified")
        self.assertFalse(delivered["delivery_verified"])

    def test_exception_handoff_requires_pending_hold(self):
        basis = self.prepared
        self.attestation["outcome"] = "exception"
        self.attestation["pending_holds"] = True
        self.attestation["case_digest"] = basis["case_digest"]
        self.assertEqual(record_handoff(basis, self.attestation)["outcome"], "exception")
        self.attestation["pending_holds"] = False
        with self.assertRaises(PermissionError):
            record_handoff(basis, self.attestation)

    def test_rejects_unverified_erasure_or_incomplete_external_review(self):
        for field, value in (("state", "partial"), ("customer_notification_pending", False),
                             ("verified_at", False), ("reviewed_rows", 0), ("review_reference", " "),
                             ("case_digest", "bad")):
            bad = {"case": self.erasure["case"], "result": dict(self.erasure["result"], **{field: value})}
            with self.subTest(field=field), self.assertRaises(PermissionError):
                record_handoff(bad, self.attestation)
        with self.assertRaises(PermissionError):
            record_handoff(self.erasure["result"], self.attestation)
        for field, value in (("case_digest", "b" * 64),
                             ("reviewed_rows", self.erasure["result"]["reviewed_rows"] + 1)):
            bad = {"case": self.erasure["case"],
                   "result": dict(self.erasure["result"], **{field: value})}
            with self.subTest(result_field=field), self.assertRaises(PermissionError):
                record_handoff(bad, self.attestation)
        for field, value in (("bindings", self.erasure["case"]["bindings"][:-1]),
                             ("books", []), ("counts", {**self.erasure["case"]["counts"], "books": 0})):
            bad_case = dict(self.erasure["case"], **{field: value})
            with self.subTest(case_field=field), self.assertRaises(PermissionError):
                record_handoff({"case": bad_case, "result": self.erasure["result"]}, self.attestation)
        for name, field in (("backups", "expiry_checked"), ("logs", "restore_checked"), ("other_systems", "reviewed")):
            bad = deepcopy(self.attestation)
            bad["external_sources"][name][field] = False
            with self.subTest(name=name, field=field), self.assertRaises(PermissionError):
                record_handoff(self.erasure, bad)

    def test_rejects_mismatched_cases_changed_receipts_and_unattested_delivery(self):
        bad = dict(self.attestation, case_digest="b" * 64)
        with self.assertRaises(PermissionError):
            record_handoff(self.erasure, bad)
        handoff = record_handoff(self.erasure, self.attestation)
        delivery = {"case_digest": handoff["case_digest"], "receipt_digest": handoff["receipt_digest"],
                    "delivery_attested": True, "outcome": "delivered", "operator_reference": "op-18",
                    "audit_receipt": "audit-43", "evidence_reference": "delivery-proof-2"}
        changed = dict(handoff, outcome="exception")
        with self.assertRaises(PermissionError):
            record_delivery(changed, delivery)
        delivery["case_digest"] = "b" * 64
        with self.assertRaises(PermissionError):
            record_delivery(handoff, delivery)

    def test_delivery_rejects_rehashed_malformed_handoff_receipts(self):
        handoff = record_handoff(self.erasure, self.attestation)
        malformed = (
            {key: value for key, value in handoff.items() if key != "operator_reference_digest"},
            dict(handoff, audit_receipt_digest="fake"),
            dict(handoff, extra=True),
            dict(handoff, format="ledger.r1-erasure-followup.v1"),
            dict(handoff, notice_handoff_reference_digest=None),
            dict(handoff, source_evidence_digests={**handoff["source_evidence_digests"], "logs": "x" * 64}),
            dict(handoff, source_evidence_digests={"backups": "a" * 64}),
            dict(handoff, retained_sources=["backups"], next_review_at=None),
            dict(handoff, retained_sources=["logs", "backups"]),
            dict(handoff, next_review_at="tomorrow"),
            dict(handoff, pending_holds=True),
        )
        for bad in malformed:
            unsigned = {key: value for key, value in bad.items() if key != "receipt_digest"}
            bad["receipt_digest"] = digest(unsigned)
            with self.subTest(receipt=bad), self.assertRaises(PermissionError):
                record_delivery(bad, {
                    "case_digest": handoff["case_digest"], "receipt_digest": bad["receipt_digest"],
                    "delivery_attested": True, "outcome": "delivered", "operator_reference": "op-18",
                    "audit_receipt": "audit-43", "evidence_reference": "delivery-proof-2",
                })

    def test_prepared_hold_creates_exception_without_erasure_completion(self):
        basis = self.prepared
        attestation = deepcopy(self.attestation)
        attestation.update(case_digest=basis["case_digest"], outcome="exception", pending_holds=True)
        result = record_handoff(basis, attestation)
        self.assertEqual(result["stage"], "erasure_not_performed")
        with self.assertRaises(PermissionError):
            record_handoff(basis, dict(attestation, outcome="completion", pending_holds=False))

    def test_real_review_and_hold_then_release(self):
        from erase_reviewed_account import check_restore
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        from erase_reviewed_account_test import ReviewedErasure
        review = ReviewedErasure()
        review.setUp()
        review.review()
        basis = {"case": review.case, "case_digest": digest(review.case)}
        self.attestation["case_digest"] = basis["case_digest"]
        held = record_handoff(basis, dict(self.attestation, outcome="exception", pending_holds=True))
        proof = {"case_digest": basis["case_digest"], "receipt_digest": held["receipt_digest"],
                 "delivery_attested": True, "outcome": "exception", "operator_reference": "op-18",
                 "audit_receipt": "audit-43", "evidence_reference": "delivery-proof-2"}
        self.assertTrue(record_delivery(held, proof)["delivery_pending"])
        delivery = record_delivery(held, dict(proof, outcome="delivered"))
        self.assertEqual(delivery["stage"], "erasure_not_performed")
        self.assertEqual(delivery["notice_outcome"], "exception")
        self.assertEqual(review.rest.mutations, [])
        verified = review.apply()
        self.assertEqual(check_restore(review.rest, review.case, verified)["state"], "previous_erasure_verified")
        completed = record_handoff({"case": review.case, "result": verified}, self.attestation)
        self.assertTrue(completed["delivery_pending"])
        with self.assertRaises(PermissionError):
            record_delivery(completed, proof)

    def test_review_cli_and_changed_sources(self):
        sources = self.attestation["external_sources"]
        command = [sys.executable, str(Path(__file__).resolve().parents[1] / "appwrite" / "normalized"
                                      / "erasure_followup.py"), "review"]
        def review():
            result = subprocess.run(command, input=json.dumps({"basis": self.prepared, "external_sources": sources}),
                                    text=True, capture_output=True, check=True)
            self.assertNotIn("logs-review-3", result.stdout)
            return json.loads(result.stdout)
        self.assertEqual(review()["source_review_digest"], self.erasure["result"]["source_review_digest"])
        sources["originals"]["evidence_reference"] = "changed"
        with self.assertRaises(PermissionError):
            record_handoff(self.erasure, self.attestation)
        sources["originals"].update(state="retained", retention_reference="exception-ref", review_at=1)
        self.assertEqual(review()["review_due"], ["originals"])
        exception = record_handoff(self.prepared, dict(self.attestation, outcome="exception", pending_holds=True))
        self.assertEqual(exception["next_review_at"], 1)
        self.assertEqual(exception["retained_sources"], ["originals"])
        self.assertEqual(record_delivery(exception, {
            "case_digest": exception["case_digest"], "receipt_digest": exception["receipt_digest"],
            "delivery_attested": True, "outcome": "delivered", "operator_reference": "op-18",
            "audit_receipt": "audit-43", "evidence_reference": "delivery-proof-2",
        })["attestation_status"], "operator_attested_unverified")
        with self.assertRaises(PermissionError):
            record_handoff(self.erasure, self.attestation)

    def test_cli_handoff_and_delivery(self):
        handoff_input = {"basis": self.erasure, "attestation": self.attestation}
        command = [sys.executable, str(Path(__file__).resolve().parents[1] / "appwrite" / "normalized" / "erasure_followup.py"), "handoff"]
        duplicate = subprocess.run(command, input='{"basis":null,' + json.dumps(handoff_input)[1:],
                                   text=True, capture_output=True)
        self.assertNotEqual(duplicate.returncode, 0)
        self.assertNotIn("private-id", duplicate.stderr)
        result = subprocess.run(command, input=json.dumps(handoff_input), text=True, capture_output=True, check=True)
        receipt = json.loads(result.stdout)
        self.assertNotIn("audit-42", result.stdout)
        delivery_input = {"handoff_receipt": receipt, "attestation": {
            "case_digest": receipt["case_digest"], "receipt_digest": receipt["receipt_digest"],
            "delivery_attested": True, "outcome": "delivered", "operator_reference": "op-18",
            "audit_receipt": "delivery-audit", "evidence_reference": "recipient@example.invalid"}}
        delivery_command = command[:-1] + ["delivery"]
        delivered = subprocess.run(delivery_command, input=json.dumps(delivery_input), text=True,
                                   capture_output=True, check=True)
        self.assertEqual(json.loads(delivered.stdout)["outcome"], "delivered")
        self.assertNotIn("recipient@example.invalid", delivered.stdout)


if __name__ == "__main__":
    unittest.main()
