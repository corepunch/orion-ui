"""Synthetic GB outgoing VAT time of supply, native journal, VAT books, full invoice and recovery."""
import argparse
import copy
import datetime as dt
import hashlib
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from country_provider_reference import money_evidence
from year_boundary_test import probe, ROOT


def run(exe, base):
    n = 0
    def scenario(completion, issue, tax, *, accepted, current='sale', mutate=None):
        nonlocal n
        n += 1
        def edit(d, lines, root):
            c=copy.deepcopy(next(i for i in root.find('counterparties') if i.get('id')==d.get('counterparty_id')))
            c.set('id','1002'); c.set('vat_id','GB999999982');root.find('counterparties').append(c);d.set('counterparty_id','1002')
            for k,v in dict(supply_kind='gb_once_sent',supply_date=completion,tax_date=tax,comment='Synthetic delivery record GB-TEST-02').items():d.set(k,v)
            if mutate:mutate(d,lines,root)
        stats,folder=probe(exe,base,'gb-2026',issue,'point-'+str(n),edit,source=current,export_name='reference.xml' if accepted else None)
        assert stats['posted']==stats['printed']==int(accepted),(n,completion,issue,tax,stats)
        if not accepted:
            assert stats['historical_reprint']==1 and stats['entries']==stats['total_minor']==0,stats
            assert not (folder/'print/SAL-0002-invoice.html').exists();return
        assert stats['entries']==stats['exact_entries']==2 and stats['total_minor']==12000
        quarter=lambda s:(dt.date.fromisoformat(s).month-1)//3+1
        assert (stats['vat_quarter'],stats['journal_quarter'])==(quarter(tax),quarter(issue)),stats
        p=folder/'reference.xml';money_evidence(p,10000,2000,1000,10000)
        saved=ET.parse(p).getroot();doc=next(d for d in saved.find('documents') if d.get('id')=='1001')
        assert [doc.get(k) for k in ('date','supply_date','tax_date','due_date','supply_kind','comment')]==[issue,completion,tax,issue,'gb_once_sent','Synthetic delivery record GB-TEST-02']
        assert any(z.get('closed_through')==issue for z in saved.find('period_locks'))
        entries=[r for r in saved.find('entries') if r.get('document_id')=='1001']; assert all(e.get('date')==issue for e in entries)
        f=folder/'print/SAL-0002-invoice.html'; rendered=f.read_bytes()
        for key,val in [('Date of issue',issue),('Supply date',completion),('Tax point',tax),('Total VAT','20.00 GBP'),('Total payable','120.00 GBP')]:assert f'{key}: {val}'.encode() in rendered,key
        dest=folder/'read-only-reopen';dest.mkdir();before=hashlib.sha256(p.read_bytes()).digest()
        result=subprocess.run([str(exe),'--verify-country-recovery','gb-2026',str(p),str(dest),issue],cwd=ROOT.parents[1],text=True,capture_output=True,timeout=40)
        assert result.returncode==0 and 'entries=2 total_minor=12000' in result.stdout,(result.stdout,result.stderr)
        assert rendered==(dest/'print/SAL-0002-invoice.html').read_bytes() and before==hashlib.sha256(p.read_bytes()).digest()
    # Day 14 and day 15 straddle calendar quarters. These are native VAT rows and native journal rows, not display dates.
    for delay in [0,1,13,14,15,30]:
        completion='2027-03-20';issue=(dt.date.fromisoformat(completion)+dt.timedelta(days=delay)).isoformat()
        scenario(completion,issue,issue if delay<=14 else completion,accepted=True)
        if delay:scenario(completion,issue,completion if delay<=14 else issue,accepted=False)
    scenario('2027-06-30','2027-07-14','2027-07-14',accepted=True)
    scenario('2027-09-30','2027-10-15','2027-09-30',accepted=True)
    scenario('2027-01-31','2027-02-14','2027-02-14',accepted=True)
    scenario('2027-02-01','2027-03-04','2027-02-01',accepted=False)
    scenario('2027-04-02','2027-04-01','2027-04-01',accepted=False)
    scenario('2026-12-31','2027-01-05','2027-01-05',accepted=False)
    scenario('2027-12-31','2028-01-01','2028-01-01',accepted=False)
    scenario('2027-02-29','2027-03-01','2027-03-01',accepted=False)
    scenario('2027-03-20','2027-04-04','2027-03-20',accepted=False,current='purchase')
    def closed(d,ls,r):
        locks = r.find('period_locks')
        if locks is None:locks=ET.SubElement(r,'period_locks')
        ET.SubElement(locks,'period_lock',id='1002',closed_through='2027-03-31')
    for change in [closed,lambda d,l,r:d.set('supply_kind','services'),lambda d,l,r:d.set('advance_invoice_refs','Prior VAT invoice for part'),lambda d,l,r:d.set('payment_reference','Earlier customer deposit'),lambda d,l,r:d.set('tax_scheme','cash'),lambda d,l,r:d.set('correction_of','2'),lambda d,l,r:d.set('supply_kind','continuous'),lambda d,l,r:d.set('supply_kind','gb_election'),lambda d,l,r:d.set('supply_kind','gb_extension'),lambda d,l,r:d.set('due_date','2027-03-01'),lambda d,l,r:d.set('comment',''),lambda d,l,r:d.set('discount_terms','2%'),lambda d,l,r:d.set('currency_id','1'),lambda d,l,r:l[0].set('vat_rate_id','2'),lambda d,l,r:next(x for x in r.find('counterparties') if x.get('id')=='1002').set('vat_id','GB999999973')]:
        scenario('2027-03-20','2027-04-04','2027-03-20',accepted=False,mutate=change)
    print(f'{n} native timing cases; nine successful full sales with independent reopen, quarter allocation and locked originals.')

if __name__=='__main__':
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--checker',required=True,type=Path);args=a.parse_args()
    with tempfile.TemporaryDirectory(prefix='ledger-gb-sent-') as tmp:run(args.checker.resolve(),Path(tmp))
