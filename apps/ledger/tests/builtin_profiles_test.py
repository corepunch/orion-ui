"""Reviewable shipped release and exact native local-selector contract. Synthetic books only."""
import argparse
import copy
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

APP = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location('builtin_profiles', APP/'tools/builtin_profiles.py')
MOD = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MOD)
SHARE = APP/'share'
CATALOG = SHARE/'business/shipped.json'
FULL, STOCK = 'ledger.accounting', 'ledger.stockdesk'
RUNNER = None


class ReleaseContract(unittest.TestCase):
    def setUp(self):
        self.release = json.loads(CATALOG.read_bytes(), object_pairs_hook=MOD.pairs)

    def test_exact_closure_order_provenance(self):
        assets, pins = MOD.prepare(self.release, SHARE)
        changed = copy.deepcopy(self.release)
        for name in ('profiles', 'packages', 'shared'):
            changed[name].reverse()
        for row in changed['profiles']:
            row['roots'] = dict(reversed(list(row['roots'].items())))
        for row in changed['packages']:
            row['dependencies'] = dict(reversed(list(row['dependencies'].items())))
        other, reordered = MOD.prepare(changed, SHARE)
        self.assertEqual(MOD.compiled(assets, pins), MOD.compiled(other, reordered))
        for key, n in [(FULL, 7), (STOCK, 4)]:
            plan = json.loads(pins[key])
            self.assertEqual(plan['publisher'], 'org.corepunch')
            self.assertEqual(len(plan['packages']), n)
            seen = set()
            for row in plan['packages']:
                self.assertTrue(row['dependencies'].keys() <= seen)
                self.assertEqual(row['sha256'], hashlib.sha256(assets[row['source']]).hexdigest())
                seen.add(row['id'])
        self.assertEqual([r['id'] for r in json.loads(pins[STOCK])['packages']],
                         ['ledger.counterparties', 'ledger.items', 'ledger.catalogs', 'ledger.stock'])

    def test_fail_closed_before_activation(self):
        def modify(key, val):
            return lambda c: c['packages'][0].__setitem__(key, val)
        cases = [
            ('release publisher', lambda c: c.update(publisher='org.example')),
            ('package publisher', modify('publisher','org.example')),
            ('unpinned version', modify('version','latest')),
            ('digest mismatch', modify('sha256','0'*64)),
            ('source identity mismatch', modify('source','other')),
            ('old dependency version', modify('dependencies',{'ledger.items':'0.0.1'})),
            ('unavailable dependency', modify('dependencies',{'ledger.absent':'1.0.0'})),
            ('self cycle', modify('dependencies',{'ledger.catalogs':'1.0.0'})),
            ('enabled conflict', modify('conflicts',['ledger.items'])),
            ('missing root', lambda c: c['profiles'][0].update(roots={'ledger.absent':'1.0.0'})),
            ('duplicate id', lambda c: c['packages'].append(copy.deepcopy(c['packages'][0]))),
        ]
        for label, fn in cases:
            with self.subTest(case=label):
                c = copy.deepcopy(self.release)
                fn(c)
                with self.assertRaises(ValueError):
                    MOD.prepare(c, SHARE)
        with self.assertRaises(ValueError):
            json.loads('{"version":"1","version":"2"}', object_pairs_hook=MOD.pairs)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            shutil.copytree(SHARE/'business', root/'business')
            shutil.copyfile(SHARE/'service.lua', root/'service.lua')
            with (root/'business/items.lua').open('ab') as f:
                f.write(b'\n-- Harmless unreviewed content.\n')
            with self.assertRaisesRegex(ValueError,'unreviewed source digest'):
                MOD.prepare(self.release, root)

    def test_only_known_local_transition(self):
        _, pins = MOD.prepare(self.release, SHARE)
        with tempfile.TemporaryDirectory() as tmp:
            lock = Path(tmp)/'selected.lock'
            MOD.activate(lock, pins[STOCK], 'absent', pins)
            self.assertEqual(lock.stat().st_mode & 0o777, 0o600)
            with self.assertRaises(ValueError):
                MOD.activate(lock, pins[FULL], 'absent', pins)
            self.assertEqual(lock.read_bytes(), pins[STOCK])
            lock.with_name(lock.name+'.writer').touch()
            with self.assertRaises(FileExistsError):
                MOD.activate(lock,pins[FULL],MOD.digest(lock.read_bytes()),pins)
            lock.with_name(lock.name+'.writer').unlink()
            MOD.activate(lock, pins[FULL], MOD.digest(pins[STOCK]), pins)
            other = Path(tmp)/'unrelated'
            other.write_bytes(b'This is not a profile')
            with self.assertRaises(ValueError):
                MOD.activate(other,pins[FULL],MOD.digest(other.read_bytes()),pins)
            self.assertEqual(other.read_bytes(),b'This is not a profile')
            symlink = Path(tmp)/'symlink'
            symlink.symlink_to(other)
            with self.assertRaises(ValueError):
                MOD.activate(symlink,pins[FULL],MOD.digest(other.read_bytes()),pins)


class NativeContract(unittest.TestCase):
    def test_independent_native_processes(self):
        if not RUNNER:
            self.skipTest('supply --runner for native contracts')
        _, pins = MOD.prepare(json.loads(CATALOG.read_bytes()), SHARE)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            data, lock, fresh = root/'book', root/'deployment.lock', root/'must-not-exist'
            # Deliberately omit the runtime business/ and service.lua source files.
            # The host must execute its embedded release, not re-read mutable factory sources.
            share = root/'minimal-share'
            share.mkdir()
            (share/'configurations').symlink_to(SHARE/'configurations',target_is_directory=True)
            shots = []
            def run(command='capabilities.list',role='admin',args=None,selector=None,dest=data,write=False):
                req = root/'request.json'
                req.write_text(json.dumps(dict(command=command,role=role,actor='synthetic.qa',args=args or {},
                                               profile=FULL,packages=['ledger.period'],publisher='org.other')))
                cmd = [str(RUNNER),'--data',str(dest),'--share',str(share),'--config','de-2026','--request',str(req)]
                if selector is not None: cmd += ['--business-profile',str(selector)]
                if write: cmd += ['--write']
                p = subprocess.run(cmd, text=True,capture_output=True,timeout=20,
                                   env=dict(os.environ,HOME=tmp,XDG_CONFIG_HOME=tmp,CFFIXED_USER_HOME=tmp))
                self.assertTrue(p.stdout.strip(),(p.returncode,p.stderr))
                shots.append(p.returncode)
                return json.loads(p.stdout)
            self.assertFalse(run(selector=lock,dest=fresh,write=True)['ok'])
            self.assertFalse(fresh.exists())
            initial = run(write=True)
            self.assertTrue(initial['ok'],initial)
            self.assertEqual(len(initial['result']['modules']),7)
            MOD.activate(lock,pins[FULL],'absent',pins)
            self.assertEqual(run(selector=lock),initial)
            old_data = (data/'infobase.xml').read_bytes()
            MOD.activate(lock,pins[STOCK],MOD.digest(pins[FULL]),pins)
            restricted = run(selector=lock)
            self.assertTrue(restricted['ok'],restricted)
            cap = restricted['result']
            self.assertEqual((cap['profile'],cap['access'],len(cap['modules'])),(STOCK,'read',4))
            self.assertTrue(all(c['mode']=='read' for c in cap['commands']))
            self.assertNotIn('journal.list',[c['id'] for c in cap['commands']])
            self.assertEqual(run(selector=lock),restricted)
            fields={'fields':{'name':'Fixture item','sku':'FIXTURE-PIN'}}
            for command,args,expected in [('items.save',fields,'read-only'),('documents.create',{},'unsupported')]:
                self.assertIn(expected,run(command,args=args,selector=lock,write=True)['error'])
            self.assertFalse(run(selector=lock,dest=fresh,write=True)['ok'])
            self.assertFalse(fresh.exists())
            tampered = root/'incorrect.lock'
            tampered.write_bytes(pins[STOCK].replace(b'org.corepunch',b'org.other'))
            self.assertFalse(run(selector=tampered,dest=fresh,write=True)['ok'])
            self.assertFalse(fresh.exists())
            self.assertEqual((data/'infobase.xml').read_bytes(),old_data)
            MOD.activate(lock,pins[FULL],MOD.digest(pins[STOCK]),pins)
            self.assertIn('role cannot invoke',run('items.save','auditor',fields,lock,write=True)['error'])
            self.assertEqual((data/'infobase.xml').read_bytes(),old_data)
            saved=run('items.save','accountant',fields,lock,write=True)
            self.assertTrue(saved['ok'],saved)
            MOD.activate(lock,pins[STOCK],MOD.digest(pins[FULL]),pins)
            read=run('catalogs.list','auditor',{'table':'items'},lock)
            self.assertTrue(read['ok'],read)
            self.assertEqual([row['sku'] for row in read['result'] if row['sku']=='FIXTURE-PIN'],['FIXTURE-PIN'])
            self.assertEqual(run(selector=lock),restricted)
            self.assertEqual(len(shots),13)


if __name__ == '__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--runner',type=Path)
    opt, rest=parser.parse_known_args()
    RUNNER=opt.runner.resolve() if opt.runner else None
    unittest.main(argv=['builtin profiles']+rest)
