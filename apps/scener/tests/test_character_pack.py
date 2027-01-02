"""Offline regression checks for the compiled Asset Browser worker."""
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
import zipfile

from character_spec_xml import write_spec
MODULE = Path(__file__).parents[1] / "tools/character/pack.py"
spec = importlib.util.spec_from_file_location("character_pack", MODULE)
pack = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pack)


class CharacterPackTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.library = self.root / "Asset Library"
        self.archive = self.root / "test.scenerpack"

    def worker(self, *args, success=True):
        result = subprocess.run([pack.WORKER, *args], text=True, capture_output=True,
                                env=dict(PATH="/nonexistent", HOME=str(self.root),
                                         SCENER_PACK_INBOX=str(self.root),
                                         SCENER_ASSET_ROOT=str(self.library)))
        self.assertEqual(result.returncode == 0, success, result.stderr)
        return result

    def build(self):
        folder = self.root / "characters"
        folder.mkdir()
        (self.root / pack.BASE).parent.mkdir(parents=True)
        (self.root / pack.BASE).write_bytes(b"body")
        (folder / "NewGuy.jpg").write_bytes(b"jpg")
        write_spec(folder / "NewGuy.xml", {
            "name": "NewGuy", "drawingSHA256": hashlib.sha256(b"jpg").hexdigest()
        })
        pack.build(self.root, "other-pack", 2, self.archive)

    def test_available_offline(self):
        rows = self.worker("catalog").stdout.splitlines()
        self.assertEqual(len(rows), 22)
        self.assertEqual(rows[0], "pack:harbor-district/1\tAdrian\t0\t")

    def test_install_and_discover_without_overwriting(self):
        self.build()
        self.worker("install", self.archive)
        drawing = self.library / "other-pack/2/characters/NewGuy.jpg"
        self.assertIn(f"pack:other-pack/2\tNewGuy\t1\t{drawing.resolve()}", self.worker("catalog").stdout)
        drawing.write_bytes(b"edit")
        self.worker("install", self.archive, success=False)
        self.assertEqual(drawing.read_bytes(), b"edit")

    def test_invalid_installed_manifest(self):
        folder = self.library / "broken/1"
        folder.mkdir(parents=True)
        (folder / "manifest.json").write_text(json.dumps({
            "id": "broken", "version": 1, "characters": ["Good", "Bad\tName"]
        }))
        result = self.worker("catalog")
        self.assertIn("Skipping", result.stderr)
        self.assertNotIn("pack:broken", result.stdout)

    def test_inbox_and_download_digest(self):
        (self.root / "harbor-district-1.scenerpack").write_bytes(b"bad")
        result = self.worker("fetch", "pack:harbor-district/1", success=False)
        self.assertIn("SHA-256 mismatch", result.stderr)
        self.assertFalse(self.library.exists())

    def test_corruption_and_path_traversal_leave_no_install(self):
        self.build()
        with zipfile.ZipFile(self.archive) as z:
            files = {name: z.read(name) for name in z.namelist()}
        for name, data in [("characters/NewGuy.jpg", b"changed"), ("../escape", b"bad")]:
            with zipfile.ZipFile(self.archive, "w") as z:
                for key, value in dict(files, **{name: data}).items():
                    z.writestr(key, value)
            self.worker("install", self.archive, success=False)
            self.assertFalse(any((self.library / "other-pack").iterdir()))


if __name__ == "__main__":
    unittest.main()
