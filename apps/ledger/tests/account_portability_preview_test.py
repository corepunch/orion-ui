#!/usr/bin/env python3
"""Synthetic account-wide portability over the real normalized Store and native writer."""
import argparse
import base64
from copy import deepcopy
from hashlib import sha256
import json
import os
from pathlib import Path
import shutil
import sqlite3
import subprocess
import tempfile
import time
import unittest
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from account_portability_preview import (PortabilityEndpoint, LIST, OPEN, PAGE, FORMAT, collect_membership,
    export_selected_account, ArchiveWitness, ordered_tables, canonical, digest, Conflict)
from account_lifecycle_preview import FencedTables, POLICY
from account_lifecycle_preview_test import (ACCOUNT,B,RECREATED,NOW,actor,DurableREST,native_posted_sample)
from store import Store
from appwrite_normalized_test import FakeREST
from registry import Registry
from schema import parse_native,schema_for

ROOT=Path(__file__).resolve().parents[3]
BIN=ROOT/'build/bin'


def native_archives(core,supplier):
    with tempfile.TemporaryDirectory(prefix='ledger-portability-native-review-') as name:
        work=Path(name)
        for p in ('apps','share'):(work/p).symlink_to(ROOT/p,target_is_directory=True)
        env={k:v for k,v in os.environ.items() if k not in ('DISPLAY','WAYLAND_DISPLAY')}
        env['EGL_PLATFORM']='surfaceless'
        issued=work/'native-issued.xml';original=work/'native-issued-payload.xml'
        subprocess.run([str(core)],cwd=work,env={**env,'LEDGER_TEST_PORTABILITY_ISSUED_SNAPSHOT':str(issued),
            'LEDGER_TEST_PORTABILITY_ISSUED_PAYLOAD':str(original)},check=True,timeout=120,capture_output=True)
        issue_snapshot=parse_native(issued.read_bytes())
        issue_original=original.read_bytes()
        assert len(issue_snapshot['tables']['issued_originals'])==1
        # Native suite writes its own fixtures. Supplier suite uses a separate
        # work directory so a previous fixture cannot become the review source.
        source_work=work/'supplier';source_work.mkdir()
        for p in ('apps','share'):(source_work/p).symlink_to(ROOT/p,target_is_directory=True)
        subprocess.run([str(supplier)],cwd=source_work,env=env,check=True,timeout=60,capture_output=True)
        fixtures=list((source_work/'build').glob('ledger-fixture-*'));assert len(fixtures)==1
        received=parse_native((fixtures[0]/'infobase.xml').read_bytes())
        received_original=(fixtures[0]/'supplier-source.xml').read_bytes()
        assert len(received['tables']['supplier_originals'])==1
        for snap in (received,issue_snapshot):
            assert snap['root']['orion-version']=='11'
            snap['root']={'orion-version':'11'}
            for t in schema_for(11):snap['tables'].setdefault(t,[])
        return received,received_original,issue_snapshot,issue_original


class ReadOnlyREST(DurableREST):
    """Independent per-request committed view, no SQLite rewrite for GET.

    This is still the exact durable protocol model: each fetch reloads provider
    state from disk and uses its native query implementation. A deliberately
    mistaken mutable RPC would fail rather than gain provider write capability.
    """
    def __call__(self,method,path,body):
        if method!='GET' or 'transactionId=' in path:raise AssertionError('Account export attempted provider mutation')
        with sqlite3.connect(self.path,timeout=10) as con:
            self._load(con)
            return FakeREST.__call__(self,method,path,body)


class PortabilityTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.base=tempfile.TemporaryDirectory(prefix='ledger-portability-baseline-')
        cls.addClassCleanup(cls.base.cleanup)
        cls.base_path=Path(cls.base.name)/'synthetic.sqlite'
        cls.ru=native_posted_sample(BIN/'test_ledger_appwrite_romashka_test')
        cls.received,cls.received_bytes,cls.issued,cls.issued_bytes=native_archives(BIN/'test_ledger_test',BIN/'test_ledger_supplier_test')
        cls.approved={digest(s)for s in (cls.ru,cls.received,cls.issued)}
        def seed(account,name,snapshot):
            db=FencedTables(DurableREST(cls.base_path),account)
            return Store(db,Registry(db),approved_seeds=cls.approved,max_open_rows=1000).seed(account,name,'initial',snapshot)['b']
        cls.ru_key=seed(ACCOUNT,'ru-2026:Romashka',cls.ru)
        cls.received_key=seed(ACCOUNT,'de-2026:Native received original',cls.received)
        cls.foreign_key=seed(B,'de-2026:Native issued original',cls.issued)
        cls.expected={cls.ru_key:cls.ru,cls.received_key:cls.received,cls.foreign_key:cls.issued}
        # Reserve one ordinary uncommitted book to prove partial seed invisibility.
        db=FencedTables(DurableREST(cls.base_path),ACCOUNT);Registry(db).create_book(ACCOUNT,'de-2026:Unpublished')
        print('Reviewed native v11 source bytes:',len(cls.received_bytes),sha256(cls.received_bytes).hexdigest(),
              'issued:',len(cls.issued_bytes),sha256(cls.issued_bytes).hexdigest(),flush=True)
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory(prefix='ledger-portability-test-');self.addCleanup(self.tmp.cleanup)
        self.work=Path(self.tmp.name);self.path=self.work/'synthetic.sqlite';shutil.copyfile(self.base_path,self.path)
        self.dest=self.work/'selected';self.dest.mkdir();self.output=self.dest/'export.ndjson'
        self.actors={'a':actor(),'b':actor(B),'new':actor(RECREATED),'demo':actor(scope='demo'),'bad':actor(impersonatorUserId='operator')}
        self.calls=[]
    def factory(self,account,read_only=False):
        db=FencedTables((ReadOnlyREST if read_only else DurableREST)(self.path),account)
        return Store(db,Registry(db),approved_seeds=self.approved,max_open_rows=1000)
    def endpoint(self):return PortabilityEndpoint(lambda account:self.factory(account,read_only=True),lambda proof:deepcopy(self.actors[proof]),lambda:NOW)
    def status(self,proof,body):return self.endpoint().handle(proof,body)
    def rpc(self,proof='a',hook=None):
        def call(body):
            self.calls.append(deepcopy(body));status,out=self.status(proof,body)
            if status!=200:raise Conflict(str(status)+': '+out['error'])
            result=out['result']
            if hook:hook(body,result)
            return result
        return call
    def export(self,proof='a',hook=None,select=None):
        return export_selected_account(self.rpc(proof,hook),select or (lambda:self.output),BIN/'test_ledger_account_portability_writer_test',ROOT)
    def inspect(self):return DurableREST(self.path).inspect()
    def assert_no_artifact(self):self.assertEqual(list(self.dest.iterdir()),[])
    def read_archive(self,expected):
        raw=self.output.read_bytes().splitlines(keepends=True);rows=[json.loads(line)for line in raw]
        self.assertEqual(rows[0]['type'],'header');self.assertEqual(rows[-1]['type'],'manifest')
        self.assertEqual(rows[-1]['format'],FORMAT);self.assertEqual(rows[-1]['book_count'],len(expected))
        self.assertEqual(self.output.stat().st_mode&0o777,0o600)
        seen={};summaries=[];all_rows=0;book=None;table=None
        for line,value in zip(raw[1:-1],rows[1:-1]):
            if value['type']=='book':
                book=value['b'];self.assertNotIn(book,seen);seen[book]={'root':value['root'],'tables':{}}
                hashed=sha256();hashed.update(line);counts=value['counts'];book_rows=0
            elif value['type']=='table':
                table=value['name'];self.assertNotIn(table,seen[book]['tables']);seen[book]['tables'][table]=[]
                self.assertEqual(value['count'],counts[table]);hashed.update(line)
            elif value['type']=='row':
                self.assertEqual(value['table'],table);book_rows+=1;all_rows+=1;hashed.update(line)
                self.assertEqual(value['order'],(len(seen[book]['tables'][table])+1)*1024)
                seen[book]['tables'][table].append(value['value'])
            else:
                self.assertEqual(value['type'],'book_end');self.assertEqual(value['b'],book)
                self.assertEqual(value['rows'],book_rows);self.assertEqual(value['sha256'],hashed.hexdigest())
                self.assertEqual({k:len(v)for k,v in seen[book]['tables'].items()},counts)
                summaries.append({k:v for k,v in value.items() if k!='type'});book=None
        self.assertEqual(rows[-1]['books'],summaries);self.assertEqual(rows[-1]['rows'],all_rows)
        self.assertEqual(canonical(seen),canonical(expected));self.assertEqual(list(self.dest.iterdir()),[self.output])
        for book,snapshot in seen.items():
            for parent,chunks,original in [('supplier_originals','supplier_original_chunks',self.received_bytes),('issued_originals','issued_original_chunks',self.issued_bytes)]:
                for receipt in snapshot['tables'][parent]:
                    parts=sorted((r for r in snapshot['tables'][chunks] if r['original_id']==receipt['id']),key=lambda r:r['ordinal'])
                    self.assertEqual(b''.join(base64.b64decode(r['data'],validate=True)for r in parts),original)
        print('Exact account export:',len(seen),'books',all_rows,'native rows',sum(map(len,raw)),'bytes,',len(self.calls),'read RPCs',flush=True)
        return rows[-1]
    def test_two_books_native_exact_read_only(self):
        before=self.inspect();manifest=self.export()
        self.assertEqual(before,self.inspect());self.assertEqual(manifest,self.read_archive({k:self.expected[k] for k in (self.ru_key,self.received_key)}))
        self.assertNotIn(self.foreign_key,self.output.read_text());self.assertEqual({x['profile']for x in manifest['books']},{'ru-2026','de-2026'})
        for call in self.calls:
            if call['o']==PAGE:self.assertEqual(set(call)-{'after'},{'o','b','r','t'})
        for book in (self.ru_key,self.received_key):self.assertEqual({x['t']for x in self.calls if x['o']==PAGE and x['b']==book},set(schema_for(11)))
    def test_foreign_issued_exact_native(self):
        before=self.inspect();self.export('b');self.assertEqual(before,self.inspect());self.read_archive({self.foreign_key:self.issued})
    def test_scope_and_cursor_no_registration(self):
        before=self.inspect();first=self.status('a',{'o':LIST})[1]['result'];cursor=first['next'];self.assertIsNotNone(cursor)
        self.assertTrue(all(set(r)=={'b','r','profile'}for r in first['books']))
        self.assertEqual(collect_membership(self.rpc('new')),[])
        for proof,request in [('b',{'o':LIST,'after':cursor}),('new',{'o':LIST,'after':cursor}),('a',{'o':LIST,'after':cursor[:-1]+('0' if cursor[-1]!='0' else '1')}),('a',{'o':OPEN,'b':self.foreign_key,'r':1}),('new',{'o':OPEN,'b':self.ru_key,'r':1}),('a',{'o':PAGE,'b':self.foreign_key,'r':1,'t':'documents'}),('demo',{'o':LIST}),('bad',{'o':LIST})]:
            self.assertEqual(self.status(proof,request)[0],403,(proof,request))
        self.assertEqual(self.status('a',{'o':LIST,'account':B})[0],400)
        self.assertEqual(before,self.inspect())
    def test_cancel_network_no_artifact(self):
        before=self.inspect();self.assertIsNone(self.export(select=lambda:None));self.assertEqual(self.calls,[]);self.assert_no_artifact()
        def fail(body,result):
            if body['o']==PAGE:raise ConnectionError('synthetic network loss')
        with self.assertRaises(ConnectionError):self.export(hook=fail)
        self.assert_no_artifact();self.assertEqual(before,self.inspect())
    def test_revision_and_membership_races(self):
        changed=False
        def revise(body,result):
            nonlocal changed
            if not changed and body['o']==PAGE and body['b']==self.ru_key:
                changed=True;self.assertEqual(self.factory(ACCOUNT).save(ACCOUNT,self.ru_key,1,'rename',[['counterparties',1,'u',{'name':'Synthetic portability race'}]])['r'],2)
        with self.assertRaises(Conflict):self.export(hook=revise)
        self.assertTrue(changed);self.assert_no_artifact()
        changed=False
        def add(body,result):
            nonlocal changed
            if not changed and body['o']==PAGE:
                changed=True;self.factory(ACCOUNT).seed(ACCOUNT,'ru-2026:Another reviewed book','new-book',self.ru)
        with self.assertRaises(Conflict):self.export(hook=add)
        self.assertTrue(changed);self.assert_no_artifact()
    def test_pending_generation_blocks_inflight_export(self):
        changed=False
        def delete(body,result):
            nonlocal changed
            if not changed and body['o']==PAGE:
                changed=True;r=FencedTables(DurableREST(self.path),ACCOUNT).request_deletion(ACCOUNT,NOW,POLICY);self.assertEqual(r['state'],'pending_review')
        with self.assertRaises(Conflict):self.export(hook=delete)
        self.assertTrue(changed);self.assert_no_artifact();self.assertEqual(self.status('a',{'o':LIST})[0],403)
    def test_unapproved_nz_book_fails_whole_export(self):
        db=FencedTables(DurableREST(self.path),ACCOUNT);Registry(db).create_book(ACCOUNT,'nz-2026:Unapproved')
        with self.assertRaises(Conflict):self.export()
        self.assert_no_artifact()
    def test_concurrent_target_and_corrupt_archive(self):
        sentinel=b'existing user-selected file';self.output.write_bytes(sentinel)
        with self.assertRaises((BrokenPipeError,OSError)):self.export()
        self.assertEqual(self.output.read_bytes(),sentinel);self.assertEqual(list(self.dest.iterdir()),[self.output]);self.output.unlink()
        def corrupt(body,result):
            if body['o']==PAGE and body['t']=='supplier_original_chunks' and result['rows']:
                result['rows'][0]['v']['data']='QQ=='
        with self.assertRaises(ValueError):self.export(hook=corrupt)
        self.assert_no_artifact()
    def test_target_created_after_staging_and_excess_zero_count(self):
        appeared=False;sentinel=b'concurrent exact existing target'
        def target(body,result):
            nonlocal appeared
            if not appeared and body['o']==PAGE:
                deadline=time.monotonic()+3
                while not list(self.dest.glob('.ledger-account-export-*.tmp')) and time.monotonic()<deadline:time.sleep(.01)
                self.assertEqual(len(list(self.dest.glob('.ledger-account-export-*.tmp'))),1)
                self.assertFalse(self.output.exists());self.output.write_bytes(sentinel);appeared=True
        with self.assertRaises((BrokenPipeError,OSError)):self.export(hook=target)
        self.assertTrue(appeared);self.assertEqual(self.output.read_bytes(),sentinel)
        self.assertEqual(list(self.dest.iterdir()),[self.output]);self.output.unlink()
        injected=False
        def extra(body,result):
            nonlocal injected
            if body['o']==PAGE and not injected and not self.expected[body['b']]['tables'][body['t']]:
                injected=True;result['rows']=[{'o':1024,'v':{'id':1}}]
        with self.assertRaises(ValueError):self.export(hook=extra)
        self.assertTrue(injected);self.assert_no_artifact()
        def wrong_profile(body,result):
            if body['o']==PAGE and body['t']=='organizations' and result['rows']:
                result['rows'][0]['v']['country_code']='NZ'
        with self.assertRaises(PermissionError):self.export(hook=wrong_profile)
        self.assert_no_artifact()
    def test_metadata_tamper_with_original_payload_unchanged(self):
        def witness(snapshot):
            observer=ArchiveWitness('de-2026')
            for table in ordered_tables(schema_for(11)):
                for row in snapshot['tables'][table]:observer.row(table,row)
            observer.finish()
        witness(self.issued);witness(self.received)
        for field,value in [('document_number','forged'),('document_date','2027-01-01'),('configuration','ru-2026'),
                            ('form_id',0),('form_name',''),('filename',''),('issued_utc',''),('template_sha256','bad'),('size',0)]:
            sample=deepcopy(self.issued);sample['tables']['issued_originals'][0][field]=value
            with self.subTest(issued=field),self.assertRaises(ValueError):witness(sample)
        sample=deepcopy(self.issued);duplicate=deepcopy(sample['tables']['issued_originals'][0]);duplicate['id']=999;sample['tables']['issued_originals'].append(duplicate)
        with self.assertRaises(ValueError):witness(sample)
        sample=deepcopy(self.issued);original=sample['tables']['issued_originals'][0]
        d=next(r for r in sample['tables']['documents']if r['id']==original['document_id']);d['posted']=False
        with self.assertRaises(ValueError):witness(sample)
        sample=deepcopy(self.issued);d=next(r for r in sample['tables']['documents']if r['id']==original['document_id']);d['correction_of']=987654
        with self.assertRaises(ValueError):witness(sample)
        sample=deepcopy(self.received);old=sample['tables']['supplier_originals'][0]['counterparty_id'];other=next(r['id']for r in sample['tables']['counterparties']if r['id']!=old)
        for field,value in [('counterparty_id',other),('source_number','altered-source'),('supplier_vat','DE000000001'),
                            ('supplier_name','altered supplier'),('buyer_name','altered buyer'),('item_name','altered item'),('recorded_utc',''),('size',0)]:
            sample=deepcopy(self.received);sample['tables']['supplier_originals'][0][field]=value
            with self.subTest(received=field),self.assertRaises(ValueError):witness(sample)
        sample=deepcopy(self.received);duplicate=deepcopy(sample['tables']['supplier_originals'][0]);duplicate['id']=999;sample['tables']['supplier_originals'].append(duplicate)
        with self.assertRaises(ValueError):witness(sample)
        for table,fk in [('entries','document_id'),('revision_entries','revision_id')]:
            sample=deepcopy(self.received);receipt=sample['tables']['supplier_originals'][0]
            parent=receipt['document_id' if table=='entries' else 'posting_revision_id']
            row=next(r for r in sample['tables'][table]if r[fk]==parent);row['credit_subconto_id']=other
            with self.subTest(posting=table),self.assertRaises(ValueError):witness(sample)
        sample=deepcopy(self.received);receipt=sample['tables']['supplier_originals'][0]
        row=next(r for r in sample['tables']['revision_lines']if r['revision_id']==receipt['posting_revision_id']);row['quantity_milli']+=1
        with self.assertRaises(ValueError):witness(sample)
        # Actual streaming RPC tamper (unchanged original payload and digest)
        # must discard the whole selected artifact, not just its archive row.
        def forged(body,result):
            if body['o']==PAGE and body['t']=='issued_originals' and result['rows']:result['rows'][0]['v']['document_number']='tampered'
        with self.assertRaises(ValueError):self.export('b',hook=forged)
        self.assert_no_artifact()
        def forged_source(body,result):
            if body['o']==PAGE and body['t']=='supplier_originals' and result['rows']:result['rows'][0]['v']['source_number']='forged source number'
        with self.assertRaises(ValueError):self.export(hook=forged_source)
        self.assert_no_artifact()
    def test_import_chunk_witness_and_unavailable(self):
        w=ArchiveWitness();data=b'bounded source attachment'+bytes(range(256))*8;hash_=sha256(data).hexdigest()
        w.row('import_attachments',{'id':1,'size':len(data),'sha256':hash_})
        w.row('import_attachments',{'id':2,'size':42,'unavailable':'source volume unavailable'})
        for i in range(0,len(data),1533):w.row('import_attachment_chunks',{'attachment_id':1,'id':i+1,'ordinal':i//1533,'data':base64.b64encode(data[i:i+1533]).decode()})
        self.assertEqual(w.finish()['import_attachments'],2)
        with self.assertRaises(ValueError):w.row('import_attachment_chunks',{'attachment_id':2,'id':999,'ordinal':0,'data':'QQ=='})

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--bin-dir',type=Path,default=BIN)
    args=parser.parse_args();BIN=args.bin_dir.resolve();unittest.main(argv=[__file__],verbosity=2)
