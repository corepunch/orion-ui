import copy
import importlib.util
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOL = Path(__file__).resolve().parents[1] / "tools/pilot_scorecard.py"
spec = importlib.util.spec_from_file_location("ps", TOOL)
p = importlib.util.module_from_spec(spec); spec.loader.exec_module(p)


class PilotTests(unittest.TestCase):
    def observed(self, track):
        c = p.blank(track, "a"*40); c.update(mode="observed", authorized_local_session=True)
        for x in c["operators"]:
            x.update(independent=True, consent=True, matched_tasks=True, manual_correct=True,
                     manual_seconds=100, orion_seconds=85, steps=dict.fromkeys(p.TRACKS[track], "pass"))
        return c

    def test_strict_boundaries_three_matching_and_never_approved_for_release(self):
        for track in p.TRACKS:
            c = self.observed(track)
            self.assertEqual(p.evaluate(c)["decision"], "REVIEW_LIMITED_NEXT_PILOT")
            c["operators"][1]["orion_seconds"] = 86
            self.assertEqual(p.evaluate(c)["decision"], "STOP")
            s = copy.deepcopy(c["operators"][0]); s["slot"] = "C"; c["operators"].append(s)
            c["operators"][1]["orion_seconds"] = 120
            self.assertEqual(p.evaluate(c)["decision"], "REVIEW_LIMITED_NEXT_PILOT")
            c["operators"][1]["orion_seconds"] = 121
            self.assertEqual(p.evaluate(c)["decision"], "STOP")

    def test_rehearsal_incomplete_and_failed_negative_controls(self):
        for track in p.TRACKS:
            self.assertEqual(p.evaluate(p.blank(track, "b"*40))["decision"], "NO_OBSERVATIONAL_EVIDENCE")
            for key, val in (("independent", False), ("consent", False), ("manual_correct", False),
                             ("matched_tasks", False), ("manual_seconds", None)):
                c = self.observed(track); c["operators"][0][key] = val
                self.assertEqual(p.evaluate(c)["decision"], "NO_OBSERVATIONAL_EVIDENCE")
            c = self.observed(track); c["operators"].pop()
            self.assertEqual(p.evaluate(c)["decision"], "NO_OBSERVATIONAL_EVIDENCE")
            c = self.observed(track); c["mode"] = "rehearsal"
            self.assertEqual(p.evaluate(c)["decision"], "NO_OBSERVATIONAL_EVIDENCE")
            for key in ("critical_events", "facilitator_interventions"):
                c = self.observed(track); c["operators"][1][key] = 1
                self.assertEqual(p.evaluate(c)["decision"], "STOP")
            c = self.observed(track); c["synthetic_only"] = False
            self.assertEqual(p.evaluate(c)["decision"], "STOP")
            c = self.observed(track); steps = c["operators"][1]["steps"]
            steps[next(iter(steps))] = "not_observed"
            self.assertEqual(p.evaluate(c)["decision"], "NO_OBSERVATIONAL_EVIDENCE")
            steps[next(iter(steps))] = "fail"
            self.assertEqual(p.evaluate(c)["decision"], "STOP")

    def test_invalid_refuses_slots_types_unknown_fields_and_private_content(self):
        c = self.observed("lodge")
        mutations = [lambda a:a["operators"][0].update(slot="B"), lambda a:a["operators"][0].update(critical_events=True),
                     lambda a:a["operators"][0].update(orion_seconds=1.5), lambda a:a["operators"][0]["steps"].pop("approve_once"),
                     lambda a:a.update(contact="not-for-output"), lambda a:a["operators"][1]["steps"].update(notes="not-for-output"),
                     lambda a:a.update(build="email@example.invalid"), lambda a:a.update(operators=a["operators"]*2)]
        for mutate in mutations:
            bad = copy.deepcopy(c); mutate(bad)
            with self.assertRaises((ValueError,TypeError)): p.evaluate(bad)
        with tempfile.TemporaryDirectory() as d:
            src = Path(d)/"local"; src.write_text(json.dumps(c))
            def cli(): return subprocess.run([sys.executable, "-IB", str(TOOL), "check", str(src)], capture_output=True)
            result=cli(); self.assertEqual(result.returncode,0); self.assertEqual(json.loads(result.stdout)["operators"],2)
            for raw in ('{"notes":"not-for-output","notes":null}', '{"private":"not-for-output"}', ' '*16385):
                src.write_text(raw); result=cli(); self.assertEqual(result.returncode,2)
                self.assertNotIn(b'not-for-output',result.stdout+result.stderr)

if __name__ == "__main__":
    unittest.main()
