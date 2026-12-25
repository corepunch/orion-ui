"""Exercise the normal CLI, IANA data and real validated Workshop journal (fictional only)."""
from datetime import datetime
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from zoneinfo import ZoneInfo

ROOT=Path(__file__).resolve().parents[3]
sys.path.insert(0,str(ROOT/'apps/ledger/tools'))
import workshop_calendar as cal


class CalendarTest(unittest.TestCase):
    z=ZoneInfo('Europe/Berlin')
    @classmethod
    def setUpClass(cls):
        cls.tmp=tempfile.TemporaryDirectory();cls.addClassCleanup(cls.tmp.cleanup)
        cls.dir=Path(cls.tmp.name);cls.journal=cls.dir/'workshop.json';clock=cal.resolve('2026-03-01T10:00',cls.z)
        events=[]
        def add(name,args):
            i=len(events);events.append(dict(request_id=f'r{i}',expected_revision=i,actor='test-actor',at_min=clock+i,command=name,args=args))
        for id_,name,kind in [('worker','Service team','worker'),('lift','Lift <A>','bay'),('second','Second bay','bay')]:
            add('resource.register',dict(id=id_,name=name,kind=kind))
        add('vehicle.register',dict(id='car',owner_ref='PRIVATE-CUSTOMER',make='QA',model='Sample',year=2020))
        minute=lambda v:cal.resolve(v,cls.z)
        def order(id_,start,end,resources):
            add('order.open',dict(id=id_,vehicle='car',complaint='PRIVATE-COMPLAINT'))
            add('order.quote',dict(id=id_,currency='EUR',lines=[dict(kind='labor',reference='qa',description='PRIVATE-PRICE-LINE',quantity=1,unit_minor=12345)]))
            add('order.approve',dict(id=id_,estimate_version=1))
            add('order.schedule',dict(id=id_,start_min=minute(start),end_min=minute(end),resources=resources))
        order('early','2026-10-25T02:15+02:00','2026-10-25T02:45+02:00',['worker','lift'])
        order('late','2026-10-25T02:15+01:00','2026-10-25T02:45+01:00',['worker','second'])
        order('cancelled','2026-10-25T04:00','2026-10-25T05:00',['worker','lift'])
        add('order.cancel',dict(id='cancelled',reason='PRIVATE-REASON'))
        order('moved','2026-10-25T06:00','2026-10-25T07:00',['worker','lift'])
        add('order.schedule',dict(id='moved',start_min=minute('2026-10-26T06:00'),end_min=minute('2026-10-26T07:00'),resources=['worker','lift']))
        add('resource.block',dict(id='midnight',resource='lift',start_min=minute('2026-10-24T23:40'),end_min=minute('2026-10-25T00:10'),reason='PRIVATE-BLOCK-REASON'))
        cls.journal.write_text(json.dumps(events));cls.digest=hashlib.sha256(cls.journal.read_bytes()).digest();cls.revision=len(events)
    def tearDown(self):
        self.assertEqual(self.digest,hashlib.sha256(self.journal.read_bytes()).digest())
    def cli(self,*args,ok=True):
        r=subprocess.run([sys.executable,'-B',str(cal.__file__),*map(str,args)],capture_output=True,text=True,timeout=10)
        if ok: self.assertEqual(r.returncode,0,r.stderr);return r.stdout
        self.assertNotEqual(r.returncode,0);self.assertEqual(r.stdout,'');return r.stderr
    def test_fold_and_gap(self):
        with self.assertRaisesRegex(ValueError,'ambiguous'):cal.resolve('2026-10-25T02:15',self.z)
        x=cal.resolve('2026-10-25T02:15',self.z,0);y=cal.resolve('2026-10-25T02:15',self.z,1)
        self.assertEqual(y-x,60);self.assertEqual(x,cal.resolve('2026-10-25T02:15+02:00',self.z));self.assertEqual(y,cal.resolve('2026-10-25T02:15+01:00',self.z))
        for value in ('2026-03-29T02:15','2026-03-29T02:15+01:00'):
            with self.assertRaisesRegex(ValueError,'does not exist'):cal.resolve(value,self.z)
        for text,fold in [('2026-10-25T02:15+05:00',None),('2026-10-25T02:15+02:00',1),('2026-10-25T10:15',1),('2026-10-25T10:15+00:60',None)]:
            with self.assertRaises(ValueError):cal.resolve(text,self.z,fold)
        self.assertIn('YYYY-MM-DD',self.cli('resolve','not-a-date','--zone','Europe/Berlin',ok=False))
        self.assertIn('no time zone',self.cli('resolve','2026-10-25T10:30','--zone','Mars/Fictional',ok=False).lower())
    def test_half_hour_fold_and_skipped_day(self):
        z=ZoneInfo('Australia/Lord_Howe');a=cal.resolve('2026-04-05T01:45',z,0);b=cal.resolve('2026-04-05T01:45',z,1)
        self.assertEqual(b-a,30)
        with self.assertRaisesRegex(ValueError,'does not exist'):cal.day_limits(datetime(2011,12,30).date(),ZoneInfo('Pacific/Apia'))
    def test_real_week_and_day_views(self):
        run=lambda date,span:json.loads(self.cli('view',self.journal,'--date',date,'--span',span,'--zone','Europe/Berlin','--resource','lift'))
        spring=run('2026-03-29','week')['days'];autumn=run('2026-10-25','week')['days']
        self.assertEqual((len(spring),spring[0]['date'],sum(d['elapsed_minutes'] for d in spring)),(7,'2026-03-23',10020))
        self.assertEqual((len(autumn),autumn[0]['date'],sum(d['elapsed_minutes'] for d in autumn)),(7,'2026-10-19',10140))
        self.assertEqual(spring[-1]['elapsed_minutes'],1380);self.assertEqual(autumn[-1]['elapsed_minutes'],1500)
        day=run('2026-10-25','day');self.assertEqual(day['source_revision'],self.revision)
        r=day['days'][0]['resources'][0];self.assertEqual(r['id'],'lift')
        self.assertEqual([(i['id'],i['elapsed_minutes']) for i in r['occupied']],[('block:midnight',10),('order:early',30)])
        self.assertEqual(sum(i['elapsed_minutes'] for i in r['unbooked']),1460)
        self.assertEqual(r['occupied'][1]['start'],'2026-10-25T02:15+02:00')
        html=self.cli('view',self.journal,'--date','2026-10-25','--format','html','--zone','Europe/Berlin')
        self.assertIn('Lift &lt;A&gt;',html);self.assertNotIn('Lift <A>',html);self.assertNotIn('PRIVATE-',html)
        for label in ('02:15+02:00','02:15+01:00','1500 elapsed minutes','order:early','order:late'):self.assertIn(label,html)
        js=self.cli('view',self.journal,'--date','2026-10-25','--zone','Europe/Berlin');self.assertNotIn('PRIVATE-',js)
    def test_real_multiresource_half_open_check(self):
        check=lambda start,end,*rs:json.loads(self.cli('check',self.journal,'--zone','Europe/Berlin','--start',start,'--end',end,*sum((['--resource',r] for r in rs),[])))
        early=check('2026-10-25T02:15+02:00','2026-10-25T02:45+02:00','lift','worker')
        self.assertFalse(early['unbooked']);self.assertEqual(len(early['conflicts']),1);self.assertEqual(early['conflicts'][0]['resources'],['lift','worker'])
        late=check('2026-10-25T02:15+01:00','2026-10-25T02:45+01:00','lift','worker')
        self.assertFalse(late['unbooked']);self.assertEqual(late['conflicts'][0]['resources'],['worker'])
        self.assertTrue(check('2026-10-25T02:45+02:00','2026-10-25T02:15+01:00','worker','lift')['unbooked'])
        self.assertTrue(check('2026-10-25T04:00','2026-10-25T07:00','worker','lift')['unbooked'])
        for opts in (['--resource','missing'],['--resource','lift','--resource','lift']):
            self.cli('check',self.journal,'--zone','Europe/Berlin','--start','2026-10-25T04:00','--end','2026-10-25T07:00',*opts,ok=False)
        self.cli('check',self.journal,'--zone','Europe/Berlin','--start','2026-10-25T02:15+01:00','--end','2026-10-25T02:45+02:00','--resource','lift',ok=False)
        self.cli('check',self.journal,'--zone','Europe/Berlin','--start','2026-10-25T02:15','--end','2026-10-25T02:45','--resource','lift',ok=False)


if __name__=='__main__':unittest.main()
