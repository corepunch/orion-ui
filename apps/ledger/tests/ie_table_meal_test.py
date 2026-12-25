"""Native Irish food-only table-service sales: precision, effective date and historical reprint."""
import argparse
import copy
import hashlib
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from country_provider_reference import money_evidence
from year_boundary_test import probe, ROOT


def run(exe, base):
    # Fresh synthetic book with a January serial-1 opener, so June precedes July
    # in an actual outgoing series. Never change a real book or the bundled demo.
    tree=ET.parse(ROOT/'share/configurations/ie-2026/demo.xml')
    for d in tree.getroot().find('documents'):
        for k in ('date','supply_date','tax_date','due_date'):d.set(k,'2026-01-08')
    original=base/'january-synthetic.xml';tree.write(original,encoding='utf-8',xml_declaration=True)
    count=0
    def scenario(date,rate,*,positive,change=None,side='sale',following=False):
        nonlocal count
        count+=1
        def edit(d,lines,raw):
            c=next((x for x in raw.find('counterparties') if x.get('id')=='1002'),None)
            if c is None:
                c=copy.deepcopy(next(x for x in raw.find('counterparties') if x.get('id')==d.get('counterparty_id')));c.set('id','1002');raw.find('counterparties').append(c);d.set('counterparty_id','1002')
            c.set('name','Fictional IE business');c.set('vat_id','IE9999998Y')
            item=copy.deepcopy(raw.find('items/item'));item.set('id','1002');item.set('name','Prepared hot meal served at restaurant table');item.set('sku','TABLE-FOOD');item.set('kind','service');item.set('unit_id','2');item.set('vat_rate_id','0');item.set('price','0');raw.find('items').append(item)
            d.set('supply_kind','ie_table_meal');l=lines[0];l.set('item_id','1002');l.set('quantity','2');l.set('price','24.99');l.set('vat_rate_id',str(rate))
            if change:change(d,l,c,item,raw)
            if following:
                # Identical service (same catalog row) with new independently chosen rate on 1 July.
                later=copy.deepcopy(d);later.set('id','1004');later.set('number','SAL-0003')
                for k in ('date','supply_date','tax_date','due_date'):later.set(k,'2026-07-01')
                raw.find('documents').append(later)
                nextline=copy.deepcopy(l);nextline.set('id','4000');nextline.set('document_id','1004');nextline.set('vat_rate_id','3');raw.find('doc_lines').append(nextline)
        stats,folder=probe(exe,base,'ie-2026',date,'served-'+str(count),edit,source=side,base_book=original,export_name='reference.xml' if positive else None)
        assert stats['posted']==stats['printed']==int(positive),(count,date,stats)
        if not positive:
            assert stats['entries']==stats['total_minor']==0 and stats['historical_reprint']==1
            assert not (folder/'print/SAL-0002-invoice.html').exists();return
        vat=675 if rate==2 else 450
        assert stats['exact_entries']==2 and stats['total_minor']==4998+vat,stats
        data=folder/'reference.xml';money_evidence(data,4998,vat,2000,2499)
        html=(folder/'print/SAL-0002-invoice.html').read_bytes()
        for v in ['served meal','Prepared hot meal served at restaurant table',date,'24.99','49.98',f'Total VAT: {vat/100:.2f} EUR',f'Total payable: {(4998+vat)/100:.2f} EUR','VAT 13.5%' if rate==2 else 'VAT 9%']:assert v.encode() in html,v
        raw=ET.parse(data).getroot()
        if following:
            both={d.get('number'):d for d in raw.find('documents')}
            assert (both['SAL-0002'].get('tax_date'),both['SAL-0002'].get('vat_minor'),both['SAL-0003'].get('tax_date'),both['SAL-0003'].get('vat_minor'))==('2026-06-30','675','2026-07-01','450')
            later_html=(folder/'print/SAL-0003-invoice.html').read_text();assert 'Total VAT: 4.50 EUR' in later_html
            for id,expected in [('1001',675),('1004',450)]:
                entries=[e for e in raw.find('entries') if e.get('document_id')==id]
                assert sorted(int(e.get('amount_minor')) for e in entries)==[expected,4998]
        # The menu may acquire a new price and default VAT later. A full-copy synthetic
        # reopen must display the original posted line, not apply those defaults.
        master=next(x for x in raw.find('items') if x.get('id')=='1002');master.set('price','99.90');master.set('vat_rate_id','1')
        data=folder/'synthetic-later-price.xml';ET.ElementTree(raw).write(data,encoding='utf-8',xml_declaration=True)
        dest=folder/'offline-reopen';dest.mkdir();before=hashlib.sha256(data.read_bytes()).digest()
        proc=subprocess.run([str(exe),'--verify-country-recovery','ie-2026',str(data),str(dest),date],cwd=ROOT.parents[1],capture_output=True,text=True,timeout=45)
        assert proc.returncode==0 and f'entries=2 total_minor={4998+vat}' in proc.stdout,(proc.stdout,proc.stderr)
        assert html==(dest/'print/SAL-0002-invoice.html').read_bytes() and before==hashlib.sha256(data.read_bytes()).digest()
    for date,rate in [('2026-06-30',2),('2026-07-01',3),('2026-12-25',3),('2027-01-01',3),('2027-12-31',3)]:
        scenario(date,rate,positive=True,following=date=='2026-06-30')
        scenario(date,3 if rate==2 else 2,positive=False)
    scenario('2028-01-01',3,positive=False)
    scenario('2027-01-01',3,positive=False,side='purchase')
    def mixed(d,l,c,i,r):
        extra=copy.deepcopy(l);extra.set('id','3020');extra.set('item_id','1');extra.set('vat_rate_id','1');r.find('doc_lines').append(extra)
    for edit in [mixed,lambda d,l,c,i,r:i.set('price','100'),lambda d,l,c,i,r:i.set('vat_rate_id','3'),lambda d,l,c,i,r:l.set('vat_rate_id','0'),lambda d,l,c,i,r:l.set('quantity','1.5'),lambda d,l,c,i,r:l.set('price','0'),lambda d,l,c,i,r:i.set('kind','goods'),lambda d,l,c,i,r:i.set('unit_id','1'),lambda d,l,c,i,r:d.set('supply_kind','ie_cater_food'),lambda d,l,c,i,r:d.set('supply_kind','takeaway'),lambda d,l,c,i,r:d.set('supply_kind','bottled_water'),lambda d,l,c,i,r:d.set('tax_scheme','cash'),lambda d,l,c,i,r:d.set('correction_of','2'),lambda d,l,c,i,r:d.set('supply_date','2026-12-31'),lambda d,l,c,i,r:d.set('discount_terms','2 for 1'),lambda d,l,c,i,r:d.set('advance_invoice_refs','prior advance'),lambda d,l,c,i,r:d.set('payment_reference','prior deposit'),lambda d,l,c,i,r:c.set('registration_kind','none'),lambda d,l,c,i,r:c.set('vat_id','IE9999999W'),lambda d,l,c,i,r:c.set('country_code','GB'),lambda d,l,c,i,r:d.set('currency_id','1')]:
        scenario('2027-01-01',3,positive=False,change=edit)
    print(f'{count} real native scenarios; five fresh offline reopens; same book €49.98 net June VAT €6.75 / July VAT €4.50; no purchase input claim or credit-note issuance.')

if __name__=='__main__':
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--checker',required=True,type=Path);args=a.parse_args()
    with tempfile.TemporaryDirectory(prefix='ledger-ie-meal-') as tmp:run(args.checker.resolve(),Path(tmp))
