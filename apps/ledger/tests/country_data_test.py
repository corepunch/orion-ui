"""Regression coverage for migrating all pre-existing typed country records to data-only Lua."""
import hashlib, json, sys, tempfile, unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import country_data

class CountryDataTest(unittest.TestCase):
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
        self.assertEqual(sum(x['rows'] for x in manifest.values()),441)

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
                'onecd_file':False,'onecd_stage_xml':False,'unf_odata_catalogs':False}])
            before=target.read_bytes()
            self.assertNotEqual(run().returncode,0);self.assertEqual(target.read_bytes(),before)
            target.unlink()
            for rejected in ('<infobase><settings /></infobase>',
                             '<cfg><settings><unexpected id="1" /></settings></cfg>',
                             '<cfg><settings><setting id="1"><external_data /></setting></settings></cfg>'):
                old.write_text(rejected)
                self.assertNotEqual(run().returncode,0);self.assertFalse(target.exists())

if __name__=='__main__':unittest.main()
