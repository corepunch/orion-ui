#!/usr/bin/env python3
"""Offline native Romashka witness for the v5 current-row protocol.

Only the checked-in sample enters the native provider. The backend fixture
must expose actual server operations and atomic writes over an isolated fake
transport, never a real Appwrite account or cloud database.
"""
import collections
from contextlib import contextmanager
import json
import os
import tempfile
from pathlib import Path
import re
import subprocess
import sys
import threading

ROOT = Path(__file__).resolve().parents[3]
FINGERPRINT = re.compile(r"native canonical content fingerprint ([a-f0-9]{64})")


def run(binary, client, fixture, paged=False, draft=False, wrapper_share=None, disabled_share=None):
    binary = Path(binary).resolve()
    client = Path(client).resolve()
    with tempfile.TemporaryDirectory(prefix='ledger-romashka-reviewed-seed-') as tmp:
        witness = Path(tmp)/'typed.json'
        materialized=Path(tmp)/'posted.xml'
        baseline = subprocess.run([str(binary), '--materialize-reviewed-fixture'], cwd=ROOT, text=True, stdout=subprocess.PIPE,
                                  env={**os.environ,'LEDGER_ROMASHKA_TEST_CAPTURE':str(witness),
                                       'LEDGER_ROMASHKA_TEST_MATERIALIZED':str(materialized),
                                       'LEDGER_ROMASHKA_TEST_SCHEMA':str(client.with_name('schema.json')),
                                       'LEDGER_ROMASHKA_TEST_FIXTURE_ONLY':'1'},
                                  timeout=60, check=True)
        # Pin the independently generated native Lua typed snapshot BEFORE
        # invoking the XML-based packager. Never repin to a different digest.
        approved=json.loads(witness.read_text())
        approved_digest=fixture.store_module.digest(approved)
        package=Path(tmp)/"reviewed-function"
        subprocess.run([sys.executable,"-B",str(client.with_name("package_function.py")),str(package),
                        "--source",str(ROOT/"apps/ledger/ledger.orion"),
                        "--reviewed-profile","ru-2026","--reviewed-example",str(materialized),"--reviewed-digest",approved_digest],
                       check=True,capture_output=True,text=True,cwd=ROOT)
        reviewed=(package/"reviewed-example.json").read_bytes()
        assert fixture.store_module.digest(json.loads(reviewed))==approved_digest
        fixture.approve_reviewed_seed(approved,reviewed)
        print("Native Lua approval and independently parsed XML package have identical SHA",approved_digest,flush=True)
        source=materialized.read_bytes()
    return run_materialized(binary,client,fixture,baseline,source,paged,draft,wrapper_share,disabled_share)


@contextmanager
def materialized_input(path,source):
    path.write_bytes(source)
    yield path


def run_materialized(binary,client,fixture,baseline,source,paged=False,draft=False,wrapper_share=None,disabled_share=None):
    expected = FINGERPRINT.findall(baseline.stdout)
    assert len(expected) == 2, baseline.stdout
    print(baseline.stdout, end='', flush=True)
    actual = []
    requests = collections.Counter()
    changes = []
    body_bytes = envelope_bytes = 0
    before = fixture.counts()
    fault = None
    pending_request = None
    phases = {}

    def census():
        now = fixture.counts()
        stats = fixture.stats()
        return {'requests': requests.copy(), 'body_bytes': body_bytes,
                'function_envelope_bytes': envelope_bytes, 'changed_data_rows': len(changes),
                'field_patch_bytes': sum(len(json.dumps(p[3], ensure_ascii=False,
                                            separators=(',', ':')).encode()) for p in changes),
                'new_business_rows': now[0] - before[0],
                'new_revisions': now[1] - before[1], 'provider': stats}

    mode = '--normalized-paged-draft-client' if paged and draft else '--normalized-draft-client' if draft else '--normalized-paged-client' if paged else '--normalized-client'
    if wrapper_share:mode='--wrapper-draft-client' if draft else '--wrapper-client'
    with tempfile.TemporaryDirectory(prefix='ledger-romashka-native-reopen-') as tmp, \
         materialized_input(Path(tmp)/'posted.xml',source) as materialized, \
         subprocess.Popen([str(binary), mode, str(wrapper_share or client)], cwd=ROOT,
                          env={**os.environ,'LEDGER_ROMASHKA_TEST_MATERIALIZED':str(materialized),
                               'LEDGER_ROMASHKA_TEST_SCHEMA':str(client.with_name('schema.json')),
                               'LEDGER_ROMASHKA_TEST_DISABLED_SHARE':str(disabled_share or '')},
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1) as proc:
        timeout = threading.Timer(90, proc.kill)
        timeout.daemon = True
        timeout.start()
        assert proc.stdin and proc.stdout
        for line in proc.stdout:
            if 'ROMASHKA_RPC ' not in line:
                actual.extend(FINGERPRINT.findall(line))
                print(line, end='', flush=True)
                continue
            prefix, payload = line.split('ROMASHKA_RPC ', 1)
            if prefix:
                print(prefix, end='', flush=True)
            req = json.loads(payload)
            op, data = req['operation'], req['request']
            wrapped_execution=False
            if op=='__http':
                assert wrapper_share
                if data['path']!='/functions/ledger-v5/executions':
                    value=fixture.account_http(data)
                    proc.stdin.write(json.dumps({'ok':True,'value':value},separators=(',',':'))+'\n');proc.stdin.flush()
                    continue
                raw=fixture.execution_http(data);parsed=json.loads(raw);op=parsed.pop('o');data=parsed
                req.update({'envelope':raw,'envelope_bytes':len(raw.encode()),'body_bytes':len(json.dumps(data,ensure_ascii=False,separators=(',',':')).encode())})
                wrapped_execution=True
            try:
                if op=='__sessions_closed':
                    fixture.verify_sessions_closed();value=True
                elif op=='__http_total':
                    value=sum(fixture.session_calls.values())+fixture.execution_http_calls
                elif op == '__reset':
                    if wrapper_share and fixture.counts()[1]==0:assert not fixture.endpoint.rows, 'No book writes allowed before reviewed example'
                    requests.clear()
                    changes.clear()
                    body_bytes = envelope_bytes = 0
                    before = fixture.counts()
                    fixture.reset_stats()
                    value = True
                elif op == '__fault':
                    fault = data['mode']
                    value = True
                elif op == '__torn':
                    fixture.arm_torn_read()
                    value = True
                elif op == '__torn_complete':
                    fixture.verify_torn_read()
                    value = True
                elif op == '__revisions':
                    value = fixture.counts()[1]
                elif op == '__effective_writes':
                    now = fixture.counts()
                    value = now[0] - before[0] + now[1] - before[1]
                elif op == '__summary':
                    label = data['label']
                    phases[label] = census()
                    if label == 'native changed-row save':
                        assert changes == [['counterparties', 1, 'u', {'name': 'QA Romashka ordinary edit'}]], changes
                        fixture.verify_exact_one_field_transaction('QA Romashka ordinary edit')
                    print(f'{label}: {phases[label]}', flush=True)
                    value = True
                else:
                    requests[op] += 1
                    body_bytes += req['body_bytes']
                    envelope_bytes += req['envelope_bytes']
                    if op == 'save':
                        assert {'b', 'r', 't', 'p'} <= set(data) <= {'b', 'r', 't', 'p', 'h'}, 'Normal save must not resend metadata'
                        changes.extend(data['p'])
                        if fault in ('publish-failure','lost-publish'):
                            pending_request=req['envelope']
                            if fault=='publish-failure':fixture.fail_next_transaction()
                        elif pending_request is not None:
                            assert req['envelope']==pending_request,'Exact pending native request/token changed during retry'
                            pending_request=None
                    assert len(req['envelope'].encode())==req['envelope_bytes']
                    value = fixture.handle(op, data, raw=req['envelope'])
                    if op == 'save' and fault == 'lost-publish':
                        fault = None
                        raise RuntimeError('mock dropped external save acknowledgement')
                reply = {'ok': True, 'value': value}
            except Exception as exc:
                if op == 'save' and fault == 'publish-failure':
                    phases['failed publish'] = census()
                    assert phases['failed publish']['new_revisions'] == 0
                    assert phases['failed publish']['new_business_rows'] == 0
                reply = {'ok': False, 'error': str(exc)}
            if wrapped_execution:
                if reply['ok']:
                    result={'status':'completed','responseStatusCode':200,'responseBody':json.dumps({'result':reply['value']},ensure_ascii=False,separators=(',',':'))}
                    reply={'ok':True,'value':{'code':201,'raw':json.dumps(result,ensure_ascii=False,separators=(',',':')),'retry':0}}
                elif reply['error'].startswith('Function HTTP '):
                    status=int(reply['error'].split(':',1)[0].split()[-1])
                    result={'status':'completed','responseStatusCode':status,'responseBody':json.dumps({'error':reply['error'].split(': ',1)[-1]})}
                    reply={'ok':True,'value':{'code':201,'raw':json.dumps(result,separators=(',',':')),'retry':0}}
            proc.stdin.write(json.dumps(reply, ensure_ascii=False, separators=(',', ':')) + '\n')
            proc.stdin.flush()
        timeout.cancel()
        if proc.wait(timeout=20):
            raise RuntimeError('Native v5 Romashka witness failed')
    assert actual == expected, 'Native provider accounting/field snapshots differ'
    assert fixture.counts()[1] == 5 + int(paged) + int(draft)
    ordinary = phases['native changed-row save']
    assert ordinary['requests'] == {'save': 1}
    if wrapper_share:assert ordinary['provider']['execution_http_calls']==1 and ordinary['provider']['execution_http_outer_body_bytes']>ordinary['function_envelope_bytes']
    assert ordinary['changed_data_rows'] == 1 and ordinary['new_revisions'] == 1
    field = {'name': 'QA Romashka ordinary edit'}
    assert ordinary['field_patch_bytes'] == len(json.dumps(field, separators=(',', ':')).encode())
    assert not ordinary['new_business_rows']
    assert phases['native changed-row retry']['requests'] == {'save': 1}
    assert phases['native changed-row retry']['new_revisions'] == 1
    assert phases['native lost-ack retry']['requests'] == {'save': 1}
    assert phases['native lost-ack retry']['new_revisions'] == 0
    assert phases['native no-op save']['requests'] == {}
    append = phases['native invoice append']
    assert append['requests'] == {'save': 1} and append['new_revisions'] == 1
    if draft:
        created=phases['native draft save']
        assert created['requests']=={'save':1} and created['new_business_rows']==2 and created['changed_data_rows']==2
        assert append['new_business_rows']==6 and append['changed_data_rows']==7
        assert fixture.draft_omission_rejected
        if wrapper_share:assert append['provider']['execution_http_calls']==1 and append['provider']['execution_http_outer_body_bytes']>append['function_envelope_bytes']
    else:assert append['new_business_rows'] >= 8 and append['changed_data_rows'] == append['new_business_rows']
    if paged:fixture.report_pages()
    print('Native provider: exact Romashka accounting, one field RPC, actual purchase, rollback and lost-ACK replay passed.', flush=True)
    return phases


if __name__ == '__main__':
    import argparse
    import importlib.util
    spec=importlib.util.spec_from_file_location("native_tables",Path(__file__).with_name("appwrite_romashka_normalized_tables.py"))
    assert spec.loader
    helper=importlib.util.module_from_spec(spec);spec.loader.exec_module(helper)
    Fixture=helper.Fixture
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary',type=Path,default=ROOT/'build/bin/test_ledger_appwrite_romashka_test')
    parser.add_argument('--protocol',type=Path,required=True)
    parser.add_argument('--paged',action='store_true',help='Force actual paged open on the same small native fixture; also test a torn read')
    parser.add_argument('--draft',action='store_true',help='Save/reopen actual native draft then post; require unchanged source line absence from delta')
    args = parser.parse_args()
    fixture=Fixture(args.protocol, force_paged=args.paged, verify_draft=args.draft)
    run(args.binary,args.protocol/'client.lua',fixture,paged=args.paged,draft=args.draft)
    fixture.verify_transaction_limit()
    fixture.verify_private_old_protocol_refusal()
    fixture.verify_current_only_source_gate()
