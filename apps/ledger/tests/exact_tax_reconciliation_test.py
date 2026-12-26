"""Genuine current native accounting fixtures, exact original XML oracle and read-only report."""
import argparse
import copy
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
sys.path.insert(0,str(Path(__file__).resolve().parent))
from year_boundary_test import probe, ROOT

EXPECTED={'de-2026':1900,'gb-2026':2000,'ie-2026':2300,'nz-2026':1500,'mt-2026':1800}
REPO=ROOT.parents[1]

def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()
def rows(root,table,key,id):return [r for r in root.findall(f'{table}/*') if r.get(key)==str(id)]
def candidate(root):return next(r for r in root.findall('documents/document') if r.get('id')=='1001')
def oracle(xml):
    root=ET.parse(xml).getroot();doc=candidate(root)
    rev,=rows(root,'posting_revisions','document_id',1001)
    assert rev.get('action')=='post' and rev.get('exact_money')=='1' and rev.get('lines_captured')=='1'
    values={}
    for row in rows(root,'revision_lines','revision_id',rev.get('id')):
        v=values.setdefault(int(row.get('vat_rate_id')),[0,0,0])
        for i,k in enumerate(('amount_minor','vat_minor','total_minor')):v[i]+=int(row.get(k,'0'))
    total=[sum(v[i] for v in values.values()) for i in range(3)]
    assert total==[int(doc.get(k)) for k in ('amount_minor','vat_minor','total_minor')]
    actual=rows(root,'entries','document_id',1001)
    assert actual and all(e.get('exact_money')=='1' and e.get('date')==doc.get('date') for e in actual)
    assert sorted(int(e.get('amount_minor')) for e in actual)==sorted(int(e.get('amount_minor')) for e in rows(root,'revision_entries','revision_id',rev.get('id')))
    assert sum(int(e.get('amount_minor')) for e in actual)==total[2]
    return doc,values,total,int(rev.get('id'))

def review(runner,folder,xml,config,start,end,render=False):
    folder.mkdir();book=folder/'infobase.xml';shutil.copyfile(xml,book)
    original=sha(book);script=folder/'report.lua';params={'date_from':start,'date_to':end}
    # The fixture script has no mutable input except the two explicit ISO dates.
    script.write_text('local j=dofile("share/lua/orion/json.lua")\nlocal p=j.decode('+json.dumps(json.dumps(params)) +')\n'
                      'local r=ledger.automation.preview("report.exact_tax_reconciliation",p)\n'
                      'local html,printable=ledger.automation.browser_preview("report.exact_tax_reconciliation",j.encode(p))\n'
                      'assert(printable and html==r.document)\nprint(j.encode(r))\n',encoding='utf-8')
    args=[str(runner),'--data',str(folder),'--config',config,'--script',str(script),'--share',str(ROOT/'share')]
    def run():
        out=subprocess.run(args,cwd=REPO,text=True,capture_output=True,timeout=40)
        assert out.returncode==0,(config,start,end,out.stdout,out.stderr)
        assert sha(book)==original
        return json.loads(out.stdout)
    r=run();second=run()
    assert r==second and r['format']=='html' and r['configuration']==config and 'review only' in r['document']
    assert sha(book)==original
    if render:(folder/'tax-review.html').write_text(r['document'],encoding='utf-8')
    return r

def changed(xml,destination,edit):
    tree=ET.parse(xml);edit(tree.getroot());tree.write(destination,encoding='utf-8',xml_declaration=True);return destination

def check(r,doc,values,total,rev,book,tax,booking):
    rec=next(d for d in r['documents'] if d['id']==1001)
    assert [rec[k] for k in ('net_minor','vat_minor','gross_minor')]==total and rec['revision_id']==rev
    assert (rec['tax_in_period'],rec['booking_in_period'],rec['tax_date'],rec['booking_date'])==(tax,booking,doc.get('tax_date'),doc.get('date'))
    for rate,expected in values.items():
        group=next(g for g in r['groups'] if g['book']==book and g['vat_rate_id']==rate)
        for side,include in [('tax',tax),('booking',booking)]:assert [group[side][k] for k in ('net_minor','vat_minor','gross_minor')]==([0,0,0] if not include else expected)

def de_consultancy(checker, runner, base):
    """Supplier evidence attestation, native exact record and two original-accounting reports."""
    cfg = 'de-2026'
    tree = ET.parse(ROOT/'share/configurations'/cfg/'demo.xml')
    organization = tree.find('organizations/organization')
    organization.set('registration_kind', 'vat')
    source = base/'de-reviewed-consultancy.xml'
    tree.write(source, encoding='utf-8', xml_declaration=True)

    def consultancy(doc, lines, root):
        party = copy.deepcopy(root.find('counterparties/counterparty'))
        party.attrib.update(id='1002', name='Synthetic consultancy GmbH', vat_id='DE999111222',
                            country_code='DE', registration_kind='vat')
        root.find('counterparties').append(party)
        item = copy.deepcopy(root.find('items/item'))
        item.attrib.update(id='1002', sku='QA-CONSULT', name='Synthetic hourly consultancy', kind='service',
                           unit_id='4', vat_rate_id='1')
        root.find('items').append(item)
        doc.attrib.update(doc_type_id='16', number='EBR-0001', counterparty_id='1002',
                          supply_kind='de_consultancy', tax_scheme='ordinary', due_date=doc.get('date'),
                          comment='Retained supplier invoice QA-ER-2026-101')
        # 1.500 × 13.37 rounds from 20.055 to 20.06; 20.06 × 19% rounds
        # to 3.81; combined payable is 23.87. No goods account or movement.
        for line in lines[1:]:
            root.find('doc_lines').remove(line)
        del lines[1:]
        lines[0].attrib.update(item_id='1002', vat_rate_id='1', quantity='1.500', price='13.37')

    count = 0
    for date in ('2026-01-01', '2027-12-31'):
        stats, folder = probe(checker, base, cfg, date, 'consultancy-'+date, consultancy,
                              base_book=source, export_name='reference.xml')
        assert [stats[k] for k in ('posted','exact_entries','total_minor','printed','default_outputs')] == [1,2,2387,0,0], stats
        xml = folder/'reference.xml'
        doc, values, total, rev = oracle(xml)
        assert values == {1:[2006,381,2387]} and doc.get('comment') == 'Retained supplier invoice QA-ER-2026-101'
        root = ET.parse(xml).getroot()
        entries = rows(root, 'entries', 'document_id', 1001)
        assert sorted((e.get('debit_id'),e.get('credit_id'),e.get('credit_subconto_id'),int(e.get('amount_minor')))
                      for e in entries) == [('11','12','1002',381),('30','12','1002',2006)]
        legacy, = rows(root, 'documents', 'number', 'EL-0001')
        goods, = rows(root, 'documents', 'number', 'ER-0001')
        assert legacy.get('posted')=='1' and legacy.get('exact_money','0')=='0' and goods.get('posted')=='1'
        r = review(runner, base/('review-consultancy-'+date), xml, cfg, date, date, render=True)
        assert not r['omissions'], r['omissions']
        check(r,doc,values,total,rev,2,True,True)
        book = xml.parent/'infobase.xml'
        shutil.copyfile(xml, book)
        h = sha(book)
        script = xml.parent/'aging.lua'
        script.write_text(
            'local j=dofile("share/lua/orion/json.lua")\n'
            'local r=ledger.automation.preview("report.debt_aging", {as_of=' + json.dumps(date) + '})\n'
            'for _,p in ipairs(r.rows) do if p.counterparty_id==1002 and p.direction=="payable" then\n'
            '  assert(p.net_due_minor==2387 and p.buckets.not_due.minimum_minor==2387)\n'
            '  print(p.net_due_minor) return end end error("supplier missing")\n',
            encoding='utf-8')
        out = subprocess.run([str(runner),'--data',str(xml.parent),'--config',cfg,'--script',str(script),
                              '--share',str(ROOT/'share')], cwd=REPO, text=True, capture_output=True, timeout=40)
        assert out.returncode == 0 and out.stdout.strip() == '2387' and sha(book) == h, (out.stdout, out.stderr)
        count += 1

    def change_document(k,v):
        return lambda d,l,r: d.set(k,v)
    def change_supplier(k,v):
        return lambda d,l,r: rows(r,'counterparties','id',1002)[0].set(k,v)
    refusals = {
        'before-window': ('2025-12-31', lambda d,l,r: None),
        'after-window': ('2028-01-01', lambda d,l,r: None),
        'different-date': ('2027-03-01', change_document('tax_date','2027-02-28')),
        'source-missing': ('2027-03-01', change_document('comment','   ')),
        'discount': ('2027-03-01', change_document('discount_terms','2%')),
        'advance': ('2027-03-01', change_document('advance_invoice_refs','QA-ADV')),
        'foreign': ('2027-03-01', change_document('currency_id','1')),
        'reverse-charge': ('2027-03-01', change_document('tax_scheme','reverse_charge')),
        'same-party': ('2027-03-01', change_supplier('vat_id',organization.get('vat_id'))),
        'foreign-supplier': ('2027-03-01', change_supplier('country_code','AT')),
        'unregistered': ('2027-03-01', change_supplier('registration_kind','')),
        'reduced': ('2027-03-01', lambda d,l,r: l[0].set('vat_rate_id','2')),
        'goods': ('2027-03-01', lambda d,l,r: rows(r,'items','id',1002)[0].set('kind','goods')),
        'header-only': ('2027-03-01', lambda d,l,r: r.find('doc_lines').remove(l[0])),
    }
    for name,(date,edit) in refusals.items():
        def invalid(doc,lines,root):
            consultancy(doc,lines,root)
            edit(doc,lines,root)
        stats,_ = probe(checker,base,cfg,date,'consultancy-refused-'+name,invalid,base_book=source)
        assert not any(stats[k] for k in ('posted','entries','printed','default_outputs')), (name,stats)
    print(f'DE consultancy: {count} dated native posts, aging and tax reports; {len(refusals)} refusals with zero posting.')
    return count

def run(checker,runner,base):
    count=de_consultancy(checker,runner,base);good={}
    for cfg,vat in EXPECTED.items():
        extra={}
        if cfg=='mt-2026':
            t=ET.parse(ROOT/'share/configurations'/cfg/'demo.xml');org=t.find('organizations/organization');org.set('vat_verified_on','2026-10-01');org.set('vat_verification_reference','QA synthetic evidence')
            source=base/'mt-reviewed.xml';t.write(source,encoding='utf-8',xml_declaration=True)
            def mt(d,ls,r):
                customer=copy.deepcopy(next(p for p in r.find('counterparties') if p.get('id')==d.get('counterparty_id')));customer.set('id','1002');customer.set('vat_id','MT88888888');r.find('counterparties').append(customer);d.set('counterparty_id','1002');d.set('supply_kind','mt_it_support')
                item=copy.deepcopy(r.find('items/item'));item.set('id','1002');item.set('name','On-site software support by the hour');r.find('items').append(item);ls[0].set('item_id','1002')
            extra={'base_book':source,'edit':mt}
        for side in ['sale','purchase']:
            if cfg=='de-2026' and side=='purchase':
                # Actual local incoming goods invoice. It is not a supplier service
                # header and must not be relabelled as a newer exact header mode.
                def incoming(d,ls,r):
                    d.set('doc_type_id','1');d.set('number','ER-0002');d.set('counterparty_id','1')
                    d.set('supply_kind','goods');d.set('tax_scheme','ordinary')
                kw={'edit':incoming};probe_side='sale';date='2026-11-01';period=('2026-11-01','2026-11-30')
            else:
                kw=extra;probe_side=side;date='2027-01-01';period=('2027-01-01','2027-01-31')
            stats,folder=probe(checker,base,cfg,date,'tax-paper-'+side,source=probe_side,export_name='reference.xml',**kw)
            assert stats['posted']==1 and stats['exact_entries']>=2,(cfg,side,stats)
            xml=folder/'reference.xml';d,values,total,rev=oracle(xml)
            if cfg!='de-2026':assert total==([10000,vat,10000+vat] if side=='sale' else [4000,vat*2//5,4000+vat*2//5]),(cfg,side,total)
            else:assert total==[64260,10773,75033] and values=={1:[52290,9935,62225],2:[11970,838,12808]},(total,values)
            r=review(runner,base/f'review-{cfg}-{side}',xml,cfg,*period,render=True)
            assert not r['omissions'],(cfg,side,r['omissions']);check(r,d,values,total,rev,1 if side=='sale' else 2,True,True)
            assert r['status']=='qualified_scope_review_only'
            if side=='sale':good[cfg]=xml
            count+=1
    # Genuine previously reviewed UK 15-day actual issue after service completion.
    def cross(d,ls,r):
        p=copy.deepcopy(next(x for x in r.find('counterparties') if x.get('id')==d.get('counterparty_id')));p.set('id','1002');p.set('vat_id','GB999999982');r.find('counterparties').append(p);d.set('counterparty_id','1002')
        for k,v in dict(supply_kind='gb_once_sent',supply_date='2027-03-20',tax_date='2027-03-20',comment='QA actual issue record').items():d.set(k,v)
    stats,folder=probe(checker,base,'gb-2026','2027-04-04','tax-paper-cross',cross,export_name='reference.xml')
    assert (stats['posted'],stats['vat_quarter'],stats['journal_quarter'])==(1,1,2)
    xml=folder/'reference.xml';d,v,t,rev=oracle(xml)
    for label,dates,tf,bf in [('march',('2027-03-01','2027-03-31'),True,False),('april',('2027-04-01','2027-04-30'),False,True)]:
        r=review(runner,base/label,xml,'gb-2026',*dates,render=True);check(r,d,v,t,rev,1,tf,bf);assert not r['omissions'];count+=1
    # Existing legally reviewed Ireland service classification changes on July 1.
    # Native two actual posted invoices share one catalog item but different
    # stored rate IDs. A later master-data price/rate edit is not a new tax fact.
    tree=ET.parse(ROOT/'share/configurations/ie-2026/demo.xml')
    for row in tree.getroot().find('documents'):
        for k in ('date','supply_date','tax_date','due_date'):row.set(k,'2026-01-08')
    ie=base/'ie-january.xml';tree.write(ie,encoding='utf-8',xml_declaration=True)
    def meal(d,ls,r):
        c=copy.deepcopy(r.find('counterparties/counterparty'));c.set('id','1002');c.set('vat_id','IE9999998Y');r.find('counterparties').append(c);d.set('counterparty_id','1002')
        item=copy.deepcopy(r.find('items/item'));item.set('id','1002');item.set('kind','service');item.set('name','Hot served meal');item.set('sku','QA-FOOD');item.set('unit_id','2');item.set('price','0');item.set('vat_rate_id','0');r.find('items').append(item)
        d.set('supply_kind','ie_table_meal');l=ls[0];l.set('item_id','1002');l.set('quantity','2');l.set('price','24.99');l.set('vat_rate_id','2')
        later=copy.deepcopy(d);later.set('id','1004');later.set('number','SAL-0003')
        for k in ('date','supply_date','tax_date','due_date'):later.set(k,'2026-07-01')
        r.find('documents').append(later);n=copy.deepcopy(l);n.set('id','4000');n.set('document_id','1004');n.set('vat_rate_id','3');r.find('doc_lines').append(n)
    stats,folder=probe(checker,base,'ie-2026','2026-06-30','tax-paper-meal-change',meal,base_book=ie,export_name='reference.xml')
    assert stats['posted']==1 and stats['total_minor']==5673
    orig=folder/'reference.xml';d,v,t,rev=oracle(orig);assert v=={2:[4998,675,5673]}
    data=ET.parse(orig).getroot();july=next(d for d in data.find('documents') if d.get('id')=='1004');assert [int(july.get(k)) for k in ('amount_minor','vat_minor','total_minor')]==[4998,450,5448]
    def change_defaults(root):
        item=next(x for x in root.find('items') if x.get('id')=='1002');item.set('price','99.90');item.set('vat_rate_id','1')
    edit=changed(orig,base/'later-meal-catalog.xml',change_defaults)
    one=review(runner,base/'ie-meal-both',orig,'ie-2026','2026-06-01','2026-07-31',render=True)
    two=review(runner,base/'ie-meal-changed',edit,'ie-2026','2026-06-01','2026-07-31')
    assert one==two and not one['omissions']
    assert len(one['documents'])==len(one['groups'])==2
    for g,rate,want in zip(one['groups'],[2,3],[[4998,675,5673],[4998,450,5448]]):
        assert g['vat_rate_id']==rate and g['book']==1
        for side in ('tax','booking'):assert [g[side][k] for k in ('net_minor','vat_minor','gross_minor')]==want
    count+=2
    # Real legacy prior-year rows must never silently become exact. Corrupt only
    # separate synthetic recovery copies; the original refs remain byte-equal.
    nz=good['nz-2026'];original=sha(nz)
    historical=review(runner,base/'historical',nz,'nz-2026','2026-10-01','2026-10-31',render=True)
    assert historical['status']=='incomplete' and not historical['documents'] and len(historical['omissions'])>=2
    count+=1
    mixed=review(runner,base/'mixed-legacy-exact',nz,'nz-2026','2026-10-01','2027-01-31',render=True)
    d,v,t,rev=oracle(nz);check(mixed,d,v,t,rev,1,True,True)
    assert mixed['status']=='incomplete' and len(mixed['documents'])==1 and len(mixed['omissions'])>=2 and 'INCOMPLETE' in mixed['document']
    count+=1
    def lose_revision(root):rows(root,'posting_revisions','document_id',1001)[0].set('lines_captured','0')
    def change_line(root):rows(root,'doc_lines','document_id',1001)[0].set('vat_minor','123')
    def change_gl(root):rows(root,'entries','document_id',1001)[0].set('amount_minor','123')
    def bad_scheme(root):candidate(root).set('tax_scheme','cash')
    def no_tax_date(root):candidate(root).set('tax_date','')
    def foreign(root):
        currencies=root.find('currencies')
        if currencies is None:currencies=ET.SubElement(root,'currencies')
        ET.SubElement(currencies,'currency',id='9999',code='TESTFX',name='Synthetic foreign currency')
        candidate(root).set('currency_id','9999')
    def correction(root):candidate(root).set('correction_of','2')
    for label,edit in [('missing-snapshot',lose_revision),('line-mismatch',change_line),('gl-mismatch',change_gl),('unsupported-scheme',bad_scheme),('missing-tax-date',no_tax_date),('foreign-currency',foreign),('correction',correction)]:
        p=changed(nz,base/(label+'.xml'),edit)
        r=review(runner,base/label,p,'nz-2026','2027-01-01','2027-01-31')
        assert all(d['id']!=1001 for d in r['documents']) and any(d['id']==1001 for d in r['omissions']), (label,r)
        assert r['status']=='incomplete' and 'INCOMPLETE' in r['document'];count+=1
    assert sha(nz)==original
    print(f'{count} real native book/report cases, each fresh process twice; independent exact original XML, captured GL and printable bridge, no source changes.')

if __name__=='__main__':
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--checker',required=True,type=Path);a.add_argument('--runner',required=True,type=Path);a.add_argument('--artifacts',type=Path);args=a.parse_args()
    if args.artifacts:args.artifacts.mkdir();run(args.checker.resolve(),args.runner.resolve(),args.artifacts.resolve())
    else:
        with tempfile.TemporaryDirectory(prefix='ledger-exact-tax-paper-') as tmp:run(args.checker.resolve(),args.runner.resolve(),Path(tmp))
