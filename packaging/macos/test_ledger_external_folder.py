"""Portable integrity regressions for the manual Powerbox proof checker."""
import base64
import json
from pathlib import Path
import tempfile
import unittest

from ledger_external_folder_witness import BOOK, SENTINEL, sha, verify_results


class LedgerExternalFolderVerifierTest(unittest.TestCase):
    def make_witness(self, root: Path) -> str:
        for directory in ("book", "exports", "unselected"):
            (root / directory).mkdir()
        binary_sha = sha(b"synthetic executable")
        preissue = b'<ib orion-version="9"/>'
        original = b"synthetic retained original"
        archive = f'''<ib orion-version="10">
          <issued_originals><issued_original id="1" document_id="12" document_number="QA-ORIGINAL-01"
             configuration="de-2026" size="{len(original)}" sha256="{sha(original)}"/></issued_originals>
          <issued_original_chunks><issued_original_chunk original_id="1" ordinal="0"
             data="{base64.b64encode(original).decode('ascii')}"/></issued_original_chunks>
        </ib>'''.encode()
        (root / "book" / BOOK).write_bytes(archive)
        (root / "book" / BOOK).with_suffix(".xml.bak").write_bytes(preissue)
        (root / "exports/issued.html").write_bytes(original)
        (root / "exports/reopened.html").write_bytes(original)
        (root / "exports/existing.html").write_bytes(SENTINEL)
        (root / "exports/book-copy.xml").write_bytes(archive)
        (root / "seed.json").write_text(json.dumps({"scope": "qa-export", "fixture_name": root.name, "sha256": sha(preissue), "document_id": "12", "binary_sha256": binary_sha}))
        (root / "denial.json").write_text(json.dumps({"exit": 1, "binary_sha256": binary_sha}))
        return binary_sha

    def test_exact_hashes_and_same_binary(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            binary_sha = self.make_witness(root)
            result = verify_results(root, root / "book", binary_sha)
            self.assertEqual(result["retained_sha256"], sha(b"synthetic retained original"))
            self.assertEqual(result["negative_exit"], 1)
            with self.assertRaisesRegex(ValueError, "mismatched fixture binary"):
                verify_results(root, root / "book", sha(b"different executable"))

    def test_rejects_changed_book_copy_even_when_original_hash_is_correct(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            binary_sha = self.make_witness(root)
            path = root / "exports/book-copy.xml"
            path.write_bytes(path.read_bytes().replace(b"</ib>", b"<organizations><organization id='99'/></organizations></ib>"))
            with self.assertRaisesRegex(ValueError, "entire reopened book"):
                verify_results(root, root / "book", binary_sha)

    def test_rejects_mismatched_reopen_backup_or_replaced_existing_output(self):
        changes = {
            "exports/reopened.html": "differs from the retained original",
            "book/infobase.xml.bak": "exact pre-issue snapshot",
            "exports/existing.html": "existing output was replaced",
            "unselected/infobase.xml.lock": "negative result",
            "exports/left-behind.tmp": "Unexpected temporary file",
        }
        for path, error in changes.items():
            with self.subTest(path=path), tempfile.TemporaryDirectory() as name:
                root = Path(name)
                binary_sha = self.make_witness(root)
                (root / path).write_bytes(b"unexpected change")
                with self.assertRaisesRegex(ValueError, error):
                    verify_results(root, root / "book", binary_sha)


if __name__ == "__main__":
    unittest.main()
