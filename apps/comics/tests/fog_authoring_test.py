"""Authoring and shipped-book checks; external masters are needed only for rebuilds."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from zipfile import ZipFile

APP = Path(__file__).resolve().parents[1]
RECIPE = APP / "art/fog-comic"
BUILDER = APP / "tools/build_fog_cbz.py"
BOOK_NAME = "the-boat-in-the-fog.cbz"
BOOK_DIR = os.environ.get("COMICS_BOOK_DIR")
SHIPPED = Path(BOOK_DIR) / BOOK_NAME if BOOK_DIR else None
MANIFEST = json.loads((RECIPE / "source-manifest.json").read_text())


def run_builder(*args, archive=None):
    env = dict(os.environ)
    env.pop("COMICS_ARCHIVE_DIR", None)
    if archive is not None:
        env["COMICS_ARCHIVE_DIR"] = str(archive)
    return subprocess.run([sys.executable, str(BUILDER), *map(str, args)],
                          env=env, capture_output=True, text=True, timeout=180)


class FogAuthoringTests(unittest.TestCase):
    @unittest.skipUnless(BOOK_DIR, "published book pack not restored")
    def test_shipped_book_self_contained(self):
        # Runtime has the complete lettered book, story, and interactive art.
        self.assertEqual(hashlib.sha256(SHIPPED.read_bytes()).hexdigest(), MANIFEST["published_book"]["sha256"])
        with ZipFile(SHIPPED) as cbz:
            self.assertIsNone(cbz.testzip())
            self.assertEqual(len(cbz.namelist()), 43)
            self.assertEqual(cbz.read("orion/story.xml"), (RECIPE / "story.xml").read_bytes())
            self.assertEqual(sum(name.endswith(".jpg") for name in cbz.namelist()), 21)
            self.assertEqual(sum(name.startswith("orion/lineart/") for name in cbz.namelist()), 10)
            for asset in MANIFEST["assets"]:
                if asset["name"] == "preview-ink.png":
                    # The ink sheet is authoring-only; its processed panels are shipped.
                    continue
                data = cbz.read(f"orion/{Path(asset['name']).stem}.art")
                self.assertEqual(len(data), asset["bytes"])
                self.assertEqual(hashlib.sha256(data).hexdigest(), asset["sha256"])

    def test_missing_or_changed_pack_does_not_replace_output(self):
        with tempfile.TemporaryDirectory() as temp:
            directory = Path(temp)
            output = directory / "existing.cbz"
            output.write_bytes(b"existing artifact")
            result = run_builder("--output", output)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("--art-dir or COMICS_ARCHIVE_DIR", result.stderr)
            result = run_builder("--art-dir", directory, "--output", output)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("Missing authoring master", result.stderr)
            (directory / MANIFEST["assets"][0]["name"]).write_bytes(b"changed master")
            result = run_builder("--art-dir", directory, "--output", output)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("does not match source-manifest.json", result.stderr)
            self.assertEqual(output.read_bytes(), b"existing artifact")

    @unittest.skipUnless(os.environ.get("COMICS_ARCHIVE_DIR") and BOOK_DIR, "external masters or published book not restored")
    def test_external_rebuild_has_identical_members_and_is_deterministic(self):
        archive = Path(os.environ["COMICS_ARCHIVE_DIR"])
        with tempfile.TemporaryDirectory() as temp:
            first = Path(temp) / "first.cbz"
            second = Path(temp) / "second.cbz"
            for result in (run_builder("--art-dir", archive, "--output", first),
                           run_builder("--output", second, archive=archive)):
                self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(first.read_bytes(), second.read_bytes())
            with ZipFile(SHIPPED) as reference, ZipFile(first) as rebuilt:
                self.assertIsNone(rebuilt.testzip())
                self.assertEqual(rebuilt.namelist(), reference.namelist())
                for name in reference.namelist():
                    self.assertEqual(rebuilt.read(name), reference.read(name), name)


if __name__ == "__main__":
    unittest.main()
