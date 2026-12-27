#!/usr/bin/env python3
"""Actual public native Ledger account and storage seam, fake execution HTTP only."""
import argparse
from copy import deepcopy
from collections import Counter
import importlib.util
import json
import os
from pathlib import Path
import shutil
import tempfile
import sys
import subprocess
import threading
import xml.etree.ElementTree as ET

ROOT=Path(__file__).resolve().parents[3]

def load(name):
    spec=importlib.util.spec_from_file_location(name,Path(__file__).with_name(name+'.py'))
    assert spec.loader
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    return module


def verify_public_stage():
    built=ROOT/'build/share/ledger'
    assert built.is_dir(),'Run make share before testing staged public resources'
    config=json.loads((built/'appwrite-v5.json').read_text())
    assert config['enabled'] is False and config['public_demo'] is False and config['reviewed_example'] is None and config['reviewed_example_name'] is None and config['account_export_preview'] is False
    assert not (ROOT/'apps/ledger/tests/fixtures/appwrite-legacy').exists() and not (ROOT/'apps/ledger/tests/fixtures/appwrite-v2.lua').exists()
    assert {p.name for p in built.glob('*appwrite*')}=={'appwrite_v5.lua','appwrite-v5.json','appwrite-v5-client.lua','appwrite-v5-schema.json','appwrite-v5-account-export.lua'}
    sys.path.insert(0,str(ROOT/'apps/ledger/tools'))
    import release_profiles
    countries={'de-2026','gb-2026','ie-2026','nz-2026','mt-2026'}
    for layout,relative in (('bundle','root/orion/share/ledger/configurations'),('package','opt/orion/share/ledger/configurations')):
        with tempfile.TemporaryDirectory(prefix='orion-'+layout+'.') as tmp:
            stage=Path(tmp);destination=stage/relative;destination.parent.mkdir(parents=True)
            shutil.copytree(built/'configurations',destination)
            shutil.copyfile(built/'appwrite-v5.json', destination.parent/'appwrite-v5.json')
            release_profiles.filter_stage(stage,layout,ROOT/'apps/ledger/share/configurations',r1=True)
            route=json.loads((destination.parent/'appwrite-v5.json').read_text())
            assert route["enabled"] and route["signup"] and route["public_demo"]
            assert route["function_id"]=="ledger-v5" and route["demo_function_id"]=="ledger-demo"
            assert route["reviewed_example"]=="de-2026" and route["deletion_policy"]=="synthetic-r1"
            assert route["project_id"]=="6b2eb951002b271cdaaa" and "key" not in route
            rows=ET.parse(destination/'index.xml').getroot().find('configurations').findall('configuration')
            assert {r.get('code') for r in rows}==countries
            assert {p.name for p in destination.iterdir() if p.is_dir()}==countries
    print('R1 release bundle and package: only DE, GB, IE, NZ, MT. Sign-in, registration and German demo enabled. Development settings untouched.',flush=True)


def verify_empty_current(binary,share,fixture,deleted_draft=False,german=False,baseline=None):
    mode='--wrapper-de-draft-delete-client' if german else '--wrapper-draft-delete-client' if deleted_draft else '--wrapper-empty-client'
    with subprocess.Popen([str(binary.resolve()),mode,str(share)],cwd=ROOT,
                          stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True,bufsize=1) as proc:
        timer=threading.Timer(45,proc.kill);timer.daemon=True;timer.start()
        assert proc.stdin and proc.stdout
        for line in proc.stdout:
            if 'ROMASHKA_RPC ' not in line:print(line,end='',flush=True);continue
            prefix,raw=line.split('ROMASHKA_RPC ',1)
            if prefix:print(prefix,end='',flush=True)
            req=json.loads(raw);assert req['operation']=='__http';http=req['request']
            if http['path']=='/functions/ledger-v5/executions':
                inner=fixture.execution_http(http);body=json.loads(inner);op=body.pop('o')
                deleting=deleted_draft and op=='save' and any(p[2]=='d' for p in body['p'])
                prior=fixture.endpoint.methods.copy() if deleting else None
                before_bytes=(fixture.endpoint.request_bytes,fixture.endpoint.response_bytes) if deleting else None
                try:
                    response=fixture.handle(op,body,raw=inner);code=200;payload={'result':response}
                    if deleting:
                        changes=[(p[0],p[2]) for p in body['p']]
                        assert changes in ([('doc_lines','d'),('documents','u')],[('doc_lines','d'),('documents','d')])
                        operations=fixture.endpoint.transaction_operations[-1]
                        assert len(operations)==3
                        expected=['delete','update' if changes[1][1]=='u' else 'delete','create']
                        assert [item['action'] for item in operations]==expected
                        assert all(set(item)=={'action','databaseId','tableId','rowId'} for item in operations if item['action']=='delete')
                        assert operations[-1]['data']['$permissions']==[]
                        print('Native delete RPC 1',len(inner.encode()),'inner bytes',len(http['body'].encode()),'outer bytes; provider call delta',dict(fixture.endpoint.methods-prior), 'request/response bytes',fixture.endpoint.request_bytes-before_bytes[0],fixture.endpoint.response_bytes-before_bytes[1],'three atomic operations incl receipt',flush=True)
                except RuntimeError as err:
                    assert str(err).startswith('Function HTTP ');code=int(str(err).split(':',1)[0].split()[-1]);payload={'error':str(err).split(': ',1)[-1]}
                value={'code':201,'raw':json.dumps({'status':'completed','responseStatusCode':code,'responseBody':json.dumps(payload,separators=(',',':'))},separators=(',',':')),'retry':0}
            else:value=fixture.account_http(http)
            proc.stdin.write(json.dumps({'ok':True,'value':value},separators=(',',':'))+'\n');proc.stdin.flush()
        timer.cancel();assert proc.wait(timeout=10)==0
    assert not fixture.sessions and all(r['$permissions']==[] for r in fixture.endpoint.rows.values())
    if not deleted_draft:
        assert fixture.counts()==(1,1)
        print('Actual new empty cloud v11: one organization row, one receipt, no documents, no entries, fresh sign-in/reopen and logout passed.',flush=True)
    else:
        endpoint=fixture.endpoint
        documents=[r for (t,_),r in endpoint.rows.items() if t=='n_documents']
        assert len(documents)==(11 if german else 2) and sum(r.get('posted') is True for r in documents)==(9 if german else 1)
        new_draft=next(r for r in documents if r.get('date')=='2026-04-03')
        assert not new_draft.get('posted') and new_draft['total_minor']==(2685 if german else 2707)
        receipts=[r for (t,_),r in endpoint.rows.items() if t=='n_revisions']
        assert len(receipts)==6, len(receipts)
        history=[json.loads(r['delta']) for r in receipts if r['revision'] in (4,5)]
        assert any([(x[0],x[2]) for x in h['rows']]==[('doc_lines','d'),('documents','u')] for h in history)
        assert any([(x[0],x[2]) for x in h['rows']]==[('doc_lines','d'),('documents','d')] for h in history)
        assert sum(t=='n_posting_revisions' for t,_ in endpoint.rows)==(9 if german else 1)
        if german:
            for t in ('entries','posting_revisions','revision_entries','revision_lines','payroll_lines','asset_lines'):
                fields=fixture.store_module.schema_for(11)[t]
                actual=[fixture.store_module.native_data(r,fields) for (table,_),r in endpoint.rows.items() if table=='n_'+t]
                assert sorted(actual,key=lambda r:r['id'])==sorted(baseline['tables'][t],key=lambda r:r['id']),t
        print('Actual C native', 'reviewed DE Musterfirma' if german else 'GB', 'provider + shipping Lua/function: unrelated posted evidence preserved, line deletion and whole draft atomic, fresh reopens, safe never-posted ID reuse; no local substitute. Provider totals',fixture.stats(),flush=True)


def verify_demo_current(binary,share,disabled,fixture,profile="ru-2026",expected_rows=192):
    from datetime import datetime,timezone
    replies=Counter();page_rows=0;max_page=0;successful_saves=[];pending=None;expired_rows=None;stale=False
    with subprocess.Popen([str(binary.resolve()),'--wrapper-de-demo-client' if profile=='de-2026' else '--wrapper-demo-client',str(share)],cwd=ROOT,
                          env={**os.environ,'LEDGER_ROMASHKA_TEST_DISABLED_SHARE':str(disabled)},
                          stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True,bufsize=1) as proc:
        timer=threading.Timer(60,proc.kill);timer.daemon=True;timer.start()
        assert proc.stdin and proc.stdout
        for line in proc.stdout:
            if 'ROMASHKA_RPC ' not in line:print(line,end='',flush=True);continue
            prefix,raw=line.split('ROMASHKA_RPC ',1)
            if prefix:print(prefix,end='',flush=True)
            req=json.loads(raw);operation=req['operation'];http=req['request']
            if operation=='__demo_bad_session':fixture.bad_anonymous_session=True;value=True
            elif operation=='__demo_good_session':fixture.bad_anonymous_session=False;value=True
            elif operation=='__demo_freeze':fixture.demo_frozen=True;value=True
            elif operation=='__demo_advance':fixture.demo_clock+=2;fixture.demo_frozen=False;value=True
            elif operation=='__demo_stale':stale=True;value=True
            elif operation=='__demo_expire':
                expired_rows=deepcopy(fixture.endpoint.rows);fixture.demo_clock+=3601;fixture.demo_frozen=True;value=True
            else:
                assert operation=='__http'
                if http['path']=='/functions/ledger-demo/executions':
                    inner=fixture.execution_http(http);body=json.loads(inner);op=body.pop('o')
                    if op=='demo_open' and replies['demo_open',200]==0:
                        # Forged ordinary route must be denied before privileged DB reads.
                        before=deepcopy(fixture.endpoint.rows);stats=fixture.endpoint.stats()
                        for private in (False,True):
                            try:fixture._invoke({'o':'open','name':'ru-2026:private'},private_endpoint=private)
                            except RuntimeError as err:assert ('403' in str(err) if not private else '401' in str(err))
                            else:raise AssertionError('Anonymous guest reached regular private book route')
                        assert fixture.endpoint.rows==before and fixture.endpoint.stats()==stats
                        wrong="de-2026" if profile=="ru-2026" else "ru-2026"
                        try:fixture._invoke({"o":"demo_open","config":wrong})
                        except RuntimeError as err:assert "404" in str(err)
                        else:raise AssertionError("Unreviewed profile admitted")
                        approved=fixture.approved_seed;fixture.approved_seed="0"*64
                        try:
                            try:fixture._invoke({"o":"demo_open","config":profile})
                            except RuntimeError as err:assert "404" in str(err)
                            else:raise AssertionError("Mismatched digest admitted")
                        finally:fixture.approved_seed=approved
                        assert fixture.endpoint.rows==before and fixture.endpoint.stats()==stats
                    if op=='demo_save' and stale:
                        # A distinct valid concurrent writer publishes the next revision.
                        winner={**body,'t':'independent-demo-concurrent','p':[['counterparties',1,'u',{'name':'QA demo concurrent winner'}]]}
                        result=fixture._invoke({'o':'demo_save',**winner})
                        assert result['r']==body['r']+1
                        prior=deepcopy(fixture.endpoint.rows);stale=False
                    else:prior=None
                    try:
                        response=fixture.handle(op,body,raw=inner);code=200;payload={'result':response}
                    except RuntimeError as err:
                        assert str(err).startswith('Function HTTP ');code=int(str(err).split(':',1)[0].split()[-1]);payload={'error':str(err).split(': ',1)[-1]}
                    if prior is not None:assert code==409 and fixture.endpoint.rows==prior
                    replies[op,code]+=1
                    if op=='demo_page' and code==200:
                        count=len(response['rows']);assert 0<count<=24;page_rows+=count;max_page=max(max_page,count)
                    if op=='demo_save':
                        if code==429:pending=inner
                        elif code==200:
                            if pending is not None:assert inner==pending,'demo throttled retry changed exact request/token';pending=None
                            successful_saves.append((len(inner.encode()),len(http['body'].encode())))
                            # An independent anonymous guest gets its own reviewed
                            # seed (same canonical sample, not invented bulk data).
                            # Even an admitted guest with a valid slot cannot use a
                            # stolen private book key or mutate another guest's row.
                            if len(successful_saves)==1:
                                fixture.anonymous_created['native-anon-other']=datetime.fromtimestamp(fixture.demo_clock,timezone.utc).isoformat()
                                frozen=fixture.demo_frozen;fixture.demo_frozen=True
                                try:
                                    other=fixture._invoke({'o':'demo_open','config':profile},principal='anon-other')
                                    assert other['b']!=body['b'] and other['r']==1
                                    before=deepcopy(fixture.endpoint.rows)
                                    stolen={**body,'t':'independent-cross-guest','r':response['r']}
                                    denied=[({'o':'demo_save',**stolen},'anon-other'),
                                            ({'o':'demo_page','b':body['b'],'r':response['r'],'t':'counterparties'},'anon-other'),
                                            ({'o':'demo_save',**stolen,'b':other['b'],'r':1},fixture.active_guest.removeprefix('native-'))]
                                    for attack,principal in denied:
                                        try:fixture._invoke(attack,principal=principal)
                                        except RuntimeError as err:assert '403' in str(err),str(err)
                                        else:raise AssertionError('Admitted guest accessed another private demo')
                                    assert fixture.endpoint.rows==before
                                finally:fixture.demo_frozen=frozen
                    value={'code':201,'raw':json.dumps({'status':'completed','responseStatusCode':code,'responseBody':json.dumps(payload,separators=(',',':'))},separators=(',',':')),'retry':0}
                else:value=fixture.account_http(http)
            proc.stdin.write(json.dumps({'ok':True,'value':value},separators=(',',':'))+'\n');proc.stdin.flush()
        timer.cancel();assert proc.wait(timeout=10)==0
    restored = 2 if profile=='de-2026' else 0
    assert fixture.counts()==(2*expected_rows,5+restored) and not fixture.sessions
    assert expired_rows is not None and expired_rows==fixture.endpoint.rows
    assert replies['demo_open',200]==3+restored and replies['demo_open',403]==1
    assert replies['demo_save',200]==2+restored and replies['demo_save',429]==1 and replies['demo_save',409]==1 and replies['demo_save',403]==1
    assert replies['demo_page',200]>0 and max_page<=24 and pending is None
    assert not any(code==200 and op not in ('demo_open','demo_page','demo_save') for op,code in replies)
    books=[r for (t,_),r in fixture.endpoint.rows.items() if t=='books'];assert len(books)==2 and all(r['profile']==profile for r in books)
    slots=[r for (t,_),r in fixture.endpoint.rows.items() if t=='demo_slots'];assert len(slots)==2 and all(r['profile']==profile and r['reviewed_digest']==fixture.approved_seed for r in slots) and {r['account_id'] for r in slots}=={'native-anon-2','native-anon-other'}
    assert all(r['$permissions']==[] for r in fixture.endpoint.rows.values())
    assert fixture.session_calls=={'POST /account/sessions/anonymous':2,'GET /account':2,'GET /account/sessions/current':2,'DELETE /account/sessions/current':2}
    print('Actual native dedicated anonymous demo: '+str(dict(replies))+'; pages max '+str(max_page)+' rows, '+str(page_rows)+' cumulative rows; successful inner/outer save bytes '+str(successful_saves),flush=True)
    print('Anonymous auth with zero credentials, verified account/session provider, rejected malformed session cleanup, separate private demo slots, no ordinary endpoint reads/writes, admitted cross-guest read/write denial, exact rate-limited token retry, stale and expiry refusal, zero partial writes and all sessions closed; no local substitute.',flush=True)
    # Bounded exact-profile slot pressure and expiry operator on this same
    # native seed, no extra financial fixtures; no live provider.
    from public_demo import admit,MAX_PUBLIC_DEMOS
    from demo_cleanup import clean_public_slot,CLEANUP_GRACE_SECONDS
    from unittest.mock import patch
    db=fixture.rest_module.Tables(fixture.endpoint,fixture.function.OWNER_QA_DATABASE)
    existing={r['account_id']:{'$id':r['account_id'],'$createdAt':r['account_created_at'],'status':True,'email':'','phone':''} for r in slots}
    with patch.object(fixture.store_module.time,'time',lambda:fixture.demo_clock):
        # Expired first two still occupy their slots until cleanup; remaining
        # six acquire only admission rows, not financial books.
        created=datetime.fromtimestamp(fixture.demo_clock,timezone.utc).isoformat()
        extra=[{'$id':'native-slot-'+str(i),'$createdAt':created,'status':True,'email':'','phone':''} for i in range(MAX_PUBLIC_DEMOS-1)]
        for account in extra[:-1]:
            admit(fixture.rest_module.Tables(fixture.endpoint,fixture.function.OWNER_QA_DATABASE),account,profile,fixture.approved_seed,True)
            existing[account['$id']]=account
        try:admit(db,extra[-1],profile,fixture.approved_seed,True)
        except fixture.store_module.DemoThrottled:pass
        else:raise AssertionError('Ninth guest admission unexpectedly accepted')
        first=extra[0]
        for wrong_profile,wrong_digest in (('ru-2026' if profile=='de-2026' else 'de-2026',fixture.approved_seed),(profile,'0'*64)):
            prior=deepcopy(fixture.endpoint.rows)
            try:admit(fixture.rest_module.Tables(fixture.endpoint,fixture.function.OWNER_QA_DATABASE),first,wrong_profile,wrong_digest,True)
            except PermissionError:pass
            else:raise AssertionError('Guest slot binding changed')
            assert fixture.endpoint.rows==prior
        fixture.demo_clock+=3600+CLEANUP_GRACE_SECONDS+1
        for i in range(MAX_PUBLIC_DEMOS):
            scoped=fixture.rest_module.Tables(fixture.endpoint,fixture.function.OWNER_QA_DATABASE)
            assert clean_public_slot(scoped,'demo-'+str(i),existing.get,lambda uid:existing.pop(uid),lambda uid:None,fixture.demo_clock)
        assert not existing and not fixture.endpoint.rows
    print('Exact profile/digest slot binding, max8 and all expired native guest data removed with mock operator, no ordinary data.',flush=True)



def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--binary',type=Path,default=ROOT/'build/bin/test_ledger_appwrite_romashka_test')
    p.add_argument('--protocol',type=Path,default=ROOT/'apps/ledger/appwrite/normalized')
    p.add_argument('--wrapper',type=Path,default=ROOT/'apps/ledger/share/appwrite_v5.lua')
    p.add_argument('--draft-delete-only',action='store_true')
    a=p.parse_args()
    runner=load('appwrite_romashka_normalized_native')
    fixture_module=load('appwrite_romashka_normalized_tables')
    with tempfile.TemporaryDirectory(prefix='ledger-v5-native-app-') as tmp:
        work=Path(tmp);protocol=work/'normalized'
        shutil.copytree(a.protocol,protocol,ignore=shutil.ignore_patterns('__pycache__','reviewed-example.json'))
        shutil.copytree(a.protocol.parent/'identity',work/'identity',ignore=shutil.ignore_patterns('__pycache__'))
        codec=work/'orion/lua/orion';codec.mkdir(parents=True)
        (codec/'json.lua').symlink_to(ROOT/'share/lua/orion/json.lua')
        share=work/'ledger';disabled=work/'ledger-disabled';guest=work/'ledger-guest'
        for path,enabled,public in ((share,True,False),(disabled,False,False),(guest,False,True)):
            path.mkdir()
            shutil.copyfile(a.wrapper,path/'appwrite_v5.lua')
            shutil.copyfile(protocol/'client.lua',path/'appwrite-v5-client.lua')
            shutil.copyfile(protocol/'schema.json',path/'appwrite-v5-schema.json')
            (path/'appwrite-v5.json').write_text(json.dumps({'project_id':'fixture-project','enabled':enabled,'signup':enabled,'public_demo':public,'function_id':'ledger-v5','demo_function_id':'ledger-demo','reviewed_example':'ru-2026' if enabled or public else None,'reviewed_example_name':'Romashka (synthetic)' if enabled or public else None}))
        if a.draft_delete_only:
            verify_empty_current(a.binary,share,fixture_module.Fixture(protocol,wrapper_mode=True),deleted_draft=True)
            return
        fixture=fixture_module.Fixture(protocol,verify_draft=True,wrapper_mode=True)
        runner.run(a.binary,protocol/'client.lua',fixture,draft=True,wrapper_share=share,disabled_share=disabled)
        fixture.verify_transaction_limit();fixture.verify_private_old_protocol_refusal();fixture.verify_current_only_source_gate()
        empty=fixture_module.Fixture(protocol,wrapper_mode=True)
        verify_empty_current(a.binary,share,empty)
        draft=fixture_module.Fixture(protocol,wrapper_mode=True)
        verify_empty_current(a.binary,share,draft,deleted_draft=True)
        demo=fixture_module.Fixture(protocol,force_paged=True,wrapper_mode=True,public_demo=True)
        reviewed=(protocol/'reviewed-example.json').read_bytes()
        demo.approve_reviewed_seed(json.loads(reviewed),reviewed)
        config=json.loads((guest/'appwrite-v5.json').read_text());config['reviewed_example_name']=json.loads(reviewed)['tables']['organizations'][0]['name'];(guest/'appwrite-v5.json').write_text(json.dumps(config))
        verify_demo_current(a.binary,guest,disabled,demo)
        # Independently materialize the sanitized authored DE source in the
        # actual native engine; separate fixture, not an altered RU snapshot.
        de_source=work/'de-native-posted.xml';de_typed=work/'de-native-typed.json'
        baseline=subprocess.run([str(a.binary.resolve()),'--materialize-de-demo'],cwd=ROOT,text=True,stdout=subprocess.PIPE,
            env={**os.environ,'LEDGER_ROMASHKA_TEST_CAPTURE':str(de_typed),'LEDGER_ROMASHKA_TEST_MATERIALIZED':str(de_source),
                 'LEDGER_ROMASHKA_TEST_SCHEMA':str(protocol/'schema.json'),'LEDGER_ROMASHKA_TEST_FIXTURE_ONLY':'1'},timeout=60,check=True)
        print(baseline.stdout,end='',flush=True)
        de=fixture_module.Fixture(protocol,force_paged=True,wrapper_mode=True,public_demo=True,demo_profile='de-2026')
        approved=json.loads(de_typed.read_text())
        pin=de.store_module.digest(approved);pack=work/'de-reviewed-function'
        packager=subprocess.run([sys.executable,'-B',str(protocol/'package_function.py'),str(pack),
            '--source',str(ROOT/'apps/ledger/ledger.orion'),'--reviewed-profile','de-2026',
            '--reviewed-example',str(de_source),'--reviewed-digest',pin],check=True,capture_output=True,text=True,cwd=ROOT)
        reviewed=(pack/'reviewed-example.json').read_bytes()
        receipt=json.loads(packager.stdout);label=receipt['reviewed_example']
        import hashlib
        assert label=={'profile':'de-2026','name':'Musterfirma GmbH (DEMO)','digest':pin}
        assert receipt['files']['reviewed-example.json']==hashlib.sha256(reviewed).hexdigest()
        assert de.store_module.digest(json.loads(reviewed))==pin
        tables=approved['tables']
        from decimal import Decimal
        assert len(tables['organizations'])==1 and tables['organizations'][0]['country_code']=='DE'
        assert tables['organizations'][0]['name']=='Musterfirma GmbH (DEMO)'
        assert len(tables['documents'])==10 and len(tables['entries'])==48
        assert sum(Decimal(str(r['amount']))*100 for r in tables['entries'])==7320849
        assert len(tables['posting_revisions'])==9 and len(tables['revision_entries'])==48
        assert all(not tables[t] for t in ('issued_originals','issued_original_chunks','supplier_originals','supplier_original_chunks'))
        assert all(not r.get(k) for t in ('organizations','counterparties','employees') for r in tables[t]
                   for k in ('tax_id','vat_id','kpp','bank','bank_account','bik','corr_account','phone','director','accountant','cashier'))
        de.approve_reviewed_seed(approved,reviewed)
        config=json.loads((guest/'appwrite-v5.json').read_text());config.update(reviewed_example=label['profile'],reviewed_example_name=label['name'])
        (guest/'appwrite-v5.json').write_text(json.dumps(config))
        verify_demo_current(a.binary,guest,disabled,de,profile='de-2026',expected_rows=sum(map(len,tables.values())))
        de_draft=fixture_module.Fixture(protocol,wrapper_mode=True,demo_profile='de-2026')
        de_draft.approve_reviewed_seed(approved,reviewed)
        config=json.loads((share/'appwrite-v5.json').read_text());config.update(reviewed_example=label['profile'],reviewed_example_name=label['name'])
        (share/'appwrite-v5.json').write_text(json.dumps(config))
        verify_empty_current(a.binary,share,de_draft,deleted_draft=True,german=True,baseline=approved)
        print('Reviewed native DE sample: exact typed rows',sum(map(len,tables.values())), 'documents 10 (9 posted), GL 48, Dr=Cr EUR73208.49, no issued/received archives or personal/payment IDs',flush=True)
        print('Actual native C public session/login/example/save/logout + shipping wrapper verified with no live HTTP.',flush=True)
    verify_public_stage()

if __name__=='__main__':main()
