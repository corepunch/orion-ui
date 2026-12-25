"""Actual native company-host bindings, restart, backup and authorization checks, synthetic only."""
import argparse
import contextlib
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import urllib.error
import urllib.request
import unittest

TOOLS=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(TOOLS))
import orion_server as server
import orion_server_admin as admin
RUNNER=TOOLS.parent/'build/bin/ledger-run'
SHARE=TOOLS.parent/'apps/ledger/share'

@unittest.skipUnless(RUNNER.is_file(),'real native Ledger host required')
class CompanyProfileTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name)
        self.executable=str(RUNNER);self.resources=str(SHARE)
        self.company=self.init('A');self.other=self.init('B')
        self.pins={}
        for name in ['ledger.accounting','ledger.stockdesk']:
            pin=self.root/(name+'.lock')
            result=subprocess.run([self.executable,'--print-business-profile',name],capture_output=True,check=True)
            pin.write_bytes(result.stdout);self.pins[name]=pin
    def init(self,name):
        dest=self.root/name
        server.initialize(argparse.Namespace(application='ledger',country='DE',state=dest,configuration=None,
                          executable=self.executable,resources=self.resources,source=None))
        return dest
    def get_info(self,path):
        with contextlib.closing(server.Company(path)) as company:return company.status()
    def bind(self,path,name,expected,identity=None):
        return server.bind_profile(argparse.Namespace(state=path,company_id=identity or self.get_info(path)['company_id'],
                  selector=self.pins[name],expect=expected))
    def request(self,cid,command,args=None,rev=0):
        return dict(request_id=cid,command=command,args=args or {},expected_revision=rev)
    def role(self,path,name,role,revoke=False):
        with contextlib.redirect_stdout(io.StringIO()) as capture:
            server.add_user(argparse.Namespace(state=path,user=name,role=role,revoke=revoke))
        return capture.getvalue().strip()
    def test_company_scoping_replay_role_and_restore(self):
        a,b=self.company,self.other
        identity=self.get_info(a)['company_id'];other=self.get_info(b)['company_id']
        self.assertNotEqual(identity,other)
        token=self.role(a,'tester','admin')
        save=self.request('only-once','items.save',{'fields':{'name':'Fixture','sku':'TEST-ONCE'}})
        with contextlib.closing(server.Company(a)) as c:
            actor,role=c.authenticate(token)
            output=c.execute(actor,role,save)
            self.assertTrue(output['ok'],output);self.assertEqual(output['revision'],1)
            self.assertEqual(c.execute(actor,role,save),output)
        legacy=self.root/'old-format'
        admin.backup(a,legacy)
        self.assertEqual(admin.verify(legacy)['format'],1)
        # One deliberately wrong company ID may not apply the selector or change a byte.
        before=(a/'server.json').read_bytes()
        with self.assertRaisesRegex(ValueError,'identity mismatch'):self.bind(a,'ledger.stockdesk','unpinned',other)
        self.assertEqual((a/'server.json').read_bytes(),before)
        stock=self.bind(a,'ledger.stockdesk','unpinned')
        self.assertEqual(self.bind(a,'ledger.stockdesk',stock),stock)
        with self.assertRaisesRegex(ValueError,'profile changed'):self.bind(a,'ledger.accounting','unpinned')
        self.assertEqual(self.get_info(a)['profile_receipt'],stock)
        self.assertNotIn('business_profile',self.get_info(b))
        profile_req=self.request('capability','capabilities.list',rev=1)
        with contextlib.closing(server.Company(a)) as c:
            actor,role=c.authenticate(token)
            with self.assertRaises(server.Refusal) as denial:c.execute(actor,role,save)
            self.assertEqual(denial.exception.status,403)  # deny prior receipt before consulting cache
            self.assertEqual(c.execute(actor,role,profile_req)['result']['profile'],'ledger.stockdesk')
            with self.assertRaises(server.Refusal):c.execute(actor,role,self.request('hidden','journal.list',rev=1))
            self.assertEqual(c.status()['revision'],1)
            self.role(a,'tester','admin',True)
            with self.assertRaises(server.Refusal) as denial:c.authenticate(token)
            self.assertEqual(denial.exception.status,401)  # HTTP handler uses this check on every request
        # Even cached commands cannot be served if the local pin's native host is absent.
        original=(a/'server.json').read_bytes()
        bad_config=json.loads(original);del bad_config['executable'];(a/'server.json').write_text(json.dumps(bad_config))
        with self.assertRaisesRegex(ValueError,'matching Ledger executable'):server.Company(a)
        (a/'server.json').write_bytes(original)
        bundle=self.root/'pinned-format'
        admin.backup(a,bundle)
        info=admin.verify(bundle)
        self.assertEqual(info['format'],2);self.assertTrue(info['company']['application'] not in server.POLICIES)
        binding=info['company']['business_profile']
        self.assertEqual(binding['company_id'],identity)
        self.assertEqual(binding['lock'].encode(),self.pins['ledger.stockdesk'].read_bytes())
        self.assertNotIn(str(a),json.dumps(info));self.assertNotIn(token,json.dumps(info))
        failed=self.root/'wrong-binary'
        with self.assertRaisesRegex(ValueError,'exact release'):admin.restore(bundle,failed,sys.executable,SHARE)
        self.assertFalse(failed.exists())
        with (bundle/'manifest.json').open() as f:raw=f.read()
        for kind in ('wrong-company','downgrade','bad-sha','strip','old-manifest'):
            bad=json.loads(raw)
            if kind=='wrong-company':bad['company']['business_profile']['company_id']=other
            elif kind=='downgrade':bad['format']=1
            elif kind=='bad-sha':bad['company']['business_profile']['sha256']='0'*64
            elif kind=='strip':del bad['company']['business_profile']
            else:
                bad['format']=1;bad['company']['application']='ledger';del bad['company']['business_profile']
            (bundle/'manifest.json').write_text(json.dumps(bad))
            with self.assertRaises(ValueError):admin.verify(bundle)
        (bundle/'manifest.json').write_text(raw)
        restored=self.root/'restored';admin.restore(bundle,restored,RUNNER,SHARE)
        self.assertEqual(json.loads((restored/'users.json').read_text()),[])
        with contextlib.closing(server.Company(restored)) as c:
            self.assertEqual((c.company_id,c.status()['profile_receipt'],c.status()['revision']),(identity,stock,1))
            self.assertEqual(c.execute('tester','admin',profile_req)['result']['profile'],'ledger.stockdesk')
            rows=c.execute('aud','auditor',self.request('list1','catalogs.list',{'table':'items'},rev=1))
            self.assertEqual([r['sku'] for r in rows['result']],['TEST-ONCE'])
        # Switch the original back to the full service; an old receipt cannot
        # bypass retiring/adding permissions or repeat a completed posting.
        full=self.bind(a,'ledger.accounting',stock);self.assertNotEqual(stock,full)
        with contextlib.closing(server.Company(a)) as c:
            with self.assertRaises(server.Refusal) as reused:c.execute('tester','admin',save)
            self.assertEqual(reused.exception.status,409)
            newtoken=self.role(a,'tester','auditor');actor,role=c.authenticate(newtoken)
            with self.assertRaises(server.Refusal) as lowered:c.execute(actor,role,save)
            self.assertEqual(lowered.exception.status,403)
            self.assertEqual(c.status()['revision'],1)
            inventory=c.execute(actor,role,self.request('confirm','catalogs.list',{'table':'items'},rev=1))
            self.assertEqual(len(inventory['result']),1)
        old_restore=self.root/'old-restored';admin.restore(legacy,old_restore,RUNNER,SHARE)
        self.assertNotIn('business_profile',self.get_info(old_restore))
        self.assertEqual(self.get_info(old_restore)['company_id'],identity)

    def test_authenticated_loopback_status_and_revoked_retry(self):
        path=self.company
        token=self.role(path,'operator','admin')
        self.bind(path,'ledger.stockdesk','unpinned')
        with contextlib.closing(server.Company(path)) as company:
            try: httpd=server.BusinessServer(('127.0.0.1',0),server.Handler)
            except PermissionError:self.skipTest('local loopback is not permitted in this testing environment')
            httpd.company=company
            thread=threading.Thread(target=httpd.serve_forever,daemon=True);thread.start()
            base=f'http://127.0.0.1:{httpd.server_port}/v1'
            def fetch(route,req=None):
                body=json.dumps(req).encode() if req else None
                with urllib.request.urlopen(urllib.request.Request(base+'/'+route,data=body,
                    headers={'Authorization':'Bearer '+token,'Content-Type':'application/json'}),timeout=5) as reply:
                    return json.loads(reply.read())
            try:
                status=fetch('status')
                self.assertEqual(status['commands'],['capabilities.list','catalogs.list','stock.balance'])
                req=self.request('same-id','capabilities.list')
                capabilities=fetch('command',req)
                self.assertEqual(capabilities['result']['profile'],status['business_profile'])
                denied=self.request('no-write','items.save',{'fields':{'name':'Must not save','sku':'DENIED'}})
                with self.assertRaises(urllib.error.HTTPError) as e:fetch('command',denied)
                self.assertEqual(e.exception.code,403)
                self.assertEqual(fetch('command',req),capabilities)
                self.role(path,'operator','admin',True)
                with self.assertRaises(urllib.error.HTTPError) as e:fetch('command',req)
                self.assertEqual(e.exception.code,401)
                self.assertEqual(company.status()['revision'],0)
            finally:
                httpd.shutdown();httpd.server_close();thread.join(timeout=3)

if __name__=='__main__':unittest.main()
