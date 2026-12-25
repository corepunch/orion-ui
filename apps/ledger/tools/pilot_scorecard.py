#!/usr/bin/env python3
"""Evaluate one local, synthetic-task pilot cohort. No network, names or arbitrary note fields."""
import argparse
import json
import re
import sys
from pathlib import Path

FORMAT = "orion-pilot-scorecard-v1"
TRACKS = {
    "warehouse": ("cancel_hold", "reserve_once", "reopen_release", "separate_availability"),
    "workshop": ("approve_actuals", "check_net", "retry_no_duplicate", "reject_bad_basis"),
    "lodge": ("check_two_nights", "review_wrong_party", "approve_once", "restore_same_intent"),
}
FIELDS = {"slot", "independent", "consent", "matched_tasks", "manual_correct", "manual_seconds",
          "orion_seconds", "critical_events", "facilitator_interventions", "steps"}
STEPS = {"pass", "fail", "not_observed"}


def need(condition):
    if not condition:
        raise ValueError("Invalid scorecard: use the exact blank template and documented allowed values.")


def exact(value, fields):
    need(type(value) is dict and value.keys() == fields)


def count(value, upper):
    return type(value) is int and 0 <= value <= upper


def blank(track, build):
    return {"schema": FORMAT, "track": track, "build": build, "mode": "rehearsal",
            "synthetic_only": True, "authorized_local_session": False, "operators": [
                {"slot": n, "independent": False, "consent": False, "matched_tasks": False,
                 "manual_correct": False, "manual_seconds": None, "orion_seconds": None,
                 "critical_events": 0, "facilitator_interventions": 0,
                 "steps": dict.fromkeys(TRACKS[track], "not_observed")} for n in ("A", "B")]}


def evaluate(card):
    exact(card, {"schema", "track", "build", "mode", "synthetic_only", "authorized_local_session", "operators"})
    need(card["schema"] == FORMAT and type(card["track"]) is str and card["track"] in TRACKS)
    need(type(card["build"]) is str and re.fullmatch(r"[a-f0-9]{40}", card["build"]))
    need(card["mode"] in ("rehearsal", "observed") and type(card["synthetic_only"]) is bool
         and type(card["authorized_local_session"]) is bool)
    ops = card["operators"]; need(type(ops) is list and len(ops) <= 3)
    seen = set(); blockers = set(); incomplete = set(); faster = 0
    if not card["synthetic_only"]: blockers.add("not_synthetic")
    if len(ops) < 2: incomplete.add("need_two_independent_operators")
    if not card["authorized_local_session"]: incomplete.add("no_session_authorization")
    for x in ops:
        exact(x, FIELDS)
        slot = x["slot"]; need(slot in ("A", "B", "C") and slot not in seen); seen.add(slot)
        for key in ("independent", "consent", "matched_tasks", "manual_correct"):
            need(type(x[key]) is bool)
            if not x[key]: incomplete.add(key + "_not_confirmed")
        for key in ("manual_seconds", "orion_seconds"):
            need(x[key] is None or (count(x[key], 21600) and x[key] > 0))
            if x[key] is None: incomplete.add("timing_not_observed")
        for key in ("critical_events", "facilitator_interventions"):
            need(count(x[key], 1000))
        if x["critical_events"]: blockers.add("critical_event")
        if x["facilitator_interventions"]: blockers.add("not_unassisted")
        exact(x["steps"], set(TRACKS[card["track"]]))
        for v in x["steps"].values():
            need(type(v) is str and v in STEPS)
            if v == "fail": blockers.add("task_failed")
            if v == "not_observed": incomplete.add("task_not_observed")
        a, b = x["manual_seconds"], x["orion_seconds"]
        if a is not None and b is not None:
            faster += 100 * b <= 85 * a
            if 100 * b > 120 * a: blockers.add("individual_over_120_percent")
    if not incomplete and faster < 2: blockers.add("fewer_than_two_at_least_15_percent_faster")
    if blockers: decision = "STOP"
    elif card["mode"] == "rehearsal" or incomplete: decision = "NO_OBSERVATIONAL_EVIDENCE"
    else: decision = "REVIEW_LIMITED_NEXT_PILOT"
    return {"track": card["track"], "build": card["build"], "decision": decision,
            "operators": len(ops), "at_least_15_percent_faster": faster,
            "reasons": sorted(blockers | incomplete | ({"rehearsal"} if card["mode"] == "rehearsal" else set()))}


def pairs(items):
    result = {}
    for key, value in items:
        need(key not in result); result[key] = value
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__); commands = parser.add_subparsers(dest="action", required=True)
    b = commands.add_parser("blank"); b.add_argument("track", choices=TRACKS); b.add_argument("build")
    c = commands.add_parser("check"); c.add_argument("file", type=Path)
    args = parser.parse_args()
    try:
        if args.action == "blank":
            data = blank(args.track, args.build); evaluate(data)
        else:
            with args.file.open("rb") as f: raw = f.read(16385)
            need(len(raw) <= 16384)
            data = evaluate(json.loads(raw, object_pairs_hook=pairs))
        print(json.dumps(data, indent=2, sort_keys=True))
    except (OSError, ValueError, UnicodeError, TypeError, RecursionError):
        parser.exit(2, "Invalid local scorecard. No input values have been printed.\n")


if __name__ == "__main__":
    main()
