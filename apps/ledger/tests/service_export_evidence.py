"""Native print/export and read-back witnesses for reopened service snapshots.

This module intentionally accepts the normalized snapshot returned by the
Appwrite verification call. The native engine reopens that snapshot; no
printed form or posting data is synthesized by this test.
"""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as ET

TESTS = Path(__file__).resolve().parent
sys.path.insert(0, str(TESTS))
from native_service_post import PROFILES, _minimal_native


def _sha(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _artifact_rows(directory: Path) -> list[dict[str, object]]:
    result = []
    for path in sorted(p for p in directory.rglob("*") if p.is_file()):
        result.append({"path": path.relative_to(directory).as_posix(),
                       "bytes": path.stat().st_size, "sha256": _sha(path)})
    return result


def verify_service_export(checker: Path, runner: Path, profile: str, side: str,
                          snapshot: dict, output: Path) -> dict:
    """Reopen, print where supported, and render/read back a native report.

    Returns only country/side, engine outcomes, row counts, byte counts and
    hashes. Full synthetic artifacts are retained beneath ``output``.
    """
    if profile not in PROFILES or side not in ("sale", "purchase"):
        raise ValueError((profile, side))
    runner = Path(runner).resolve(strict=True)
    output = Path(output).resolve()
    output.mkdir(parents=True)
    native = output / "reopened-v11.xml"
    native.write_bytes(_minimal_native(snapshot, snapshot["tables"]))
    tree = ET.parse(native)
    root = tree.getroot()
    document, = root.findall("documents/document")
    if document.get("posted") != "1" or document.get("exact_money") != "1":
        raise AssertionError("reopened snapshot is not a native exact posting")

    # Actual native read-only accounting report, reconciled against persisted
    # exact rows and rendered twice by ledger-run.
    from exact_tax_reconciliation_test import check, review, oracle
    doc, values, total, revision_id = oracle(native)
    report_result = review(runner, output / "tax-report", native, profile,
                           doc.get("tax_date"), doc.get("tax_date"), render=True)
    if report_result["omissions"]:
        raise AssertionError((profile, side, report_result["omissions"]))
    report_file = output / "tax-report" / "tax-review.html"
    check(report_result, doc, values, total, revision_id,
          1 if side == "sale" else 2, True, True)

    checker = checker.resolve(strict=True)
    print_status = "no-supplier-print-form"
    print_reason = ""
    entries = snapshot["tables"]["entries"]
    if len(entries) != 2 or not all(row["exact_money"] for row in entries):
        raise AssertionError("Expected the two exact journal entries")
    print_result = {"posted": 1, "exact_entries": len(entries)}
    if side == "sale":
        outputs = []
        result_lines = []
        for attempt in ("print-readback-a", "print-readback-b"):
            printed = output / attempt
            printed.mkdir()
            proc = subprocess.run([str(checker), "--verify-country-fixture", profile,
                                   str(native), str(printed), doc.get("date", ""),
                                   doc.get("number", "")],
                                  cwd=TESTS.parents[2], capture_output=True, text=True,
                                  timeout=60)
            if proc.returncode:
                raise AssertionError((profile, side, proc.stdout, proc.stderr))
            result_lines.append(proc.stdout.strip())
            outputs.append(printed)
        extension = "invoice-ubl.xml" if profile == "de-2026" else "invoice.html"
        form_name = f"{doc.get('number')}-{extension}"
        reopened_prints = [folder / "print" / form_name for folder in outputs]
        if not all(path.is_file() for path in reopened_prints) or \
           reopened_prints[0].read_bytes() != reopened_prints[1].read_bytes():
            raise AssertionError(f"native print readback differs: {form_name}")
        invoice = reopened_prints[0].read_text(encoding="utf-8")
        amounts = [f"{value // 100}.{value % 100:02d}" for value in total]
        if doc.get("number") not in invoice or any(value not in invoice for value in amounts):
            raise AssertionError("Printed invoice number or amounts do not match the saved journal")
        if profile == "de-2026":
            invoice_xml = ET.fromstring(invoice)
            if (invoice_xml.findtext("{*}ID") != doc.get("number")
                    or invoice_xml.findtext("{*}LegalMonetaryTotal/{*}PayableAmount") != amounts[2]):
                raise AssertionError("Unexpected UBL document number or payable total")
        expected = f"{profile} reopened posted=1 entries=2 total_minor={total[2]}"
        if any(expected != line for line in result_lines):
            raise AssertionError((profile, side, total, result_lines))
        print_result.update({"bytes": reopened_prints[0].stat().st_size,
                             "sha256": _sha(reopened_prints[0]),
                             "readbacks": 2, "total_minor": total[2]})
        print_status = "reopened-and-byte-matched"
        print_reason = result_lines[0]
    else:
        # Supplier documents do not use customer invoice print forms.
        from year_boundary_test import ROOT
        sys.path.insert(0, str(ROOT / "tools"))
        import country_data
        model = country_data.read_country(ROOT / "share/configurations" / profile / "configuration.lua")
        doc_type = int(doc.get("doc_type_id"))
        matching = [f for f in model["print_forms"] if f.get("doc_type_id") == doc_type]
        if matching:
            raise AssertionError((profile, side, doc_type, matching))
        print_reason = f"no configured document print form for supplier document type {doc_type}"

    artifacts = _artifact_rows(output)
    summary = {
        "profile": profile,
        "side": side,
        "native_readback": "exact-posting",
        "print": {"status": print_status, "reason": print_reason,
                  "native_readback": print_result},
        "tax_report": {"status": "rendered-and-reopened-twice",
                       "documents": len(report_result["documents"]),
                       "groups": len(report_result["groups"]),
                       "bytes": report_file.stat().st_size,
                       "sha256": _sha(report_file)},
        "artifacts": artifacts,
    }
    (output / "evidence.json").write_text(json.dumps(summary, sort_keys=True, indent=2) + "\n",
                                           encoding="utf-8")
    return summary
