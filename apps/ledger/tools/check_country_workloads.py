#!/usr/bin/env python3
"""Synthetic 2027 service+bank workloads in disposable books, not tax return certification."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
import time
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[3]
SHARE = ROOT / 'apps/ledger/share'
# Independent fixed expected amounts in minor units; do not derive expected
# arithmetic from the same configuration/rates being exercised.
COUNTRIES = {
    'gb-2026': (2000, ('GB999999973', 'GB999999982', 'GB999999991')),
    'ie-2026': (2300, ('IE0000001A', 'IE0000001B', 'IE0000001C')),
    'nz-2026': (1500, ('NZ000000001', 'NZ000000002', 'NZ000000003')),
    'mt-2026': (1800, ('MT12345678', 'MT87654321', 'MT12348765')),
}


def seed(config, path):
    tree = ET.parse(SHARE / 'configurations' / config / 'demo.xml')
    root = tree.getroot()
    root.find('documents').clear()
    root.find('doc_lines').clear()
    ids = COUNTRIES[config][1]
    parties = [root.find('organizations/organization'), *root.findall('counterparties/counterparty')]
    for party, registration in zip(parties, ids, strict=True):
        party.set('vat_id', registration)
        party.set('registration_kind', 'article10' if config == 'mt-2026' else 'vat')
        party.set('vat_verified_on', '2026-10-01')
        party.set('vat_verification_reference', 'SYNTHETIC-only recorded evidence')
    item = root.find('items/item')
    item.set('kind', 'service')
    item.set('name', 'Synthetic domestic service (not a real supply)')
    tree.write(path, encoding='utf-8', xml_declaration=True)


def grouped(root, table, field):
    result = {}
    for row in root.findall(f'{table}/*'):
        result.setdefault(row.get(field), []).append(row)
    return result


def exact(row, amount):
    assert row.get('exact_money') == '1' and int(row.get('amount_minor')) == amount


def check_book(path, tax, count):
    root = ET.parse(path).getroot()
    docs = root.findall('documents/document')
    revisions = grouped(root, 'posting_revisions', 'document_id')
    entries = grouped(root, 'entries', 'document_id')
    snapshots = grouped(root, 'revision_entries', 'revision_id')
    rev_lines = grouped(root, 'revision_lines', 'revision_id')
    allocations = grouped(root, 'revision_bank_allocations', 'revision_id')
    gross = 10000 + tax
    assert len(docs) == len(revisions) == len(entries) == len(snapshots) == count
    assert len(allocations) == len(rev_lines) == count // 2
    by_id = {d.get('id'): d for d in docs}
    by_type = {i: 0 for i in (1, 2, 6, 7)}
    settled = set()
    for d in docs:
        doc_id, kind = d.get('id'), int(d.get('doc_type_id'))
        by_type[kind] += 1
        rev, = revisions[doc_id]
        rev_id = rev.get('id')
        assert rev.get('action') == 'post' and d.get('posted') == '1'
        assert rev.get('date') == d.get('date')
        if kind in (1, 2):
            for record in (d, rev):
                exact(record, 10000)
                assert int(record.get('vat_minor')) == tax and int(record.get('total_minor')) == gross
            line, = rev_lines[rev_id]
            assert [int(line.get(f)) for f in ('quantity_milli', 'price_minor', 'amount_minor', 'vat_minor', 'total_minor')] == [1000, 10000, 10000, tax, gross]
            want = [(8, 4, 10000), (3, 4, tax)] if kind == 1 else [(2, 7, 10000), (2, 5, tax)]
        else:
            value = 5000 if kind == 6 else gross
            for record in (d, rev):
                assert record.get('exact_money') == '1' and int(record.get('total_minor')) == value
                assert int(record.get('vat_minor', '0')) == 0
            allocation, = allocations[rev_id]
            invoice = allocation.get('invoice_id')
            assert invoice not in settled
            settled.add(invoice)
            assert by_id[invoice].get('doc_type_id') == ('2' if kind == 6 else '1')
            assert d.get('counterparty_id') == by_id[invoice].get('counterparty_id')
            assert allocation.get('invoice_revision_id') == revisions[invoice][0].get('id')
            assert int(allocation.get('amount_minor')) == value
            want = [(1, 2, value)] if kind == 6 else [(4, 1, value)]
        for evidence in (entries[doc_id], snapshots[rev_id]):
            assert all(e.get('exact_money') == '1' and e.get('date') == d.get('date') for e in evidence)
            got = [(int(e.get('debit_id')), int(e.get('credit_id')), int(e.get('amount_minor'))) for e in evidence]
            assert sorted(got) == sorted(want), (kind, got, want)
    assert set(by_type.values()) == {count // 4} and len(settled) == count // 2
    assert root.find('balances') is None  # transient reports stay out of the book


# Actual native recipes, not duplicated report implementation. Return small
# aggregates so even the 10k run doesn't need to buffer full printable HTML.
REPORT = '''local json=dofile("share/lua/orion/json.lua")
local tax=ledger.automation.preview("report.exact_tax_reconciliation",{date_from="2027-01-01",date_to="2027-02-28"})
local result={groups=tax.groups,documents=#tax.documents,omissions=#tax.omissions,periods={}}
for _,date in ipairs({"2027-01-31","2027-02-01"}) do
  local report=ledger.automation.preview("report.debt_aging",{as_of=date})
  local rows={}
  assert(#report.rows==2)
  for _,row in ipairs(report.rows) do
    assert(not rows[row.direction])
    rows[row.direction]={due=row.net_due_minor,status=row.status}
  end
  result.periods[date]=rows
end
print(json.encode(result))
'''


def review(runner, config, folder, count, tax, timeout):
    script = folder / 'report.lua'
    script.write_text(REPORT)
    def run():
        result = subprocess.run([str(runner), '--data', str(folder), '--config', config,
                                 '--script', str(script), '--share', str(SHARE)],
                                cwd=ROOT, timeout=timeout, text=True, capture_output=True)
        assert result.returncode == 0, (result.stdout, result.stderr)
        return json.loads(result.stdout)
    path = folder / 'infobase.xml'
    original = hashlib.sha256(path.read_bytes()).digest()
    result = run()
    assert hashlib.sha256(path.read_bytes()).digest() == original
    assert result == run()
    assert hashlib.sha256(path.read_bytes()).digest() == original
    groups = count // 4
    assert result['documents'] == 2 * groups and result['omissions'] == 0
    assert len(result['groups']) == 2 and {g['book'] for g in result['groups']} == {1, 2}
    for group in result['groups']:
        assert group['vat_rate_id'] == 1
        for date_basis in ('tax', 'booking'):
            values = group[date_basis]
            assert [values[k] for k in ('documents', 'net_minor', 'vat_minor', 'gross_minor')] == [groups, 10000*groups, tax*groups, (10000+tax)*groups]
    pre = result['periods']['2027-01-31']
    post = result['periods']['2027-02-01']
    for direction in ('receivable', 'payable'):
        assert pre[direction] == {'due': (10000+tax)*groups, 'status': 'exact_bands'}
        assert post[direction] == {'due': (5000+tax)*groups if direction == 'receivable' else 0,
                                   'status': 'allocation_exact'}


def check_seed_guard(checker, config, timeout):
    with tempfile.TemporaryDirectory(prefix='ledger-country-workload-refusal-') as tmp:
        folder = Path(tmp)
        path = folder / 'infobase.xml'
        seed(config, path)
        tree = ET.parse(path)
        tree.getroot().find('organizations/organization').set('tax_id', 'QA-OTHER-ID')
        tree.write(path, encoding='utf-8', xml_declaration=True)
        original = path.read_bytes()
        rejected = subprocess.run([str(checker), '--country-workload', config, str(folder), '4'],
                                  cwd=ROOT, timeout=timeout, capture_output=True, text=True)
        assert rejected.returncode != 0 and 'TEST-ONLY' in rejected.stderr, rejected.stderr
        assert path.read_bytes() == original


def run_country(checker, runner, config, count, timeout):
    check_seed_guard(checker, config, timeout)
    with tempfile.TemporaryDirectory(prefix=f'ledger-country-workload-{config}-') as tmp:
        folder = Path(tmp)
        path = folder / 'infobase.xml'
        seed(config, path)
        raw_sha = hashlib.sha256(path.read_bytes()).hexdigest()
        start = time.perf_counter()
        subprocess.run([str(checker), '--country-workload', config, str(folder), str(count)],
                       cwd=ROOT, timeout=timeout, check=True)
        tax = COUNTRIES[config][0]
        check_book(path, tax, count)
        review(runner, config, folder, count, tax, timeout)
        print(f'{config} raw_sha256={raw_sha} saved_bytes={path.stat().st_size} '
              f'wall_seconds={time.perf_counter()-start:.3f}: exact GL, allocation, tax and aging/reopens passed', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--checker', type=Path, default=ROOT/'build/bin/ledger-fixture-check')
    parser.add_argument('--runner', type=Path, default=ROOT/'build/bin/ledger-run')
    parser.add_argument('--documents', type=int, default=100)
    parser.add_argument('--country', choices=COUNTRIES, action='append')
    parser.add_argument('--timeout', type=int, default=3600)
    args = parser.parse_args()
    if args.documents < 4 or args.documents > 100000 or args.documents % 4:
        parser.error('--documents must be a multiple of 4 from 4 to 100000')
    for config in args.country or COUNTRIES:
        run_country(args.checker.resolve(), args.runner.resolve(), config, args.documents, args.timeout)


if __name__ == '__main__':
    main()
