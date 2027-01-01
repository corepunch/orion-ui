#!/usr/bin/env python3
"""Run retired Python character tests from a pinned, disposable Basemesh tree.

Usage: python3 run_character_reference.py --basemesh /path/to/basemesh SUITE [arguments]
The reference source is extracted from commit 8fd2709c8f583c8ab24c112a125a2cdd0be0eeb4.
All mutable test inputs and baseline outputs live in a TemporaryDirectory.
"""
from __future__ import annotations

import argparse
import os
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import sys
import tarfile
import tempfile


REFERENCE_COMMIT = "8fd2709c8f583c8ab24c112a125a2cdd0be0eeb4"
ARCHIVE_PATHS = ("tools/characters", "src", "config", "requirements.txt", "tests/test_characters.py", "textures/harbor")
UI = Path(__file__).resolve().parents[3]


def copy_tree(source: Path, destination: Path) -> None:
	"""Copy regular inputs only; never let test writes reach the user checkout."""
	destination.mkdir(parents=True, exist_ok=True)
	for item in source.iterdir():
		if item.is_symlink():
			raise RuntimeError(f"refusing symlink in test input tree: {item}")
		out = destination / item.name
		if item.is_dir():
			copy_tree(item, out)
		elif item.is_file():
			shutil.copy2(item, out)


def extract_reference(repository: Path, destination: Path) -> None:
	process = subprocess.Popen(
		["git", "-C", str(repository), "archive", "--format=tar", REFERENCE_COMMIT, *ARCHIVE_PATHS],
		stdout=subprocess.PIPE,
		stderr=subprocess.PIPE,
	)
	assert process.stdout is not None
	with tarfile.open(fileobj=process.stdout, mode="r|") as archive:
		for member in archive:
			name = PurePosixPath(member.name)
			if name.is_absolute() or ".." in name.parts or not (member.isdir() or member.isfile()):
				process.kill()
				raise RuntimeError(f"unsafe file in pinned reference archive: {member.name}")
			out = destination.joinpath(*name.parts)
			if member.isdir():
				out.mkdir(parents=True, exist_ok=True)
				continue
			out.parent.mkdir(parents=True, exist_ok=True)
			source = archive.extractfile(member)
			if source is None:
				raise RuntimeError(f"cannot read pinned reference file: {member.name}")
			with source, out.open("wb") as target:
				shutil.copyfileobj(source, target)
		if process.wait() != 0:
			error = process.stderr.read().decode("utf-8", "replace") if process.stderr else ""
			raise RuntimeError(f"git archive failed: {error}")


def run(command: list[str], cwd: Path, env: dict[str, str]) -> None:
	print("+", " ".join(command), flush=True)
	subprocess.run(command, cwd=cwd, env=env, check=True)


def main() -> int:
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("--basemesh", type=Path, default=Path.cwd(), help="read-only source checkout with the retained reference commit")
	parser.add_argument("suite", choices=("characters", "body", "measurements", "checks", "draft", "panel", "benchmark", "golden"))
	parser.add_argument("args", nargs=argparse.REMAINDER, help="arguments forwarded to the selected test")
	args = parser.parse_args()
	repository = args.basemesh.resolve()
	if not (repository / ".git").exists() and not (repository / ".git").is_file():
		parser.error(f"not a git checkout: {repository}")
	if args.suite == "golden":
		run([sys.executable, "-B", str(UI / "apps/scener/tests/test_character_native_golden.py"), *args.args], UI, dict(os.environ))
		return 0
	for source in (repository / "characters", repository / ".local/harbor-district/heads", repository / ".local/harbor-district/animations"):
		if not source.is_dir():
			parser.error(f"missing read-only reference input: {source}")

	with tempfile.TemporaryDirectory(prefix="scener-character-reference-") as temporary:
		root = Path(temporary)
		extract_reference(repository, root)
		copy_tree(repository / "characters", root / "characters")
		local_inputs = repository / ".local/harbor-district"
		for name in ("animations", "heads", "textures", "config", "launch", "models", "preview", "README.md", "rebuild.command"):
			source = local_inputs / name
			if source.is_dir():
				copy_tree(source, root / ".local/harbor-district" / name)
			elif source.is_file():
				destination = root / ".local/harbor-district" / name
				destination.parent.mkdir(parents=True, exist_ok=True)
				shutil.copy2(source, destination)
		(root / "build").mkdir(exist_ok=True)
		poses = repository / "build/harbor-district/male/poses.plist"
		if not poses.is_file():
			parser.error(f"missing retained generic pose input: {poses}; run the Basemesh native build first")
		pose_copy = root / "build/harbor-district/male/poses.plist"
		pose_copy.parent.mkdir(parents=True, exist_ok=True)
		shutil.copy2(poses, pose_copy)
		env = dict(os.environ)
		env["PYTHONDONTWRITEBYTECODE"] = "1"
		env["PYTHONPATH"] = str(root) + (os.pathsep + env["PYTHONPATH"] if env.get("PYTHONPATH") else "")
		env["BASEMESH_ROOT"] = str(root)
		env["CHARACTER_BASE"] = str(root / "build/characters/base.bin")
		env["BASEMESH_EXPORTS"] = str(root / "build/python-exports")

		# Rebuild the historical base in the disposable tree for every suite.
		run([sys.executable, "-B", "-m", "tools.characters", "base"], root, env)
		python = [sys.executable, "-B"]
		if args.suite == "characters":
			command = [*python, str(root / "tests/test_characters.py"), *args.args]
		elif args.suite == "body":
			body = str(UI / "apps/scener/tests/test_character_body.py")
			run([*python, body, "record"], root, env)
			command = [*python, body, *(args.args or ["all"])]
		elif args.suite == "measurements":
			command = [*python, str(UI / "apps/scener/tests/test_character_measurements.py"), *(args.args or ["all"])]
		elif args.suite == "checks":
			env["CHARACTER_CHECK_BIN"] = str(UI / "build/bin/character_check")
			command = [*python, str(UI / "apps/scener/tests/test_character_checks.py"), *args.args]
		elif args.suite == "draft":
			command = [*python, str(UI / "apps/scener/tests/test_character_draft.py"), "--characters", str(root / "characters"), "--binary",
			           str(UI / "build/bin/character_draft"), *args.args]
		elif args.suite == "panel":
			env["SCENER_BASE_BODY"] = str(root / "build/characters/base.bin")
			env["SCENER_TEST_BIN"] = str(UI / "build/bin/test_scener_input_test")
			env["SCENER_MODEL_BUILD"] = str(UI / "build/models")
			env["SCENER_PANEL_BUILD"] = str(UI / "build/panels")
			command = [*python, str(UI / "apps/scener/tests/test_character_panel.py"), str(root), *args.args]
		else:
			command = [*python, str(UI / "apps/scener/tests/benchmark_character.py"), *args.args]
		run(command, root, env)
	return 0


if __name__ == "__main__":
	raise SystemExit(main())
