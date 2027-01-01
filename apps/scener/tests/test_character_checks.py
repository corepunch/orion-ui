"""Bounded parity check for Scener's native character reports.

Run after building `build/bin/character_check` and `build/characters/base.bin`:
`python3 apps/scener/tests/test_character_checks.py`.
The Basemesh checkout is expected at ~/Desktop/basemesh; override with
BASEMESH_ROOT, CHARACTER_NAME, CHARACTER_CHECK_BIN, CHARACTER_BASE.
"""
import json
import os
from pathlib import Path
import subprocess
import tempfile
import argparse


ROOT = Path(__file__).resolve().parents[3]
BASEMESH = Path(os.environ.get("BASEMESH_ROOT", Path.home() / "Desktop/basemesh"))
NAME = os.environ.get("CHARACTER_NAME")
CHECKER = Path(os.environ.get("CHARACTER_CHECK_BIN", ROOT / "build/bin/character_check"))
BASE = Path(os.environ.get("CHARACTER_BASE", ROOT / "build/characters/base.bin"))
PYTHON_EXPORTS = Path(os.environ.get("BASEMESH_EXPORTS", BASEMESH / "models/characters/Turnarounds-05"))


def near(a, b, tolerance, label):
    if a is None or b is None:
        assert a is b, f"{label}: {a!r} != {b!r}"
    else:
        assert abs(a - b) <= tolerance, f"{label}: {a} != {b} (tol {tolerance})"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--all", action="store_true", help="compare every character listed by Basemesh specs")
    args = parser.parse_args()
    assert CHECKER.is_file(), f"missing checker: {CHECKER}"
    assert BASE.is_file(), f"missing base: {BASE}"
    assert BASEMESH.is_dir(), f"missing Basemesh checkout: {BASEMESH}"
    with tempfile.TemporaryDirectory(prefix="character-check-test-") as temp:
        temp = Path(temp)
        list_source = "import json; from tools.characters import specs; print(json.dumps(specs.names()))"
        names = json.loads(subprocess.check_output([
            "uv", "run", "--offline", "--no-project", "--python", "3.14",
            "--with-requirements", "requirements.txt", "python", "-B", "-c", list_source,
        ], cwd=BASEMESH, text=True))
        if not args.all:
            names = [NAME or names[0]]
        for index, name in enumerate(names):
            reference = temp / f"python-{index}"
            native = temp / f"native-{index}"
            python_folder = PYTHON_EXPORTS if (PYTHON_EXPORTS / name / f"{name}.glb").is_file() else reference
            if python_folder == reference:
                # Fallback for an unbuilt character. Existing fresh GLBs and
                # Metrics.json are reused directly when available.
                subprocess.run([
                    "uv", "run", "--offline", "--no-project", "--python", "3.14",
                    "--with-requirements", "requirements.txt", "python", "-B", "-c",
                    "import sys; from pathlib import Path; from tools.characters import export; export.export(Path(sys.argv[1]),[sys.argv[2]])",
                    str(reference), name,
                ], cwd=BASEMESH, check=True)
            outline_path = temp / f"outline-{index}.json"
            marks_path = temp / f"marks-{index}.json"
            outline_source = (
                "import json,sys; from pathlib import Path; from tools.characters import silhouettes,points,checks,render,specs; "
                "from tools.characters.sections import sections; "
                "p=Path(sys.argv[2]); x=silhouettes.review(Path(sys.argv[1]),sys.argv[3],p.with_suffix('.png')); "
                "p.write_text(json.dumps(x,allow_nan=False)+'\\n'); "
                "Path(sys.argv[4]).write_text(json.dumps(points.misplaced(sections(sys.argv[3])[0]),allow_nan=False)+'\\n'); "
                "_,scores=checks.compare(sys.argv[3],render.Model(Path(sys.argv[1])/sys.argv[3]/f'{sys.argv[3]}.glb')); "
                "Path(sys.argv[5]).write_text(json.dumps({f'{v} {part}':list(score) for (part,v),score in scores.items()},allow_nan=False)+'\\n'); "
                "spec=specs.load(sys.argv[3]); metrics=json.loads((Path(sys.argv[1])/sys.argv[3]/'Metrics.json').read_text()); "
                "p2=list(checks._shoulder(render.Model(Path(sys.argv[1])/sys.argv[3]/f'{sys.argv[3]}.glb'),metrics['chestLoop'],spec['measurements']['height'],sections(sys.argv[3])[1],spec['garment']['sleeve']['kind'])); "
                "Path(sys.argv[6]).write_text(json.dumps(p2)+'\\n')"
            )
            colour_path = temp / f"colour-{index}.json"
            shoulder_path = temp / f"shoulder-{index}.json"
            subprocess.run([
                "uv", "run", "--offline", "--no-project", "--python", "3.14",
                "--with-requirements", "requirements.txt", "python", "-B", "-c",
                outline_source, str(python_folder), str(outline_path), name, str(marks_path), str(colour_path), str(shoulder_path),
            ], cwd=BASEMESH, check=True)
            proc = subprocess.run([
                str(CHECKER), "--characters", str(BASEMESH / "characters"),
                "--body", str(BASE), "--out", str(native), name,
            ], text=True, capture_output=True)
            assert proc.returncode == 0, proc.stderr or proc.stdout
            py_points = json.loads((python_folder / name / "Metrics.json").read_text())["points"]
            c_points = json.loads((native / name / "Points.json").read_text())["points"]
            assert len(py_points) == len(c_points), (name, len(py_points), len(c_points))
            for expected, found in zip(py_points, c_points):
                assert (expected["view"], expected["point"]) == (found["view"], found["point"])
                for field in ("target", "model"):
                    for axis, (a, b) in enumerate(zip(expected[field], found[field])):
                        near(a, b, .0003, f"{name} {found['view']} {found['point']} {field}[{axis}]")
                near(expected["off"], found["off"], 1.0, f"{name} {found['view']} {found['point']} off")

            py_outline = json.loads(outline_path.read_text())
            c_outline = json.loads((native / name / "Outline.json").read_text())
            rows = 0
            for view in ("front", "side", "back"):
                for measure, shares in py_outline[view].items():
                    for share, expected in shares.items():
                        found = c_outline[view][measure][f"{float(share):.3f}"]
                        for field in ("drawn", "model", "difference"):
                            near(expected[field], found[field], 1.0, f"{name} {view} {measure} {share} {field}")
                        rows += 1
            review = json.loads((native / name / "Review.json").read_text())
            python_colour = json.loads(colour_path.read_text())
            max_colour_delta = 0.0
            for key, expected in python_colour.items():
                found = review["colourDifference"][key]
                # The review compares 8x8 cell averages of RGB values from a
                # uint8 atlas; one RGB level covers native/Python edge rounding.
                for label, a, b in (("mean", expected[0], found[0]), ("p95", expected[1], found[1])):
                    delta = abs(a - b)
                    max_colour_delta = max(max_colour_delta, delta)
                    near(a, b, 1.0, f"{name} {key} {label} colour")
            assert review["pointsChecked"] == len(py_points)
            implemented = review["implementedChecks"]
            shoulder = review["shoulderTopology"]
            python_shoulder = json.loads(shoulder_path.read_text())
            fold_errors = [problem for problem in python_shoulder if problem.startswith("the skin doubles back")]
            joined_errors = [problem for problem in python_shoulder if problem.startswith("no line of edges")]
            ring_errors = [problem for problem in python_shoulder if "rings cross" in problem]
            assert shoulder["folds"] == len(fold_errors), (name, shoulder, python_shoulder)
            assert shoulder["chestLineJoined"] == (not joined_errors), (name, shoulder, python_shoulder)
            expected_rings = {"front": 3, "back": 3}
            for problem in ring_errors:
                count, rest = problem.split(" rings cross the ", 1)
                expected_rings[rest.split()[0]] = int(count)
            assert (shoulder["frontRings"], shoulder["backRings"]) == (expected_rings["front"], expected_rings["back"])
            assert implemented["shoulderFolds"] == (not fold_errors)
            assert implemented["chestLineJoined"] == (not joined_errors)
            assert implemented["chestRings"] == (not ring_errors)
            assert review["coverageComplete"] and review["unimplemented"] == []
            metrics = review["outlineMeanMm"]
            silhouette_ok = all(value is None or value <= limit for value, limit in (
                (metrics["frontWidth"], 35), (metrics["frontTotal"], 40),
                (metrics["frontGap"], 26), (metrics["sideDepth"], 35), (metrics["legs"], 22),
            )) and review["peaksMm"]["shoulder"] <= 18 and review["peaksMm"]["hips"] <= 18
            assert implemented["points"] == (review["pointMaxMm"] <= 40)
            assert implemented["silhouette"] == silhouette_ok
            assert implemented["triangleBudget"] == (review["triangles"] <= 1500)
            geometry = review["geometry"]
            assert implemented["animationIntegrity"] == geometry["clipsValid"]
            assert implemented["skinWeights"] == (geometry["badWeights"] == 0)
            assert implemented["uvIntegrity"] == (geometry["badUV"] == 0 and geometry["degenerateUV"] == 0)
            assert implemented["walkGeometry"] == (geometry["collapsedWalkTriangles"] == 0 and geometry["collapsedWalkNormals"] == 0)
            marks = json.loads(marks_path.read_text())
            for key in ("elbow", "wrist", "armpit"):
                near(marks.get(key), review["markOffsetsMm"][key], .1, f"{name} mark {key}")
            assert implemented["marks"] == all(value is None or value <= 20 for value in review["markOffsetsMm"].values())
            reference_metrics = json.loads((python_folder / name / "Metrics.json").read_text())
            proportions = review["proportions"]
            stretch = review["texelStretch"]
            assert review["triangles"] == reference_metrics["triangles"]
            assert geometry["maxInfluences"] == reference_metrics["maxInfluences"]
            assert geometry["walkFrames"] == reference_metrics["walkFrames"]
            near(reference_metrics["maxGapMM"], geometry["maxSeamGapMm"], .001, f"{name} maxGapMM")
            stretch_ok = True
            for panel, values in reference_metrics["panels"].items():
                for field in ("bindWorst", "walkWorst"):
                    near(values[field], stretch[panel][field], .051, f"{name} {panel} {field}")
                bind_limit, walk_limit = (26, 14) if panel == "torso" else (18, 18) if panel == "head" else (7, 8)
                stretch_ok &= stretch[panel]["bindWorst"] <= bind_limit and stretch[panel]["walkWorst"] <= walk_limit
            assert implemented["textureStretch"] == stretch_ok
            for key, value in reference_metrics["chestLoop"].items():
                near(value, proportions["chestLoop"][key], .0001, f"{name} chestLoop {key}")
            for key, measure, size in (("handShare", "hand", .223), ("footShare", "foot", .324)):
                expected = reference_metrics["turnaround"]["build"][measure] * size / reference_metrics["heightMetres"]
                near(expected, proportions[key], .0001, f"{name} {key}")
            assert implemented["headSize"] == (proportions["headRatioError"] <= .05)
            assert implemented["handProportion"] == (.095 <= proportions["handShare"] <= .13)
            assert implemented["footProportion"] == (.145 <= proportions["footShare"] <= .185)
            assert implemented["chestLoop"] == (proportions["chestLoop"]["arm"] - proportions["chestLoop"]["middle"] >= .015 and
                                                proportions["chestLoop"]["arm"] - proportions["chestLoop"]["back"] >= .015 and
                                                proportions["chestLoop"]["armpit"] <= proportions["chestLoop"]["arm"])
            colour_ok = all(mean <= (6.5 if key.endswith("heads") else 11) and high <= (20 if key.endswith("heads") else 35)
                            for key, (mean, high) in review["colourDifference"].items())
            assert implemented["colourLikeness"] == colour_ok
            for file in ("Outline.png", "Closeup.png", "Walk.png", "Review.png"):
                assert (native / name / file).stat().st_size > 1000, file
            print(f"{name}: {len(py_points)} points, {rows} outline cells, four pages; max colour delta {max_colour_delta:.3f}")
        # Failure cases: bad character paths and absent input data are rejected.
        bad_name = subprocess.run([
            str(CHECKER), "--characters", str(BASEMESH / "characters"),
            "--body", str(BASE), "--out", str(temp / "bad"), "../escape",
        ], capture_output=True)
        assert bad_name.returncode == 2
        bad_body = subprocess.run([
            str(CHECKER), "--characters", str(BASEMESH / "characters"),
            "--body", str(temp / "missing.bin"), "--out", str(temp / "missing"), names[0],
        ], capture_output=True)
        assert bad_body.returncode == 2


if __name__ == "__main__":
    main()
