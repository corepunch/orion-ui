"""Real loopback/native ledger + restore, only synthetic disposable books; no cloud service."""
import argparse
import contextlib
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import unittest
import urllib.request
import urllib.error
import xml.etree.ElementTree as ET

TOOLS=Path(__file__).resolve().parents[1]
ROOT=TOOLS.parent
sys.path.insert(0,str(TOOLS))
import orion_server as server
import orion_server_admin as admin
RUNNER = ROOT/'build/bin/ledger-run'
SHARE = ROOT/'apps/ledger/share'
class CountryServiceTests(unittest.TestCase):
    def setUp(self):
        tmp=tempfile.TemporaryDirectory();self.addCleanup(tmp.cleanup)
        self.root=Path(tmp.name)
        self.serial=0
    def add(self,path,role):
        with contextlib.redirect_stdout(io.StringIO()) as f:
            server.add_user(argparse.Namespace(state=path,user='qa-'+role,role=role,revoke=False))
        return f.getvalue().strip()
    @contextlib.contextmanager
    def serve(self,path):
        with contextlib.closing(server.Company(path)) as company, server.BusinessServer(('127.0.0.1',0),server.Handler) as httpd:
            httpd.company=company
            thread=threading.Thread(target=httpd.serve_forever,args=(.01,),daemon=True);thread.start()
            self.url=f'http://127.0.0.1:{httpd.server_port}/v1/'
            try:yield company
            finally:httpd.shutdown();thread.join(2)
    def http(self,token,command=None,args=None,revision=0,status=200):
        self.serial+=1
        data=None if command is None else json.dumps(dict(request_id=f'qa-{self.serial}',expected_revision=revision,command=command,args=args or {})).encode()
        req=urllib.request.Request(self.url+('command' if command else 'status'),data=data,headers={'Authorization':'Bearer '+token,'Content-Type':'application/json'})
        # The test never consults proxy environment or reaches another host.
        opener=urllib.request.build_opener(urllib.request.ProxyHandler({}))
        try:f=opener.open(req,timeout=20)
        except urllib.error.HTTPError as e:f=e
        with f:self.assertEqual(f.status,status);return json.load(f)
    def call(self,c,token,command,args=None,ok=True,status=200):
        prev=c.status()['revision'];body=self.http(token,command,args,prev,status)
        if status==200:self.assertIs(body.get('ok'),ok,body)
        if not ok or status!=200:self.assertEqual(c.status()['revision'],prev)
        return body.get('result')
    def bytes(self,c):
        cur=c.db.execute('SELECT snapshot FROM current').fetchone()[0]
        return (c.root/'snapshots'/cur/'infobase.xml').read_bytes()
    def workflow(self,country):
        code=country.lower()+'-2026';source=self.root/'source';source.mkdir()
        t=ET.parse(SHARE/'configurations'/code/'demo.xml');raw=t.getroot()
        kind,reference,units,price,vatid,supply,issue,net,vat=('gb_once_sent','QA dispatch 230',1,'100.00',1,'2027-03-20','2027-04-04',10000,2000) if country=='GB' else ('ie_table_meal','QA table service 17',2,'24.99',3,'2027-01-01','2027-01-01',4998,450)
        raw.find('counterparties/counterparty').set('vat_id','GB999999982' if country=='GB' else 'IE9999998Y')
        if country=='IE':
            ET.SubElement(raw.find('items'),'item',id='3',sku='QA-MEAL',name='Prepared hot meal served at restaurant table',kind='service',unit_id='2',vat_rate_id='0',price='0')
        init=source/'infobase.xml';t.write(init,encoding='utf-8',xml_declaration=True);original=init.read_bytes()
        dest=self.root/'company';server.initialize(argparse.Namespace(state=dest,application='ledger',country=country,configuration=None,executable=RUNNER,resources=SHARE,source=source))
        tokens={r:self.add(dest,r) for r in ('accountant','admin','auditor')};writer=tokens['accountant'];auditor=tokens['auditor']
        line=dict(item_id=1 if country=='GB' else 3,vat_rate_id=vatid,quantity=str(units),price=price)
        base=dict(doc_type_id=2,counterparty_id=1,date=issue,supply_date=supply,tax_date=supply,due_date=issue,
                  supply_facts=dict(kind=kind,scheme='ordinary',reference=reference),lines=[line])
        with self.serve(dest) as c:
            status=self.http(auditor);self.assertEqual((status['country'],status['configuration']),(country,code))
            self.call(c,tokens['admin'],'maintenance.upgrade')
            before=self.bytes(c)
            self.call(c,auditor,'documents.create',base,ok=False,status=403)
            invalid=[dict(doc_type_id=1),dict(doc_type_id=3),dict(supply_facts=None),dict(supply_facts={}),dict(supply_facts=dict(base['supply_facts'],reference='  ')),dict(supply_facts=dict(base['supply_facts'],reference='invalid\x00tail')),dict(supply_facts=dict(base['supply_facts'],reference='x'*256)),dict(supply_facts=dict(base['supply_facts'],reference=123)),dict(supply_facts=dict(base['supply_facts'],kind='services')),dict(supply_facts=dict(base['supply_facts'],scheme='cash')),dict(supply_facts=dict(base['supply_facts'],approval=True)),dict(currency='USD'),dict(lines=[dict(line,price='0')]),dict(lines=[dict(line,quantity='1\x00x')]),dict(lines=[dict(line,vat_rate_id=2)])]
            for change in invalid:
                args=dict(base,**change)
                if change=={'supply_facts':None}:del args['supply_facts']
                with self.subTest(country=country,change=repr(change)):
                    self.call(c,writer,'documents.create',args,ok=False);self.assertEqual(self.bytes(c),before)
            doc=self.call(c,writer,'documents.create',base)
            # No new classification is inferred on update; an explicitly
            # identical reference and unchanged, revalidated lines are accepted.
            self.call(c,writer,'documents.update',dict(**doc,counterparty_id=1,date=issue,supply_facts=base['supply_facts']))
            self.call(c,writer,'documents.replace_lines',dict(**doc,lines=[line]))
            draft_bytes=self.bytes(c)
            self.assertIn(b'QA ',draft_bytes)
            def row(company,tok):return next(r for r in self.call(company,tok,'documents.list') if r['id']==doc['document_id'])
            def check(company,tok,posted):
                v=row(company,tok)
                self.assertEqual((v['posted'],v['supply_kind'],v['tax_scheme'],v['comment'],v['supply_date'],v['tax_date'],v['date']),(posted,kind,'ordinary',reference,supply,supply,issue))
                self.assertEqual(tuple(map(int,(v['amount_minor'],v['vat_minor'],v['total_minor']))),(net,vat,net+vat))
                entries=[x for x in self.call(company,tok,'journal.list') if x['document_id']==doc['document_id']]
                self.assertEqual(sorted(int(x['amount_minor']) for x in entries),sorted([net,vat]) if posted else [])
                self.assertEqual(len(self.call(company,tok,'documents.history',doc)),int(posted))
            check(c,auditor,False)
            for cmd,bad in [('documents.replace_lines',dict(**doc,lines=[dict(line,price='0.00')])),('documents.replace_lines',dict(**doc,lines=[line],extra='ignored?')),('documents.update',dict(**doc,counterparty_id=1,date=issue,supply_facts=dict(base['supply_facts'],reference='Different approval')))]:
                self.call(c,writer,cmd,bad,ok=False);self.assertEqual(self.bytes(c),draft_bytes)
            self.call(c,auditor,'documents.post',doc,ok=False,status=403);self.assertEqual(self.bytes(c),draft_bytes)
        with self.serve(dest) as c:
            check(c,auditor,False)
            self.call(c,writer,'documents.post',doc);check(c,auditor,True)
            posted_bytes=self.bytes(c);revision=c.status()['revision'];identity=c.company_id
            self.call(c,writer,'documents.reverse',dict(**doc,date=issue,reason='test'),ok=False);self.assertEqual(self.bytes(c),posted_bytes)
        bundle=self.root/'backup';admin.backup(dest,bundle)
        manifest=admin.verify(bundle);self.assertEqual((manifest['company']['country'],manifest['company']['configuration'],manifest['revision']),(country,code,revision))
        mp=bundle/'manifest.json';pristine=mp.read_bytes()
        bad=json.loads(pristine);bad['company']['configuration']='ie-2026' if country=='GB' else 'gb-2026';mp.write_text(json.dumps(bad))
        wrong=self.root/'wrong-restore'
        with self.assertRaises(ValueError):admin.restore(bundle,wrong,RUNNER,SHARE)
        self.assertFalse(wrong.exists());mp.write_bytes(pristine)
        restored=self.root/'restored';admin.restore(bundle,restored,RUNNER,SHARE)
        self.assertEqual(json.loads((restored/'users.json').read_text()),[])
        with self.serve(restored) as c:
            self.http(writer,status=401)
            new=self.add(restored,'auditor')
            self.assertEqual(c.company_id,identity);self.assertEqual(self.bytes(c),posted_bytes);check(c,new,True)
            self.call(c,new,'documents.create',base,ok=False,status=403)
        self.assertEqual(init.read_bytes(),original)
    def test_british_cross_quarter_synthetic_native_and_restore(self):self.workflow('GB')
    def test_irish_served_meal_synthetic_native_and_restore(self):self.workflow('IE')
    def test_unqualified_apps_countries_configurations_and_generated_views(self):
        released=server.jurisdictions
        self.assertEqual(set(released.MATRIX['ledger']),{'RU','DE','GB','IE'})
        self.assertEqual(released.MATRIX['lodge'],{'RU':'RUB','DE':'EUR'})
        self.assertEqual((ROOT/'share/lua/orion/ledger_jurisdictions.lua').read_text(),released.generate('lua'))
        for app,c,code in [('lodge','GB',None),('lodge','IE',None),('ledger','MT',None),('ledger','NZ',None),('ledger','GB','ie-2026'),('ledger','IE','gb-2026'),('ledger','RU','ru-2003')]:
            target=self.root/(c+(code or ''))
            with self.assertRaises(ValueError):server.initialize(argparse.Namespace(state=target,application=app,country=c,configuration=code,executable=RUNNER,resources=SHARE,source=None))
            self.assertFalse(target.exists())
        for cfg in ['mt-2026','nz-2026','de-2003']:
            target=self.root/('bad-'+cfg)
            r=subprocess.run([RUNNER,'--data',target,'--config',cfg,'--request',self.root/'nonexistent.json','--write'],capture_output=True,timeout=8)
            self.assertEqual(r.returncode,2);self.assertFalse(target.exists())
        # A mispackaged resource directory cannot turn UK commands into a
        # German book. Host checks the source's own canonical accounting ID.
        resources=self.root/'wrong-share'
        cfg=resources/'configurations/gb-2026/configuration.lua';cfg.parent.mkdir(parents=True)
        cfg.write_bytes((SHARE/'configurations/de-2026/configuration.lua').read_bytes())
        target=self.root/'mismatch-source'
        r=subprocess.run([RUNNER,'--data',target,'--config','gb-2026','--request',self.root/'not-a-command','--share',resources,'--write'],capture_output=True,timeout=8)
        self.assertEqual(r.returncode,2);self.assertEqual(json.loads(r.stdout)['error'],'configuration identity mismatch')
        self.assertFalse((target/'infobase.xml').exists())
if __name__=='__main__':unittest.main()
