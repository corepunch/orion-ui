#!/usr/bin/env python3
"""Validate and restrict configuration resources in a temporary release stage."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import stat
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

# Catalog IDs are persistent. Filtering a release must never renumber Malta.
PROFILE_IDS = {"de-2026": 4, "gb-2026": 5, "ie-2026": 6, "nz-2026": 7, "mt-2026": 8}
RELEASE_COUNTRIES = ("de", "gb", "ie", "mt")
RELEASE_LAYOUTS = {
    "bundle": ("orion-bundle.", "root/orion/share/ledger/configurations"),
    "package": ("orion-package.", "opt/orion/share/ledger/configurations"),
    "cloud-client": ("orion-cloud-client.", "share/ledger/configurations"),
}


class ReleaseProfileError(Exception):
    pass


def _regular_tree(root: Path) -> dict[str, tuple[int, str]]:
    """Return a digest inventory, rejecting links and non-regular entries."""
    if not root.is_dir() or root.is_symlink():
        raise ReleaseProfileError(f"not a regular directory: {root}")
    result: dict[str, tuple[int, str]] = {}
    stack = [(root, "")]
    while stack:
        directory, prefix = stack.pop()
        with os.scandir(directory) as entries:
            for entry in entries:
                path = Path(entry.path)
                rel = f"{prefix}/{entry.name}" if prefix else entry.name
                mode = entry.stat(follow_symlinks=False).st_mode
                if stat.S_ISDIR(mode):
                    stack.append((path, rel))
                elif stat.S_ISREG(mode):
                    digest = hashlib.sha256()
                    with path.open("rb") as stream:
                        for block in iter(lambda: stream.read(1024 * 1024), b""):
                            digest.update(block)
                    result[rel] = (entry.stat(follow_symlinks=False).st_size, digest.hexdigest())
                else:
                    raise ReleaseProfileError(f"unsupported entry in configuration: {path}")
    return result


def _read_catalog(path: Path) -> tuple[ET.ElementTree, ET.Element, ET.Element, dict[str, ET.Element]]:
    if path.is_symlink() or not path.is_file():
        raise ReleaseProfileError(f"missing regular catalog: {path}")
    try:
        tree = ET.parse(path)
    except (ET.ParseError, OSError) as exc:
        raise ReleaseProfileError(f"invalid catalog {path}: {exc}") from exc
    root = tree.getroot()
    if len(root.findall("configurations")) != 1:
        raise ReleaseProfileError(f"catalog must contain exactly one configurations element: {path}")
    configs = root.find("configurations")
    languages = root.find("languages")
    if root.tag != "catalog" or configs is None or languages is None:
        raise ReleaseProfileError(f"unexpected catalog structure: {path}")
    found: dict[str, ET.Element] = {}
    ids: set[str] = set()
    for node in configs.findall("configuration"):
        code, ident = node.get("code"), node.get("id")
        if not code or not ident or code in found or ident in ids:
            raise ReleaseProfileError(f"missing or duplicate configuration code/id in {path}")
        found[code] = node
        ids.add(ident)
    language_ids = [node.get("id") for node in languages.findall("language")]
    language_codes = [node.get("code") for node in languages.findall("language")]
    if (not language_ids or any(not item for item in language_ids + language_codes)
            or len(set(language_ids)) != len(language_ids)
            or len(set(language_codes)) != len(language_codes)):
        raise ReleaseProfileError(f"missing or duplicate language id/code in {path}")
    return tree, configs, languages, found


def cloud_route(project_id: str, function_id: str, *, login: bool, signup: bool,
                demo_function_id: str | None, deletion_policy: str | None) -> dict:
    """Only public routing information belongs in the client."""
    demo = demo_function_id is not None
    config = {
        "project_id": project_id,
        "function_id": function_id,
        "enabled": login,
        "signup": signup,
        "public_demo": demo,
        "demo_function_id": demo_function_id,
        "reviewed_example": "de-2026" if demo else None,
        "reviewed_example_name": "Musterfirma GmbH (DEMO)" if demo else None,
        "account_export_preview": False,
    }
    if deletion_policy:
        config["deletion_policy"] = deletion_policy
    return config


def r1_route() -> dict:
    return cloud_route("6b2eb951002b271cdaaa", "ledger-v5", login=True, signup=True,
                       demo_function_id="ledger-demo", deletion_policy="synthetic-r1")


def filter_stage(stage_root: Path, layout: str, source_configurations: Path, *, r1: bool = False) -> None:
    expected_stage, relative = RELEASE_LAYOUTS[layout]
    if not stage_root.is_dir() or stage_root.is_symlink() or not stage_root.name.startswith(expected_stage):
        raise ReleaseProfileError(f"unexpected temporary stage root: {stage_root}")
    staged = stage_root / relative
    source = source_configurations
    if source.is_symlink() or staged.is_symlink() or os.path.samefile(source, staged):
        raise ReleaseProfileError("source and staged configuration directories must be distinct regular directories")
    cursor = staged.parent
    while cursor != stage_root:
        if cursor.is_symlink():
            raise ReleaseProfileError(f"symlink in staged configuration path: {cursor}")
        cursor = cursor.parent
    if (source / "index.xml").is_symlink() or (staged / "index.xml").is_symlink():
        raise ReleaseProfileError("configuration catalog must not be a symlink")
    if (source / "index.xml").read_bytes() != (staged / "index.xml").read_bytes():
        raise ReleaseProfileError("staged catalog differs from source catalog")
    if os.path.samefile(source / "index.xml", staged / "index.xml"):
        raise ReleaseProfileError("source and staged catalogs must not be hard links")
    _, source_nodes, source_languages, source_catalog = _read_catalog(source / "index.xml")
    tree, staged_nodes, staged_languages, staged_catalog = _read_catalog(staged / "index.xml")
    public_codes = [f"{country}-2026" for country in RELEASE_COUNTRIES]
    if set(source_catalog) != set(PROFILE_IDS) | {"ru-2026"}:
        raise ReleaseProfileError("source catalog profile set changed; review release allowlist")
    if not set(public_codes).issubset(staged_catalog):
        raise ReleaseProfileError("staged catalog is missing a release profile")
    for code in public_codes:
        if source_catalog[code].attrib != staged_catalog[code].attrib:
            raise ReleaseProfileError(f"staged catalog entry changed: {code}")
        if int(staged_catalog[code].get("id", "0")) != PROFILE_IDS[code]:
            raise ReleaseProfileError(f"unexpected stable profile id: {code}")
        if _regular_tree(source / code) != _regular_tree(staged / code):
            raise ReleaseProfileError(f"staged profile is incomplete or changed: {code}")
    for child in list(staged.iterdir()):
        if child.name == "index.xml" or child.name in public_codes:
            continue
        if child.is_dir() and child.is_symlink():
            raise ReleaseProfileError(f"unexpected symlink in configuration stage: {child}")
        quarantine = stage_root / ".filtered-profiles"
        if quarantine.is_symlink():
            raise ReleaseProfileError("filtered-profile quarantine must not be a symlink")
        quarantine.mkdir(exist_ok=True)
        if not quarantine.is_dir():
            raise ReleaseProfileError("filtered-profile quarantine is not a directory")
        destination = quarantine / child.name
        if destination.exists() or destination.is_symlink():
            raise ReleaseProfileError(f"duplicate filtered profile: {child.name}")
        os.replace(child, destination)
    for node in list(staged_nodes):
        if node.tag == "configuration" and node.get("code") not in public_codes:
            staged_nodes.remove(node)
    temporary_catalog = staged / ".index.xml.tmp"
    tree.write(temporary_catalog, encoding="utf-8", xml_declaration=True)
    os.replace(temporary_catalog, staged / "index.xml")
    _, _, _, final_catalog = _read_catalog(staged / "index.xml")
    if set(final_catalog) != set(public_codes):
        raise ReleaseProfileError("filtered catalog contains unexpected profiles")
    if {p.name for p in staged.iterdir() if p.is_dir()} != set(public_codes):
        raise ReleaseProfileError("filtered stage contains unexpected profile directories")
    if r1:
        # This file is public routing metadata. Never copy an operator env file.
        config = staged.parent / "appwrite-v5.json"
        if config.is_symlink() or not config.is_file() or config.stat().st_nlink != 1:
            raise ReleaseProfileError("expected an independent staged client configuration")
        route = r1_route()
        config.write_text(json.dumps(route, separators=(",", ":")) + "\n", encoding="utf-8")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    stage = sub.add_parser("stage", help="validate and filter a temporary install stage")
    stage.add_argument("--stage-root", required=True, type=Path)
    stage.add_argument("--layout", required=True, choices=RELEASE_LAYOUTS)
    stage.add_argument("--source-configurations", required=True, type=Path)
    stage.add_argument("--r1", action="store_true", help="Enable the live R1 test service in this stage")
    args = parser.parse_args(argv)
    try:
        filter_stage(args.stage_root, args.layout, args.source_configurations, r1=args.r1)
    except (ReleaseProfileError, OSError, ValueError) as exc:
        print(f"release profile filtering failed: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
