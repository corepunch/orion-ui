"""Authoring tool for creating releases. Scener itself runs scener-pack."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import zipfile

BASE = "build/characters/base.bin"
WORKER = Path(__file__).resolve().parents[4] / "build/bin/scener-pack"


def unpack(archive, root):
    installed = subprocess.check_output(
        [WORKER, "install", archive], text=True,
        env=dict(os.environ, SCENER_ASSET_ROOT=str(root)))
    return Path(installed.strip())


def build(source, pack, version, output):
    names = sorted(p.stem for p in (source / "characters").glob("*.xml"))
    paths = [BASE] + [f"characters/{n}.{ext}" for n in names for ext in ("xml", "jpg")]
    hashes = {}
    manifest = dict(format=1, id=pack, version=version, characters=names, sha256=hashes)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        archive = Path(tmp) / "pack.zip"
        with zipfile.ZipFile(archive, "w") as z:
            for path in paths:
                data = (source / path).read_bytes()
                hashes[path] = hashlib.sha256(data).hexdigest()
                z.writestr(path, data, zipfile.ZIP_STORED if path.endswith(".jpg") else zipfile.ZIP_DEFLATED)
            z.writestr("manifest.json", json.dumps(manifest, indent=2))
        unpack(archive, Path(tmp) / "check")
        os.link(archive, output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["build"])
    parser.add_argument("source", type=Path)
    parser.add_argument("id")
    parser.add_argument("version", type=int)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        build(args.source, args.id, args.version, args.output)
    except (OSError, subprocess.CalledProcessError) as error:
        parser.error(str(error))
