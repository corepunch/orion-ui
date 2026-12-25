"""Real POSIX workbench processes and private writable workspace, simulated transport only."""
import datetime, json, os, shutil, signal, subprocess, sys, tempfile, time, unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[3]
APP=ROOT/'apps/ledger'
CLI=APP/'tools/marketplace_workbench.lua'
LUA=shutil.which('lua5.4') or shutil.which('lua')
START=1800000000
def at(n):
    return datetime.datetime.fromtimestamp(n,datetime.timezone.utc).strftime('%Y-%m-%dT%H:%M:%S.000Z')
class Checkpoint(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.d=Path(self.temp.name);self.w=self.d/'store';self.w.mkdir(mode=0o700)
        self.config=self.d/'options'; self.control=self.d/'control';self.log=self.d/'request'
        self.options={'environment':'sandbox','account':'store-a','seller_user_id':'synthetic-user-A',
                      'initial_from_epoch':START,'page_size':1,'max_pages':5}
        self.config.write_text(json.dumps(self.options))
        header=self.d/'headers';header.write_text('Authorization: Bearer synthetic-only\n');header.chmod(0o600)
        mock=self.d/'curl'
        mock.write_text('#!'+sys.executable+'\n'+'''import json,os,sys,time,urllib.parse
from pathlib import Path
d=Path(os.environ['FIXTURE'])
assert '@-' in sys.argv and 'Authorization: Bearer synthetic-only' in sys.stdin.buffer.read().decode()
assert not any('synthetic-only' in arg for arg in sys.argv)
scenario=json.loads((d/'control').read_text())
url=next(x for x in sys.argv[1:] if x.startswith('https://'))
parsed=urllib.parse.urlparse(url);query=urllib.parse.parse_qs(parsed.query)
with (d/'request').open('a') as f:f.write(url+'\\n')
assert parsed.scheme=='https'
code=200
if parsed.netloc=='apiz.sandbox.ebay.com' and parsed.path=='/commerce/identity/v1/user':
    code=scenario.get('identity_status',200)
    if scenario.get('rotate_after_identity'):(d/'headers').write_text('Authorization: Bearer different-account-token\\n')
    body={'userId':scenario.get('identity','synthetic-user-A'),'email':'private-identity-detail@example.invalid',
          'businessAccount':{'phone':'PRIVATE IDENTITY PROFILE'}}
else:
    assert parsed.netloc=='api.sandbox.ebay.com' and parsed.path=='/sell/fulfillment/v1/order'
    assert query['filter'][0].startswith('lastmodifieddate:[') and query['limit']==['1']
    offset=int(query['offset'][0]);items=scenario.get('orders',[])
    if os.environ.get('PAUSE') and offset==0:
        (d/'paused').touch()
        for i in range(160):
            if (d/'resume').exists():break
            time.sleep(.025)
        else:sys.exit(1)
    if scenario.get('fail_page')==offset:code=scenario.get('code',429);body={'text':'PRIVATE ERROR BODY'}
    else:
        body={'total':len(items),'offset':offset,'orders':items[offset:offset+1]}
        if scenario.get('warning'):body['warnings']=[{'message':'PRIVATE WARNING BODY'}]
        if scenario.get('change_total') and offset>0:body['total']+=1
print(json.dumps(body)+'\\n'+str(code),end='')
''')
        mock.chmod(0o700)
        self.wrapper=self.d/'clock.lua';self.wrapper.write_text("""
local path=table.remove(arg,1);arg[0]=path
local epoch=assert(tonumber(os.getenv('SYNTHETIC_CLOCK')))
local prev=os.time;os.time=function(t) if t then return prev(t) end;return epoch end
if os.getenv('REJECT_RENAME') then
 local rename=os.rename;os.rename=function(a,b) if b:match('/state%.json$') then return nil end;return rename(a,b) end
end
dofile(path)
""")
        self.base=dict(os.environ,PATH=str(self.d)+os.pathsep+os.environ.get('PATH',''),FIXTURE=str(self.d),ORION_EBAY_HEADERS=str(header))
        self.raw=json.loads((APP/'tests/fixtures/marketplaces/ebay.json').read_text())['orders'][0]['orders'][0]
        self.raw['creationDate']=at(START-150*86400) # stock work started long before the modification window
    def order(self,id='O1',when=START+86300,pending=False):
        row=json.loads(json.dumps(self.raw));row['orderId']=id;row['lastModifiedDate']=at(when)
        if pending:row['cancelStatus']['cancelState']='CANCEL_REQUESTED'  # pending/unknown must HOLD, never infer a refund
        return row
    def scenario(self,**values):self.control.write_text(json.dumps(values))
    def runcli(self,*args,clock=START+3*86400,fail=False,background=False,**env):
        self.assertTrue(LUA,'Lua 5.4 CLI is required')
        p=subprocess.Popen([LUA,str(self.wrapper),str(CLI),str(self.w),*args],stdout=subprocess.PIPE,stderr=subprocess.PIPE,
            env=dict(self.base,SYNTHETIC_CLOCK=str(clock),**env),start_new_session=True)
        if background:return p
        out,err=p.communicate(timeout=10)
        self.assertEqual(p.returncode!=0,fail,(p.returncode,out,err))
        self.assertNotIn(b'PRIVATE',out+err);self.assertNotIn(b'synthetic-only',out+err)
        return err.decode() if fail else json.loads(out)
    def pull(self,**opts):return self.runcli('pull-ebay',str(self.config),**opts)
    def rawstate(self):return (self.w/'state.json').read_bytes()
    def state(self):return json.loads(self.rawstate())
    def initial(self):
        self.scenario(orders=[self.order(),self.order('O2',START+86200)])
        a=self.pull();self.assertEqual(a['inserted'],2);self.assertEqual(a['through'],START+86400)
        return self.rawstate()
    def test_account_window_pick_cancel_review_crash_and_restart(self):
        self.initial()
        # The real fixture variant is a provider ID; map the exact normalized value, not its colored display.
        row=self.state()['orders']['O1'];variant=row['source']['lines'][0].get('variant','')
        self.runcli('map','0007',variant,'item-7','0000123')
        self.runcli('scan','O1','0000123','scan-1')
        old=self.rawstate();self.scenario(orders=[self.order(when=START+86411,pending=True)])
        self.assertIn('publish',self.pull(clock=START+3*86400+1,fail=True,REJECT_RENAME='1'))
        self.assertEqual(self.rawstate(),old)
        self.pull(clock=START+3*86400+1)
        updated=self.state()['orders']['O1'];self.assertFalse(updated['source']['eligible']);self.assertTrue(updated['review'])
        self.assertEqual(list(updated['picked'].values()),[1]);self.assertEqual(list(updated['previous_picks'].values())[0]['picked'],1)
        self.assertEqual(self.state()['orders']['O2']['revision'],1) # omission does not signal cancellation
        self.runcli('pack','O1',fail=True)
        q=(self.log.read_text());self.assertNotIn('creationdate',q)
        self.assertIn('%5B'+at(START+86400-3600).replace('.000Z','Z').replace(':','%3A'),q)
        self.scenario(orders=[]);before=self.state()['orders'];self.pull(clock=START+4*86400)
        self.assertEqual(self.state()['orders'],before)
        self.assertNotIn(b'PRIVATE',self.rawstate());self.assertNotIn(b'private-identity',self.rawstate())
        self.assertNotIn(b'synthetic-only',self.rawstate())
    def test_wrong_identity_pagination_warnings_epoch_and_stale_control(self):
        previous=self.initial()
        for opts in ({'identity':'wrong','orders':[]},{'orders':[self.order(),self.order('O2')],'fail_page':1},
            {'orders':[self.order(),self.order('O2')],'change_total':True},{'orders':[self.order(),self.order()]},
            {'orders':[self.order()],'warning':True},{'orders':[self.order(when=START+1)]}):
            self.scenario(**opts);self.pull(fail=True);self.assertEqual(self.rawstate(),previous)
        self.scenario(orders=[self.order(when=START+86250)]) # old overlapping order after a newer captured revision
        result=self.pull(clock=START+3*86400+2);self.assertEqual(result['stale'],1);self.assertEqual(self.state()['orders']['O1']['provider_modified'],at(START+86300))
        self.options['account']='other';self.config.write_text(json.dumps(self.options));before=self.rawstate();self.pull(fail=True);self.assertEqual(self.rawstate(),before)
        self.options['account']='store-a';self.config.write_text(json.dumps(self.options));self.pull(clock=START+90*86400,fail=True);self.assertEqual(self.rawstate(),before)
    def test_invalid_times_and_failed_identity_never_advance(self):
        before=self.initial();self.log.write_text('')
        self.scenario(orders=[],identity_status=401);self.pull(fail=True)
        self.assertEqual(self.rawstate(),before);self.assertEqual(len(self.log.read_text().splitlines()),1)
        for invalid in [None,'2026-02-31T12:00:00Z','2027-01-15T08:00:00.12345Z']:
            row=self.order()
            if invalid is None:del row['lastModifiedDate']
            else:row['lastModifiedDate']=invalid
            self.scenario(orders=[row]);self.pull(fail=True);self.assertEqual(self.rawstate(),before)
        self.scenario(orders=[self.order('lower',when=START+86400-3600),self.order('upper',when=START+2*86400)])
        self.assertEqual(self.pull()['inserted'],2)
    def test_concurrent_scan_and_compare_and_swap(self):
        self.initial();self.scenario(orders=[self.order(when=START+86408,pending=True)])
        self.log.write_text('');p=self.pull(clock=START+3*86400+2,background=True,PAUSE='1')
        try:
            for _ in range(100):
                if (self.d/'paused').exists():break
                time.sleep(.035)
            self.assertTrue((self.d/'paused').exists());self.assertFalse((self.w/'.writer').exists())
            variant=self.state()['orders']['O1']['source']['lines'][0].get('variant','')
            self.runcli('map','0007',variant,'item-7','0000123');self.runcli('scan','O1','0000123','scan-concurrent')
            self.pull(clock=START+3*86400+3);winning=self.rawstate()
            (self.d/'resume').touch();out,err=p.communicate(timeout=9)
            self.assertNotEqual(p.returncode,0);self.assertIn(b'checkpoint changed',err);self.assertEqual(self.rawstate(),winning)
            self.assertEqual(list(self.state()['orders']['O1']['picked'].values()),[1])
        finally:
            if p.poll() is None:os.killpg(p.pid,signal.SIGKILL);p.communicate()
    def test_rotating_credential_file_cannot_mix_sellers_within_pull(self):
        self.scenario(orders=[self.order()],rotate_after_identity=True)
        self.assertEqual(self.pull()['inserted'],1)
        self.assertIn('different-account-token',(self.d/'headers').read_text())
        self.assertNotIn(b'different-account-token',self.rawstate())
    def test_same_source_revision_disagreement_and_killed_read(self):
        before=self.initial();self.scenario(orders=[self.order(pending=True)])
        self.assertIn('same provider modification time',self.pull(fail=True).lower())
        self.assertEqual(self.rawstate(),before)
        p=self.pull(clock=START+3*86400+1,background=True,PAUSE='1')
        try:
            for _ in range(120):
                if (self.d/'paused').exists():break
                time.sleep(.025)
            self.assertTrue((self.d/'paused').exists());os.killpg(p.pid,signal.SIGKILL);p.communicate(timeout=5)
            self.assertEqual(self.rawstate(),before);self.assertFalse((self.w/'.writer').exists())
        finally:
            if p.poll() is None:os.killpg(p.pid,signal.SIGKILL);p.communicate()
    def test_old_offline_adoption_is_explicit_no_silent_overwrite(self):
        self.scenario(orders=[]);self.pull();v=self.state()
        v['schema']='orion-market-picks-v1';v.pop('ebay_checkpoint');(self.w/'state.json').write_text(json.dumps(v))
        before=self.rawstate();self.pull(fail=True);self.assertEqual(self.rawstate(),before)
        self.options['adopt_existing']=True;self.config.write_text(json.dumps(self.options));self.pull()
        snapshot=self.d/'manual';snapshot.write_text(json.dumps({'schema':'orion-marketplace-v1','provider':'ebay','environment':'sandbox','account':'store-a','mode':'orders','orders':[],'observed_at':START+4*86400}))
        original=self.rawstate();self.runcli('sync',str(snapshot),fail=True);self.assertEqual(self.rawstate(),original)
if __name__=='__main__':unittest.main()
