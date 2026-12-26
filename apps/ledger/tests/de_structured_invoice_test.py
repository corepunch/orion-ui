"""Germany 2027: verify real emitted XML, refusal paths and historical output selection."""
import argparse,copy,hashlib,tempfile
import xml.etree.ElementTree as ET
from pathlib import Path
from year_boundary_test import probe,CASE_NUMBER

def run(exe, export=None, export_units=None):
    with tempfile.TemporaryDirectory(prefix='ledger-de-structured-') as tmp:
        base=Path(tmp)
        for day in ['2026-12-31','2027-01-01','2027-12-31','2028-01-01']:
            val,dst=probe(exe,base,'de-2026',day,day)
            out=dst/'print'/f'{CASE_NUMBER}-invoice-ubl.xml'
            if day.startswith('2026'):
                assert val['default_outputs']==2 and val['selected_form']==1 and out.is_file()
            elif day.startswith('2027'):
                assert val['required_form']==9 and val['default_outputs']==1 and val['selected_form']==0
                root=ET.parse(out).getroot()
                assert root.findtext('{*}CustomizationID')=='urn:cen.eu:en16931:2017'
                assert root.findtext('{*}IssueDate')==day and root.findtext('{*}ID')==CASE_NUMBER
                assert root.findtext('{*}DocumentCurrencyCode')=='EUR'
                assert root.findtext('{*}LegalMonetaryTotal/{*}TaxExclusiveAmount')=='642.60'
                assert root.findtext('{*}TaxTotal/{*}TaxAmount')=='107.73'
                assert root.findtext('{*}LegalMonetaryTotal/{*}PayableAmount')=='750.33'
                amounts=sorted((r.findtext('{*}TaxCategory/{*}Percent'),r.findtext('{*}TaxableAmount'),r.findtext('{*}TaxAmount')) for r in root.findall('.//{*}TaxSubtotal'))
                assert amounts==[('19.00','522.90','99.35'),('7.00','119.70','8.38')],amounts
                assert not (dst/'print'/f'{CASE_NUMBER}-invoice.html').exists()
                if export and day=='2027-01-01':
                    with export.open('xb') as f:f.write(out.read_bytes())
                    print('Synthetic UBL (SHA-256):',hashlib.sha256(out.read_bytes()).hexdigest())
            else:
                assert val['default_outputs']==val['selected_form']==0 and not out.exists()
            assert val['historical_reprint']==1
        def overseas(d,lines,r):
            old=next(x for x in r.find('counterparties') if x.get('id')==d.get('counterparty_id'))
            party=copy.deepcopy(old);party.set('id','1002');party.set('country_code','AT')
            r.find('counterparties').append(party);d.set('counterparty_id','1002')
        def missing_tax_id(d,lines,r):
            old=next(x for x in r.find('counterparties') if x.get('id')==d.get('counterparty_id'))
            party=copy.deepcopy(old);party.set('id','1002');party.set('vat_id','');party.set('tax_id','')
            r.find('counterparties').append(party);d.set('counterparty_id','1002')
        for label,edit in {
            'foreign-supplier-or-customer':overseas,'missing-business-id':missing_tax_id,
            'missing-due':lambda d,l,r:d.set('due_date',''),
            'earlier-supply':lambda d,l,r:d.set('supply_date','2026-12-31'),
            'discounted':lambda d,l,r:d.set('discount_terms','2%'),
            'advance':lambda d,l,r:d.set('tax_date','2026-12-29'),
            'advance-invoice-reference':lambda d,l,r:d.set('advance_invoice_refs','earlier advance invoice'),
            'correction-or-reversal':lambda d,l,r:d.set('correction_of','2'),
            'special-regime':lambda d,l,r:d.set('tax_scheme','reverse-charge'),
            'zero-rate':lambda d,l,r:l[0].set('vat_rate_id','3'),
        }.items():
            val,dst=probe(exe,base,'de-2026','2027-01-01',label,edit)
            assert val['default_outputs']==val['selected_form']==0 and val['historical_reprint']==1,(label,val)
            assert not list((dst/'print').glob(CASE_NUMBER+'-*')),(label,dst)
        # Test every canonical DE catalogue unit without changing its local ID/code.
        # The PK packaging row deliberately uses the actual bundled item 1.
        for unit_id, expected in [(1,'C62'),(2,'XPK'),(3,'KGM'),(4,'HUR'),(5,'MON')]:
            def single_unit(d, lines, root):
                d.set('supply_kind','services')
                for line in lines[1:]:
                    root.find('doc_lines').remove(line)
                item_id='1'
                if unit_id!=2:
                    item=copy.deepcopy(root.find('items/item'))
                    item.set('id','1002')
                    item.set('unit_id',str(unit_id))
                    root.find('items').append(item)
                    item_id='1002'
                lines[0].set('item_id',item_id)
                lines[0].set('quantity','1.5')
                lines[0].set('price','13.37')
                lines[0].set('vat_rate_id','1')
            val,dst=probe(exe,base,'de-2026','2027-01-08','unit-'+expected,single_unit)
            assert val['posted']==val['default_outputs']==1 and val['required_form']==9,(expected,val)
            out=dst/'print'/f'{CASE_NUMBER}-invoice-ubl.xml'
            root=ET.parse(out).getroot()
            quantities=root.findall('.//{*}InvoicedQuantity')
            assert len(quantities)==1 and quantities[0].get('unitCode')==expected,(expected,quantities)
            assert quantities[0].text=='1.500'
            if export_units:
                path=export_units/(expected+'.xml')
                with path.open('xb') as f:f.write(out.read_bytes())
        def small(d,lines,r):
            for line in lines:line.set('price','1')
        val,dst=probe(exe,base,'de-2026','2027-01-01','small',small)
        assert val['required_form']==9 and val['default_outputs']==1 and val['selected_form']==0
        assert ET.parse(dst/'print'/f'{CASE_NUMBER}-invoice-ubl.xml').findtext('.//{*}PayableAmount')=='6.78'
    print('DE: existing 2026 options, both 2027 boundaries, mandatory structured route and no silent HTML fallback; 10 exclusions and small invoice checked.')
if __name__=='__main__':
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--checker',required=True,type=Path)
    a.add_argument('--emit-synthetic',type=Path,help='write the exact synthetic January UBL to a NEW path for independent validation')
    a.add_argument("--emit-unit-fixtures",type=Path,help="Existing empty directory: export synthetic unit witnesses for independent UBL validation")
    v=a.parse_args();run(v.checker.resolve(),v.emit_synthetic,v.emit_unit_fixtures)
