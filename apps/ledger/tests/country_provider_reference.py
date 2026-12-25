"""Generate disposable country books from checked-in synthetic fixtures, never a user's files."""
import argparse
import copy
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
sys.path.insert(0,str(Path(__file__).resolve().parent))
from year_boundary_test import probe,ROOT

# January 2027, scope defined and guarded by each reviewed country's real rules.
EXPECTED={'gb-2026':12000,'ie-2026':12300,'nz-2026':11500,'mt-2026':11800}
def money_evidence(reference,net,vat,qty,price):
    root=ET.parse(reference).getroot()
    def rows(table,key,value):
        node=root.find(table)
        return [] if node is None else [x for x in node if x.get(key)==str(value)]
    def only(values):
        assert len(values)==1,values
        return values[0]
    doc=only(rows('documents','id',1001));change=only(rows('posting_revisions','document_id',1001))
    for node in [doc,change]:
        assert node.get('exact_money')=='1' and [int(node.get(f)) for f in ('amount_minor','vat_minor','total_minor')]==[net,vat,net+vat],node.attrib
    assert change.get('lines_captured')=='1'
    for entry_list in [rows('entries','document_id',1001),rows('revision_entries','revision_id',change.get('id'))]:
        assert len(entry_list)==2 and all(r.get('exact_money')=='1' for r in entry_list)
        assert sorted(int(r.get('amount_minor')) for r in entry_list)==sorted([net,vat])
    for row in [only(rows('doc_lines','document_id',1001)),only(rows('revision_lines','revision_id',change.get('id')))]:
        assert [int(row.get(f)) for f in ('quantity_milli','price_minor','amount_minor','vat_minor','total_minor')]==[qty,price,net,vat,net+vat]
    # The original 2026 bundled document was read/reposted in the older numeric
    # representation, never silently rewritten to the new authoring format.
    original=only(rows('documents','number','SAL-0001'))
    assert original.get('exact_money','0')=='0' and original.get('posted')=='1'
    old=rows('posting_revisions','document_id',original.get('id'));assert old and all(r.get('exact_money','0')=='0' for r in old)

def references(checker,workspace):
    out={}
    for cfg,total in EXPECTED.items():
        kwargs={}
        if cfg=='mt-2026':
            base=ET.parse(ROOT/'share/configurations'/cfg/'demo.xml')
            org=base.getroot().find('organizations/organization')
            org.set('vat_verified_on','2026-10-01');org.set('vat_verification_reference','SYNTHETIC recorded registration evidence - no live service')
            source=workspace/'mt-reviewed-org.xml';base.write(source,encoding='utf-8',xml_declaration=True)
            def edit(document,lines,r):
                customer=copy.deepcopy(next(p for p in r.find('counterparties') if p.get('id')==document.get('counterparty_id')))
                customer.set('id','1002');customer.set('vat_id','MT88888888');customer.set('name','MT test buyer')
                r.find('counterparties').append(customer);document.set('counterparty_id','1002');document.set('supply_kind','mt_it_support')
                item=copy.deepcopy(r.find('items/item'));item.set('id','1002');item.set('name','On-site software support by the hour')
                r.find('items').append(item);lines[0].set('item_id','1002')
            kwargs={'base_book':source,'edit':edit}
        stats,folder=probe(checker,workspace,cfg,'2027-01-01','provider-reference',export_name='reference.xml',**kwargs)
        assert stats['posted']==stats['printed']==stats['historical_reprint']==1 and stats['exact_entries']==2 and stats['total_minor']==total,(cfg,stats)
        reference=folder/'reference.xml'
        money_evidence(reference,10000,total-10000,1000,10000)
        form='SAL-0002-taxable-supply-info.html' if cfg=='nz-2026' else 'SAL-0002-invoice.html'
        rendering=(folder/'print'/form).read_bytes()
        destination=folder/'explicit-recovery';destination.mkdir()
        unchanged=hashlib.sha256(reference.read_bytes()).digest()
        check=subprocess.run([str(checker),'--verify-country-recovery',cfg,str(reference),str(destination)],cwd=ROOT.parents[1],
                             capture_output=True,text=True,timeout=45)
        assert check.returncode==0 and f'posted=1 entries=2 total_minor={total}' in check.stdout,(cfg,check.stderr,check.stdout)
        assert unchanged==hashlib.sha256(reference.read_bytes()).digest()
        assert rendering==(destination/'print'/form).read_bytes()
        print(f'{cfg}: 2 exact journal entries; gross {total} minor; fresh read-only reopen reproduces identical {form}',flush=True)
        # 1.5 × 13.37 gives 20.055: first round a positive line to 20.06,
        # then the configured standard-rate VAT to whole minor units.
        vat={'gb-2026':401,'ie-2026':461,'nz-2026':301,'mt-2026':361}[cfg]
        base_edit=kwargs.get('edit')
        def fractional(doc,lines,raw):
            if base_edit:base_edit(doc,lines,raw)
            lines[0].set('quantity','1.5');lines[0].set('price','13.37')
        # Test both sides, using the actual supplier / recipient fields.
        for side in ['sale','purchase']:
            fx,dir2=probe(checker,workspace,cfg,'2027-01-01','fractional-'+side,
                          **dict(kwargs,edit=fractional),source=side,export_name='reference.xml')
            assert fx['posted']==1 and fx['exact_entries']==2 and fx['total_minor']==2006+vat,(cfg,side,fx)
            money_evidence(dir2/'reference.xml',2006,vat,1500,1337)
        # These are data boundaries, not legal restrictions. Every DB write
        # and the original historical reprint must remain honest on refusal.
        for key,value in [('quantity','0.0001'),('price','13.375'),('quantity','10000.001'),('price','100000.01')]:
            def bad(doc,lines,raw,key=key,value=value):
                if base_edit:base_edit(doc,lines,raw)
                lines[0].set(key,value)
            result,_=probe(checker,workspace,cfg,'2027-01-01',f'refuse-{key}-{value}',**dict(kwargs,edit=bad))
            assert result.get('line_refused')==1 and result['posted']==result['printed']==result['entries']==0 and result['historical_reprint']==1,(cfg,key,value,result)
        out[cfg]={'file':reference,'form':form,'rendering':rendering,'total_minor':total}
    return out

if __name__=='__main__':
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--checker',required=True,type=Path);args=a.parse_args()
    with tempfile.TemporaryDirectory(prefix='ledger-country-provider-reference-') as tmp:
        references(args.checker.resolve(),Path(tmp))
