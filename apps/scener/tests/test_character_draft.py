#!/usr/bin/env python3
"""Compare native draft fill/accept with basemesh on a disposable character copy."""
import argparse
import json
import pathlib
import shutil
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--characters", type=pathlib.Path, required=True)
    parser.add_argument("--binary", type=pathlib.Path, required=True)
    args = parser.parse_args()
    source = args.characters.resolve()
    binary = args.binary.resolve()
    import sys
    sys.path.insert(0, str(source.parent))
    from tools.characters import draft as python_draft, points, specs
    item = next((p for p in sorted(source.glob("*.json")) if (source / (p.stem + ".jpg")).is_file()), None)
    if item is None:
        raise SystemExit("no character fixture is available")
    name = item.stem
    original = json.loads(item.read_text())
    with tempfile.TemporaryDirectory(prefix="scener-character-draft-") as temporary:
        folder = pathlib.Path(temporary)
        draft = json.loads(json.dumps(original))
        draft["drawingSHA256"] = None
        draft["order"] = None
        draft["body"].pop("points", None)
        (folder / (name + ".json")).write_text(json.dumps(draft) + "\n")
        shutil.copyfile(source / (name + ".jpg"), folder / (name + ".jpg"))

        specs.FOLDER = folder
        expected = json.loads((folder / (name + ".json")).read_text())
        points.fill(expected)
        result = subprocess.run([str(binary), "--characters", str(folder), "fill", name], capture_output=True, text=True)
        if result.returncode:
            raise AssertionError(result.stderr or result.stdout)
        actual = json.loads((folder / (name + ".json")).read_text())
        for view, entries in expected["body"]["points"].items():
            for key, xy in entries.items():
                got = actual["body"]["points"][view][key]
                if got != xy:
                    raise AssertionError(f"{view}.{key}: native {got}, Python {xy}")

        result = subprocess.run([str(binary), "--characters", str(folder), "accept", name], capture_output=True, text=True)
        if result.returncode:
            raise AssertionError(result.stderr or result.stdout)
        accepted = json.loads((folder / (name + ".json")).read_text())
        expected["drawingSHA256"] = specs.digest(folder / (name + ".jpg"))
        expected["order"] = 0
        if accepted != expected:
            differing = [key for key in expected if accepted.get(key) != expected[key]]
            details = {key: (accepted.get(key), expected[key]) for key in differing}
            raise AssertionError(f"native accepted JSON differs from Python's accepted specification at {details}")
        print(f"character draft native/Python parity: {name}, {sum(map(len, expected['body']['points'].values()))} points")

    all_specs = sorted(source.glob("*.json"))
    with tempfile.TemporaryDirectory(prefix="scener-native-new-") as native_tmp, tempfile.TemporaryDirectory(prefix="scener-python-new-") as python_tmp:
        native_folder, python_folder = pathlib.Path(native_tmp), pathlib.Path(python_tmp)
        for root in (native_folder, python_folder):
            for path in all_specs:
                art = source / (path.stem + ".jpg")
                if art.is_file():
                    shutil.copyfile(path, root / path.name)
                    shutil.copyfile(art, root / art.name)
        new_name = name + "DraftFixture"
        result = subprocess.run([str(binary), "--characters", str(native_folder), "new", new_name,
                                 str(source / (name + ".jpg")), "--height", str(original["measurements"]["height"]), "--like", name],
                                capture_output=True, text=True)
        if result.returncode:
            raise AssertionError(result.stderr or result.stdout)
        automatic_proof = native_folder / "proofs" / new_name
        if len(list(automatic_proof.glob("*.png"))) != 6:
            raise AssertionError("native new did not generate its proof pages")
        specs.FOLDER = python_folder
        python_draft.new(new_name, source / (name + ".jpg"), original["measurements"]["height"], name)
        native = json.loads((native_folder / (new_name + ".json")).read_text())
        python = json.loads((python_folder / (new_name + ".json")).read_text())
        draft_path = native_folder / (new_name + ".json")
        original_draft_bytes = draft_path.read_bytes()
        malformed = json.loads(original_draft_bytes)
        malformed["body"]["points"]["front"].pop("neck")
        draft_path.write_text(json.dumps(malformed) + "\n")
        partial_bytes = draft_path.read_bytes()
        result = subprocess.run([str(binary), "--characters", str(native_folder), "accept", new_name], capture_output=True, text=True)
        if result.returncode == 0 or draft_path.read_bytes() != partial_bytes:
            raise AssertionError("native accept must reject and preserve a malformed draft")
        draft_path.write_bytes(original_draft_bytes)
        for section in ("head", "body", "garment", "measurements", "props", "paint"):
            if native[section] != python[section]:
                raise AssertionError(f"native/Python new differs in {section}")
        proof_dir = native_folder / "proof"
        result = subprocess.run([str(binary), "--characters", str(native_folder), "proof", new_name, "--out", str(proof_dir)],
                                capture_output=True, text=True)
        if result.returncode:
            raise AssertionError(result.stderr or result.stdout)
        pages = list(proof_dir.glob("*.png"))
        if len(pages) != 6 or not (proof_dir / "Points.tsv").is_file():
            raise AssertionError("native proof did not create six PNG pages and a point legend")
        proof_rows = (proof_dir / "Points.tsv").read_text().splitlines()
        if not any(row.startswith("bar\t") for row in proof_rows):
            raise AssertionError("native proof omitted measurement bars")
        print(f"character draft new median/point parity: {name}; proof pages: {len(pages)}")

    specs.FOLDER = source
    candidates = specs.names()
    observed = set()
    with tempfile.TemporaryDirectory(prefix="scener-suggest-native-") as native_tmp, tempfile.TemporaryDirectory(prefix="scener-suggest-python-") as python_tmp:
        native_folder, python_folder = pathlib.Path(native_tmp), pathlib.Path(python_tmp)
        for candidate in candidates:
            source_spec = json.loads((source / (candidate + ".json")).read_text())
            for root in (native_folder, python_folder):
                draft = json.loads(json.dumps(source_spec))
                draft["order"] = None
                draft["drawingSHA256"] = None
                draft["body"].pop("points", None)
                draft["paint"] = {}
                (root / (candidate + ".json")).write_text(json.dumps(draft) + "\n")
                shutil.copyfile(source / (candidate + ".jpg"), root / (candidate + ".jpg"))
            specs.FOLDER = python_folder
            python_draft.fill(candidate)
            result = subprocess.run([str(binary), "--characters", str(native_folder), "fill", candidate], capture_output=True, text=True)
            if result.returncode:
                raise AssertionError(result.stderr or result.stdout)
            native = json.loads((native_folder / (candidate + ".json")).read_text())
            python = json.loads((python_folder / (candidate + ".json")).read_text())
            if native["paint"] != python["paint"] or native["body"]["points"] != python["body"]["points"]:
                raise AssertionError(f"native/Python fill or paint suggestions differ for {candidate}")
            for feature in ("edges", "stripe", "bands"):
                if python["paint"].get(feature):
                    observed.add(feature)
    if observed != {"edges", "stripe", "bands"}:
        raise AssertionError(f"fixture cohort lacks nonempty suggestion feature coverage: {sorted(observed)}")
    print(f"character fill/suggestion parity: all {len(candidates)} published fixtures; edges, stripe and bands included")


if __name__ == "__main__":
    main()
