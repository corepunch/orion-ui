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
from types import SimpleNamespace
from unittest.mock import patch
from urllib.parse import urlsplit, parse_qs


def encoded(data):
    return json.dumps(data, ensure_ascii=False, sort_keys=True, separators=(',', ':')).encode()


class FakeTablesDB:
    def __init__(self, http_error):
        self.http_error = http_error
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
        if 'ord' in data:
            assert 'book_key' in data and 'seed_key' in data
            if any(t==table and all(r.get(k)==data[k] for k in ('book_key','seed_key','ord')) for (t,_),r in rows.items()):
                self.error(409)
        row = {'$id': rowid, **deepcopy(data)}
        rows[table, rowid] = row
        return deepcopy(row)

    def _materialize(self, ops):
        # Atomic conflict cannot expose any of the earlier staged operations.
        copy = deepcopy(self.rows)
        for entry in ops:
            assert entry['databaseId'] == 'ledger-normalized-native'
            action, table, rowid, data = (entry[key] for key in ('action', 'tableId', 'rowId', 'data'))
            if action == 'create':
                self._create(copy, table, rowid, data)
            elif action == 'update':
                if (table, rowid) not in copy:
                    self.error(409)
                assert not any(field.startswith('$') for field in data)
                copy[table, rowid].update(deepcopy(data))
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
                if len(ops) > self.operation_limit:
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
        assert parts[:3] == ['tablesdb', 'ledger-normalized-native', 'tables'] and parts[4] == 'rows', path
        table = parts[3]
        if len(parts) == 6:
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
    def __init__(self, protocol):
        protocol=Path(protocol).resolve()
        sys.path.insert(0,str(protocol.parent/'identity'))
        sys.path.insert(0,str(protocol))
        self.store_module=importlib.import_module('store')
        self.rest_module=importlib.import_module('rest')
        self.function=importlib.import_module('main')
        self.endpoint=FakeTablesDB(self.rest_module.HTTPFailure)
        self.account={'$id':'native-test-owner','$createdAt':'2026-12-01T10:00:00.000+00:00',
                      'status':True,'email':'native@example.invalid'}
        self.approved_seed=None
        self.auth_calls=0
        self.auth_response_bytes=0

    def approve_reviewed_seed(self,snapshot):
        self.approved_seed=self.store_module.digest(snapshot)
        self.reviewed_generation=snapshot['root']['orion-version']
        assert int(self.reviewed_generation)>=9, 'No legacy provider schema projection allowed'
        print('Independently materialized native generation '+self.reviewed_generation+' exact approved seed SHA '+self.approved_seed,flush=True)

    def transport(self,endpoint,project,auth,deadline):
        assert endpoint=='https://test.cloud.appwrite.io/v1' and project=='native-test'
        if set(auth)=={'X-Appwrite-JWT'}:
            assert auth['X-Appwrite-JWT'] in ('native-owner-jwt','native-other-jwt')
            def verified_account(method,path,body):
                assert (method,path,body)==('GET','/account',None)
                result=deepcopy(self.account)
                if auth['X-Appwrite-JWT']=='native-other-jwt':result['$id']='native-other-owner'
                self.auth_calls+=1
                self.auth_response_bytes+=len(encoded(result))
                return result
            return verified_account
        assert auth=={'X-Appwrite-Key':'native-fake-runtime-key'}, 'Only fake Function runtime may access TablesDB'
        return self.endpoint

    def _invoke(self,body,principal='owner',raw=None):
        env={'LEDGER_V5_PREVIEW_ENABLED':'isolated-qualification-only',
             'LEDGER_V5_ISOLATED_DATABASE':'ledger-normalized-native',
             'LEDGER_V5_REVIEWED_SEED_SHA':self.approved_seed or '',
             'APPWRITE_FUNCTION_API_ENDPOINT':'https://test.cloud.appwrite.io/v1',
             'APPWRITE_FUNCTION_PROJECT_ID':'native-test'}
        if raw is not None:
            assert json.loads(raw)==body
        req=SimpleNamespace(headers={'x-appwrite-user-jwt':'native-'+principal+'-jwt',
                                     'x-appwrite-user-id':'forged-identity',
                                     'x-appwrite-key':'native-fake-runtime-key'},
                            body_text=raw if raw is not None else json.dumps(body,ensure_ascii=False,separators=(',',':')))
        res=SimpleNamespace(json=lambda body,status,headers:(body,status,headers))
        with patch.dict('os.environ',env,clear=True),patch.object(self.function,'transport',self.transport):
            result,status,headers=self.function.main(SimpleNamespace(req=req,res=res))
        assert headers=={'Cache-Control':'no-store'}
        if status!=200:raise RuntimeError('Function HTTP '+str(status)+': '+result.get('error',''))
        return result['result']

    def handle(self, operation, data, raw=None):
        stale=operation=='save' and data.get('t')=='native-stale-writer'
        prior=deepcopy(self.endpoint.rows) if stale else None
        try:return self._invoke({'o':operation,**data},raw=raw)
        except RuntimeError as err:
            if stale:assert '409' in str(err) and self.endpoint.rows==prior
            raise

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

    def stats(self):
        return {**self.endpoint.stats(),'jwt_account_get':self.auth_calls,
                'jwt_account_response_bytes':self.auth_response_bytes}

    def verify_transaction_limit(self):
        before=deepcopy(self.endpoint.rows)
        snapshot=self.handle('open',{'name':'Romashka native fixture'})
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
        assert self.handle('open',{'name':'Romashka native fixture'})==snapshot
        print('Actual Function + Tables REST transaction operation-limit rejection left every native row and revision unchanged.',flush=True)

    def verify_private_old_protocol_refusal(self):
        prior=deepcopy(self.endpoint.rows)
        assert all(r['$permissions']==[] for r in prior.values())
        for body,principal,status in (({'o':'open','name':'Romashka native fixture'},'other',404),
              ({'operation':'head','request':{'book':'Romashka native fixture'}},'owner',400),
              ({'o':'open','name':'Romashka native fixture','account':'forged'},'owner',400)):
            try:self._invoke(body,principal)
            except RuntimeError as err:assert str(status) in str(err),str(err)
            else:raise AssertionError('Unsafe/legacy request unexpectedly accepted')
        assert self.endpoint.rows==prior
        print('Actual Function rejects prior protocol envelope, caller identity field and another verified owner; all stored row ACLs server-only.',flush=True)
