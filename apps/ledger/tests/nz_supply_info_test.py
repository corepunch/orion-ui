"""Actual signed-amount boundary, native posting, supplier-vs-recipient and rendered fields."""
import argparse,copy,sys,tempfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from year_boundary_test import probe
def run(exe):
    with tempfile.TemporaryDirectory(prefix='ledger-nz-tsi-') as tmp:
        base=Path(tmp);cfg='nz-2026';date='2027-01-01'
        # Exact net minor-unit LINE amounts. IRD thresholds use rounded aggregate
        # GST-inclusive consideration. In particular 1000.00 needs two lines.
        amounts={19999:(17388,3),20000:(17389,3),20001:(17390,2),99999:(86953,3),100000:(86954,3),100001:(86955,3)}
        def case(value,name,source='sale',party=None,doc=None,rate=None,expect=True):
            def edit(d,lines,r):
                q,b=amounts[value];ls=r.find('doc_lines');line=lines[0];line.set('price',f'{q/100:.2f}');line.set('quantity','1')
                other=copy.deepcopy(line);other.set('id','6142');other.set('price',f'{b/100:.2f}');ls.append(other)
                if rate:line.set('vat_rate_id',str(rate))
                for k,v in (doc or {}).items():d.set(k,v)
                cp=next(c for c in r.find('counterparties') if c.get('id')==d.get('counterparty_id'))
                for k,v in (party or {}).items():cp.set(k,v)
            v,folder=probe(exe,base,cfg,date,name,edit,source=source)
            assert bool(v['posted'])==expect and v['total_minor']==(value if expect else 0),(name,v)
            if source=='sale':
                assert bool(v['printed'])==expect and v['selected_form']==0 and v['required_form']==3,(name,v)
                if expect:
                    html=(folder/'print'/'SAL-0002-taxable-supply-info.html').read_text()
                    for text in ['TAXABLE SUPPLY INFORMATION','SAL-0002',date,'NZD','GST 15%','Supplier','Consulting services',f'{value/100:.2f}']:
                        assert text in html,(name,text)
                    assert 'TAX INVOICE —' not in html and not (folder/'print'/'SAL-0002-invoice.html').exists()
                    if (party or {}).get('phone'):assert party['phone'] in html
            else:
                assert not list((folder/'print').glob('PUR-0002*')),name # no output purporting to issue for supplier
        noid={'address':'','phone':'','vat_id':''}
        for v in amounts:
            case(v,'sale-'+str(v),party=noid,expect=v<=100000)
            case(v,'purchase-no-seller-gst-'+str(v),source='purchase',party={'address':'','vat_id':''},expect=v<=20000)
        case(100001,'named-with-address',party={'vat_id':''})
        case(100001,'named-with-phone',party={'address':'','vat_id':'','phone':'+64 SYNTHETIC 000'})
        case(100001,'supplier-provided-record',source='purchase',party={'address':''})
        for label,kwargs in {
          'notified-status':{'party':{'registration_kind':'none'}}, 'no-name-at-high':{'party':{'name':''}},
          'foreign-party':{'party':{'country_code':'AU'}}, 'different-scheme':{'doc':{'tax_scheme':'cash'}},
          'zero-rated':{'rate':2},'foreign-currency':{'doc':{'currency_id':'1'}},
          'early-payment':{'doc':{'tax_date':'2026-12-30'}},'other-supply':{'doc':{'supply_date':'2026-12-31'}},
          'discount':{'doc':{'discount_terms':'early payment 2%'}},'generic-no-attestation':{'doc':{'supply_kind':'services'}},
          'goods':{'doc':{'supply_kind':'goods'}},'buyer-created':{'doc':{'supply_kind':'selfbilling'}}}.items():
            case(100001,label,expect=False,**kwargs)
        for dt,success in [('2026-12-31',True),('2027-12-31',True),('2028-01-01',False)]:
            v,_=probe(exe,base,cfg,dt,'boundary-'+dt)
            assert bool(v['posted'])==success and bool(v['printed'])==success and v['total_minor']==(11500 if success else 0)
            assert v['default_outputs']==int(success),v  # 2026 legacy default must still emit its only selected form.
    print('NZ native: 6 exact GST-inclusive cents at both thresholds, both directions, address/phone and rejection controls; 30 disposable draft→post→output/reprint runs.')
if __name__=='__main__':
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--checker',required=True,type=Path);run(a.parse_args().checker.resolve())
