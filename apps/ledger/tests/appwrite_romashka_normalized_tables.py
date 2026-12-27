"""Independent fake TablesDB endpoint for native v5 Romashka tests.

This deliberately models only the documented API used by the adapter. All
state exists in memory; no credentials, network or live account are touched.
"""
from collections import Counter
from copy import deepcopy
import importlib
import json
from pathlib import Path
import sys
from contextlib import nullcontext
from datetime import datetime,timezone
from types import SimpleNamespace
from unittest.mock import patch
from urllib.parse import urlsplit, parse_qs


def encoded(data):
    return json.dumps(data, ensure_ascii=False, sort_keys=True, separators=(',', ':')).encode()


class FakeTablesDB:
    def __init__(self, http_error, database="ledger-normalized-native", clock=None):
        self.http_error = http_error
        self.database=database
        self.clock=clock
        self.rows = {}
        self.transactions = {}
        self.sequence = 0
        self.fail_commit = False
        self.operation_limit = 100
        self.reset_stats()

    def reset_stats(self):
        self.methods = Counter()
        self.request_bytes = self.response_bytes = 0
        self.transaction_operations = []

    def error(self, code):
        raise self.http_error(code)

    def _create(self, rows, table, rowid, data):
        if (table, rowid) in rows:
            self.error(409)
        assert data.get('$permissions') == [], 'Storage row unexpectedly grants direct access'
        if table=='demo_slots' and any(t==table and r.get('identity')==data.get('identity') for (t,_),r in rows.items()):
            self.error(409)
        if 'ord' in data:
            assert 'book_key' in data and 'seed_key' in data
            if any(t==table and all(r.get(k)==data[k] for k in ('book_key','seed_key','ord')) for (t,_),r in rows.items()):
                self.error(409)
        row = {'$id': rowid, **deepcopy(data)}
        if self.clock:row['$createdAt']=datetime.fromtimestamp(self.clock(),timezone.utc).isoformat()
        rows[table, rowid] = row
        return deepcopy(row)

    def _materialize(self, ops):
        # Atomic conflict cannot expose any of the earlier staged operations.
        copy = deepcopy(self.rows)
        for entry in ops:
            assert entry['databaseId'] == self.database
            action, table, rowid = (entry[key] for key in ('action', 'tableId', 'rowId'))
            if action == 'create':
                self._create(copy, table, rowid, entry['data'])
            elif action == 'update':
                if (table, rowid) not in copy:
                    self.error(409)
                assert not any(field.startswith('$') for field in entry['data'])
                copy[table, rowid].update(deepcopy(entry['data']))
            elif action == 'delete':
                if (table, rowid) not in copy:
                    self.error(409)
                del copy[table, rowid]
            else:
                raise AssertionError('Undocumented transaction operation')
        self.rows = copy

    def _execute(self, method, path, body):
        parsed = urlsplit(path)
        parts = parsed.path.split('/')[1:]
        if parts[:2] == ['tablesdb', 'transactions']:
            if len(parts) == 2:
                assert method == 'POST'
                self.sequence += 1
                txid = 'native-tx-' + str(self.sequence)
                self.transactions[txid] = {'$id': txid, 'status': 'pending', 'operations': []}
                return {'$id': txid, 'status': 'pending'}
            tx = self.transactions[parts[2]]
            if len(parts) == 4:
                assert method == 'POST' and parts[3] == 'operations' and tx['status'] == 'pending'
                ops = body['operations']
                self.transaction_operations.append(deepcopy(ops))
                if len(ops) > self.operation_limit or any(op['action']=='delete' and 'data' in op for op in ops):
                    self.error(400)
                tx['operations'] = deepcopy(ops)
                return {'$id': tx['$id'], 'status': 'pending'}
            if method == 'GET':
                return {'$id': tx['$id'], 'status': tx['status'], 'operations':len(tx['operations'])}
            assert method == 'PATCH'
            if body == {'rollback': True}:
                assert tx['status'] == 'pending'
                tx['status'] = 'rolled_back'
            else:
                assert body == {'commit': True} and tx['status'] == 'pending'
                if self.fail_commit:
                    self.fail_commit = False
                    tx['status'] = 'failed'
                    self.error(409)
                try:
                    self._materialize(tx['operations'])
                except self.http_error:
                    tx['status'] = 'failed'
                    raise
                tx['status'] = 'committed'
            return {'$id': tx['$id'], 'status': tx['status']}
        assert parts[:3] == ['tablesdb', self.database, 'tables'] and parts[4] == 'rows', path
        table = parts[3]
        if len(parts) == 6:
            if method == 'DELETE':
                if (table,parts[5]) not in self.rows:self.error(404)
                del self.rows[table,parts[5]];return {}
            assert method == 'GET'
            row = self.rows.get((table, parts[5]))
            if row is None:
                self.error(404)
            return deepcopy(row)
        if method == 'POST':
            if 'rows' in body:
                copy = deepcopy(self.rows)
                result = [self._create(copy, table, row['$id'], row) for row in body['rows']]
                self.rows = copy
                return {'rows': result, 'total': len(result)}
            assert body['permissions'] == []
            return self._create(self.rows, table, body['rowId'], {**body['data'], '$permissions': []})
        assert method == 'GET'
        options = parse_qs(parsed.query)
        assert options['ttl'] == ['0'] and options['total'] == ['false']
        rows = [r for (t, _), r in self.rows.items() if t == table]
        queries = [json.loads(q) for q in options['queries[]']]
        filters = [q for q in queries if q['method'] == 'equal']
        assert filters, 'Unscoped provider query'
        for q in filters:
            rows = [r for r in rows if r.get(q['attribute']) in q['values']]
        orders = [q for q in queries if q['method'] in ('orderAsc', 'orderDesc')]
        if orders:
            q, = orders
            rows.sort(key=lambda r:r[q['attribute']], reverse=q['method']=='orderDesc')
        else:
            rows.sort(key=lambda r:r['$id'])
        for q in queries:
            if q['method'] == 'cursorAfter':
                index = next(i for i, row in enumerate(rows) if row['$id'] == q['values'][0])
                rows = rows[index + 1:]
        limit, = [q['values'][0] for q in queries if q['method'] == 'limit']
        return {'rows': deepcopy(rows[:limit]), 'total': None}

    def __call__(self, method, path, body):
        self.methods[method] += 1
        self.request_bytes += len(encoded(body)) if body is not None else 0
        result = self._execute(method, path, body)
        self.response_bytes += len(encoded(result))
        return result

    def stats(self):
        return {'api_requests': dict(self.methods), 'request_json_bytes': self.request_bytes,
                'response_json_bytes': self.response_bytes,
                'transaction_operations': [len(ops) for ops in self.transaction_operations]}


class Fixture:
    def __init__(self, protocol, force_paged=False, verify_draft=False, wrapper_mode=False, demo_mode=False, public_demo=False,demo_profile="ru-2026"):
        protocol=Path(protocol).resolve()
        self.protocol=protocol
        self.wrapper_mode=wrapper_mode
        self.demo_mode=demo_mode or public_demo
        self.public_demo=public_demo
        self.demo_profile=demo_profile
        self.anonymous_created={}
        self.anonymous_sequence=0
        self.bad_anonymous_session=False
        self.active_guest=None
        self.demo_clock=1766100000
        self.demo_created=datetime.fromtimestamp(self.demo_clock,timezone.utc).isoformat()
        self.demo_frozen=False
        self.book_name="ru-2026:Romashka native fixture"
        self.sessions={}
        self.signup_emails=set()
        self.session_calls=Counter()
        self.execution_http_body_bytes=0
        self.execution_http_calls=0
        sys.path.insert(0,str(protocol.parent/'identity'))
        sys.path.insert(0,str(protocol))
        self.store_module=importlib.import_module('store')
        self.rest_module=importlib.import_module('rest')
        self.function=importlib.import_module('main')
        self.endpoint=FakeTablesDB(self.rest_module.HTTPFailure,self.function.OWNER_QA_DATABASE,lambda:self.demo_clock) if self.demo_mode else FakeTablesDB(self.rest_module.HTTPFailure)
        self.account={'$id':'native-test-owner','$createdAt':'2026-12-01T10:00:00.000+00:00',
                      'status':True,'email':'native@example.invalid'}
        self.approved_seed=None
        self.force_paged=force_paged
        self.verify_draft=verify_draft
        self.draft_omission_rejected=False
        self.opened_pages=self.page_requests=self.page_rows=self.max_page_rows=0
        self.read_request_bytes=self.read_response_bytes=0
        self.torn_state=None
        self.auth_calls=0
        self.auth_response_bytes=0

    def approve_reviewed_seed(self,snapshot,reviewed_package):
        self.approved_seed=self.store_module.digest(snapshot)
        self.reviewed_generation=snapshot['root']['orion-version']
        assert int(self.reviewed_generation)==11, 'Only current native v11 source is admitted'
        assert self.store_module.digest(json.loads(reviewed_package))==self.approved_seed
        if self.wrapper_mode:(self.protocol/'reviewed-example.json').write_bytes(reviewed_package)
        print('Independently materialized native generation '+self.reviewed_generation+' exact approved seed SHA '+self.approved_seed,flush=True)

    def transport(self,endpoint,project,auth,deadline):
        if self.demo_mode:assert endpoint==self.function.OWNER_QA_ENDPOINT and project==self.function.OWNER_QA_PROJECT
        else:assert endpoint=='https://test.cloud.appwrite.io/v1' and project=='native-test'
        if set(auth)=={'X-Appwrite-JWT'}:
            principal=auth['X-Appwrite-JWT']
            assert principal in ('native-owner-jwt','native-other-jwt','native-demo-jwt') or principal.removesuffix('-jwt') in self.anonymous_created
            def verified_account(method,path,body):
                assert method=='GET' and body is None and path in ('/account','/account/sessions/current')
                result=deepcopy(self.account)
                if principal=='native-other-jwt':result['$id']='native-other-owner'
                if principal=='native-demo-jwt':result.update({'$id':'native-demo-owner','$createdAt':self.demo_created,'email':'demo-native@example.invalid'})
                uid=principal.removesuffix('-jwt')
                if uid in self.anonymous_created:
                    result.update({'$id':uid,'$createdAt':self.anonymous_created[uid],'email':'','phone':''})
                if path=='/account/sessions/current':
                    result={'userId':result['$id'],'provider':'anonymous' if uid in self.anonymous_created else 'email'}
                self.auth_calls+=1
                self.auth_response_bytes+=len(encoded(result))
                return result
            return verified_account
        assert auth=={'X-Appwrite-Key':'native-fake-runtime-key'}, 'Only fake Function runtime may access TablesDB'
        return self.endpoint

    def account_http(self, request):
        assert self.wrapper_mode
        method,path,session=request['method'],request['path'],request['session']
        body=json.loads(request['body']) if request.get('body') is not None else None
        self.session_calls[method+' '+path]+=1
        def reply(code,value):return {'code':code,'raw':json.dumps(value,separators=(',',':')),'retry':0}
        if (method,path)==('POST','/account'):
            assert not self.public_demo, 'Anonymous demo attempted account signup'
            assert body['userId']=='unique()' and body['email']=='signup-native@example.invalid'
            assert body['password']=='qa-only-password' and not self.signup_emails
            self.signup_emails.add(body['email']);return reply(201,{'$id':'native-signup-owner'})
        if (method,path)==('POST','/account/sessions/email'):
            assert not self.public_demo, 'Anonymous demo attempted human login'
            assert session not in self.sessions
            if body['password']!='qa-only-password':return reply(401,{'error':'fake_auth_failure'})
            assert body['email'] in ({'native@example.invalid','demo-native@example.invalid'}|self.signup_emails)
            self.sessions[session]=body['email'];return reply(201,{'$id':'fake-session'})
        if (method,path)==('POST','/account/sessions/anonymous'):
            assert self.public_demo and session not in self.sessions and body=={}, 'Anonymous auth must send no credentials'
            self.anonymous_sequence+=1
            uid='native-anon-'+str(self.anonymous_sequence)
            self.anonymous_created[uid]=datetime.fromtimestamp(self.demo_clock,timezone.utc).isoformat()
            self.sessions[session]=uid;self.active_guest=uid
            return reply(201,{'$id':'fake-anonymous-session','userId':uid,'provider':'anonymous'})
        if (method,path)==('GET','/account'):
            if session not in self.sessions:return reply(401,{'error':'fake_auth_required'})
            if self.sessions[session] in self.anonymous_created:
                aid=self.sessions[session]
                return reply(200,{**self.account,'$id':aid,'$createdAt':self.anonymous_created[aid],'email':'','phone':''})
            aid='native-signup-owner' if self.sessions[session] in self.signup_emails else 'native-demo-owner' if self.sessions[session]=='demo-native@example.invalid' else 'native-test-owner'
            return reply(200,{**self.account,'$id':aid,'email':self.sessions[session]})
        if (method,path)==('GET','/account/sessions/current'):
            uid=self.sessions.get(session)
            assert self.public_demo and uid in self.anonymous_created
            return reply(200,{'userId':uid,'provider':'email' if self.bad_anonymous_session else 'anonymous'})
        if (method,path)==('DELETE','/account/sessions/current'):
            assert session in self.sessions
            del self.sessions[session];self.active_guest=None;return reply(204,{})
        raise AssertionError('App attempted legacy direct storage or unexpected HTTP path: '+path)

    def execution_http(self,request):
        assert self.wrapper_mode and request['method']=='POST' and request['path']==('/functions/ledger-demo/executions' if self.public_demo else '/functions/ledger-v5/executions')
        if self.public_demo:
            assert self.active_guest and self.sessions.get(request['session'])==self.active_guest
        else:assert self.sessions.get(request['session'])==('demo-native@example.invalid' if self.demo_mode else 'native@example.invalid'),'unauthenticated or unexpected account attempted execution'
        raw=request['body'];outer=json.loads(raw)
        assert set(outer)=={'async','method','body'} and outer['async'] is False and outer['method']=='POST'
        assert isinstance(outer['body'],str)
        self.execution_http_body_bytes+=len(raw.encode());self.execution_http_calls+=1
        return outer['body']

    def verify_sessions_closed(self):
        assert self.wrapper_mode and not self.sessions
        assert self.session_calls['POST /account']==1 and self.session_calls['DELETE /account/sessions/current']>=3
        assert self.session_calls['POST /account/sessions/email']==self.session_calls['DELETE /account/sessions/current']+1
        print('Actual native C disabled/auth failure cleared active state; canceled verified sessions and signup logged out with no book writes; all sessions closed.',flush=True)

    def _invoke(self,body,principal='owner',raw=None,private_endpoint=False):
        env={'LEDGER_V5_PREVIEW_ENABLED':'isolated-qualification-only',
             'LEDGER_V5_ISOLATED_DATABASE':'ledger-normalized-native',
             'LEDGER_V5_REVIEWED_SEED_SHA':self.approved_seed or '',
             'LEDGER_V5_REVIEWED_EXAMPLE_CONFIG':self.demo_profile if self.wrapper_mode else '',
             'APPWRITE_FUNCTION_API_ENDPOINT':'https://test.cloud.appwrite.io/v1',
             'APPWRITE_FUNCTION_PROJECT_ID':'native-test'}
        if self.demo_mode:
            env.pop('LEDGER_V5_PREVIEW_ENABLED');env.pop('LEDGER_V5_ISOLATED_DATABASE')
            if self.public_demo and not private_endpoint:
                env.update({'LEDGER_V5_PUBLIC_DEMO_ENABLED':'anonymous-demo-only','LEDGER_V5_PUBLIC_DEMO_DATABASE':self.function.OWNER_QA_DATABASE,
                            'APPWRITE_FUNCTION_API_ENDPOINT':self.function.OWNER_QA_ENDPOINT,'APPWRITE_FUNCTION_PROJECT_ID':self.function.OWNER_QA_PROJECT})
            else:
                env.update({'LEDGER_V5_OWNER_QA_ENABLED':'owner-internal-qa-only','LEDGER_V5_OWNER_QA_DATABASE':self.function.OWNER_QA_DATABASE,
                            'LEDGER_V5_OWNER_QA_USERS':'native-demo-owner,native-test-owner','LEDGER_V5_OWNER_QA_DEMO_USERS':'native-demo-owner',
                            'APPWRITE_FUNCTION_API_ENDPOINT':self.function.OWNER_QA_ENDPOINT,'APPWRITE_FUNCTION_PROJECT_ID':self.function.OWNER_QA_PROJECT})
            if not self.demo_frozen:self.demo_clock+=2
            principal=self.active_guest.removeprefix('native-') if self.public_demo and principal=='owner' else ('demo' if principal=='owner' else principal)
        if raw is not None:
            assert json.loads(raw)==body
        req=SimpleNamespace(headers={'x-appwrite-user-jwt':'native-'+principal+'-jwt',
                                     'x-appwrite-user-id':'forged-identity',
                                     'x-appwrite-key':'native-fake-runtime-key'},
                            body_text=raw if raw is not None else json.dumps(body,ensure_ascii=False,separators=(',',':')))
        res=SimpleNamespace(json=lambda body,status,headers:(body,status,headers))
        def store_factory(*a,**kw):
            if self.force_paged:kw['max_open_rows']=10
            return self.store_module.Store(*a,**kw)
        with patch.dict('os.environ',env,clear=True),patch.object(self.function,'transport',self.transport),patch.object(self.function,'Store',store_factory), (patch.object(self.store_module.time,'time',lambda:self.demo_clock) if self.demo_mode else nullcontext()):
            result,status,headers=self.function.main(SimpleNamespace(req=req,res=res))
        if body.get('o') in ('open','page'):
            self.read_request_bytes+=len(req.body_text.encode())
            self.read_response_bytes+=len(encoded(result))
        assert headers=={'Cache-Control':'no-store'}
        if status!=200:raise RuntimeError('Function HTTP '+str(status)+': '+result.get('error',''))
        return result['result']

    def handle(self, operation, data, raw=None):
        stale=operation=='save' and (data.get('t')=='native-stale-writer' or self.wrapper_mode)
        prior=deepcopy(self.endpoint.rows) if stale else None
        if self.verify_draft and operation=='save' and any(p[0]=='documents' and p[2]=='u' and p[3].get('posted') is True for p in data['p']):
            assert all(p[0]!='doc_lines' for p in data['p']), 'Actual native posting unexpectedly resent source lines'
            capture=[p for p in data['p'] if p[0]=='revision_lines']
            assert len(capture)==1, 'Expected one captured native draft line'
            malformed=deepcopy(data);malformed['t']='native-malformed-capture';malformed['p']=[p for p in malformed['p'] if p[0]!='revision_lines']
            prior=deepcopy(self.endpoint.rows)
            try:self._invoke({'o':'save',**malformed})
            except RuntimeError as err:assert '400' in str(err),str(err)
            else:raise AssertionError('Omitted captured untouched draft line accepted')
            assert self.endpoint.rows==prior and not self.endpoint.transaction_operations
            self.draft_omission_rejected=True
            print('Actual Function rejected omitted captured prior draft line before transaction; prior row evidence exact.',flush=True)
            outer_bytes,outer_calls=self.execution_http_body_bytes,self.execution_http_calls
            self.reset_stats()
            self.execution_http_body_bytes,self.execution_http_calls=outer_bytes,outer_calls
        if operation=='page' and self.torn_state is not None and not self.torn_state['fired']:
            if self.torn_state['seen']:
                result=self._invoke({'o':'save','b':data['b'],'r':data['r'],'t':'native-torn-read-winner',
                                     'p':[['counterparties',1,'u',{'name':'QA Romashka torn read winner'}]]})
                assert result['r']==data['r']+1
                self.torn_state['fired']=True
            else:self.torn_state['seen']=True
        try:
            result=self._invoke({'o':operation,**data},raw=raw)
            if operation=='open' and 'counts' in result:self.opened_pages+=1
            if operation=='page':
                self.page_requests+=1;rows=len(result['rows']);self.page_rows+=rows
                self.max_page_rows=max(self.max_page_rows,rows);assert 0<rows<=24
            return result
        except RuntimeError as err:
            if stale and '409' in str(err):assert self.endpoint.rows==prior
            raise

    def arm_torn_read(self):
        assert self.force_paged and self.torn_state is None
        self.torn_state={'before':deepcopy(self.endpoint.rows),'seen':False,'fired':False}

    def verify_torn_read(self):
        state=self.torn_state;assert state and state['seen'] and state['fired']
        old=state['before'];new=self.endpoint.rows
        added=set(new)-set(old);assert len(added)==1 and next(iter(added))[0]=='n_revisions'
        assert not set(old)-set(new)
        changes=[k for k in old if old[k]!=new[k]]
        assert len(changes)==1 and changes[0][0]=='n_counterparties'
        k=changes[0];assert new[k]=={**old[k],'name':'QA Romashka torn read winner'}
        self.torn_state=None
        print('Actual native Lua paged open rejected torn revision before XML exposure; only concurrent permitted name+receipt persisted.',flush=True)

    def report_pages(self):
        assert self.opened_pages>0 and self.page_requests>self.opened_pages and self.max_page_rows<=24
        print(f'Forced native paged opens={self.opened_pages}, successful pages={self.page_requests}, rows={self.page_rows}, maximum page rows={self.max_page_rows}, compact read JSON={self.read_request_bytes} request/{self.read_response_bytes} response bytes')

    def verify_exact_one_field_transaction(self,name):
        ops,=self.endpoint.transaction_operations
        assert len(ops)==2
        update,= [op for op in ops if op['action']=='update']
        assert update['tableId']=='n_counterparties' and update['data']=={'name':name}
        receipt,= [op for op in ops if op['action']=='create']
        assert receipt['tableId']=='n_revisions' and receipt['data']['$permissions']==[]

    def fail_next_transaction(self):
        self.endpoint.fail_commit = True

    def counts(self):
        revisions = sum(t=='n_revisions' for t,_ in self.endpoint.rows)
        business=sum(t.startswith('n_') and t not in ('n_revisions','n_seed_intents') for t,_ in self.endpoint.rows)
        return business,revisions

    def reset_stats(self):
        self.endpoint.reset_stats()
        self.auth_calls=self.auth_response_bytes=0
        self.execution_http_body_bytes=self.execution_http_calls=0

    def stats(self):
        return {**self.endpoint.stats(),'jwt_account_get':self.auth_calls,
                'jwt_account_response_bytes':self.auth_response_bytes,
                'execution_http_outer_body_bytes':self.execution_http_body_bytes,
                'execution_http_calls':self.execution_http_calls}

    def verify_transaction_limit(self):
        before=deepcopy(self.endpoint.rows)
        snapshot=self.handle('open',{'name':self.book_name})
        self.endpoint.operation_limit=1
        try:
            self.handle('save',{'b':snapshot['b'],'r':snapshot['r'],'t':'native-limit-probe',
                                'p':[['counterparties',1,'u',{'name':'QA transaction limit probe'}]]})
        except RuntimeError as err:
            assert '503' in str(err),str(err)
        else:
            raise AssertionError('Provider refused limit but publication succeeded')
        finally:
            self.endpoint.operation_limit=100
        assert self.endpoint.rows==before,'Limit violation leaked staged or partial data'
        assert self.handle('open',{'name':self.book_name})==snapshot
        print('Actual Function + Tables REST transaction operation-limit rejection left every native row and revision unchanged.',flush=True)

    def verify_current_only_source_gate(self):
        from schema import schema_for
        prior=deepcopy(self.endpoint.rows)
        complete={t:[] for t in schema_for(11)}
        invalid=[{'root':{'orion-version':str(v)},'tables':complete} for v in (8,9,10)]
        invalid.append({'root':{'orion-version':'11','orion-history':'9,10,11'},'tables':complete})
        missing=deepcopy(complete);missing.pop('supplier_originals');invalid.append({'root':{'orion-version':'11'},'tables':missing})
        for i,snapshot in enumerate(invalid):
            try:self._invoke({'o':'seed','name':'Invalid current-source QA','t':'old-root-'+str(i),'snapshot':snapshot})
            except RuntimeError as err:assert '400' in str(err),str(err)
            else:raise AssertionError('Old, migrated or incomplete native root admitted')
            assert self.endpoint.rows==prior
        print('Actual Function rejected v8/v9/v10, migrated-history v11 and incomplete-table v11 before any registry or data write.',flush=True)

    def verify_private_old_protocol_refusal(self):
        prior=deepcopy(self.endpoint.rows)
        assert all(r['$permissions']==[] for r in prior.values())
        for body,principal,status in (({'o':'open','name':self.book_name},'other',404),
              ({'operation':'head','request':{'book':'Romashka native fixture'}},'owner',400),
              ({'o':'open','name':self.book_name,'account':'forged'},'owner',400)):
            try:self._invoke(body,principal)
            except RuntimeError as err:assert str(status) in str(err),str(err)
            else:raise AssertionError('Unsafe/legacy request unexpectedly accepted')
        assert self.endpoint.rows==prior
        print('Actual Function rejects prior protocol envelope, caller identity field and another verified owner; all stored row ACLs server-only.',flush=True)
