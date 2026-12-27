"""Cross-country mapping is source checked, deterministic, and never an eligibility engine."""
import importlib.util
import re
import shutil
from pathlib import Path
import tempfile
import unittest
import xml.etree.ElementTree as ET
APP=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('workflow_matrix',APP/'tools/country_workflows.py')
M=importlib.util.module_from_spec(spec);spec.loader.exec_module(M)

class TestCountryMatrix(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.model=M.snapshot()

    def test_management_report_pack_parity(self):
        for stem,report,formid in [('trial-balance','exact_balances',5),('general-journal','exact_journal',6)]:
            templates=[]
            for country in ('gb','ie','nz','mt'):
                config=APP/'share/configurations'/self.model['countries'][country]['profile']
                rows=M.country_data.read_country(config/'configuration.lua')['print_forms']
                selected=[r for r in rows if r['id']==formid]
                self.assertEqual(len(selected),1)
                self.assertEqual(selected[0]['report'],report)
                self.assertEqual(selected[0]['template'],stem+'.html')
                templates.append((config/'print'/selected[0]['template']).read_bytes())
            self.assertTrue(all(x==templates[0] for x in templates))
        de=APP/'share/configurations/de-2026'
        de_forms=M.country_data.read_country(de/'configuration.lua')['print_forms']
        for formid,report,name in ((12,'exact_balances','summen-und-saldenliste.html'),
                                   (13,'exact_journal','buchungsjournal.html')):
            form,=[r for r in de_forms if r['id']==formid]
            self.assertEqual((form['report'],form['template']),(report,name))
            html=(de/'print'/name).read_text(encoding='utf-8')
            english_name='trial-balance.html' if formid==12 else 'general-journal.html'
            english=(APP/'share/configurations/gb-2026/print'/english_name).read_text(encoding='utf-8')
            structure=lambda text:(re.findall(r'</?(?:table|thead|tbody|tfoot|tr|th|td)(?:\s[^>]*)?>',text),
                                   re.findall(r'{{[^}]+}}',text))
            self.assertEqual(structure(html),structure(english))
        # Existing German legacy report identities and outputs remain intact.
        self.assertEqual([(r['id'],r['name'],r['template']) for r in de_forms if r['id'] in (5,8)],
                         [(5,'Summen- und Saldenliste','trial-balance.html'),
                          (8,'Buchungsjournal','general-journal.html')])
    def test_exact_bank_report_roles_and_template_parity(self):
        templates=[]
        for country in ('de','gb','ie','nz','mt'):
            config=APP/'share/configurations'/self.model['countries'][country]['profile']
            data=M.country_data.read_country(config/'configuration.lua')
            role=data['settings'][0]['bank_account_id']
            account,=[r for r in data['accounts'] if r['id']==role]
            self.assertEqual(account['code'],'1200' if country=='de' else '1000')
            self.assertFalse(account.get('currency',False))
            if country=='de':self.assertNotEqual(data['settings'][0]['cash_account_id'],role)
            form,=[r for r in data['print_forms'] if r.get('report')=='exact_bank']
            self.assertEqual(form['id'],11 if country=='de' else 7)
            self.assertEqual(form['template'],'bank-ledger.html')
            templates.append((config/'print'/form['template']).read_bytes())
        self.assertTrue(all(x==templates[0] for x in templates))
    def test_graph_complete_and_pins_real(self):
        countries=self.model['countries']
        self.assertEqual(list(countries),list(M.COUNTRIES))
        self.assertEqual(len(M.ROWS),19)
        for key,node in countries.items():
            raw=M.country_data.read_country(APP/'share/configurations'/node['profile']/'configuration.lua')
            self.assertEqual(set(node['record_fingerprints']),set(raw))
            self.assertEqual(sum(map(len,node['record_fingerprints'].values())),sum(map(len,raw.values())))
            self.assertEqual(len(node['workflows']),19)
            docs={r['code'] for r in raw['doc_types']}; forms={r['id'] for r in raw['print_forms']}
            all_sources={r['id'] for r in raw['regulations']}
            for row in node['workflows']:
                self.assertTrue(set(row['documents'])<=docs)
                self.assertTrue(set(row['forms'])<=forms)
                self.assertTrue(set(row['relevant_source_ids'])<=all_sources)
                self.assertIn(row['status'],M.KINDS)
                if row['status']=='tested':self.assertTrue(row['tests'],(key,row['id']))
                for ref in row['tests']:self.assertEqual(M.evidence_ref(ref),ref)
            self.assertEqual(next(w for w in node['workflows'] if w['id']=='filing')['status'],'gap')
        self.assertFalse(countries['ru']['workflow_reviews'])  # posting must not imply 2027 form coverage
        self.assertTrue(all(countries[c]['workflow_reviews'] for c in M.COUNTRIES if c!='ru'))

    def test_deterministic_output_and_separate_dates(self):
        again=M.snapshot()
        self.assertEqual(self.model,again)
        self.assertEqual(M.changes(self.model,again),'')
        self.assertEqual(M.render(self.model),(APP/'docs/country-workflow-matrix.md').read_text())
        gb=self.model['countries']['gb'];recent=[r for r in gb['regulations'] if r.get('evidence_only')]
        self.assertTrue(recent);self.assertTrue(all(r.get('checked_on') and not r.get('valid_from') for r in recent))
        self.assertEqual([w for w in gb['workflow_reviews'] if w['code']=='gb_domestic_b2b_service'][0]['reviewed_through'],'2027-12-31')

    def test_storage_declarations_are_per_type_not_inferred_from_printed_totals(self):
        def modes(data):return {r['code']:r['new_record_money'] for r in data['countries']['gb']['documents']}
        with tempfile.TemporaryDirectory() as temp:
            config_dir=Path(temp)/'configurations'
            shutil.copytree(APP/'share/configurations',config_dir)
            p=config_dir/self.model['countries']['gb']['profile']/'configuration.lua'
            orig=p.read_text();rows=orig.splitlines(keepends=True)
            index,= [i for i,line in enumerate(rows) if 'code = "purchase",' in line]
            # Test both sides against the same source, regardless of which is
            # active in a newer release; only the purchase row may change.
            rows[index]=rows[index].replace('exact_money = 1, ','')
            p.write_text(''.join(rows));legacy=M.snapshot(config_dir)
            rows[index]=rows[index].replace('code = "purchase",','code = "purchase", exact_money = 1,')
            p.write_text(''.join(rows));exact=M.snapshot(config_dir)
        a,b=modes(legacy),modes(exact)
        self.assertEqual(a['purchase'],'legacy-floating-point')
        self.assertEqual(b['purchase'],'integer-minor-units')
        self.assertEqual([k for k in a if a[k]!=b[k]],['purchase'])
        self.assertIn('| gb-2026 | `purchase`: **legacy floating-point; no stored-integer guarantee**',M.render(legacy))
        self.assertIn('| gb-2026 | `purchase`: integer minor units declared',M.render(exact))
        self.assertEqual(legacy['countries']['gb']['workflows'],exact['countries']['gb']['workflows'])

    def test_real_reference_evidence_is_separate_from_source_declarations(self):
        for c,group in self.model['countries'].items():
            proof=group['service_record_evidence']
            if c=='ru':
                self.assertEqual(proof,{})
                continue
            if c=='de':
                self.assertEqual(set(proof), {'consultancy_purchase'})
                row=proof['consultancy_purchase']
                mode={d['code']:d['new_record_money'] for d in group['documents']}
                self.assertEqual(mode['consultancy_purchase'],row['expected_mode'])
                self.assertEqual(mode['expense_invoice'],'legacy-floating-point')
                self.assertIn(row['native_local_regression'],group['implementation_fingerprints'])
                self.assertTrue((APP/row['report']).is_file())
                continue
            self.assertEqual(set(proof),{'purchase','sale'})
            docs={r['code']:r['new_record_money'] for r in group['documents']}
            for code,row in proof.items():
                self.assertEqual(docs[code],row['expected_mode'])
                self.assertIn(row['native_local_regression'],group['implementation_fingerprints'])
                self.assertTrue((APP/row['report']).is_file())
            self.assertIn('outgoing v2 revision',proof['sale']['cloud_round_trip'])
            self.assertIn('not separately exercised',proof['purchase']['cloud_round_trip'])

    def test_class_transition_detected_without_numeric_change(self):
        # Change an actual canonical file only in an isolated copy. The same
        # five numeric rate records now describe a different transition date.
        with tempfile.TemporaryDirectory() as temp:
            config_dir=Path(temp)/'configurations'
            shutil.copytree(APP/'share/configurations', config_dir)
            p=config_dir/self.model['countries']['ie']['profile']/'configuration.lua'
            original=p.read_text()
            self.assertEqual(original.count('valid_from = "2026-07-01"'),1)
            p.write_text(original.replace('valid_from = "2026-07-01"','valid_from = "2026-07-02"'))
            revised=M.snapshot(config_dir)
        ie=self.model['countries']['ie']
        food=[w for w in ie['vat_class_windows'] if w['activity']=='ie_cater_food']
        self.assertEqual([w['vat_rate_id'] for w in food],[2,3,3])
        self.assertEqual({r['rate'] for r in ie['vat_rates']},{0,4.8,9,13.5,23})
        delta=M.changes(self.model,revised)
        self.assertIn('2026-07-01',delta);self.assertIn('2026-07-02',delta)
        self.assertEqual(ie['vat_rates'],revised['countries']['ie']['vat_rates'])
        for c in M.COUNTRIES:
            before=self.model['countries'][c]['record_fingerprints']
            after=revised['countries'][c]['record_fingerprints']
            changed=[(t,i) for t in before for i in before[t] if before[t][i]!=after[t][i]]
            self.assertEqual(changed,[('vat_class_windows','3')] if c=='ie' else [])
        # Same number of payroll records, but a changed authored value is
        # independently distinguishable in a source-backed data-only snapshot.
        a={'id':1,'rate':2};b=dict(a,rate=3)
        self.assertNotEqual(M.fingerprint(a),M.fingerprint(b))
        self.assertEqual(M.fingerprint(a),M.fingerprint(dict(reversed(list(a.items())))))

    def test_selector_is_canonical_not_a_year_guess(self):
        src=APP/'share/configurations/index.xml'
        with tempfile.TemporaryDirectory() as temp:
            d=Path(temp)
            tree=ET.parse(src); configs=tree.find('./configurations')
            ie=next(n for n in configs if n.attrib['code'].startswith('ie-'))
            ie.set('code','ie-future');tree.write(d/'index.xml')
            self.assertEqual(M.active_profiles(d)['ie'],'ie-future')
            configs.append(ET.fromstring('<configuration code="ie-other"/>'));tree.write(d/'index.xml')
            with self.assertRaisesRegex(ValueError,'multiple active'):M.active_profiles(d)
            configs.remove(configs[-1]);ie.set('code','xy-2030');tree.write(d/'index.xml')
            with self.assertRaisesRegex(ValueError,'unmapped active country'):M.active_profiles(d)
            configs.remove(ie);tree.write(d/'index.xml')
            with self.assertRaisesRegex(ValueError,'active country missing'):M.active_profiles(d)

if __name__=='__main__':unittest.main()
