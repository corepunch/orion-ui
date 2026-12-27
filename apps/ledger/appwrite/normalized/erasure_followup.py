"""Offline operator attestations for the reviewed-erasure follow-through.

This module validates handoff records only. It never contacts a provider or
delivers a notice. Returned receipts hash opaque references to avoid leaking
operator supplied identifiers into later output.
"""
import json
import re
import sys

from erase_reviewed_account import FORMAT, verified_result
from main import R1_POLICY, strict_loads
from store import digest

_DIGEST = re.compile(r"[0-9a-f]{64}\Z")
_SOURCES = ("backups", "originals", "logs", "other_systems")


def _reference(value):
    return (isinstance(value, str) and 1 <= len(value) <= 512 and value.strip()
            and all(ord(char) >= 32 and ord(char) != 127 for char in value))


def _case_digest(basis):
    if not isinstance(basis, dict):
        raise PermissionError("Reviewed case or erasure result required")
    if verified_result(basis):
        return basis["case_digest"], "erased"
    case = basis.get("case")
    case_digest = basis.get("case_digest")
    if (not isinstance(case, dict) or case.get("format") != FORMAT or case.get("policy") != R1_POLICY
            or not all(case.get(key) for key in ("request_id", "uid", "created", "generation", "provider", "policy"))
            or not isinstance(case_digest, str) or not _DIGEST.fullmatch(case_digest)
            or digest(case) != case_digest):
        raise PermissionError("Verified prepared review or erasure result required")
    return case_digest, "prepared"


def record_handoff(basis, attestation):
    """Record an operator's source review and notice handoff for one case."""
    case_digest, stage = _case_digest(basis)
    if not isinstance(attestation, dict):
        raise PermissionError("Explicit operator handoff attestation required")
    if (attestation.get("case_digest") != case_digest
            or not _reference(attestation.get("operator_reference"))
            or not _reference(attestation.get("audit_receipt"))
            or attestation.get("operator_attested") is not True):
        raise PermissionError("Case-bound operator attestation required")
    holds = attestation.get("pending_holds")
    outcome = attestation.get("outcome")
    if type(holds) is not bool or outcome not in ("completion", "exception"):
        raise PermissionError("Explicit hold and handoff outcome required")
    if ((stage == "erased" and (outcome != "completion" or holds))
            or (stage == "prepared" and (outcome != "exception" or not holds))):
        raise PermissionError("Handoff outcome does not match pending holds")
    sources = attestation.get("external_sources")
    if not isinstance(sources, dict) or set(sources) != set(_SOURCES):
        raise PermissionError("Review evidence for all external sources required")
    for name in _SOURCES:
        source = sources[name]
        if (not isinstance(source, dict) or source.get("reviewed") is not True
                or source.get("expiry_checked") is not True
                or source.get("restore_checked") is not True
                or not _reference(source.get("evidence_reference"))):
            raise PermissionError("External source review evidence incomplete")
    notice = attestation.get("notice_handoff")
    if (not isinstance(notice, dict) or notice.get("attested") is not True
            or not _reference(notice.get("reference"))):
        raise PermissionError("Notice handoff attestation required")
    receipt = {
        "format": "ledger.r1-erasure-followup.v1",
        "case_digest": case_digest,
        "stage": "erasure_verified" if stage == "erased" else "erasure_not_performed",
        "outcome": outcome,
        "pending_holds": holds,
        "operator_reference_digest": digest(attestation["operator_reference"]),
        "audit_receipt_digest": digest(attestation["audit_receipt"]),
        "source_evidence_digests": {name: digest(sources[name]["evidence_reference"]) for name in _SOURCES},
        "notice_handoff_reference_digest": digest(notice["reference"]),
        "delivery_pending": True,
    }
    receipt["receipt_digest"] = digest(receipt)
    return receipt


def record_delivery(handoff_receipt, attestation):
    """Record separately attested notice delivery or its exception; sends nothing."""
    if (not isinstance(handoff_receipt, dict)
            or handoff_receipt.get("format") != "ledger.r1-erasure-followup.v1"
            or not isinstance(handoff_receipt.get("case_digest"), str)
            or not _DIGEST.fullmatch(handoff_receipt.get("case_digest", ""))
            or handoff_receipt.get("delivery_pending") is not True):
        raise PermissionError("Pending case-bound handoff receipt required")
    expected = ("completion", "erasure_verified", False) if handoff_receipt.get("outcome") == "completion" else (
        "exception", "erasure_not_performed", True)
    if (handoff_receipt.get("outcome") != expected[0] or handoff_receipt.get("stage") != expected[1]
            or handoff_receipt.get("pending_holds") is not expected[2]):
        raise PermissionError("Inconsistent handoff stage")
    unsigned = {k: v for k, v in handoff_receipt.items() if k != "receipt_digest"}
    if handoff_receipt.get("receipt_digest") != digest(unsigned):
        raise PermissionError("Handoff receipt changed")
    if (not isinstance(attestation, dict)
            or attestation.get("case_digest") != handoff_receipt["case_digest"]
            or attestation.get("receipt_digest") != handoff_receipt["receipt_digest"]
            or attestation.get("delivery_attested") is not True
            or attestation.get("outcome") not in ("delivered", "exception")
            or not _reference(attestation.get("operator_reference"))
            or not _reference(attestation.get("audit_receipt"))
            or not _reference(attestation.get("evidence_reference"))):
        raise PermissionError("Separate case-bound delivery attestation required")
    result = {
        "format": "ledger.r1-erasure-delivery.v1",
        "case_digest": handoff_receipt["case_digest"],
        "handoff_receipt_digest": handoff_receipt["receipt_digest"],
        "stage": handoff_receipt["stage"],
        "notice_outcome": handoff_receipt["outcome"],
        "delivery_pending": attestation["outcome"] != "delivered",
        "outcome": attestation["outcome"],
        "operator_reference_digest": digest(attestation["operator_reference"]),
        "audit_receipt_digest": digest(attestation["audit_receipt"]),
        "evidence_reference_digest": digest(attestation["evidence_reference"]),
    }
    result["receipt_digest"] = digest(result)
    return result


def cli(argv=None):
    """Read one JSON handoff or delivery record from stdin and print its receipt."""
    argv = sys.argv[1:] if argv is None else argv
    if len(argv) != 1 or argv[0] not in ("handoff", "delivery"):
        raise ValueError("Expected handoff or delivery")
    data = strict_loads(sys.stdin.read())
    if not isinstance(data, dict):
        raise ValueError("Expected JSON object")
    if argv[0] == "handoff":
        result = record_handoff(data.get("basis"), data.get("attestation"))
    else:
        result = record_delivery(data.get("handoff_receipt"), data.get("attestation"))
    print(json.dumps(result, sort_keys=True, separators=(",", ":")))


if __name__ == "__main__":
    try:
        cli()
    except Exception:
        sys.exit("Operator follow-up stopped. Reconcile this case before retrying; no identifiers emitted.")
