#!/usr/bin/env python3
"""Opt-in existing v2 project: one disposable owner and four generated country books."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import secrets
import subprocess
import sys
import tempfile
import urllib.error
import urllib.request
import uuid
sys.path.insert(0,str(Path(__file__).resolve().parent))
from provision import ROOT,api_key
from provision import synthetic_fixture_v8
from reference_client import Appwrite,Books,ENDPOINT,PROJECT,META,NoRedirect,model,parse_xml,q
sys.path.insert(0,str(ROOT/'tests'))
from country_provider_reference import references

def run(env_file,exe):
    assert ENDPOINT=='https://fra.cloud.appwrite.io/v1' and PROJECT=='6b2eb951002b271cdaaa'
    with tempfile.TemporaryDirectory(prefix='ledger-country-auth-qa-') as td:
        home=Path(td);cases=references(exe,home)
        # No external files or caller-provided identity/book names accepted.
        uid=uuid.uuid4().hex;email='ledger-country-qa-'+uid+'@example.com';password=secrets.token_urlsafe(34)
        key=api_key(env_file)
        ctl=urllib.request.build_opener(NoRedirect(),urllib.request.ProxyHandler({}))
        def admin(method,path,body=None):
            data=json.dumps(body).encode() if body is not None else None
            req=urllib.request.Request(ENDPOINT+path,method=method,data=data,headers={'Content-Type':'application/json','X-Appwrite-Project':PROJECT,'X-Appwrite-Key':key})
            with ctl.open(req,timeout=35) as res:return res.read()
        api=Appwrite()
        account=json.loads(admin('POST','/users',{'userId':uid,'email':email,'password':password}))
        if account.get('$id')!=uid or account.get('email')!=email:raise RuntimeError('Unexpected disposable account identity; no writes permitted.')
        def native(opts,auth=True):
            proc=subprocess.run([str(exe),*map(str,opts)],cwd=ROOT.parents[1],env={'HOME':td,'PATH':'/no-external-programs','LANG':'C'},
                input=email+'\n'+password+'\n' if auth else '',text=True,capture_output=True,timeout=1000)
            if proc.returncode:raise RuntimeError('Native verification failed: '+str(opts[0])+' (no credential or document output logged).')
            return proc.stdout
        logged=False;removed=0
        try:
            assert api.login(email,password,False)==uid;logged=True
            for cfg,case in cases.items():
                reference=case['file'];copied=reference.parent/'cloud-export.xml';dest=reference.parent/'recovered-cloud';dest.mkdir()
                b=Books(api,uid,cfg,'Synthetic country provider proof');assert b.head()==(0,None)
                fixture=reference.parent/'cloud-fixture.xml'
                fixture.write_bytes(synthetic_fixture_v8(reference.read_bytes()))
                native(['--country-qa-cloud-new',cfg,fixture])
                before=b.head();assert before[0]==2 and before[1]['v']==2
                native(['--country-qa-cloud-reopen',cfg,copied])
                persisted=parse_xml(fixture.read_bytes(),model())
                assert persisted==parse_xml(copied.read_bytes(),model())==parse_xml(b.load(),model()),'Complete typed native/remote comparison failed: '+cfg
                assert len(persisted[1])==35 and b.head()==before
                prev=hashlib.sha256(copied.read_bytes()).digest()
                msg=native(['--verify-country-recovery',cfg,copied,dest],False)
                assert f'posted=1 entries=2 total_minor={case["total_minor"]}' in msg and (dest/'print'/case['form']).read_bytes()==case['rendering']
                assert prev==hashlib.sha256(copied.read_bytes()).digest() and not list(home.rglob('infobase.xml'))
                print(f'{cfg}: full 35-table live v2 parity (untouched timestamps, exact source lines/history), fresh native owner reopen, read-only recovery reprint byte-identical.',flush=True)
        finally:
            # NEVER enumerate financial tables with the admin key. The synthetic
            # account can see only its rows; require exact immutable owner ACL.
            if logged:
                for table in [META,*model()]:
                    while True:
                        page=api.find(table,[q('limit',values=[100])])
                        if not page:break
                        for row in page:
                            if row.get('$permissions')!=[f'read("user:{uid}")']:raise RuntimeError('Unexpected row ownership; halted cleanup.')
                            admin('DELETE',api.rows(table)+'/'+row['$id']);removed+=1
                assert all(not api.find(t,[q('limit',values=[1])]) for t in [META,*model()])
                api.logout()
            admin('DELETE','/users/'+uid)
            try:admin('GET','/users/'+uid)
            except urllib.error.HTTPError as e:
                if e.code!=404:raise
            else:raise RuntimeError('Disposable owner still exists after cleanup')
            print(f'Cleanup verified: {removed} exact synthetic owner rows removed; owner 404.',flush=True)

if __name__=='__main__':
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--checker',required=True,type=Path);a.add_argument('--env-file',required=True);args=a.parse_args()
    run(args.env_file,args.checker.resolve())
