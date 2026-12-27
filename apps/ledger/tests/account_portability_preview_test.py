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
import runpy
import sqlite3
import subprocess
import tempfile
import time
import threading
from unittest.mock import patch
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
import main as function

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
        # Execute the actual dry-built Function entrypoint from its package.
        # The independent packaged-import test also verifies no parent cwd or
        # sibling path is needed in a fresh interpreter.
        cls.package=Path(cls.base.name)/'function-package'
        provider=ROOT/'apps/ledger/appwrite/normalized'
        subprocess.run([sys.executable,'-B',str(provider/'package_function.py'),str(cls.package)],check=True,capture_output=True,timeout=60)
        for name in ('main.py','account_auth.py','account_portability.py','store.py','rest.py','schema.py'):
            assert (cls.package/name).read_bytes()==(provider/name).read_bytes()
        cls.package_main=staticmethod(runpy.run_path(str(cls.package/'main.py'))['main'])
        if str(cls.package) in sys.path:sys.path.remove(str(cls.package))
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
    def native_export(self,proof='a',hook=None,enabled=True,client_gate=True,server_gate=True,guest=False):
        """Real C/Lua session + writer and actual Function entrypoint over an
        isolated synthetic HTTP seam. Never invokes libcurl or real Appwrite.
        """
        share=self.work/'native-share'/'ledger';share.mkdir(parents=True,exist_ok=True)
        built=ROOT/'build/share/ledger'
        for name in ('appwrite_v5.lua','appwrite-v5-client.lua','appwrite-v5-schema.json','appwrite-v5-account-export.lua'):
            shutil.copyfile(built/name,share/name)
        json_path=share.parent/'orion/lua/orion/json.lua';json_path.parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(ROOT/'share/lua/orion/json.lua',json_path)
        config={'project_id':'fixture-project','enabled':enabled,'public_demo':guest,'function_id':'ledger-v5','demo_function_id':'ledger-demo',
                'reviewed_example':'ru-2026' if guest else None,'reviewed_example_name':'Romashka' if guest else None,'account_export_preview':client_gate}
        (share/'appwrite-v5.json').write_text(json.dumps(config))
        account,session,_=deepcopy(self.actors[proof]);account['phone']=''
        if guest:account['email']='';session['provider']='anonymous'
        environment={'LEDGER_V5_PREVIEW_ENABLED':'isolated-qualification-only','APPWRITE_FUNCTION_API_ENDPOINT':'https://test.cloud.appwrite.io/v1',
            'APPWRITE_FUNCTION_PROJECT_ID':'synthetic','LEDGER_V5_ISOLATED_DATABASE':'ledger-normalized-test'}
        if server_gate:environment['LEDGER_V5_ACCOUNT_EXPORT_PREVIEW']='isolated-read-only'
        auth_calls=[]
        def transport(endpoint,project,headers,deadline):
            if 'X-Appwrite-JWT' in headers:
                self.assertEqual(headers,{'X-Appwrite-JWT':'synthetic-jwt'})
                def request(method,path,body):
                    self.assertEqual(method,'GET');self.assertIsNone(body);auth_calls.append(path)
                    if path=='/account':return deepcopy(account)
                    if path=='/account/sessions/current':return deepcopy(session)
                    raise AssertionError(path)
                return request
            self.assertEqual(headers,{'X-Appwrite-Key':'synthetic-dynamic'});return ReadOnlyREST(self.path)
        class Res:
            @staticmethod
            def json(body,status,headers):return body,status,headers
        class Context:res=Res()
        class Req:headers={'x-appwrite-user-jwt':'synthetic-jwt','x-appwrite-key':'synthetic-dynamic','x-appwrite-user-id':'forged'}
        native_env=dict(os.environ)
        with patch.dict(os.environ,environment,clear=True),patch.dict(self.package_main.__globals__,{'transport':transport}),patch.object(function.time,'time',lambda:NOW):
            with subprocess.Popen([str(BIN/'test_ledger_appwrite_romashka_test'),'--wrapper-account-export',str(share),str(self.output),'guest' if guest else 'ordinary'],
                cwd=ROOT,env=native_env,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,bufsize=1) as proc:
                timer=threading.Timer(180,proc.kill);timer.daemon=True;timer.start()
                try:
                    for raw in proc.stdout:
                        if 'ROMASHKA_RPC ' not in raw:continue
                        msg=json.loads(raw.split('ROMASHKA_RPC ',1)[1]);self.assertEqual(msg['operation'],'__http');http=msg['request'];path=http['path'];method=http['method']
                        if path in ('/account/sessions/email','/account/sessions/anonymous') and method=='POST':code,body=201,{'$id':'synthetic-session'}
                        elif path=='/account' and method=='GET':code,body=200,account
                        elif path=='/account/sessions/current' and method=='GET':code,body=200,session
                        elif path=='/account/sessions/current' and method=='DELETE':code,body=204,None
                        elif path=='/functions/ledger-v5/executions' and method=='POST':
                            envelope=json.loads(http['body']);inner=json.loads(envelope['body']);self.calls.append(deepcopy(inner))
                            self.assertIn(inner['o'],(LIST,OPEN,PAGE));req=Req();req.body_text=envelope['body'];ctx=Context();ctx.req=req
                            response,status,_=self.package_main(ctx)
                            if status==200 and hook:
                                try:hook(inner,response['result'])
                                except ConnectionError:
                                    proc.stdin.write(json.dumps({'ok':False,'error':'Synthetic export connection lost'})+'\n');proc.stdin.flush();continue
                            code,body=201,{'status':'completed','responseStatusCode':status,'responseBody':json.dumps(response,ensure_ascii=False,separators=(',',':'))}
                        else:raise AssertionError((method,path))
                        value={'code':code,'raw':json.dumps(body,ensure_ascii=False,separators=(',',':'))if body is not None else '', 'retry':0}
                        proc.stdin.write(json.dumps({'ok':True,'value':value},ensure_ascii=False,separators=(',',':'))+'\n');proc.stdin.flush()
                    status=proc.wait(timeout=10);error=proc.stderr.read()
                finally:timer.cancel()
        if self.calls and server_gate:self.assertEqual(auth_calls.count('/account/sessions/current'),len(self.calls))
        return status,error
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
    def test_native_lua_c_two_books_and_issued(self):
        before=self.inspect();status,error=self.native_export();self.assertEqual(status,0,error)
        self.assertEqual(before,self.inspect());self.read_archive({k:self.expected[k] for k in (self.ru_key,self.received_key)})
        self.output.unlink();self.calls=[];status,error=self.native_export('b');self.assertEqual(status,0,error)
        self.assertEqual(before,self.inspect());self.read_archive({self.foreign_key:self.issued})
    def test_native_lua_c_disabled_guest_and_forced_refusal(self):
        before=self.inspect();status,error=self.native_export(client_gate=False);self.assertEqual(status,3,error);self.assertEqual(self.calls,[]);self.assert_no_artifact()
        status,error=self.native_export(enabled=False,guest=True);self.assertEqual(status,3,error);self.assertEqual(self.calls,[]);self.assert_no_artifact()
        status,error=self.native_export(server_gate=False);self.assertEqual(status,3,error);self.assertEqual(len(self.calls),1);self.assert_no_artifact();self.calls=[]
        status,error=self.native_export('bad');self.assertEqual(status,3,error);self.assert_no_artifact();self.calls=[]
        def corrupt(body,result):
            if body['o']==PAGE and body['t']=='issued_originals' and result['rows']:result['rows'][0]['v']['document_number']='tampered'
        status,error=self.native_export('b',hook=corrupt);self.assertEqual(status,3,error);self.assert_no_artifact()
        self.assertEqual(before,self.inspect())
    def test_native_lua_c_forged_cursor_source_and_network(self):
        before=self.inspect();other=self.status('b',{'o':LIST})[1]['result']['next'];forged=False
        def cross_cursor(body,result):
            nonlocal forged
            if not forged and body['o']==LIST:result['next']=other;forged=True
        status,error=self.native_export(hook=cross_cursor);self.assertEqual(status,3,error);self.assertTrue(forged);self.assert_no_artifact();self.calls=[]
        def source(body,result):
            if body['o']==PAGE and body['t']=='supplier_originals' and result['rows']:result['rows'][0]['v']['source_number']='forged retained source ID'
        status,error=self.native_export(hook=source);self.assertEqual(status,3,error);self.assertIn('Retained supplier source',error);self.assert_no_artifact();self.calls=[]
        def lost(body,result):
            if body['o']==PAGE:raise ConnectionError('synthetic native transport loss')
        status,error=self.native_export(hook=lost);self.assertEqual(status,3,error);self.assertIn('Synthetic export connection lost',error);self.assert_no_artifact()
        self.assertEqual(before,self.inspect())
    def test_native_lua_c_revision_race_and_existing_target(self):
        changed=False
        def revise(body,result):
            nonlocal changed
            if not changed and body['o']==PAGE:
                changed=True;b=body['b'];account=ACCOUNT
                self.assertEqual(self.factory(account).save(account,b,1,'native-route-race',[['counterparties',1,'u',{'name':'Synthetic native preview race'}]])['r'],2)
        status,error=self.native_export(hook=revise);self.assertEqual(status,3,error);self.assertTrue(changed);self.assert_no_artifact()
        self.calls=[];sentinel=b'independent existing output';self.output.write_bytes(sentinel)
        status,error=self.native_export();self.assertEqual(status,3,error);self.assertEqual(self.calls,[]);self.assertEqual(self.output.read_bytes(),sentinel)
        self.assertEqual(list(self.dest.iterdir()),[self.output]);self.output.unlink();self.calls=[]
        appeared=False
        def concurrent_target(body,result):
            nonlocal appeared
            if not appeared and body['o']==PAGE:
                self.assertEqual(len(list(self.dest.glob('.ledger-account-export-*.tmp'))),1)
                self.assertFalse(self.output.exists());self.output.write_bytes(sentinel);appeared=True
        status,error=self.native_export(hook=concurrent_target);self.assertEqual(status,3,error);self.assertTrue(appeared)
        self.assertEqual(self.output.read_bytes(),sentinel);self.assertEqual(list(self.dest.iterdir()),[self.output])
    def test_native_server_gate_owner_public_and_disabled(self):
        with self.assertRaises(ValueError):function.account_export_enabled({'LEDGER_V5_ACCOUNT_EXPORT_PREVIEW':'isolated-read-only'},None)
        for key in ('LEDGER_V5_OWNER_QA_ENABLED','LEDGER_V5_PUBLIC_DEMO_ENABLED'):
            env={'LEDGER_V5_ACCOUNT_EXPORT_PREVIEW':'isolated-read-only','LEDGER_V5_PREVIEW_ENABLED':'isolated-qualification-only',key:'test'}
            with self.assertRaises(ValueError):function.account_export_enabled(env,('endpoint','project','db',None,frozenset()))
        self.assertFalse(function.account_export_enabled({},None))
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
