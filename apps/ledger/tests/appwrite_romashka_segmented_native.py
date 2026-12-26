#!/usr/bin/env python3
"""Offline native witness against independently injected reference transport.

The native binary owns the XML provider, SHA, typed ledger posting and actual
Lua client. This process supplies only a local reference server using JSON RPC
on stdio. No actual Appwrite credentials, network or production storage.
"""
import argparse
import collections
import importlib.util
import json
from pathlib import Path
import subprocess
import re
import threading
import tempfile
import sqlite3

ROOT = Path(__file__).resolve().parents[3]


def run(binary, protocol, database_path=None):
    baseline = subprocess.run([str(binary)],cwd=ROOT,text=True,stdout=subprocess.PIPE,timeout=60,check=True)
    print(baseline.stdout,end="",flush=True)
    baseline_digest = re.findall(r"native canonical content fingerprint ([a-f0-9]{64})",baseline.stdout)
    assert len(baseline_digest)==1
    candidate_digest=[]
    spec = importlib.util.spec_from_file_location('reference_segmented', protocol / 'prototype.py')
    module = importlib.util.module_from_spec(spec)
    assert spec.loader
    spec.loader.exec_module(module)
    secret = b'Romashka native witness: test only secret'
    def open_store():
        return module.SQLiteReferenceStore(database_path,secret) if database_path else module.MemoryStore(secret)
    store = open_store()
    def counts():
        if database_path is None:
            return len(store.segments),len(store.revisions)
        with sqlite3.connect(database_path) as db:
            return tuple(db.execute('SELECT count(*) FROM '+name).fetchone()[0] for name in ('segments','revisions'))
    print('Reference backend: '+('durable SQLite' if database_path else 'memory'),flush=True)
    fault = None
    requests = collections.Counter()
    written_rows = body_bytes = 0
    before_segments = before_revisions = 0
    phases = {}
    with subprocess.Popen([str(binary), '--segmented-client', str(protocol / 'client.lua')], cwd=ROOT,
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1) as proc:
        assert proc.stdin and proc.stdout
        timeout = threading.Timer(60, proc.kill)
        timeout.daemon = True
        timeout.start()
        for line in proc.stdout:
            # Native framework prefixes its first TEST line before flushing.
            if 'ROMASHKA_RPC ' not in line:
                candidate_digest.extend(re.findall(r'native canonical content fingerprint ([a-f0-9]{64})',line))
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
                    written_rows = body_bytes = 0
                    before_segments, before_revisions = counts()
                    value = True
                elif op == '__fault':
                    fault = data['mode']
                    value = True
                elif op == '__revisions':
                    value = counts()[1]
                elif op == '__effective_writes':
                    now_segments,now_revisions=counts()
                    value = now_segments - before_segments + now_revisions - before_revisions
                elif op == '__summary':
                    label = data['label']
                    now_segments,now_revisions=counts()
                    evidence = dict(requests=requests.copy(), transmitted_rows=written_rows,body_bytes=body_bytes,
                                    new_segments=now_segments-before_segments,
                                    new_revisions=now_revisions-before_revisions)
                    phases[label] = evidence
                    print(f'{label}: {evidence}', flush=True)
                    value = True
                else:
                    requests[op] += 1
                    body_bytes += req["body_bytes"]
                    if op == 'stage_delta':
                        written_rows += sum(len(s['changes']) for s in data['segments'])
                    elif op == 'stage':
                        raise AssertionError('Changed-row native client must use stage_delta, not full segment bodies')
                    if op in ('commit','commit_patch') and fault == 'publish-failure':
                        phases['failed publish'] = dict(requests=requests.copy(),transmitted_rows=written_rows,body_bytes=body_bytes)
                        print(f'failed publish: {phases["failed publish"]}',flush=True)
                        if database_path: store=open_store() # process-like durable restart
                        raise RuntimeError('mock publish failure before commit')
                    value = store.handle('synthetic-native-owner', op, data)
                    if op in ('commit','commit_patch') and fault == 'lost-publish':
                        fault = None
                        if database_path: store=open_store() # receipt must survive
                        raise RuntimeError('mock lost commit acknowledgement')
                reply = {'ok': True, 'value': value}
            except Exception as exc:
                reply = {'ok': False, 'error': str(exc)}
            proc.stdin.write(json.dumps(reply, ensure_ascii=False, separators=(',', ':')) + '\n')
            proc.stdin.flush()
        timeout.cancel()
        if proc.wait(timeout=20):
            raise RuntimeError('Native Romashka segmented witness failed')
    assert candidate_digest==baseline_digest,"Independent native postings differ (except audit timestamps)"
    assert counts()[1] == 4
    initial = phases['native canonical initial']
    assert initial['transmitted_rows'] == 192 and initial['new_revisions'] == 1
    assert initial['requests'] == {'status':1,'missing':1,'stage_delta':4,'commit':1}
    ordinary = phases['native changed-row save']
    assert ordinary['transmitted_rows'] == 1 and ordinary['new_segments'] == ordinary['new_revisions'] == 1
    assert ordinary['requests'] == {'status':1,'missing':1,'stage_delta':1,'commit_patch':1}
    failed = phases['failed publish']
    assert failed['transmitted_rows'] == 1 and failed['requests'] == {'status':1,'missing':1,'stage_delta':1,'commit_patch':1}
    assert phases['native lost-ack retry']['new_revisions'] == 0
    assert phases['native lost-ack retry']['transmitted_rows'] == 0
    assert phases['native lost-ack retry']['requests'] == {'status':1,'commit_patch':1}
    assert not phases['native no-op save']['requests']
    # One supplier edit follows a staged-but-unpublished attempt, then a retry.
    # The retry must not send any segment again. The staging approach's payload
    # granularity is measured separately from the request count in each phase.
    retry = phases['native changed-row retry']
    assert retry['transmitted_rows'] == 0 and retry['new_segments'] == 0 and retry['new_revisions'] == 1
    assert retry['requests'] == {'status':1,'missing':1,'commit_patch':1}
    print('Native typed provider and independently executed reference protocol passed.', flush=True)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--binary', type=Path, default=ROOT/'build/bin/test_ledger_appwrite_romashka_test')
    p.add_argument('--protocol', type=Path, required=True)
    p.add_argument('--backend',choices=['memory','durable','both'],default='both')
    a = p.parse_args()
    if a.backend in ('memory','both'):
        run(a.binary.resolve(), a.protocol.resolve())
    if a.backend in ('durable','both'):
        with tempfile.TemporaryDirectory(prefix='ledger-romashka-reference-') as tmp:
            run(a.binary.resolve(),a.protocol.resolve(),Path(tmp)/'reference.sqlite')
