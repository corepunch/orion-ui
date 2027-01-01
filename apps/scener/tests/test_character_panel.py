#!/usr/bin/env python3
"""Run the Scener character panel's transient model preview against private fixture copies.

    python3 apps/scener/tests/test_character_panel.py /path/to/basemesh
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


BASEMESH = Path(sys.argv[1]).resolve()
CHARACTERS = BASEMESH / "characters"
BODY = Path(os.environ.get("SCENER_BASE_BODY", "build/characters/base.bin")).resolve()
TEST_BIN = Path(os.environ.get("SCENER_TEST_BIN", "build/bin/test_scener_input_test")).resolve()


def point_pair(spec):
    for pair in spec.get("body", {}).get("points", {}).get("front", {}).values():
        if isinstance(pair, list) and len(pair) == 2 and all(isinstance(value, (int, float)) for value in pair):
            return pair
    raise ValueError("character has no two dimensional front specification point")


def write_fixture(directory, name, spec):
    directory.mkdir()
    (directory / f"{name}.json").write_text(json.dumps(spec, indent=2) + "\n")
    shutil.copyfile(CHARACTERS / f"{name}.jpg", directory / f"{name}.jpg")


def main():
    if not BODY.is_file():
        raise SystemExit(f"missing generated body file: {BODY}; run the character base preparation first")
    if not TEST_BIN.is_file():
        raise SystemExit(f"missing {TEST_BIN}; build the Scener input test target first")

    name = next((path.stem for path in sorted(CHARACTERS.glob("*.json")) if (CHARACTERS / f"{path.stem}.jpg").is_file()), None)
    if not name:
        raise SystemExit(f"no character JSON and drawing pair under {CHARACTERS}")
    source = json.loads((CHARACTERS / f"{name}.json").read_text())
    point_x, point_y = point_pair(source)
    with tempfile.TemporaryDirectory(prefix="scener-character-panel-") as temporary:
        root = Path(temporary)
        base, draft, draft2, invalid = (root / part for part in ("base", "draft", "draft2", "invalid"))
        write_fixture(base, name, source)

        first = json.loads(json.dumps(source))
        first_pair = point_pair(first)
        first_pair[0] += 12 if first_pair[0] <= 1500 else -12
        write_fixture(draft, name, first)

        second = json.loads(json.dumps(source))
        second_pair = point_pair(second)
        second_pair[0] += 14 if second_pair[0] <= 1520 else -14
        write_fixture(draft2, name, second)

        rejected = json.loads(json.dumps(source))
        point_pair(rejected)[0] = -1
        write_fixture(invalid, name, rejected)

        env = dict(os.environ)
        env.update({
            "SCENER_CHARACTER_TEST_NAME": name,
            "SCENER_CHARACTER_TEST_BASE": str(base),
            "SCENER_CHARACTER_TEST_DRAFT": str(draft),
            "SCENER_CHARACTER_TEST_DRAFT2": str(draft2),
            "SCENER_CHARACTER_TEST_INVALID": str(invalid),
            "SCENER_CHARACTER_TEST_BODY": str(BODY),
            "SCENER_CHARACTER_TEST_POINT_X": str(point_x),
            "SCENER_CHARACTER_TEST_POINT_Y": str(point_y),
            "SCENER_MODEL_PATH": os.environ.get("SCENER_MODEL_BUILD", str(Path("build/models").resolve())),
            "SCENER_PANEL_PATH": os.environ.get("SCENER_PANEL_BUILD", str(Path("build/panels").resolve())),
        })
        result = subprocess.run([str(TEST_BIN)], env=env, text=True, capture_output=True)
        if result.returncode:
            sys.stderr.write(result.stdout)
            sys.stderr.write(result.stderr)
            raise SystemExit(result.returncode)
        for line in result.stdout.splitlines():
            if "character editor preview" in line or "Test Results" in line or "Total:" in line or "Passed:" in line or "Failed:" in line:
                print(line)


if __name__ == "__main__":
    main()
