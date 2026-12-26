#!/usr/bin/env python3
"""Prepare and verify a QA-only external export-folder Powerbox witness.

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
BOOK = Path("infobase.xml")
SENTINEL = b"Ledger sandbox QA: do not replace this existing test file.\n"


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def container_books(home: Path) -> Path:
    from bundle import LEDGER_SMOKE_ID
    return home / "Library/Containers" / LEDGER_SMOKE_ID / "Data/Library/Application Support/CorePunch"


def fixture_directory(root: Path) -> Path:
    # The fixture remains inside the signed QA container. The only positive
    # outside-container selection is the output folder, not a local book.
    return container_books(root.parent) / root.name


def prepare(checker: Path, app: Path, parent: Path) -> Path:
    binary = signed_binary(app)
    books = container_books(parent)
    container = books.parents[3]
    require(not container.exists(), "Expected a fresh isolated QA container; never use an existing account's QA data")
    root = Path(tempfile.mkdtemp(prefix=TAG, dir=parent))
    for directory in ("exports", "unselected"):
        (root / directory).mkdir()
    # Match the already-qualified sandbox CI route. Launch the explicit QA
    # fixture path (no product local/Open dialog) only to initialize its own
    # container and settings hierarchy. Never touch another app's container.
    bootstrap = books / (root.name + "-bootstrap")
    frame = bootstrap / "bootstrap.png"
    with (root / "bootstrap.log").open("xb") as log:
        result = subprocess.run([str(binary), "--storage", "local", "--config", "de-2026", "--lang", "en",
                                 "--offscreen", "--no-assistant", "--data", str(bootstrap),
                                 "--screenshot", str(frame)], cwd=root, stdout=log,
                                stderr=subprocess.STDOUT, timeout=100)
    image = frame.read_bytes() if frame.is_file() else b""
    require(result.returncode == 0 and image.startswith(b"\x89PNG\r\n\x1a\n") and
            image.endswith(b"IEND\xaeB`\x82") and (bootstrap / BOOK).is_file() and books.is_dir(),
            "The fresh signed QA container bootstrap did not persist and paint")
    fixture_dir = fixture_directory(root)
    fixture_dir.mkdir()
    subprocess.run([str(checker.resolve()), "--prepare-original-ui", str(fixture_dir)],
                   cwd=ROOT, timeout=60, check=True)
    data = (fixture_dir / BOOK).read_bytes()
    book = ET.fromstring(data)
    fixture = book.find('./documents/document[@number="QA-ORIGINAL-01"]')
    require(book.get("orion-version") == "9" and fixture is not None
            and fixture.get("posted") == "1" and book.find("issued_originals") is None,
            "The native fixture is not the expected unissued QA book")
    (root / "exports/existing.html").write_bytes(SENTINEL)
    (root / "seed.json").write_text(json.dumps({"scope": "qa-export", "fixture_name": root.name,
        "sha256": sha(data), "document_id": fixture.get("id"), "binary_sha256": sha(binary.read_bytes())}) + "\n")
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
    seed = json.loads((root / "seed.json").read_text())
    require(seed.get("binary_sha256") == sha(binary.read_bytes()), "Different signed QA binary from fixture preparation")
    unused = root / "unselected"
    require(not any(unused.iterdir()), "The no-grant directory must start empty")
    denied_frame = root / "unexpected-frame.png"
    require(not denied_frame.exists(), "A previous denied run left an unexpected frame")
    with (root / "denied.log").open("xb") as log:
        proc = subprocess.run([str(binary), "--storage", "local", "--config", "de-2026", "--offscreen", "--no-assistant",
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


def canonical_tree(node: ET.Element) -> tuple:
    return (node.tag, tuple(sorted(node.attrib.items())), (node.text or "").strip(),
            tuple(canonical_tree(child) for child in node))


def verify_results(root: Path, fixture_dir: Path, binary_sha: str) -> dict[str, int | str]:
    seed = json.loads((root / "seed.json").read_text())
    require(seed.get("scope") == "qa-export" and seed.get("fixture_name") == root.name and
            seed.get("binary_sha256") == binary_sha, "Missing QA scope or mismatched fixture binary")
    denial = json.loads((root / "denial.json").read_text())
    require(denial == {"exit": 1, "binary_sha256": binary_sha} and not any((root / "unselected").iterdir()) and
            not (root / "unexpected-frame.png").exists(), "Missing or inconsistent negative result for this binary")
    backup = (fixture_dir / BOOK).with_suffix(".xml.bak").read_bytes()
    require(sha(backup) == seed["sha256"], "The book backup did not retain the exact pre-issue snapshot")
    book = ET.parse(fixture_dir / BOOK).getroot()
    data = retained(book, seed["document_id"])
    root_exports = root / "exports"
    for filename in ("issued.html", "reopened.html"):
        require((root_exports / filename).read_bytes() == data, f"Native export differs from the retained original: {filename}")
    exported = ET.parse(root_exports / "book-copy.xml").getroot()
    copy = retained(exported, seed["document_id"])
    require(copy == data and canonical_tree(exported) == canonical_tree(book),
            "Portable copy did not preserve the entire reopened book and retained original")
    require((root_exports / "existing.html").read_bytes() == SENTINEL, "The existing output was replaced")
    require({p.name for p in root_exports.iterdir()} == {"issued.html", "reopened.html", "book-copy.xml", "existing.html"} and
            {p.name for p in fixture_dir.iterdir()} <= {"infobase.xml", "infobase.xml.bak", "infobase.xml.lock"},
            "Unexpected temporary file or output left behind")
    return {"scope": "qa-export", "operator_grant": "not inferred", "retained_bytes": len(data), "retained_sha256": sha(data), "backup_sha256": seed["sha256"],
            "binary_sha256": binary_sha, "negative_exit": denial["exit"]}


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__)
    commands = p.add_subparsers(dest="command", required=True)
    start = commands.add_parser("prepare")
    start.add_argument("--checker", type=Path, required=True)
    start.add_argument("--app", type=Path, required=True)
    for name in ("deny", "verify"):
        phase = commands.add_parser(name)
        phase.add_argument("--app", type=Path, required=True)
        phase.add_argument("--witness", type=Path, required=True)
    args = p.parse_args()
    if args.command == "prepare":
        print(prepare(args.checker, args.app.resolve(), Path.home()))
        return
    root = args.witness.resolve()
    require(root.parent == Path.home().resolve() and root.name.startswith(TAG) and (root / "seed.json").is_file(),
            "Choose a prepared disposable witness directory in the isolated account's home")
    if args.command == "deny":
        deny_without_grant(root, args.app.resolve())
    else:
        binary = signed_binary(args.app.resolve())
        print(json.dumps(verify_results(root, fixture_directory(root), sha(binary.read_bytes())), indent=2))
        print("Byte evidence checked; operator-observed panel choices and refusal still need recording.")


if __name__ == "__main__":
    main()
