#!/usr/bin/env python3
"""Independent golden for the hand raster called by the native base builder."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile


UI = Path(__file__).resolve().parents[3]


def main() -> int:
	source = UI / "apps/scener/tests/character/hand_relief_golden.c"
	with tempfile.TemporaryDirectory(prefix="scener-character-golden-") as temporary:
		executable = Path(temporary) / "hand-relief-golden"
		command = [*shlex.split(os.environ.get("CC", "cc")), "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(UI), str(source), "-lm", "-o", str(executable)]
		subprocess.run(command, cwd=UI, check=True)
		subprocess.run([str(executable)], check=True)
	return 0


if __name__ == "__main__":
	raise SystemExit(main())
