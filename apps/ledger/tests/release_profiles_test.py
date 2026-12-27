#!/usr/bin/env python3
"""Offline checks for public release profile staging."""

from __future__ import annotations

import json
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import release_profiles

SOURCE = Path(__file__).resolve().parents[1] / "share" / "configurations"
PUBLIC = {f"{country}-2026" for country in release_profiles.RELEASE_COUNTRIES}


class ReleaseProfilesTest(unittest.TestCase):
    def stage(self, base: Path, layout: str) -> tuple[Path, Path]:
        root = base / ("orion-bundle.test" if layout == "bundle" else "orion-package.test")
        config_rel = (Path("root/orion/share/ledger/configurations") if layout == "bundle"
                      else Path("opt/orion/share/ledger/configurations"))
        staged = root / config_rel
        staged.parent.mkdir(parents=True)
        shutil.copytree(SOURCE, staged)
        future = staged / "future-2028"
        future.mkdir()
        (future / "unknown.txt").write_text("future", encoding="utf-8")
        return root, staged

    def test_filters_both_release_layouts_and_preserves_source(self) -> None:
        for layout in ("bundle", "package"):
            with self.subTest(layout=layout), tempfile.TemporaryDirectory() as temporary:
                root, staged = self.stage(Path(temporary), layout)
                release_profiles.filter_stage(root, layout, SOURCE)
                catalog = release_profiles.ET.parse(staged / "index.xml").getroot()
                rows = catalog.find("configurations").findall("configuration")
                self.assertEqual({row.get("code") for row in rows}, PUBLIC)
                self.assertEqual({row.get("id") for row in rows}, {"4", "5", "6", "8"})
                self.assertEqual({p.name for p in staged.iterdir() if p.is_dir()}, PUBLIC)
                self.assertTrue((SOURCE / "ru-2026").is_dir())
                self.assertTrue((SOURCE / "nz-2026").is_dir())
                self.assertTrue((root / ".filtered-profiles/nz-2026").is_dir())
                self.assertEqual(len(catalog.find("languages").findall("language")), 4)

    def test_r1_client_has_only_public_routes_and_four_countries(self) -> None:
        for layout in ("bundle", "package"):
            with self.subTest(layout=layout), tempfile.TemporaryDirectory() as temporary:
                root, staged = self.stage(Path(temporary), layout)
                config = staged.parent / "appwrite-v5.json"
                config.write_text("{}", encoding="utf-8")
                release_profiles.filter_stage(root, layout, SOURCE, r1=True)
                self.assertEqual({p.name for p in staged.iterdir() if p.is_dir()}, PUBLIC)
                self.assertEqual(json.loads(config.read_text(encoding="utf-8")), {
                    "project_id": "6b2eb951002b271cdaaa", "function_id": "ledger-v5",
                    "enabled": True, "signup": True, "public_demo": True,
                    "demo_function_id": "ledger-demo", "reviewed_example": "de-2026",
                    "reviewed_example_name": "Musterfirma GmbH (DEMO)",
                    "account_export_preview": False, "deletion_policy": "synthetic-r1",
                })

    def test_incomplete_profile_blocks_filter_without_discarding_unknown(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root, staged = self.stage(Path(temporary), "bundle")
            (staged / "ie-2026" / "rules.lua").unlink()
            with self.assertRaises(release_profiles.ReleaseProfileError):
                release_profiles.filter_stage(root, "bundle", SOURCE)
            self.assertTrue((staged / "future-2028").is_dir())

    def test_symlink_in_public_profile_blocks_filter(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root, staged = self.stage(Path(temporary), "package")
            (staged / "de-2026" / "linked.lua").symlink_to("rules.lua")
            with self.assertRaises(release_profiles.ReleaseProfileError):
                release_profiles.filter_stage(root, "package", SOURCE)

    def test_unexpected_stage_name_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root, _ = self.stage(Path(temporary), "bundle")
            with self.assertRaises(release_profiles.ReleaseProfileError):
                release_profiles.filter_stage(root, "package", SOURCE)


if __name__ == "__main__":
    unittest.main()
