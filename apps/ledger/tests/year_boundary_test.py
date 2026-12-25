"""Generate disposable draft→post→print witnesses from the bundled synthetic books.

Only the UK's newly reviewed domestic B2B service slice is an acceptance contract.
The other five Jan-1 results are observed as distinct posting/printing gaps, not
assertions that the gaps should persist. Historical invoices must stay printable.
"""
import argparse, copy, json, re, shutil, subprocess, sys, tempfile
from pathlib import Path
import xml.etree.ElementTree as ET
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import country_data
CASE_NUMBER="SAL-0002"
def probe(exe, base, cfg, date, label, edit=None, source='sale'):
    source_dir=ROOT/'share/configurations'/cfg
    model=country_data.read_country(source_dir/'configuration.lua')
    # Pick the first actually printable named document, not a fictional canonical type.
    form=next(r for r in model['print_forms'] if r.get('doc_type_id',0) and r.get('valid_from'))
    root=ET.parse(source_dir/'demo.xml').getroot()
    original=next(d for d in root.find('documents') if d.get('doc_type_id')==str(form['doc_type_id']))
    candidate=original
    if source=='purchase':
        pt=next(r for r in model['doc_types'] if r['code']=='purchase')
        candidate=next(d for d in root.find('documents') if d.get('doc_type_id')==str(pt['id']))
    new=copy.deepcopy(candidate);new.set('id','1001');new.set('number',CASE_NUMBER if source=='sale' else 'PUR-0002')
    new.set('posted','0')
    for f in ('date','supply_date','tax_date','due_date'):new.set(f,date)
    root.find('documents').append(new)
    lines=[]
    for i,ln in enumerate(list(root.find('doc_lines'))):
        if ln.get('document_id')!=candidate.get('id'):continue
        row=copy.deepcopy(ln);row.set('id',str(2000+i));row.set('document_id','1001')
        root.find('doc_lines').append(row);lines.append(row)
    if cfg=='ru-2026':
        # The original teaching inventory is historical floating-point stock.
        # Buy this new article through the exact posting API before selling it;
        # never treat a nonexact opening balance as exact cost.
        item=copy.deepcopy(root.find('items/item'));item.set('id','1002')
        item.set('name','Synthetic 2026 boundary article');item.set('sku','BOUNDARY-TEST')
        root.find('items').append(item)
        purchase=next(d for d in root.find('documents') if d.get('doc_type_id')=='1')
        receipt=copy.deepcopy(purchase);receipt.set('id','1003');receipt.set('number','PUR-BOUNDARY')
        for f in ('date','supply_date','tax_date'):receipt.set(f,'2026-12-30')
        receipt.set('posted','0');root.find('documents').append(receipt)
        ET.SubElement(root.find('doc_lines'),'doc_line',id='3000',document_id='1003',item_id='1002',vat_rate_id='1',quantity='100',price='10')
        for row in lines:row.set('item_id','1002');row.set('vat_rate_id','1')
    if cfg=='gb-2026' and date=='2027-01-01' and label==date:
        # A second issued number must not stop reprinting its predecessor.
        later=copy.deepcopy(new);later.set('id','1004');later.set('number','SAL-0003')
        root.find('documents').append(later)
        for i,line in enumerate(lines):
            ln=copy.deepcopy(line);ln.set('id',str(4000+i));ln.set('document_id','1004')
            root.find('doc_lines').append(ln)
    if edit:edit(new,lines,root)
    dst=base/(cfg+'-'+label);dst.mkdir();data=dst/'fictional.xml'
    shutil.copyfile(source_dir/'demo.xml',dst/'original.xml')
    ET.ElementTree(root).write(data,encoding='utf-8',xml_declaration=True)
    proc=subprocess.run([str(exe),'--year-boundary',cfg,str(data),str(dst),original.get('id'),'1001',str(form['id'])],cwd=ROOT.parents[1],text=True,capture_output=True,timeout=100)
    if proc.returncode:raise AssertionError((cfg,date,proc.stdout,proc.stderr))
    values={k:int(v) for k,v in re.findall(r'(draft|posted|entries|total_minor|printed|historical_reprint|selected_form|default_outputs|required_form)=(\d+)',proc.stdout)}
    assert values['draft']==values['historical_reprint']==1,values
    if values['posted']==0:assert values['entries']==values['total_minor']==0,values
    return values,dst
def run(exe):
    with tempfile.TemporaryDirectory(prefix='ledger-synthetic-year-') as tmp:
        base=Path(tmp)
        for cfg in ['gb-2026','de-2026','ie-2026','mt-2026','nz-2026','ru-2026']:
            for date in ['2026-12-31','2027-01-01']:
                val,dst=probe(exe,base,cfg,date,date)
                assert date!='2026-12-31' or val['posted']==val['printed']==1,(cfg,val)
                if cfg=='gb-2026':
                    assert val['posted']==val['printed']==1 and val['entries']==2 and val['total_minor']==12000,val
                    html=(dst/'print'/f'{CASE_NUMBER}-invoice.html').read_text()
                    if date=='2027-01-01':assert (dst/'print'/'SAL-0003-invoice.html').is_file()
                    for text in [CASE_NUMBER,date,'VAT INVOICE','Example Services (SYNTHETIC)','Synthetic customer address','GB999999973','Consulting services','100.00','20.00','120.00','GBP','VAT 20%']:
                        assert text in html,text
                if cfg=='de-2026' and date=='2027-01-01':
                    assert val['posted']==val['printed']==1 and val['selected_form']==0 and val['required_form']==9,val
                    assert val['default_outputs']==1 and val['total_minor']==75033
                    ubl=ET.parse(dst/'print'/f'{CASE_NUMBER}-invoice-ubl.xml').getroot()
                    assert ubl.findtext('.//{*}PayableAmount')=='750.33'
                    assert not (dst/'print'/f'{CASE_NUMBER}-invoice.html').exists()
                print(cfg,date,json.dumps(val,sort_keys=True))
        for date,posted in [('2027-04-06',1),('2027-12-31',1),('2028-01-01',0)]:
            v,_=probe(exe,base,'gb-2026',date,'limit-'+date)
            assert v['posted']==v['printed']==posted and v['total_minor']==posted*12000,v
        v,_=probe(exe,base,'gb-2026','2027-01-01','purchase',source='purchase')
        assert v['posted']==1 and v['entries']==2 and v['total_minor']==4800,v
        # The narrow supported path must fail closed instead of silently pricing
        # other transactions as ordinary 20% domestic services.
        def bad_party(key,value):
            def edit(d,lines,r):
                old=next(p for p in r.find('counterparties') if p.get('id')==d.get('counterparty_id'))
                new=copy.deepcopy(old);new.set('id','1002');new.set(key,value)
                r.find('counterparties').append(new);d.set('counterparty_id','1002')
            return edit
        def no_unit(d,lines,r):
            old=next(i for i in r.find('items') if i.get('id')==lines[0].get('item_id'))
            new=copy.deepcopy(old);new.set('id','1002');new.set('unit_id','0')
            r.find('items').append(new);lines[0].set('item_id','1002')
        cases={
            'reduced':lambda d,l,r:l[0].set('vat_rate_id','2'),
            'zero':lambda d,l,r:l[0].set('vat_rate_id','3'),
            'goods':lambda d,l,r:d.set('supply_kind','goods'),
            'other-tax-point':lambda d,l,r:d.set('tax_date','2026-12-31'),
            'advance-point':lambda d,l,r:d.set('supply_date','2027-01-02'),
            'discount':lambda d,l,r:d.set('discount_terms','2% early payment'),
            'currency':lambda d,l,r:d.set('currency_id','1'),
            'negative-line':lambda d,l,r:l[0].set('quantity','-1'),
            'duplicate':lambda d,l,r:d.set('number','SAL-0001'),
            'skipped-number':lambda d,l,r:d.set('number','SAL-0009'),
            'different-series':lambda d,l,r:d.set('number','ALT-0002'),
            'no-registration':bad_party('vat_id',''),
            'no-unit':no_unit,
            'cross-border':bad_party('country_code','IE'),
        }
        for name,edit in cases.items():
            val,_=probe(exe,base,'gb-2026','2027-01-01',name,edit)
            assert val['posted']==val['printed']==0,(name,val)
        print('GB: exact 100+20=120 GBP sale and 40+8=48 GBP purchase; source-backed window, 14 unsupported controls and historical reprints verified.')
if __name__=='__main__':
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--checker',required=True,type=Path);run(a.parse_args().checker.resolve())
