"""Offline operator attestations for the reviewed-erasure follow-through.

This module validates handoff records only. It never contacts a provider or
delivers a notice. Returned receipts hash opaque references to avoid leaking
operator supplied identifiers into later output.
"""
import json
import re
import sys

from erase_reviewed_account import reviewed_case, reviewed_result_for_case
from main import strict_loads
from retention_review import SOURCES, review_sources, valid_reference
from store import digest

_DIGEST = re.compile(r"[0-9a-f]{64}\Z")
_HANDOFF_FIELDS = {
    "format", "case_digest", "stage", "outcome", "pending_holds",
    "operator_reference_digest", "audit_receipt_digest", "source_review_digest",
    "retained_sources", "next_review_at", "source_evidence_digests",
    "notice_handoff_reference_digest", "delivery_pending", "receipt_digest",
}


def _is_digest(value):
    return isinstance(value, str) and _DIGEST.fullmatch(value) is not None


def _valid_handoff_receipt(receipt):
    if not isinstance(receipt, dict) or set(receipt) != _HANDOFF_FIELDS:
        return False
    if (receipt.get("format") != "ledger.r1-erasure-followup.v2"
            or not _is_digest(receipt.get("case_digest"))
            or not _is_digest(receipt.get("operator_reference_digest"))
            or not _is_digest(receipt.get("audit_receipt_digest"))
            or not _is_digest(receipt.get("source_review_digest"))
            or not _is_digest(receipt.get("notice_handoff_reference_digest"))
            or receipt.get("delivery_pending") is not True):
        return False
    sources = receipt.get("source_evidence_digests")
    if (not isinstance(sources, dict) or set(sources) != set(SOURCES)
            or any(not _is_digest(value) for value in sources.values())):
        return False
    retained = receipt.get("retained_sources")
    if (not isinstance(retained, list) or any(not isinstance(source, str) for source in retained)
            or any(source not in SOURCES for source in retained)
            or retained != sorted(set(retained))):
        return False
    deadline = receipt.get("next_review_at")
    if ((retained and (type(deadline) is not int or deadline <= 0))
            or (not retained and deadline is not None)):
        return False
    if receipt.get("outcome") == "completion":
        if (receipt.get("stage") != "erasure_verified" or receipt.get("pending_holds") is not False
                or retained):
            return False
    elif receipt.get("outcome") == "exception":
        if receipt.get("stage") != "erasure_not_performed" or receipt.get("pending_holds") is not True:
            return False
    else:
        return False
    unsigned = {key: value for key, value in receipt.items() if key != "receipt_digest"}
    return _is_digest(receipt.get("receipt_digest")) and receipt["receipt_digest"] == digest(unsigned)


def _case_digest(basis):
    if not isinstance(basis, dict):
        raise PermissionError("Reviewed case or erasure result required")
    case = basis.get("case")
    if not reviewed_case(case):
        raise PermissionError("Verified prepared review or erasure result required")
    if set(basis) == {"case", "result"}:
        result = basis["result"]
        if not reviewed_result_for_case(case, result):
            raise PermissionError("Verified prepared review or erasure result required")
        return result["case_digest"], "erased"
    case_digest = basis.get("case_digest")
    if (set(basis) != {"case", "case_digest"} or not isinstance(case_digest, str)
            or not _DIGEST.fullmatch(case_digest) or digest(case) != case_digest):
        raise PermissionError("Verified prepared review or erasure result required")
    return case_digest, "prepared"


def record_handoff(basis, attestation):
    """Record an operator's source review and notice handoff for one case."""
    case_digest, stage = _case_digest(basis)
    if not isinstance(attestation, dict):
        raise PermissionError("Explicit operator handoff attestation required")
    if (attestation.get("case_digest") != case_digest
            or not valid_reference(attestation.get("operator_reference"))
            or not valid_reference(attestation.get("audit_receipt"))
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
    review = review_sources(case_digest, sources)
    if stage == "erased" and (review["retained"] or
            basis["result"].get("source_review_digest") != review["source_review_digest"]):
        raise PermissionError("Source evidence changed or retention review still pending")
    notice = attestation.get("notice_handoff")
    if (not isinstance(notice, dict) or notice.get("attested") is not True
            or not valid_reference(notice.get("reference"))):
        raise PermissionError("Notice handoff attestation required")
    receipt = {
        "format": "ledger.r1-erasure-followup.v2",
        "case_digest": case_digest,
        "stage": "erasure_verified" if stage == "erased" else "erasure_not_performed",
        "outcome": outcome,
        "pending_holds": holds,
        "operator_reference_digest": digest(attestation["operator_reference"]),
        "audit_receipt_digest": digest(attestation["audit_receipt"]),
        "source_review_digest": review["source_review_digest"],
        "retained_sources": review["retained"],
        "next_review_at": review["next_review_at"],
        "source_evidence_digests": {name: digest(sources[name]["evidence_reference"]) for name in SOURCES},
        "notice_handoff_reference_digest": digest(notice["reference"]),
        "delivery_pending": True,
    }
    receipt["receipt_digest"] = digest(receipt)
    return receipt


def record_delivery(handoff_receipt, attestation):
    """Record an operator-attested delivery claim or exception; sends nothing."""
    if not _valid_handoff_receipt(handoff_receipt):
        raise PermissionError("Pending case-bound handoff receipt required")
    if (not isinstance(attestation, dict)
            or attestation.get("case_digest") != handoff_receipt["case_digest"]
            or attestation.get("receipt_digest") != handoff_receipt["receipt_digest"]
            or attestation.get("delivery_attested") is not True
            or attestation.get("outcome") not in ("delivered", "exception")
            or not valid_reference(attestation.get("operator_reference"))
            or not valid_reference(attestation.get("audit_receipt"))
            or not valid_reference(attestation.get("evidence_reference"))):
        raise PermissionError("Separate case-bound delivery attestation required")
    result = {
        "format": "ledger.r1-erasure-delivery.v2",
        "case_digest": handoff_receipt["case_digest"],
        "handoff_receipt_digest": handoff_receipt["receipt_digest"],
        "stage": handoff_receipt["stage"],
        "notice_outcome": handoff_receipt["outcome"],
        "delivery_pending": attestation["outcome"] != "delivered",
        "outcome": attestation["outcome"],
        "attestation_status": "operator_attested_unverified",
        "delivery_verified": False,
        "operator_reference_digest": digest(attestation["operator_reference"]),
        "audit_receipt_digest": digest(attestation["audit_receipt"]),
        "evidence_reference_digest": digest(attestation["evidence_reference"]),
    }
    result["receipt_digest"] = digest(result)
    return result


def cli(argv=None):
    """Read one JSON handoff or delivery record from stdin and print its receipt."""
    argv = sys.argv[1:] if argv is None else argv
    if len(argv) != 1 or argv[0] not in ("review", "handoff", "delivery"):
        raise ValueError("Expected review, handoff or delivery")
    data = strict_loads(sys.stdin.read())
    if not isinstance(data, dict):
        raise ValueError("Expected JSON object")
    if argv[0] == "review":
        case_digest, stage = _case_digest(data.get("basis"))
        if stage != "prepared":
            raise PermissionError("An open case is required")
        result = review_sources(case_digest, data.get("external_sources"))
    elif argv[0] == "handoff":
        result = record_handoff(data.get("basis"), data.get("attestation"))
    else:
        result = record_delivery(data.get("handoff_receipt"), data.get("attestation"))
    print(json.dumps(result, sort_keys=True, separators=(",", ":")))


if __name__ == "__main__":
    try:
        cli()
    except Exception:
        sys.exit("Operator follow-up stopped. Reconcile this case before retrying; no identifiers emitted.")
