"""Generate disposable draft→post→print witnesses from the bundled synthetic books.

Reviewed domestic UK/DE/IE slices have independent acceptance contracts.
Unreviewed Jan-1 results are observed as distinct posting/printing gaps, not
assertions that the gaps should persist. Historical invoices must stay printable.
"""
import argparse, copy, json, re, shutil, subprocess, sys, tempfile
from pathlib import Path
import xml.etree.ElementTree as ET
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import country_data
CASE_NUMBER="SAL-0002"
def probe(exe, base, cfg, date, label, edit=None, source='sale', base_book=None, export_name=None):
    source_dir=ROOT/'share/configurations'/cfg
    model=country_data.read_country(source_dir/'configuration.lua')
    # Pick the first actually printable named document, not a fictional canonical type.
    form=next(r for r in model['print_forms'] if r.get('doc_type_id',0) and r.get('valid_from'))
    original_path=base_book or source_dir/'demo.xml'
    root=ET.parse(original_path).getroot()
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
    if cfg=='ie-2026' and date >= '2027-01-01':
        # The old teaching book intentionally contains dummy names/registrations.
        # Add a new distinct synthetic recipient AND explicitly select the work
        # type, never infer a VAT class from the description or legacy default.
        cp=copy.deepcopy(next(r for r in root.find('counterparties') if r.get('id')==new.get('counterparty_id')))
        cp.set('id','1002');cp.set('vat_id','IE-SYNTHETIC-B');root.find('counterparties').append(cp)
        new.set('counterparty_id','1002');new.set('supply_kind','ie_mgmt')
    if cfg=='nz-2026' and date >= '2027-01-01':
        cp=copy.deepcopy(next(r for r in root.find('counterparties') if r.get('id')==new.get('counterparty_id')))
        cp.set('id','1002');cp.set('vat_id','NZ-SYNTHETIC-B');root.find('counterparties').append(cp)
        new.set('counterparty_id','1002');new.set('supply_kind','nz_b2b_tsi')
    if cfg in ('gb-2026','ie-2026') and date=='2027-01-01' and label==date:
        # A second issued number must not stop reprinting its predecessor.
        later=copy.deepcopy(new);later.set('id','1004');later.set('number','SAL-0003')
        root.find('documents').append(later)
        for i,line in enumerate(lines):
            ln=copy.deepcopy(line);ln.set('id',str(4000+i));ln.set('document_id','1004')
            root.find('doc_lines').append(ln)
    if edit:edit(new,lines,root)
    dst=base/(cfg+'-'+label);dst.mkdir();data=dst/'fictional.xml'
    shutil.copyfile(original_path,dst/'original.xml')
    ET.ElementTree(root).write(data,encoding='utf-8',xml_declaration=True)
    proc=subprocess.run([str(exe),'--year-boundary',cfg,str(data),str(dst),original.get('id'),'1001',str(form['id']),*([str(dst/export_name)] if export_name else [])],cwd=ROOT.parents[1],text=True,capture_output=True,timeout=100)
    if proc.returncode:raise AssertionError((cfg,date,proc.stdout,proc.stderr))
    values={k:int(v) for k,v in re.findall(r'(draft|posted|exact_entries|entries|total_minor|printed|historical_reprint|selected_form|default_outputs|required_form|line_refused|vat_quarter|journal_quarter)=(\d+)',proc.stdout)}
    assert values['draft']==values['historical_reprint']==1,values
    if values['posted']==0:assert values['entries']==values['total_minor']==0,values
    return values,dst
def run(exe):
    with tempfile.TemporaryDirectory(prefix='ledger-synthetic-year-') as tmp:
        base=Path(tmp)
        mt_verified=base/'mt-verified.xml'
        mt_root=ET.parse(ROOT/'share/configurations/mt-2026/demo.xml').getroot()
        mt_org=mt_root.find('organizations/organization')
        mt_org.set('vat_verified_on','2026-10-01')
        mt_org.set('vat_verification_reference','SYNTHETIC recorded registration evidence - no live service')
        ET.ElementTree(mt_root).write(mt_verified,encoding='utf-8',xml_declaration=True)
        def mt_reviewed_facts(d,lines,root):
            party=copy.deepcopy(next(p for p in root.find('counterparties') if p.get('id')==d.get('counterparty_id')))
            party.set('id','1002');party.set('name','MT synthetic registered business B');party.set('vat_id','MT88888888')
            root.find('counterparties').append(party);d.set('counterparty_id','1002');d.set('supply_kind','mt_it_support')
        for cfg in ['gb-2026','de-2026','ie-2026','mt-2026','nz-2026','ru-2026']:
            for date in ['2026-12-31','2027-01-01']:
                val,dst=probe(exe,base,cfg,date,date,
                              mt_reviewed_facts if cfg=='mt-2026' and date>='2027-01-01' else None,
                              base_book=mt_verified if cfg=='mt-2026' and date>='2027-01-01' else None)
                assert date!='2026-12-31' or val['posted']==val['printed']==1,(cfg,val)
                if cfg=='gb-2026':
                    assert val['posted']==val['printed']==1 and val['entries']==2 and val['total_minor']==12000,val
                    html=(dst/'print'/f'{CASE_NUMBER}-invoice.html').read_text()
                    if date=='2027-01-01':assert (dst/'print'/'SAL-0003-invoice.html').is_file()
                    for text in [CASE_NUMBER,date,'VAT INVOICE','Example Services (SYNTHETIC)','Synthetic customer address','GB999999973','Consulting services','100.00','20.00','120.00','GBP','VAT 20%']:
                        assert text in html,text
                if cfg=='ie-2026':
                    assert val['posted']==val['printed']==1 and val['entries']==2 and val['total_minor']==12300,val
                    html=(dst/'print'/f'{CASE_NUMBER}-invoice.html').read_text()
                    for value in [date,CASE_NUMBER,'VAT INVOICE','IE9999999W','Synthetic customer address','hour','Consulting services','100.00','23.00','123.00','EUR','VAT 23%']:
                        assert value in html,value
                    if date=='2027-01-01':
                        assert 'IE-SYNTHETIC-B' in html and (dst/'print'/'SAL-0003-invoice.html').is_file()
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
        for date,posted in [('2027-12-31',1),('2028-01-01',0)]:
            v,_=probe(exe,base,'ie-2026',date,'limit-'+date)
            assert v['posted']==v['printed']==posted and v['total_minor']==posted*12300,v
        v,_=probe(exe,base,'ie-2026','2027-01-01','purchase',source='purchase')
        assert v['posted']==1 and v['entries']==2 and v['total_minor']==4920,v
        def transition_edit(field):
            def edit(d,lines,root):
                if field=='advance':d.set('advance_invoice_refs','Prior advance invoice')
                elif field=='correction':d.set('correction_of','2')
                else:
                    old=next(i for i in root.find('items') if i.get('id')==lines[0].get('item_id'))
                    item=copy.deepcopy(old);item.set('id','1002')
                    item.set('kind','goods' if field=='goods' else 'inventory')
                    root.find('items').append(item);lines[0].set('item_id','1002')
            return edit
        for cfg in ('gb-2026','ie-2026','nz-2026','mt-2026'):
            for source in ('sale','purchase'):
                mt_setup=mt_reviewed_facts if cfg=='mt-2026' else None
                mt_book=mt_verified if cfg=='mt-2026' else None
                positive,_=probe(exe,base,cfg,'2027-01-01','reviewed-positive-'+source,
                                 edit=mt_setup,source=source,base_book=mt_book)
                assert positive['posted']==1 and positive['entries']==2 and positive['total_minor']>0,(cfg,source,positive)
                def set_explicit_service(d,lines,root,setup=mt_setup):
                    if setup:setup(d,lines,root)
                    next(i for i in root.find('items') if i.get('id')==lines[0].get('item_id')).set('kind','service')
                service_control,_=probe(exe,base,cfg,'2027-01-01','explicit-service-'+source,
                                        set_explicit_service,source=source,base_book=mt_book)
                assert service_control['posted']==1 and service_control['entries']==2,(cfg,source,service_control)
                for field in ('advance','correction','goods','other-kind'):
                    def combined(d,lines,root,setup=mt_setup,control=transition_edit(field)):
                        if setup:setup(d,lines,root)
                        control(d,lines,root)
                    rejected,_=probe(exe,base,cfg,'2027-01-01','reject-'+field+'-'+source,
                                     combined,source=source,base_book=mt_book)
                    assert rejected['posted']==0 and rejected['entries']==rejected['total_minor']==0,(cfg,field,source,rejected)
                    assert rejected['historical_reprint']==1,(cfg,field,source,rejected)
                    if source=='sale':assert rejected['printed']==0,(cfg,field,source,rejected)
        print('GB/IE/NZ/MT: positive domestic service sales/purchases with missing and explicit service kind; 32 advance/correction/goods/other-kind refusals and outgoing print refusals.')
        ie=dict(cases)
        # Edit only newly inserted synthetic objects. The genuine prior-year
        # invoice and customer stay byte-for-byte unchanged on every rejection.
        def ie_party(key,value):
            return lambda d,l,r: next(p for p in r.find('counterparties') if p.get('id')=='1002').set(key,value)
        ie.update({'zero':lambda d,l,r:l[0].set('vat_rate_id','5'),
                   'cross-border':ie_party('country_code','GB'), 'no-registration':ie_party('vat_id',''),
                   'unregistered':ie_party('registration_kind','none'),
                   'same-registration':ie_party('vat_id','IE9999999W'),
                   'legacy-generic':lambda d,l,r:d.set('supply_kind','services'),
                   'catering':lambda d,l,r:d.set('supply_kind','ie_cater_food'),
                   'farm-advice':lambda d,l,r:d.set('supply_kind','farm_advice'),
                   'reverse-charge':lambda d,l,r:d.set('tax_scheme','reverse')})
        for name,edit in ie.items():
            val,_=probe(exe,base,'ie-2026','2027-01-01',name,edit)
            assert val['posted']==val['printed']==0,(name,val)
        print(f'IE: 100+23=123 EUR sale, 40+9.20=49.20 purchase, {len(ie)} unsupported controls, sequential and historical reprints.')
        print('GB: exact 100+20=120 GBP sale and 40+8=48 GBP purchase; source-backed window, 14 unsupported controls and historical reprints verified.')
if __name__=='__main__':
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--checker',required=True,type=Path);run(a.parse_args().checker.resolve())
