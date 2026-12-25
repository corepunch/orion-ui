"""Full, supplier-issued Maltese tax invoices (not cash register fiscal receipts)."""
import argparse, copy, sys, tempfile
from pathlib import Path
import xml.etree.ElementTree as ET
sys.path.insert(0,str(Path(__file__).resolve().parent))
from year_boundary_test import probe, ROOT

def run(exe):
    with tempfile.TemporaryDirectory(prefix='ledger-mt-synthetic-art10-') as tmp:
        base=Path(tmp);cfg='mt-2026';original_input=ROOT/'share/configurations'/cfg/'demo.xml'
        def base_book(name, **changes):
            root=ET.parse(original_input).getroot()
            org=root.find('organizations/organization')
            org.set('vat_verified_on','2026-10-01')
            org.set('vat_verification_reference','SYNTHETIC recorded registration evidence - no live service')
            for k,v in changes.items():org.set(k,v)
            path=base/(name+'.xml');ET.ElementTree(root).write(path,encoding='utf-8',xml_declaration=True)
            return path
        verified=base_book('verified')
        count=0
        def case(name,source='sale',date='2027-01-01',party=None,doc=None,line=None,book=verified,expect=True):
            nonlocal count
            def edit(d,lines,r):
                customer=copy.deepcopy(next(p for p in r.find('counterparties') if p.get('id')==d.get('counterparty_id')))
                customer.set('id','1002');customer.set('vat_id','MT88888888')
                customer.set('name','MT test buyer' if source=='sale' else 'MT test seller')
                for k,v in (party or {}).items():customer.set(k,v)
                r.find('counterparties').append(customer);d.set('counterparty_id','1002')
                d.set('supply_kind','mt_it_support')
                for k,v in (doc or {}).items():d.set(k,v)
                for k,v in (line or {}).items():lines[0].set(k,v)
                item=copy.deepcopy(r.find('items/item'));item.set('id','1002')
                item.set('name','On-site software support by the hour')
                if name=='missing-unit':item.set('unit_id','0')
                if name=='free':item.set('price','0')  # no normal catalog default to fill the zero line
                r.find('items').append(item);lines[0].set('item_id','1002')
                if name=='later-issued':
                    later=copy.deepcopy(d);later.set('id','1004');later.set('number','SAL-0003')
                    r.find('documents').append(later)
                    for n,ln in enumerate(lines):
                        after=copy.deepcopy(ln);after.set('id',str(4000+n));after.set('document_id','1004')
                        r.find('doc_lines').append(after)
            val,folder=probe(exe,base,cfg,date,name,edit,source,book)
            count+=1
            assert bool(val['posted'])==expect and val['entries']==2*int(expect),(name,val)
            expected=11800 if source=='sale' else 4720
            if line and 'price' in line and expect:expected=5900
            assert val['total_minor']==(expected if expect else 0),(name,val)
            if expect and source=='sale':
                assert val['printed']==val['selected_form']==val['default_outputs']==1,val
                html=(folder/'print/SAL-0002-invoice.html').read_text()
                for text in ['TAX INVOICE','SAL-0002',date,'Example Services (SYNTHETIC)','Synthetic demo address',
                             'MT99999999','MT test buyer','MT88888888','Synthetic customer address',
                             'On-site software support by the hour','hour','VAT 18%','118.00' if expected==11800 else '59.00',
                             '18.00' if expected==11800 else '9.00','100.00' if expected==11800 else '50.00','EUR']:
                    assert text in html,text
            elif source=='purchase':
                assert not list((folder/'print').glob('PUR-0002*')),name
            if name=='later-issued':assert (folder/'print/SAL-0003-invoice.html').is_file()
            return val
        case('later-issued');case('incoming',source='purchase')
        case('full-even-when-simplification-possible',line={'price':'50'})
        case('end-of-review',date='2027-12-31');case('outside-review',date='2028-01-01',expect=False)
        cases={
            'article11-seller':dict(source='purchase',party={'registration_kind':'article11'}),
            'article11-recipient':dict(party={'registration_kind':'article11'}),
            'foreign-supplier':dict(source='purchase',party={'country_code':'IT'}),
            'no-customer-vat':dict(party={'vat_id':''}), 'same-entity':dict(party={'vat_id':'MT99999999'}),
            'no-supplier-verification':dict(source='purchase',party={'vat_verification_reference':''}),
            'future-recipient-verification':dict(party={'vat_verified_on':'2027-01-02'}),
            'organization-not-verified':dict(book=original_input),
            'foreign-currency':dict(doc={'currency_id':'1'}),'self-billing':dict(doc={'supply_kind':'selfbilling'}),
            'receipt':dict(doc={'supply_kind':'fiscal_receipt'}),'construction':dict(doc={'supply_kind':'construction'}),
            'legacy-generic':dict(doc={'supply_kind':'services'}),'other-scheme':dict(doc={'tax_scheme':'reverse'}),
            'different-tax-point':dict(doc={'tax_date':'2026-12-31'}),'advance':dict(doc={'supply_date':'2027-01-02'}),
            'discount':dict(doc={'discount_terms':'early settlement discount'}),
            'skipped-number':dict(doc={'number':'SAL-0009'}),'duplicate-number':dict(doc={'number':'SAL-0001'}),
            'reduced':dict(line={'vat_rate_id':'2'}),'zero':dict(line={'vat_rate_id':'5'}),
            'credit':dict(line={'quantity':'-1'}),'free':dict(line={'price':'0'}),'missing-unit':{},
        }
        for label,kwargs in cases.items():case(label,expect=False,**kwargs)
        historical,_=probe(exe,base,cfg,'2026-12-31','historical')
        assert historical['posted']==historical['printed']==historical['default_outputs']==1
        print(f'MT actual native: {count+1} disposable runs, {len(cases)} explicit negative controls; 100+18=118 sale, 40+7.20=47.20 received, full invoice at EUR59, no buyer-issued output, historical reprint and review window verified.')

if __name__=='__main__':
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--checker',required=True,type=Path);run(a.parse_args().checker.resolve())
