#!/usr/bin/env python3
"""Exercise optional example staging independently of any real artwork."""
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from penciltest_examples import EXAMPLES, RETIRED_PREVIEWS, stage_examples


class ExamplePackTests(unittest.TestCase):
    def test_complete_pack_and_asset_free_rebuilds(self):
        with tempfile.TemporaryDirectory(prefix="orion examples ") as directory:
            root = Path(directory)
            pack, share = root / "External Pack", root / "build/share/imageeditor/penciltest"
            pack.mkdir()
            staged = share / "examples"
            staged.mkdir(parents=True)
            (staged / "preview.gif").write_bytes(b"preview")
            (staged / "stale.ptf").write_bytes(b"old")
            (staged / "qa.ptf.gz").write_bytes(b"old QA")
            for name in RETIRED_PREVIEWS:
                (staged / name).write_bytes(b"old preview")
                (pack / (Path(name).stem + ".ptf")).write_bytes(b"retired project")
            for name in EXAMPLES:
                (pack / name).write_bytes(name.encode())
            (pack / "private.ptf").write_bytes(b"not a distributed demo")

            with patch.dict(os.environ, {"PENCILTEST_EXAMPLE_DIR": str(pack)}):
                stage_examples(share)
                self.assertEqual({p.name for p in staged.iterdir()}, set(EXAMPLES) | {"preview.gif", "index.txt"})
                self.assertEqual((staged / "index.txt").read_text().splitlines(), list(EXAMPLES))
                for name in EXAMPLES:
                    self.assertEqual((staged / name).read_bytes(), (pack / name).read_bytes())

                (pack / EXAMPLES[0]).unlink()
                with self.assertRaisesRegex(ValueError, "Incomplete"):
                    stage_examples(share)
                self.assertTrue((staged / EXAMPLES[0]).is_file())

            with patch.dict(os.environ, {"PENCILTEST_EXAMPLE_DIR": ""}):
                stage_examples(share)
                self.assertEqual({p.name for p in staged.iterdir()}, {"preview.gif", "index.txt"})
                self.assertEqual((staged / "index.txt").read_text(), "")

    def test_missing_directory_and_self_copy_fail_safely(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            share = root / "stage"
            with patch.dict(os.environ, {"PENCILTEST_EXAMPLE_DIR": str(root / "missing")}):
                with self.assertRaisesRegex(ValueError, "Incomplete"):
                    stage_examples(share)
                self.assertFalse(share.exists())
            with patch.dict(os.environ, {"PENCILTEST_EXAMPLE_DIR": str(share / "examples")}):
                with self.assertRaisesRegex(ValueError, "separate"):
                    stage_examples(share)


if __name__ == "__main__":
    unittest.main()
