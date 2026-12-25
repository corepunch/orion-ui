import copy
import importlib.util
import json
import unittest
from pathlib import Path

p = Path(__file__).resolve().parents[1]/"tools/vertical_research.py"
spec = importlib.util.spec_from_file_location('vm',p);m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)

class ResearchTests(unittest.TestCase):
    def setUp(self): self.data=json.loads(m.DATA.read_text())
    def test_exact_published_document(self):
        self.assertEqual(m.render(self.data),m.PAGE.read_text());self.assertEqual(m.changes(self.data,self.data),[])
        for r in self.data["sectors"]:
            for s in r["sources"]:self.assertIn(s["url"],m.PAGE.read_text())
    def test_one_price_vs_changed_terms_vs_outcome(self):
        after=copy.deepcopy(self.data);o=after["sectors"][0]["offers"][0];o["fixed_minor"]+=3
        self.assertEqual(m.changes(self.data,after),["commerce/offers/billbee-zero/fixed_minor"])
        o["terms"]+=" Test-only amended volume unit."
        self.assertEqual(m.changes(self.data,after)[1],"commerce/offers/billbee-zero/terms")
        after["sectors"][0]["willingness_to_pay"]="proven"
        with self.assertRaises(ValueError):m.validate(after)
    def test_quote_only_is_not_a_zero_cost_offer(self):
        after=copy.deepcopy(self.data);o=after["sectors"][0]["offers"][0];o["kind"]="quote_only"
        with self.assertRaises(ValueError):m.validate(after)
        for k in ("currency","period","fixed_minor","variable_basis_points"):o[k]=None
        self.assertIn("**quote only**",m.render(after));self.assertEqual(len(m.changes(self.data,after)),5)
    def test_bad_prices_opaque_claims_and_missing_targets_refused(self):
        failures=[lambda a:a["sectors"].pop(),lambda a:a["sectors"][3].update(pilot_rank=2),
            lambda a:a["sectors"][0].update(repo_evidence=["../../not-a-path"]),
            lambda a:a["sectors"][0]["offers"][0].update(source="unbound"),
            lambda a:a["sectors"][0]["offers"][0].update(fixed_minor=9.0),
            lambda a:a["sectors"][0]["offers"][0].update(variable_basis_points=125),
            lambda a:a["sectors"][0]["sources"][0].update(checked_utc="2026-02-31"),
            lambda a:a["sectors"][1]["sources"][0].update(id=a["sectors"][0]["sources"][0]["id"])]
        for mutate in failures:
            data=copy.deepcopy(self.data);mutate(data)
            with self.assertRaises(ValueError):m.validate(data)
if __name__=="__main__":unittest.main()
