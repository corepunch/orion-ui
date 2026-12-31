#!/usr/bin/env python3
"""Stage and verify the externally published Comics book, never authoring art."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import tempfile

ROOT = Path(__file__).resolve().parents[1]
NAME = "the-boat-in-the-fog.cbz"


def verify_book(path, root=ROOT):
    info = json.loads((root / "apps/comics/art/fog-comic/source-manifest.json").read_text())["published_book"]
    if info["name"] != NAME or not path.is_file():
        raise ValueError(f"Missing published Comics book: {path}")
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
    if path.stat().st_size != info["bytes"] or digest.hexdigest() != info["sha256"]:
        raise ValueError(f"Published Comics book does not match source-manifest.json: {path}")
    return path


def configured_book(required=False, root=ROOT):
    configured = os.environ.get("COMICS_BOOK_DIR")
    if not configured:
        if required:
            raise ValueError("Set COMICS_BOOK_DIR to the published book archive before packaging Comics")
        return None
    return verify_book(Path(configured).expanduser().resolve() / NAME, root)


def stage_book(app_share, required=False, root=ROOT):
    """Use only the pinned external book. Unconfigured dev builds have no book."""
    app_share = Path(app_share)
    destination = app_share / "books"
    if destination.is_symlink():
        raise ValueError(f"Refusing symlinked Comics book staging directory: {destination}")
    source = configured_book(required, root)
    target = destination / NAME
    if source and source.resolve() == target.resolve():
        raise ValueError("COMICS_BOOK_DIR must be separate from staged books")
    if target.is_symlink():
        raise ValueError(f"Refusing symlinked staged Comics book: {target}")
    if not source:
        target.unlink(missing_ok=True)
        return
    destination.mkdir(parents=True, exist_ok=True)
    fd, temporary = tempfile.mkstemp(prefix=NAME + ".", dir=destination)
    os.close(fd)
    try:
        # Copy bytes only, not resource xattrs or source filesystem metadata.
        shutil.copyfile(source, temporary)
        verify_book(Path(temporary), root)
        os.chmod(temporary, 0o644)
        os.replace(temporary, target)
    finally:
        Path(temporary).unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Require the configured release book")
    parser.add_argument("--required", action="store_true", help="Fail instead of staging an empty developer shelf")
    parser.add_argument("app_share", type=Path, nargs="?")
    args = parser.parse_args()
    try:
        if args.check:
            print(configured_book(required=True))
        elif args.app_share:
            stage_book(args.app_share, required=args.required)
        else:
            parser.error("Specify app_share or --check")
    except (OSError, ValueError, KeyError) as error:
        raise SystemExit(str(error))


if __name__ == "__main__":
    main()
