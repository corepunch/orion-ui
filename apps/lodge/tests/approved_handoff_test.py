"""Actual native Lodge host, always disposable data. No external service or live hotel."""
import argparse
import copy
import hashlib
import json
import secrets
import threading
import urllib.error
import urllib.request
from pathlib import Path
import tempfile
import sys
import unittest
from unittest.mock import patch

ROOT=Path(__file__).resolve().parents[3];sys.path.insert(0,str(ROOT/'tools'))
import lodge_handoffs
import orion_server as server
import orion_server_admin as backup

class StayTests(unittest.TestCase):
    def setUp(self):
        self.binary=ROOT/'build/bin/orion-service';self.resources=ROOT/'apps/lodge/share'
        self.assertTrue(self.binary.is_file(),'make build/bin/orion-service first')
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name);self.companies=[];self.addCleanup(self.close_all)
        self.seq=0
    def close_all(self):
        for company in self.companies:company.close()
    def company(self,name,country):
        path=self.root/name
        server.initialize(argparse.Namespace(state=str(path),application='lodge',country=country,configuration=None,
                         executable=str(self.binary),resources=str(self.resources),source=None))
        return self.open(path)
    def open(self,path):
        company=server.Company(path);self.companies.append(company)
        return company
    def close(self,c):
        c.close();self.companies.remove(c)
    def req(self,c,cmd,data,role='admin',actor='operator',key=None):
        self.seq+=1
        return {'request_id':key or 'request-'+str(self.seq),'expected_revision':c.status()['revision'],'command':cmd,'args':data}
    def call(self,c,cmd,data,role='admin',actor='operator'):
        req=self.req(c,cmd,data)
        return c.execute(actor,role,req)
    def ok(self,c,cmd,data,**kwargs):
        r=self.call(c,cmd,data,**kwargs);self.assertTrue(r['ok'],r);return r['result']
    def bind(self,c,country):
        book={'source_company':c.company_id,'destination_company':'abcdef0123456789'*2,'supplier_ref':'hotel-entity-24',
              'book':'training-operations','configuration':country.lower()+'-2026'}
        return self.ok(c,'folio.bind',book)
    def make_stay(self,c,suffix='',extra=0,settle=True):
        room=self.ok(c,'save_room',{'name':'TEST'+suffix,'capacity':2,'rate':99.95})['id']
        guest=self.ok(c,'save_guest',{'name':'Synthetic Private Name '+suffix,'phone':'private-phone-123'})['id']
        r=self.ok(c,'reserve',{'room_id':room,'guest_id':guest,'arrival':'2026-12-19','departure':'2026-12-21',
                             'persons':1,'rate':99.95,'extras':extra,'notes':'not for accounting export'})['id']
        self.ok(c,'set_night',{'id':r,'night':'2026-12-20','amount_minor':11237})
        self.ok(c,'set_room_cleaning',{'id':room,'state':'clean'},role='housekeeping')
        self.ok(c,'check_in',{'id':r})
        if settle:
            self.ok(c,'payment',{'id':r,'amount_minor':21232+100*extra,'request_key':'pay'+suffix})
            self.ok(c,'check_out',{'id':r})
        return r,guest
    def review(self,c,b,r,guest,currency):
        src=self.ok(c,'folio.charges',{'reservation_id':r},role='reception')
        self.assertEqual([n['unit_minor'] for n in src['nights']],[9995,11237])
        self.assertEqual(src['total_minor'],21232)
        return {'reservation_id':r,'binding':b,'guest_ref':guest,'counterparty_id':924,'party_evidence':'corporate-billing-44',
             'currency':currency,'price_basis':'gross','basis_evidence':'hotel-gross-tariff-25','issue_date':'2026-12-22','supply_date':'2026-12-21',
             'tax_date':'2026-12-21','due_date':'2027-01-21',
             'nights':[dict(n,item_id=13,tax_code='reviewed-accommodation') for n in src['nights']]}
    def test_replay_isolation_and_recovery(self):
        ids=[]
        for country,currency in [('RU','RUB'),('DE','EUR')]:
            c=self.company(country,country);b=self.bind(c,country);r,guest=self.make_stay(c)
            review=self.review(c,b,r,guest,currency);rev=c.status()['revision']
            p=self.req(c,'folio.preview',review);pr=c.execute('night-manager','admin',p)['result'];self.assertEqual(c.status()['revision'],rev)
            attempt=self.req(c,'folio.approve',dict(review,preview_sha256=pr['preview_sha256'],preview_request=p['request_id']))
            result=c.execute('night-manager','admin',attempt);self.assertTrue(result['ok'],result)
            self.assertEqual(result['revision'],rev+1)
            approved=self.ok(c,'folio.export',{'reservation_id':r},role='auditor')
            self.assertEqual(result['result']['approved_sha256'],lodge_handoffs.sha(approved))
            self.assertEqual(approved['recorded_actor'],'night-manager');self.assertEqual(approved['approval_revision'],rev+1)
            self.assertEqual(approved['source_revision'],rev)
            self.assertEqual(approved['approval_request'],attempt['request_id'])
            self.assertEqual([n['quantity_milli'] for n in approved['nights']],[1000,1000])
            self.assertEqual(approved['reviewed_minor'],21232);self.assertEqual(approved['currency'],currency)
            self.assertTrue(all(x not in str(approved) for x in ('Synthetic Private','private-phone','not for accounting export')))
            ids.append(approved['intent_id'])
            self.assertEqual(c.execute('night-manager','admin',attempt),result)
            with self.assertRaises(server.Refusal) as denied:c.execute('night-manager','reception',attempt)
            self.assertEqual(denied.exception.status,403)
            self.assertFalse(self.call(c,'folio.approve',attempt['args'],actor='someone-else')['ok'])
            # Later refund is operational activity; it must never edit issued intent.
            self.ok(c,'payment',{'id':r,'amount_minor':-32,'request_key':'refund-after-approval'})
            self.assertEqual(self.ok(c,'folio.export',{'reservation_id':r}),approved)
            self.assertFalse(self.call(c,'folio.charges',{'reservation_id':r})['ok'])
            snap=self.ok(c,'snapshot',{});self.assertEqual(snap['reservations'][0]['balance'],0.32)
            self.close(c);c=self.open(self.root/country)
            self.assertEqual(c.execute('night-manager','admin',attempt),result)
            self.assertEqual(self.ok(c,'folio.export',{'reservation_id':r}),approved)
            self.close(c)
            bundle=self.root/(country+'-backup');dest=self.root/(country+'-restored')
            backup.backup(self.root/country,bundle);backup.verify(bundle)
            backup.restore(bundle,dest,self.binary,self.resources)
            restored=self.open(dest)
            self.assertEqual(self.ok(restored,'folio.export',{'reservation_id':r}),approved)
            self.assertEqual(restored.execute('night-manager','admin',attempt),result)
            self.close(restored)
        self.assertNotEqual(*ids);self.assertTrue(all(i.endswith(':stay:1') for i in ids))
    def test_no_guessing_or_partial_approval(self):
        c=self.company('controls','DE');b=self.bind(c,'DE');r,guest=self.make_stay(c)
        review=self.review(c,b,r,guest,'EUR')
        base_rev=c.status()['revision']
        for field,value in [('guest_ref',guest+1),('counterparty_id',True),('currency','USD'),('price_basis','net'),('basis_evidence',''),('party_evidence',''),
                            ('tax_date','2026-02-31'),('issue_date','2026-12-18'),('due_date','2026-12-20'),('supply_date','2026-12-18'),
                            ('binding',dict(b,supplier_ref='some-other-entity')),('nights',review['nights'][::-1]),('nights',review['nights'][:1])]:
            self.assertFalse(self.call(c,'folio.preview',dict(review,**{field:value}))['ok'],field)
        for field,value in [('quantity_milli',2000),('unit_minor',9994),('unit_minor',9995.0),('night','2026-12-20'),('tax_code',''),('item_id',0)]:
            v=copy.deepcopy(review);v['nights'][0][field]=value
            self.assertFalse(self.call(c,'folio.preview',v)['ok'],field)
        self.assertFalse(self.call(c,'folio.preview',dict(review,actor='forged'))['ok'])
        self.assertFalse(self.call(c,'folio.export',{'reservation_id':r})['ok'])
        self.assertFalse(self.call(c,'folio.bind',{k:v for k,v in b.items() if k!='version'})['ok'])
        self.assertEqual(base_rev,c.status()['revision'])
        pre=self.req(c,'folio.preview',review);preview=c.execute('operator','admin',pre)['result']
        modified=dict(review,counterparty_id=1,preview_sha256=preview['preview_sha256'],preview_request=pre['request_id'])
        self.assertFalse(self.call(c,'folio.approve',modified)['ok'])
        other,_=self.make_stay(c,'-extra',extra=1);self.assertFalse(self.call(c,'folio.charges',{'reservation_id':other})['ok'])
        open_id,_=self.make_stay(c,'-open',settle=False);self.assertFalse(self.call(c,'folio.charges',{'reservation_id':open_id})['ok'])
        # A paid, checked-out member is still not authority to charge a group
        # or its master account. Use the actual booking/settlement transitions.
        rooms=[self.ok(c,'save_room',{'name':'Group'+str(n),'capacity':2,'rate':100})['id'] for n in range(2)]
        values={'guest_id':guest,'arrival':'2026-12-01','departure':'2026-12-02','persons':1,'rate':100,'extras':0,'notes':''}
        group=self.ok(c,'group_reserve',{'name':'training group','stays':[dict(values,room_id=room) for room in rooms]})
        member=group['reservations'][0]
        self.ok(c,'set_room_cleaning',{'id':rooms[0],'state':'clean'},role='housekeeping')
        self.ok(c,'check_in',{'id':member})
        self.ok(c,'payment',{'id':member,'amount_minor':10000,'request_key':'group-member'})
        self.ok(c,'check_out',{'id':member})
        self.assertIn('group',self.call(c,'folio.charges',{'reservation_id':member})['error'])
        # Correct parameters but another operational change: must re-review.
        self.assertFalse(self.call(c,'folio.approve',dict(review,preview_sha256=preview['preview_sha256'],preview_request=pre['request_id']))['ok'])
        for cmd,args,role in [('folio.charges',{'reservation_id':r},'housekeeping'),('folio.approve',modified,'reception'),('folio.export',{'reservation_id':r},'reception')]:
            with self.assertRaises(server.Refusal) as e:self.call(c,cmd,args,role=role)
            self.assertEqual(e.exception.status,403)
        self.assertFalse(self.call(c,'folio.export',{'reservation_id':r})['ok'])
        fresh_body=self.req(c,'folio.preview',review);fresh=c.execute('operator','admin',fresh_body)['result']
        approval=self.req(c,'folio.approve',dict(review,preview_sha256=fresh['preview_sha256'],preview_request=fresh_body['request_id']))
        self.assertFalse(c.execute('other-admin','admin',approval)['ok'])
        previous=c.status()['revision'];original_seal=server.seal
        def fail_after_staging(stage):
            if (stage/'lodge-handoffs-v1'/f'stay-{r}.json').exists():raise OSError('injected disposable storage failure')
            return original_seal(stage)
        with patch.object(server,'seal',side_effect=fail_after_staging),self.assertRaises(server.Refusal) as failure:
            c.execute('operator','admin',approval)
        self.assertEqual(failure.exception.status,503)
        self.assertEqual(c.status()['revision'],previous)
        self.assertFalse(self.call(c,'folio.export',{'reservation_id':r})['ok'])
        self.assertTrue(c.execute('operator','admin',approval)['ok'])
        self.assertEqual(self.ok(c,'folio.export',{'reservation_id':r})['reviewed_minor'],21232)

    def test_pure_opening_balance_cannot_be_approved(self):
        src=self.root/'legacy-input';src.mkdir()
        (src/'hotel.xml').write_text('<lodge><rooms><room id="1" name="synthetic" capacity="1" rate="1"/></rooms>'
          '<guests><guest id="1" name="legacy synthetic"/></guests><reservations><reservation id="1" room_id="1" guest_id="1" '
          'arrival="2026-01-01" departure="2026-01-03" persons="1" rate="1" extras="0" paid="2" status="checked_out"/></reservations></lodge>')
        path=self.root/'legacy'
        server.initialize(argparse.Namespace(state=str(path),application='lodge',country='DE',configuration=None,
                         executable=str(self.binary),resources=str(self.resources),source=str(src)))
        c=self.open(path);original=c.status()['revision'];actual=self.ok(c,'snapshot',{})['reservations'][0]
        self.assertEqual((actual['total'],actual['paid'],actual['balance']),(2,2,0))
        result=self.call(c,'folio.charges',{'reservation_id':1})
        self.assertFalse(result['ok']);self.assertIn('opening balance',result['error']);self.assertEqual(original,c.status()['revision'])

    def test_authenticated_http_preview_and_same_request_retry(self):
        c=self.company('http','DE');b=self.bind(c,'DE');r,guest=self.make_stay(c)
        review=self.review(c,b,r,guest,'EUR')
        token=secrets.token_urlsafe(32)
        userfile=c.root/'users.json'
        directory=[{'id':'approved-manager','role':'admin','token_sha256':hashlib.sha256(token.encode()).hexdigest()}]
        userfile.write_text(json.dumps(directory))
        httpd=server.http.server.ThreadingHTTPServer(('127.0.0.1',0),server.Handler);httpd.company=c
        th=threading.Thread(target=httpd.serve_forever,daemon=True);th.start()
        def send(body):
            req=urllib.request.Request('http://127.0.0.1:'+str(httpd.server_port)+'/v1/command',data=server.canonical(body).encode(),
                    headers={'Content-Type':'application/json','Authorization':'Bearer '+token})
            with urllib.request.urlopen(req,timeout=10) as response:return json.loads(response.read())
        try:
            a=self.req(c,'folio.preview',review);pr=send(a)
            self.assertTrue(pr['ok'],pr)
            b=self.req(c,'folio.approve',dict(review,preview_sha256=pr['result']['preview_sha256'],preview_request=a['request_id']))
            outcome=send(b);self.assertTrue(outcome['ok'],outcome)
            self.assertEqual(send(b),outcome)
            userfile.write_text('[]')
            with self.assertRaises(urllib.error.HTTPError) as denied:send(b)
            self.assertEqual(denied.exception.code,401)
            self.assertEqual(self.ok(c,'folio.export',{'reservation_id':r})['recorded_actor'],'approved-manager')
        finally:httpd.shutdown();th.join(timeout=5);httpd.server_close()

if __name__=='__main__':unittest.main()
