#!/usr/bin/env python3
"""Prepare and verify a synthetic external-folder Powerbox witness.

The positive panel selections are made by an operator on a disposable Mac.
This verifier checks the durable results; it does not simulate their consent.
"""
from __future__ import annotations

import argparse
import base64
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
TAG = "ledger-external-folder-"
BOOK = Path("book/infobase.xml")
SENTINEL = b"Ledger sandbox QA: do not replace this existing test file.\n"


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def prepare(checker: Path, parent: Path) -> Path:
    root = Path(tempfile.mkdtemp(prefix=TAG, dir=parent))
    for directory in ("book", "exports", "unselected"):
        (root / directory).mkdir()
    subprocess.run([str(checker.resolve()), "--prepare-original-ui", str(root / BOOK.parent)],
                   cwd=ROOT, timeout=60, check=True)
    data = (root / BOOK).read_bytes()
    book = ET.fromstring(data)
    fixture = book.find('./documents/document[@number="QA-ORIGINAL-01"]')
    require(book.get("orion-version") == "9" and fixture is not None
            and fixture.get("posted") == "1" and book.find("issued_originals") is None,
            "The native fixture is not the expected unissued book")
    (root / "exports/existing.html").write_bytes(SENTINEL)
    (root / "seed.json").write_text(json.dumps({"sha256": sha(data), "document_id": fixture.get("id")}) + "\n")
    return root


def signed_binary(app: Path) -> Path:
    if sys.platform != "darwin":
        raise RuntimeError("The signed external-folder witness requires macOS")
    # Shared verification for the dedicated QA identity and entitlements.
    from ledger_sandbox_witness import verify_profiles, verify_signature
    verify_signature(app)
    verify_profiles(app)
    return app / "Contents/MacOS/ledger"


def deny_without_grant(root: Path, app: Path) -> None:
    binary = signed_binary(app)
    unused = root / "unselected"
    require(not any(unused.iterdir()), "The no-grant directory must start empty")
    denied_frame = root / "unexpected-frame.png"
    require(not denied_frame.exists(), "A previous denied run left an unexpected frame")
    with (root / "denied.log").open("xb") as log:
        proc = subprocess.run([str(binary), "--storage", "local", "--config", "de-2026", "--no-assistant",
                               "--data", str(unused), "--screenshot", str(denied_frame)],
                              cwd=root, stdout=log, stderr=subprocess.STDOUT, timeout=100)
    output = (root / "denied.log").read_text(errors="replace")
    require(proc.returncode == 1 and not denied_frame.exists() and not any(unused.iterdir()) and
            "cannot lock new destination" in output and str(unused) in output,
            "The signed process did not reach and fail the expected outside-container writer lock")
    (root / "denial.json").write_text(json.dumps({"exit": proc.returncode, "binary_sha256": sha(binary.read_bytes())}) + "\n")
    print("Signed process refused an unselected outside folder without writing a book, lock or backup.")


def retained(book: ET.Element, document_id: str) -> bytes:
    originals = book.findall("./issued_originals/issued_original")
    require(book.get("orion-version") == "10" and len(originals) == 1 and
            originals[0].get("document_id") == document_id and
            originals[0].get("document_number") == "QA-ORIGINAL-01" and
            originals[0].get("configuration") == "de-2026", "Unexpected issued document or revision count")
    row = originals[0]
    chunks = sorted(book.findall("./issued_original_chunks/issued_original_chunk"), key=lambda c: int(c.get("ordinal", "-1")))
    require(bool(chunks) and all(c.get("original_id") == row.get("id") and
            int(c.get("ordinal", "-1")) == i for i, c in enumerate(chunks)), "Invalid issued-original chunk order or ownership")
    data = b"".join(base64.b64decode(c.get("data", ""), validate=True) for c in chunks)
    require(len(data) == int(row.get("size", "-1")) and sha(data) == row.get("sha256"), "The retained digest or byte count is incorrect")
    return data


def verify_results(root: Path, binary_sha: str) -> dict[str, int | str]:
    seed = json.loads((root / "seed.json").read_text())
    denial = json.loads((root / "denial.json").read_text())
    require(denial == {"exit": 1, "binary_sha256": binary_sha} and not any((root / "unselected").iterdir()) and
            not (root / "unexpected-frame.png").exists(), "Missing or inconsistent negative result for this binary")
    backup = (root / BOOK).with_suffix(".xml.bak").read_bytes()
    require(sha(backup) == seed["sha256"], "The book backup did not retain the exact pre-issue snapshot")
    data = retained(ET.parse(root / BOOK).getroot(), seed["document_id"])
    root_exports = root / "exports"
    for filename in ("issued.html", "reopened.html"):
        require((root_exports / filename).read_bytes() == data, f"Native export differs from the retained original: {filename}")
    copy = retained(ET.parse(root_exports / "offline-copy.xml").getroot(), seed["document_id"])
    require(copy == data, "Offline copy did not preserve the retained original")
    require((root_exports / "existing.html").read_bytes() == SENTINEL, "The existing output was replaced")
    require({p.name for p in root_exports.iterdir()} == {"issued.html", "reopened.html", "offline-copy.xml", "existing.html"} and
            {p.name for p in (root / "book").iterdir()} <= {"infobase.xml", "infobase.xml.bak", "infobase.xml.lock"},
            "Unexpected temporary file or output left behind")
    return {"retained_bytes": len(data), "retained_sha256": sha(data), "backup_sha256": seed["sha256"],
            "binary_sha256": binary_sha, "negative_exit": denial["exit"]}


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__)
    commands = p.add_subparsers(dest="command", required=True)
    start = commands.add_parser("prepare")
    start.add_argument("--checker", type=Path, required=True)
    for name in ("deny", "verify"):
        phase = commands.add_parser(name)
        phase.add_argument("--app", type=Path, required=True)
        phase.add_argument("--witness", type=Path, required=True)
    args = p.parse_args()
    if args.command == "prepare":
        print(prepare(args.checker, Path.home()))
        return
    root = args.witness.resolve()
    require(root.parent == Path.home().resolve() and root.name.startswith(TAG) and (root / "seed.json").is_file(),
            "Choose a prepared disposable witness directory in the isolated account's home")
    if args.command == "deny":
        deny_without_grant(root, args.app.resolve())
    else:
        binary = signed_binary(args.app.resolve())
        print(json.dumps(verify_results(root, sha(binary.read_bytes())), indent=2))
        print("Byte evidence checked; operator-observed panel choices and refusal still need recording.")


if __name__ == "__main__":
    main()
