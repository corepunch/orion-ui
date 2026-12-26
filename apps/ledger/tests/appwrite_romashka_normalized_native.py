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
import threading

ROOT = Path(__file__).resolve().parents[3]
FINGERPRINT = re.compile(r"native canonical content fingerprint ([a-f0-9]{64})")


def run(binary, client, fixture, paged=False, draft=False):
    binary = Path(binary).resolve()
    client = Path(client).resolve()
    with tempfile.TemporaryDirectory(prefix='ledger-romashka-reviewed-seed-') as tmp:
        witness = Path(tmp)/'typed.json'
        materialized=Path(tmp)/'posted.xml'
        baseline = subprocess.run([str(binary), '--local-materialize'], cwd=ROOT, text=True, stdout=subprocess.PIPE,
                                  env={**os.environ,'LEDGER_ROMASHKA_TEST_CAPTURE':str(witness),
                                       'LEDGER_ROMASHKA_TEST_MATERIALIZED':str(materialized),
                                       'LEDGER_ROMASHKA_TEST_SCHEMA':str(client.with_name('schema.json')),
                                       'LEDGER_ROMASHKA_LOCAL_FILE':str(Path(tmp)/'local.xml')},
                                  timeout=60, check=True)
        fixture.approve_reviewed_seed(json.loads(witness.read_text()))
        source=materialized.read_bytes()
    return run_materialized(binary,client,fixture,baseline,source,paged,draft)


@contextmanager
def materialized_input(path,source):
    path.write_bytes(source)
    yield path


def run_materialized(binary,client,fixture,baseline,source,paged=False,draft=False):
    expected = FINGERPRINT.findall(baseline.stdout)
    assert len(expected) == 2, baseline.stdout
    print(baseline.stdout, end='', flush=True)
    actual = []
    requests = collections.Counter()
    changes = []
    body_bytes = envelope_bytes = 0
    before = fixture.counts()
    fault = None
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
    with tempfile.TemporaryDirectory(prefix='ledger-romashka-native-reopen-') as tmp, \
         materialized_input(Path(tmp)/'posted.xml',source) as materialized, \
         subprocess.Popen([str(binary), mode, str(client)], cwd=ROOT,
                          env={**os.environ,'LEDGER_ROMASHKA_TEST_MATERIALIZED':str(materialized),
                               'LEDGER_ROMASHKA_TEST_SCHEMA':str(client.with_name('schema.json'))},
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
            try:
                if op == '__reset':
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
                        assert {'b', 'r', 't', 'p'} <= set(data) <= {'b', 'r', 't', 'p', 'q', 'h'}, 'Normal save must not resend metadata'
                        changes.extend(data['p'])
                        if fault == 'publish-failure':
                            fixture.fail_next_transaction()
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
            proc.stdin.write(json.dumps(reply, ensure_ascii=False, separators=(',', ':')) + '\n')
            proc.stdin.flush()
        timeout.cancel()
        if proc.wait(timeout=20):
            raise RuntimeError('Native v5 Romashka witness failed')
    assert actual == expected, 'Native provider accounting/field snapshots differ'
    assert fixture.counts()[1] == 5 + int(paged) + int(draft)
    ordinary = phases['native changed-row save']
    assert ordinary['requests'] == {'save': 1}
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
