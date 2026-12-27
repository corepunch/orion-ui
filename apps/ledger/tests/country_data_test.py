"""Regression coverage for migrating all pre-existing typed country records to data-only Lua."""
import datetime, hashlib, json, shutil, sys, tempfile, unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import country_data
from check_configuration import PAYROLL_SUPPORT_WINDOWS, check, check_payroll_families
from regulatory_deadlines import build_report, load_country_data, payroll_family

class CountryDataTest(unittest.TestCase):
    def test_payroll_transition_register_matches_december_2026_deadlines(self):
        register=json.loads((ROOT/'regulatory/payroll-transition-2027.json').read_text(encoding='utf-8'))
        entries=register['entries']
        self.assertEqual(len(entries),14)
        keys=[(row['country'],row['code']) for row in entries]
        self.assertEqual(len(set(keys)),len(keys))

        data=load_country_data(ROOT/'share/configurations')
        report=build_report(data,datetime.date(2026,12,31),0)
        events=[event for event in report['events'] if event['kind']=='payroll_rule_validity']
        actual={(event['country'],event['code']):
                (event['window_start'],event['ends_on']) for event in events}
        self.assertEqual(len(actual),len(events))
        expected={(row['country'],row['code']):tuple(row['configured_period']) for row in entries}
        self.assertEqual(actual,expected)

        for row in entries:
            with self.subTest(country=row['country'],code=row['code']):
                self.assertTrue(row['sources'])
                self.assertTrue(row['status_2027'].strip())
                self.assertTrue(row['next_step'].strip())
                for source in row['sources']:
                    self.assertTrue(source['url'].startswith('https://'),source)

    def test_payroll_family_ranges_and_current_year_completeness(self):
        self.assertEqual(len(PAYROLL_SUPPORT_WINDOWS['ru'])+len(PAYROLL_SUPPORT_WINDOWS['de']),14)
        self.assertEqual(PAYROLL_SUPPORT_WINDOWS['de']['soli'][0],'2026-01-01')
        source=ROOT/'share/configurations'
        for country in ('ru','de'):
            data=country_data.read_country(source/f'{country}-2026'/'configuration.lua')
            families={}
            for row in data['payroll_taxes']:
                families.setdefault(payroll_family(country,row['code']),[]).append(row)
            with self.subTest(real_profile=country):
                self.assertEqual(check_payroll_families(families,datetime.date(2026,1,1),country),[])
                not_refreshed=check_payroll_families(families,datetime.date(2027,1,1),country)
                self.assertEqual(len([item for item in not_refreshed
                                      if 'no configured rule is in force' in item]),len(families))

        overlap={"av_ag":[
            {"code":"av_ag_2025","valid_from":"2025-01-01","valid_to":"2025-12-31"},
            {"code":"av_ag","valid_from":"2025-01-01","valid_to":"2026-12-31"},
        ]}
        findings=check_payroll_families(overlap,datetime.date(2026,1,1),'de')
        self.assertTrue(any('validity ranges overlap' in item for item in findings))

        invalid_history={"av_ag":[
            {"code":"av_ag_2025","valid_from":"2025-01-01","valid_to":"2025-02-31"},
            {"code":"av_ag","valid_from":"2026-01-01","valid_to":"2026-12-31"},
        ]}
        findings=check_payroll_families(invalid_history,datetime.date(2026,1,1),'de')
        self.assertTrue(any('invalid calendar date' in item and 'av_ag_2025' in item for item in findings))

        gap={"contributions":[
            {"code":"contributions_2","valid_from":"2025-01-01","valid_to":"2025-12-30"},
            {"code":"contributions","valid_from":"2026-01-01","valid_to":"2027-12-31"},
        ]}
        findings=check_payroll_families(gap,datetime.date(2026,1,1),'ru')
        self.assertTrue(any('internal validity gap' in item for item in findings))

        partial={"kv_an":[{"code":"kv_an","valid_from":"2026-01-01","valid_to":"2027-12-31"}],
                 "pv_an":[{"code":"pv_an","valid_from":"2026-01-01","valid_to":"2026-12-31"}]}
        findings=check_payroll_families(partial,datetime.date(2027,1,1),'de')
        uncovered=[item for item in findings if 'no configured rule is in force' in item]
        self.assertEqual(len(uncovered),1)
        self.assertTrue(any('payroll family pv_an' in item for item in uncovered),uncovered)
        removed=check_payroll_families({},datetime.date(2027,1,1),'ru')
        self.assertTrue(any('expected logical tax family has no configured rows' in item for item in removed))
        for extended_end in ('2027-01-02','2027-12-31'):
            extended={"ndfl":[{"code":"ndfl","valid_from":"2025-01-01","valid_to":extended_end}]}
            findings=check_payroll_families(extended,datetime.date(2026,12,26),'ru')
            self.assertTrue(any('exceeds configured support' in item for item in findings))

        sequential={family:[{"code":family,"valid_from":start,"valid_to":end}]
                    for family,(start,end) in PAYROLL_SUPPORT_WINDOWS['de'].items()}
        sequential['lst']=[
            {"code":"lst_2025","valid_from":"2025-01-01","valid_to":"2025-12-31"},
            {"code":"lst","valid_from":"2026-01-01","valid_to":"2026-12-31"},
        ]
        self.assertEqual(check_payroll_families(sequential,datetime.date(2026,12,26),'de'),[])
        other_country={"salary":[
            {"code":"salary","valid_from":"2025-01-01","valid_to":"2025-12-31"},
            {"code":"salary","valid_from":"2025-01-01","valid_to":"2026-12-31"},
        ]}
        findings=check_payroll_families(other_country,datetime.date(2027,1,1),'gb')
        self.assertEqual(len(findings),1)
        self.assertIn('validity ranges overlap',findings[0])
        self.assertEqual(check_payroll_families({},datetime.date(2027,1,1),'gb'),[])

    def test_full_configuration_checker_rejects_missing_partial_and_undated_families(self):
        cases=(('ru-2026',('contributions_2','contributions')),
               ('de-2026',('av_ag_2025','av_ag')))
        for profile,codes in cases:
            source=ROOT/'share/configurations'/profile
            original=(source/'configuration.lua').read_text(encoding='utf-8')
            current=codes[-1]
            def without_family(text):
                for code in codes:
                    line=next(row for row in text.splitlines(keepends=True) if f'code = "{code}"' in row)
                    text=text.replace(line,'',1)
                return text
            current_line=next(row for row in original.splitlines(keepends=True) if f'code = "{current}"' in row)
            short_line=current_line.replace('valid_to = "2026-12-31"','valid_to = "2026-01-02"')
            undated_line=current_line.replace('valid_to = "2026-12-31"','valid_to = ""')
            self.assertNotEqual(short_line,current_line)
            self.assertNotEqual(undated_line,current_line)
            variants=(('removed',without_family(original)),
                      ('short',original.replace(current_line,short_line,1)),
                      ('undated',original.replace(current_line,undated_line,1)))
            for label,content in variants:
                with self.subTest(profile=profile,case=label), tempfile.TemporaryDirectory() as temp:
                    package=Path(temp)/profile
                    shutil.copytree(source,package)
                    (package/'configuration.lua').write_text(content,encoding='utf-8')
                    findings=check(str(package),datetime.date(2026,12,26))
                    expected_family=payroll_family(profile[:2],current)
                    self.assertTrue(any(f'payroll family {expected_family}' in item for item in findings),findings)

    def test_all_authoritative_profiles(self):
        manifest=json.loads((ROOT/'tests/fixtures/country_data_parity.json').read_text())['profiles']
        source=ROOT/'share/configurations'
        self.assertEqual(set(manifest),{p.parent.name for p in source.glob('*/configuration.lua')})
        self.assertFalse(list(source.glob('*/configuration.xml')))
        for profile,expected in manifest.items():
            with self.subTest(profile=profile):
                data=country_data.read_country(source/profile/'configuration.lua')
                self.assertEqual(sum(map(len,data.values())),expected['rows'])
                for table,rows in data.items():
                    for row in rows:
                        for k,v in row.items():
                            if country_data.schema()[table][k]['kind'] in ('float','double'):row[k]=float(v)
                canonical=json.dumps(data,ensure_ascii=False,sort_keys=True,separators=(',',':')).encode()
                self.assertEqual(hashlib.sha256(canonical).hexdigest(),expected['typed_sha256'])
        self.assertEqual(sum(x['rows'] for x in manifest.values()),527)

    def test_exact_bank_payment_declarations_are_limited_to_reviewed_profiles(self):
        source=ROOT/'share/configurations'
        currencies={'gb-2026':'GBP','ie-2026':'EUR','nz-2026':'NZD','mt-2026':'EUR'}
        for profile,currency in currencies.items():
            with self.subTest(profile=profile):
                data=country_data.read_country(source/profile/'configuration.lua')
                self.assertEqual(data['settings'][0]['currency_code'],currency)
                types={r['code']:r for r in data['doc_types']}
                for code,debit,credit in (('bank_in',1,2),('bank_out',4,1)):
                    with self.subTest(profile=profile,code=code):
                        row=types[code]
                        self.assertEqual((row['form'],row['base'],row.get('exact_money'),row['debit_id'],row['credit_id']),
                                         ('bank_payment','total',1,debit,credit))
                for code in ('receipt','payment'):
                    with self.subTest(profile=profile,legacy_code=code):
                        self.assertEqual(types[code]['form'],'document')
                        self.assertNotEqual(types[code].get('exact_money'),1)

        # Existing Russia/Germany bank document IDs remain ordinary forms.
        # Only the new German receipt is offered in the exact recording dialog.
        for profile in ('ru-2026','de-2026'):
            with self.subTest(profile=profile):
                data=country_data.read_country(source/profile/'configuration.lua')
                types={r['code']:r for r in data['doc_types']}
                for code in ('bank_in','bank_out'):
                    row=types[code]
                    self.assertEqual(row['form'],'document')
                    self.assertNotEqual(row.get('exact_money'),1)
                exact = [r for r in data['doc_types'] if r['form']=='bank_payment']
                if profile == 'de-2026':
                    self.assertEqual([(r['id'],r['code'],r['base'],r['exact_money'],r['debit_id'],r['credit_id'])
                                      for r in exact], [(15,'bank_in_allocated','total',1,7,9)])
                else:
                    self.assertEqual(exact, [])

    def test_incremental_bundle_has_only_current_profiles(self):
        from prune_staged_profiles import prune
        with tempfile.TemporaryDirectory() as root:
            stage=Path(root)/'build/share'; pack=stage/'ledger/configurations'; old=pack/'de-2003'
            (old/'print').mkdir(parents=True)
            (old/'configuration.lua').write_text('archived bundled metadata')
            (old/'print/invoice.html').write_text('archived bundled form')
            current=pack/'de-2026';current.mkdir();(current/'demo.xml').write_text('unmodified')
            protected=old/'private.xml';protected.write_text('must not delete')
            with self.assertRaises(ValueError):prune(stage,ROOT/'share/configurations')
            self.assertTrue(protected.is_file())
            protected.unlink();prune(stage,ROOT/'share/configurations')
            self.assertFalse(old.exists());self.assertEqual((current/'demo.xml').read_text(),'unmodified')
            try:old.symlink_to(current,target_is_directory=True)
            except OSError:return  # Windows accounts without symlink privileges.
            with self.assertRaises(ValueError):prune(stage,ROOT/'share/configurations')
            self.assertTrue((current/'demo.xml').is_file())

    def test_dated_workflow_evidence(self):
        from urllib.parse import urlparse
        src=(ROOT/'share/configurations/gb-2026/configuration.lua').read_text()
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'configuration.lua'
            for rejected in (src.replace('reviewed_through = "2027-12-31"','reviewed_through = "2026-01-01"'),
                    src.replace('valid_from = "2027-01-01"','valid_from = "2026-12-31"'),
                    src.replace('form_source_id = 3','form_source_id = 9999'),
                    src.replace('rate_source_id = 2, ',''),
                    src.replace('url = "https://www.gov.uk/guidance/','url = "http://www.gov.uk/guidance/')):
                self.assertNotEqual(src,rejected);p.write_text(rejected)
                with self.assertRaises(ValueError):country_data.read_country(p)
            p.write_text(src);model=country_data.read_country(p)
            refs={r['id']:r for r in model['regulations']}
            timing=next(w for w in model['workflow_reviews'] if w['code']=='gb_oneoff_sent')
            self.assertEqual((timing['family'],refs[timing['period_source_id']]['url'],refs[timing['form_source_id']]['url']),('gb_completed_service','https://www.legislation.gov.uk/ukpga/1994/23/section/6','https://www.gov.uk/guidance/vat-guide-notice-700'))
            w=next(w for w in model['workflow_reviews'] if w['code']=='gb_domestic_b2b_service')
            self.assertEqual((w['valid_from'],w['reviewed_through'],w['reviewed_on']),('2027-01-01','2027-12-31','2026-12-25'))
            from check_configuration import check
            pkg=ROOT/'share/configurations/gb-2026'
            import shutil
            testpkg=Path(d)/'gb-2026';shutil.copytree(pkg,testpkg)
            # A legal effective date may not be silently replaced by an undated web link.
            (testpkg/'configuration.lua').write_text(src.replace('checked_on = "2026-12-25", ', '', 1))
            self.assertTrue(any('checked date' in msg for msg in check(str(testpkg))))
            for role in ('rate_source_id','form_source_id','period_source_id'):
                self.assertIn(urlparse(refs[w[role]]['url']).hostname,('www.gov.uk','www.legislation.gov.uk'))

    def test_mandatory_output_must_exist_for_entire_window(self):
        src=(ROOT/'share/configurations/de-2026/configuration.lua').read_text()
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'configuration.lua'
            row=next(line for line in src.splitlines() if 'exclusive_form_id = 9' in line)
            bad=(src.replace('exclusive_form_id = 9','exclusive_form_id = 999'),
                 src.replace('exclusive_form_id = 9','exclusive_form_id = 1'),
                 src.replace(row,row+'\n'+row.replace('id = 1, code =','id = 2, code =',1)
                             .replace('family = "de_issued_domestic_invoice"','family = "different"')))
            for case in bad:
                p.write_text(case)
                with self.assertRaises(ValueError):country_data.read_country(p)

    def test_irish_classifications_are_reviewed_not_issuance_permissions(self):
        import shutil,subprocess
        src=(ROOT/"share/configurations/ie-2026/configuration.lua").read_text()
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"configuration.lua"
            for bad in (src.replace('reviewed_through = "2026-06-30"','reviewed_through = "2026-07-01"'),
                        src.replace('vat_rate_id = 3, source_id = 8','vat_rate_id = 15, source_id = 8'),
                        src.replace('vat_rate_id = 2, source_id = 7','vat_rate_id = 2, source_id = 9999'),
                        src.replace('activity = "ie_mgmt", scope =','activity = "", scope ='),
                        src.replace('reviewed_through = "2026-06-30"','reviewed_through = "2027-12-31"')):
                self.assertNotEqual(bad,src);p.write_text(bad)
                with self.assertRaises(ValueError):country_data.read_country(p)
            p.write_text(src);model=country_data.read_country(p)
        lua=next(x for name in ('lua5.4','lua5.5','lua') if (x:=shutil.which(name)))
        subprocess.run([lua,'-E',str(ROOT/'tests/ie_classification_audit.lua'),str(ROOT)],
                       input=json.dumps(model),text=True,check=True)
        self.assertFalse(any(w['code']=='ie_cater_food' for w in model['workflow_reviews']))
        self.assertEqual([w['code'] for w in model['workflow_reviews'] if w['family']=='ie_served_meal'],['ie_food_table_sale'])

    def test_supply_evidence_thresholds_belong_to_one_currency_and_workflow(self):
        src=(ROOT/'share/configurations/nz-2026/configuration.lua').read_text()
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'configuration.lua'
            row=next(l for l in src.splitlines() if 'buyer_identification_above_minor' in l)
            for bad in (src.replace('seller_registration_above_minor = 20000','seller_registration_above_minor = -1'),
                        src.replace('buyer_identification_above_minor = 100000','buyer_identification_above_minor = 20000'),
                        src.replace('workflow_id = 2, currency = "NZD"','workflow_id = 2, currency = "AUD"'),
                        src.replace('workflow_id = 2,','workflow_id = 999,'),
                        src.replace('100000, source_id = 4','100000, source_id = 999'),
                        src.replace(row,row+'\n'+row.replace('id = 1,','id = 2,',1))):
                self.assertNotEqual(src,bad);p.write_text(bad)
                with self.assertRaises(ValueError):country_data.read_country(p)

    def test_strict_data_only(self):
        src=(ROOT/'share/configurations/de-2026/configuration.lua').read_text()
        with tempfile.TemporaryDirectory() as d:
            target=Path(d)/'configuration.lua'
            cases=[src.replace('return {','return buildCountry({',1),src+'\nreturn {}',
                   src.replace('enterprise_data_xml = false','enterprise_data_xml = "false"',1),
                   src.replace('enterprise_data_xml = false, ','',1),
                   src.replace('onecd_file = false','extra_policy = false',1),
                   src.replace('id = 1,','id = 1, id = 2,',1),
                   src.replace('currency_code = "EUR"','currency_code = "EURO"',1),
                   src.replace('return {','return { unknown_table = {},',1)]
            for s in cases:
                self.assertNotEqual(s,src);target.write_text(s)
                with self.assertRaises(ValueError):country_data.read_country(target)
            target.write_text(src.replace('enterprise_data_xml = false','enterprise_data_xml = true',1))
            self.assertTrue(country_data.read_country(target)['import_options'][0]['enterprise_data_xml'])

    def test_bank_preview_is_separate_country_capability(self):
        for profile in ('de-2026','gb-2026','ie-2026','nz-2026','mt-2026','ru-2026'):
            row,=country_data.read_country(ROOT/'share/configurations'/profile/'configuration.lua')['import_options']
            self.assertEqual(row['camt053_v08_preview'],profile in ('de-2026','gb-2026','ie-2026','mt-2026'))
            self.assertEqual(any(row[k] for k in ('enterprise_data_xml','onecd_file','onecd_stage_xml','unf_odata_catalogs')),profile=='ru-2026')

        with tempfile.TemporaryDirectory() as d:
            src=(ROOT/'share/configurations/nz-2026/configuration.lua').read_text()
            path=Path(d)/'configuration.lua'
            path.write_text(src.replace('camt053_v08_preview = false','camt053_v08_preview = true'))
            with self.assertRaises(ValueError):country_data.read_country(path)
            for country in ('de','gb','ie','mt'):
                cfg=(ROOT/f'share/configurations/{country}-2026/configuration.lua').read_text()
                currency='GBP' if country=='gb' else 'EUR'
                path.write_text(cfg.replace(f'currency_code = "{currency}"','currency_code = "USD"'))
                with self.assertRaises(ValueError):country_data.read_country(path)

    def test_external_legacy_conversion_is_explicit_and_never_overwrites(self):
        import subprocess
        tool=ROOT/'tools/migrate_country_config.py'
        with tempfile.TemporaryDirectory() as d:
            old=Path(d)/'legacy.xml';target=Path(d)/'configuration.lua'
            old.write_text('<cfg><settings><setting id="1" currency_code="EUR" /></settings></cfg>')
            def run():
                return subprocess.run([sys.executable,'-I',str(tool),str(old),'--output',str(target)],
                                      capture_output=True)
            self.assertEqual(run().returncode,0)
            data=country_data.read_country(target)
            self.assertEqual(data['settings'][0]['currency_code'],'EUR')
            self.assertEqual(data['import_options'],[{'id':1,'enterprise_data_xml':False,
                'onecd_file':False,'onecd_stage_xml':False,'unf_odata_catalogs':False,'camt053_v08_preview':False}])
            before=target.read_bytes()
            self.assertNotEqual(run().returncode,0);self.assertEqual(target.read_bytes(),before)
            target.unlink()
            for rejected in ('<infobase><settings /></infobase>',
                             '<cfg><settings><unexpected id="1" /></settings></cfg>',
                             '<cfg><settings><setting id="1"><external_data /></setting></settings></cfg>'):
                old.write_text(rejected)
                self.assertNotEqual(run().returncode,0);self.assertFalse(target.exists())

if __name__=='__main__':unittest.main()
