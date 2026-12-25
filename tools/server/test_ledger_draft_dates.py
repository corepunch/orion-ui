"""Public native draft actions; only fabricated source journal and destination are opened."""
import argparse
import contextlib
import hashlib
import io
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
TOOLS=Path(__file__).resolve().parents[1]
ROOT=TOOLS.parent;APP=ROOT/'apps/ledger'
sys.path.insert(0,str(TOOLS))
import orion_server as server

class TestReviewedDraftDates(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name);self.state=self.root/'destination';self.source=self.root/'seed';self.source.mkdir()
        # Explicit destination fixture IDs: the approved Workshop source actually
        # names this counterparty and these items. No identity/name matching.
        ib=ET.Element('ib')
        ET.SubElement(ET.SubElement(ib,'organizations'),'organization',id='1',name='Synthetic private workshop',country_code='DE')
        ET.SubElement(ET.SubElement(ib,'counterparties'),'counterparty',id='9',name='Training customer',country_code='DE')
        items=ET.SubElement(ib,'items')
        for i,k,u in [(83,'Pads','1'),(84,'Completed repair','1')]:
            ET.SubElement(items,'item',id=str(i),name=k,sku='QA-'+str(i),vat_rate_id='1',unit_id=u)
        ET.ElementTree(ib).write(self.source/'infobase.xml',encoding='utf-8')
        self.original=(self.source/'infobase.xml').read_bytes()
        server.initialize(argparse.Namespace(state=self.state,application='ledger',country='DE',configuration='de-2026',
            executable=str(ROOT/'build/bin/ledger-run'),resources=str(APP/'share'),source=self.source))
        self.tokens={}
        for role in ['accountant','admin','auditor']:
            with contextlib.redirect_stdout(io.StringIO()) as f:
                server.add_user(argparse.Namespace(state=self.state,user='review-'+role,role=role,revoke=False))
            self.tokens[role]=f.getvalue().strip()
        self.c=server.Company(self.state);self.addCleanup(lambda:self.c.close());self.n=0
        self.call('maintenance.upgrade',role='admin')
    def call(self,cmd,args=None,role='accountant',ok=True):
        self.n+=1; actor,authenticated_role=self.c.authenticate(self.tokens[role])
        r=self.c.execute(actor,authenticated_role,dict(request_id='dates-'+str(self.n),expected_revision=self.c.status()['revision'],
                         command=cmd,args=args or {}))
        self.assertEqual(r.get('ok'),ok,r);return r.get('result')
    def bytes(self):
        current=self.c.db.execute('SELECT snapshot FROM current').fetchone()[0]
        return (self.state/'snapshots'/current/'infobase.xml').read_bytes()
    def refuse(self,cmd,args):
        prev=self.c.status()['revision'];before=self.bytes()
        self.call(cmd,args,ok=False)
        self.assertEqual(self.c.status()['revision'],prev);self.assertEqual(self.bytes(),before)
    def test_authentic_source_to_nonposting_disposable_draft(self):
        journal=self.root/'workshop.json';intent=self.root/'intent.json'
        lua=next(x for v in ['lua5.4','lua5.5','lua'] if (x:=shutil.which(v)))
        subprocess.run([lua,str(APP/'tests/workshop_handoff_test.lua'),str(journal),str(intent)],cwd=ROOT,
                       capture_output=True,check=True)
        sealed=hashlib.sha256(journal.read_bytes()+intent.read_bytes()).digest();i=json.loads(intent.read_text())
        self.assertEqual((i['configuration'],i['book'],i['price_basis'],i['currency'],i['counterparty_id'],i['reviewed_minor']),
                         ('de-2026','Synthetic Workshop books','net','EUR',9,7998))
        self.assertEqual(i['status'],'approved_for_ledger_review');self.assertNotEqual(i['recorded_actor'],'review-accountant')
        # A destination reviewer explicitly selects domestic 19% for these
        # two synthetic lines; 'standard' is a source hint, not a rate lookup.
        self.assertTrue(any(r['id']==1 and r['rate']==19 for r in self.call('catalogs.list',{'table':'vat_rates'})))
        reviewed={83:(2,1999,3998,760),84:(1,4000,4000,760)}
        lines=[]
        for row in i['lines']:
            qty,unit,net,vat=reviewed[row['item_id']]
            self.assertEqual((row['reviewed_quantity_milli'],row['unit_minor'],row['subtotal_minor']),(qty*1000,unit,net))
            self.assertEqual((net*19+50)//100,vat)
            lines.append({'item_id':row['item_id'],'vat_rate_id':1,'quantity':str(qty),'price':f'{unit//100}.{unit%100:02d}'})
        doc_type=next(t['id'] for t in self.call('catalogs.list',{'table':'doc_types'}) if t['code']=='outgoing_invoice')
        dates={k:i[k] for k in ('supply_date','tax_date','due_date')}
        args=dict(doc_type_id=doc_type,counterparty_id=9,date=i['issue_date'],lines=lines,**dates)
        before=self.bytes()
        with self.assertRaises(server.Refusal) as e:self.call('documents.create',args,'auditor')
        self.assertEqual(e.exception.status,403);self.assertEqual(before,self.bytes())
        d=self.call('documents.create',args)
        def stored():return next(r for r in self.call('documents.list',role='auditor') if r['id']==d['document_id'])
        def assert_facts(expected):
            row=stored();self.assertEqual({k:row[k] for k in ('date','supply_date','tax_date','due_date')},expected)
            self.assertFalse(row['posted']);self.assertEqual((row['amount_minor'],row['vat_minor'],row['total_minor']),('7998','1520','9518'))
            self.assertFalse(self.call('journal.list',role='auditor'));self.assertFalse(self.call('documents.history',d,'auditor'))
        facts=dict(date=i['issue_date'],**dates);assert_facts(facts)
        self.c.close();self.c=server.Company(self.state);assert_facts(facts)
        self.call('documents.update',dict(**d,counterparty_id=9,date=i['issue_date'],due_date='2027-01-28'))
        facts['due_date']='2027-01-28';assert_facts(facts)
        self.refuse('documents.update',dict(**d,counterparty_id=9,date=i['issue_date'],tax_date='2026-02-29'))
        # Accounting closing remains based on BOOKING date, not an asserted
        # VAT-filing close. Source review can't silently retime or post this
        # draft once its explicitly captured tax point has crossed that window.
        preview=self.call('period.preview_close',dict(date='2026-12-21'),'admin')
        self.assertEqual(preview['blockers'],0)
        self.call('period.close',dict(date='2026-12-21'),'admin')
        self.refuse('documents.post',d)
        self.refuse('documents.update',dict(**d,counterparty_id=9,date=i['issue_date'],tax_date='2026-12-22'))
        self.refuse('documents.replace_lines',dict(**d,lines=lines))
        assert_facts(facts)
        # Discarding an as-yet-unposted draft in an open booking period is
        # possible after reconciliation. No financial or filing entry exists.
        self.call('documents.delete',d);self.assertFalse(self.call('journal.list',role='auditor'))
        self.assertEqual((self.source/'infobase.xml').read_bytes(),self.original)
        self.assertEqual(hashlib.sha256(journal.read_bytes()+intent.read_bytes()).digest(),sealed)
    def test_invalid_or_closed_facts_fail_without_a_draft(self):
        args={'doc_type_id':2,'counterparty_id':9,'date':'2026-12-22','lines':[{'item_id':83,'vat_rate_id':1,'quantity':'1','price':'1.00'}]}
        # Existing callers without separate fields continue using their existing mode.
        self.call('period.close',{'date':'2026-11-30'},'admin')
        for field,value in [('date','2026-11-30'),('date','2026-12-22\x00junk'),('supply_date','2026-02-29'),
               ('tax_date','2026-11-30'),('tax_date','2024-02-30'),('due_date',20270121),('due_date','2027-01-21\x00junk'),
               ('due_date',''),('supply_date','2026-12-2')]:
            with self.subTest(field=field,value=value):self.refuse('documents.create',dict(args,**{field:value}))
        for extra in [dict(currency='USD'),dict(price_basis='gross'),dict(supply_kind='special'),
                      dict(posted=True),dict(lines=[dict(args['lines'][0],discount_minor=20)])]:
            self.refuse('documents.create',dict(args,**extra))
        d=self.call('documents.create',args)
        edit={'document_id':d['document_id'],'counterparty_id':9,'date':'2026-12-22'}
        self.refuse('documents.update',dict(edit,price_basis='gross'))
        self.refuse('documents.update',dict(edit,tax_date='2026-11-30'))
        # A description of an earlier delivery alone isn't a prior GL/VAT posting.
        self.call('documents.update',dict(edit,supply_date='2026-11-29',tax_date='2026-12-22',due_date='2028-02-29'))
        self.assertFalse(self.call('journal.list',role='auditor'))
    def test_completed_and_later_controls(self):
        # A later reversal is a distinct product operation, not a way to rewrite
        # a posted document's original dated facts.
        args=dict(doc_type_id=2,counterparty_id=9,date='2026-12-22',supply_date='2026-12-20',
                  tax_date='2026-12-21',due_date='2027-01-21',
                  lines=[dict(item_id=83,vat_rate_id=1,quantity='1',price='1.00')])
        d=self.call('documents.create',args)
        self.call('documents.post',d);self.assertEqual(len(self.call('journal.list',role='auditor')),2)
        self.call('period.close',dict(date='2026-12-22'),'admin')
        self.refuse('documents.update',dict(**d,counterparty_id=9,date='2026-12-23',tax_date='2026-12-23'))
        self.refuse('documents.reverse',dict(**d,date='2026-12-21',reason='test correction'))
        self.call('documents.reverse',dict(**d,date='2026-12-27',reason='test correction'))
        # Missing tax date still follows existing booking-date-only path.
        future=self.call('documents.create',dict(doc_type_id=2,counterparty_id=9,date='2026-12-28',lines=args['lines']))
        self.call('documents.post',future)
        self.c.close();self.c=server.Company(self.state)
        row=next(x for x in self.call('documents.list',role='auditor') if x['id']==d['document_id'])
        self.assertEqual([row[k] for k in ('date','supply_date','tax_date','due_date')],
                         [args[k] for k in ('date','supply_date','tax_date','due_date')])
        self.assertEqual(len(self.call('journal.list',role='auditor')),6)
if __name__=='__main__':unittest.main()
