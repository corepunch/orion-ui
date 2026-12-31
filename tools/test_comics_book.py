#!/usr/bin/env python3
"""The external book must be exact; absent packs cannot leak stale content."""
import hashlib
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from comics_book import NAME, configured_book, stage_book


class ComicsBookTests(unittest.TestCase):
    def test_stage_and_reject_missing_wrong_or_stale_book(self):
        with tempfile.TemporaryDirectory(prefix="comics book staging ") as temp:
            root = Path(temp)
            pack, share = root / "External Books", root / "build/share/comics"
            pack.mkdir()
            pinned = b"exact release book"
            book = pack / NAME
            book.write_bytes(pinned)
            manifest = root / "apps/comics/art/fog-comic/source-manifest.json"
            manifest.parent.mkdir(parents=True)
            manifest.write_text(json.dumps({"published_book": {
                "name": NAME, "bytes": len(pinned), "sha256": hashlib.sha256(pinned).hexdigest()}}))
            target = share / "books" / NAME
            target.parent.mkdir(parents=True)
            (target.parent / "unrelated.txt").write_text("leave intact")
            target.write_bytes(b"old build")
            with patch.dict(os.environ, {"COMICS_BOOK_DIR": str(pack)}):
                self.assertEqual(configured_book(required=True, root=root), book.resolve())
                stage_book(share, required=True, root=root)
                self.assertEqual(target.read_bytes(), pinned)
                book.write_bytes(b"wrong release")
                with self.assertRaisesRegex(ValueError, "does not match"):
                    stage_book(share, root=root)
                self.assertEqual(target.read_bytes(), pinned)
                book.unlink()
                with self.assertRaisesRegex(ValueError, "Missing published"):
                    stage_book(share, root=root)
                self.assertEqual(target.read_bytes(), pinned)
            with patch.dict(os.environ, {"COMICS_BOOK_DIR": ""}):
                with self.assertRaisesRegex(ValueError, "Set COMICS_BOOK_DIR"):
                    stage_book(share, required=True, root=root)
                stage_book(share, root=root)
                self.assertFalse(target.exists())
                self.assertEqual((target.parent / "unrelated.txt").read_text(), "leave intact")


if __name__ == "__main__":
    unittest.main()
