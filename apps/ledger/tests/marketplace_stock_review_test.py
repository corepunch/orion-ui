"""Actual offline workbench + native book integration; no marketplace, real account or book."""
import argparse, copy, hashlib, json, os, shlex, shutil, subprocess, sys, tempfile
from pathlib import Path
import xml.etree.ElementTree as ET
ROOT=Path(__file__).resolve().parents[3]
TOOLS=ROOT/'apps/ledger/tools'

def run_test(test,runner,lua):
    checks=0
    with tempfile.TemporaryDirectory(prefix='ledger-market-stock-') as tmp:
        d=Path(tmp);book=d/'book';workspace=d/'work';book.mkdir();workspace.mkdir()
        target=book/'infobase.xml';state=workspace/'state.json'
        subprocess.run([test],cwd=ROOT,env={**os.environ,'ORION_STOCK_AMEND_FIXTURE':str(target)},stdout=subprocess.DEVNULL,check=True)
        seed=ET.parse(target).getroot()
        def find(tab,field,value):return int(next(x for x in seed.find(tab) if x.get(field)==value).get('id'))
        sku=find('items','sku','QA-AMEND');location=find('warehouses','name','Synthetic amendment location')
        hold_key='marketplace/approved-order-41/line-a';hold=find('stock_operations','source_key',hold_key)
        source=d/'snapshot.json';binding=d/'binding.json'
        order={'id':'O41','eligible':True,'status':'open','lines':[
            {'id':'L1','sku':'0007','variant':'blue','quantity':3,'barcode':'000123'},
            {'id':'L2','sku':'0007-P','quantity':2,'barcode':'000456'}]}
        report={'schema':'orion-marketplace-v1','mode':'orders','provider':'ebay','environment':'sandbox',
            'account':'synthetic','observed_at':1790000000,'orders':[order]}
        source.write_text(json.dumps(report))
        def work(*args):
            result=subprocess.run([lua,str(TOOLS/'marketplace_workbench.lua'),str(workspace),*args],capture_output=True,check=True)
            return json.loads(result.stdout)
        work('sync',str(source));work('map','0007','blue','alias-A','000123')
        def review(act='review',ok=True,config='ru-2026',use_default=False):
            nonlocal checks
            original=(target.read_bytes(),state.read_bytes())
            cmd=[sys.executable,'-IB',str(TOOLS/'marketplace_stock_review.py'),act,'--lua',lua,'--runner',runner,
                 '--workspace',workspace,'--book',book,'--config',config,'--order','O41','--binding',binding]
            if use_default:del cmd[cmd.index('--lua'):cmd.index('--lua')+2]
            r=subprocess.run(cmd,capture_output=True,timeout=60)
            assert (r.returncode==0)==ok,(r.returncode,r.stdout,r.stderr)
            assert original==(target.read_bytes(),state.read_bytes()),'a read-only preview changed input bytes'
            assert ok or not r.stdout,'partial or ambiguous preview must not escape'
            checks+=1
            return json.loads(r.stdout) if ok else None
        review('prepare',False) # one unresolved source line blocks whole report
        work('map','0007-P','','alias-B','000456');work('scan','O41','000123','physical-1')
        base=review('prepare');assert set(base['lines'][0]['source'])=={'line_id','sku','variant','workbench_item','barcode','picked','ordered'}
        assert base['scope']=='ebay/sandbox/synthetic' and base['source_revision']==1 and base['order_id']=='O41'
        def write(value):binding.write_text(json.dumps(value))
        write(base);review(ok=False) # no implicit SKU, warehouse or pack size
        for line in base['lines']:
            line['mapping'].update(item_id=sku,book_sku='QA-AMEND',warehouse_id=location,
                     warehouse_name='Synthetic amendment location',unit_id=1,unit_code='796',base_units_milli_per_sold_unit=1000)
        base['lines'][0]['mapping']['hold']={'status':'operator-linked','id':hold,'source_key':hold_key}
        write(base);out=review();assert review(use_default=True)==out;g,=out['groups']
        assert g['ordered_milli']=='5000' and g['picked_milli']=='1000' and g['unpicked_milli']=='4000'
        assert (g['on_hand_milli'],g['reserved_milli'],g['unreserved_milli'])==('6750','6750','0')
        assert g['unpicked_exceeds_unreserved'] and g['operator_linked_remaining_milli']=='2500'
        assert out['lines'][0]['remaining_hold_milli']=='2500' and out['lines'][1]['reservation_link']=='unknown'
        assert 'original_hold_milli' not in out['lines'][1] and 'amount' not in out
        for k,v in [('item_id',True),('item_id',99999),('warehouse_id',0),('warehouse_name','South'),('unit_id',2),
                    ('unit_code','pcs'),('book_sku','qa-amend'),('base_units_milli_per_sold_unit',2000),
                    ('base_units_milli_per_sold_unit',None),('hold',{'status':'operator-linked','id':hold,'source_key':'no-such-hold'}),
                    ('hold',{'status':'operator-linked','id':hold+1,'source_key':hold_key})]:
            bad=copy.deepcopy(base);bad['lines'][0]['mapping'][k]=v;write(bad);review(ok=False)
        bad=copy.deepcopy(base);bad['lines'][1]['mapping']['hold']=bad['lines'][0]['mapping']['hold'];write(bad);review(ok=False)
        for k,v in [('scope','ebay/production/other'),('order_id','other'),('source_revision',2),('pick_epoch',2),('book_sha256','0'*64)]:
            bad=copy.deepcopy(base);bad[k]=v;write(bad);review(ok=False)
        bad=copy.deepcopy(base);bad['lines'][0]['source']['picked']=True;write(bad);review(ok=False)
        bad=copy.deepcopy(base);bad['lines'].reverse();write(bad);review(ok=False)
        write(base);before=target.read_bytes();target.write_bytes(before+b'\n');review(ok=False);target.write_bytes(before)
        wrong=review('prepare',config='de-2026')
        for n,line in enumerate(wrong['lines']):line['mapping']=base['lines'][n]['mapping']
        write(wrong);review(ok=False,config='de-2026')
        # Opening a different native snapshot or selecting the wrong country must not
        # succeed merely because the same local integer IDs were present.
        for mode in ('duplicate-sku','different-kind','second-organization'):
            root=ET.fromstring(before)
            if mode=='duplicate-sku':
                dup=copy.deepcopy(next(x for x in root.find('items') if int(x.get('id'))==sku));dup.set('id','499999');root.find('items').append(dup)
            elif mode=='different-kind':
                next(x for x in root.find('items') if int(x.get('id'))==sku).set('kind','service')
            else:
                dup=copy.deepcopy(root.find('organizations')[0]);dup.set('id','2');root.find('organizations').append(dup)
            target.write_bytes(ET.tostring(root,encoding='utf-8'));bad=copy.deepcopy(base)
            bad['book_sha256']=hashlib.sha256(target.read_bytes()).hexdigest();write(bad);review(ok=False)
        target.write_bytes(before);write(base);assert review()==out
        # A second local process changes its own synthetic input after the
        # real native read. Even a complete, otherwise valid report is withheld.
        for changed in (state,target):
            bb,ww=target.read_bytes(),state.read_bytes()
            wrapper=d/'read-then-change';wrapper.write_text(
                '#!/bin/sh\n'+shlex.quote(str(runner))+' "$@" || exit $?\nprintf "\\n" >> '+shlex.quote(str(changed))+'\n')
            wrapper.chmod(0o700)
            r=subprocess.run([sys.executable,'-IB',str(TOOLS/'marketplace_stock_review.py'),'review','--lua',lua,
                '--runner',wrapper,'--workspace',workspace,'--book',book,'--config','ru-2026','--order','O41',
                '--binding',binding],capture_output=True,timeout=60)
            assert r.returncode and not r.stdout and b'inputs changed during review' in r.stderr
            assert target.read_bytes()==bb+(b'\n' if changed==target else b'') and state.read_bytes()==ww+(b'\n' if changed==state else b'')
            target.write_bytes(bb);state.write_bytes(ww);checks+=1
        work('scan','O41','000456','physical-2');review(ok=False) # source revision unchanged; pick changed
        nextbinding=review('prepare')
        for i,line in enumerate(nextbinding['lines']):line['mapping']=base['lines'][i]['mapping']
        write(nextbinding);assert review()['groups'][0]['unpicked_milli']=='3000'
        order['lines'][0]['quantity']=2;report['observed_at']+=1;source.write_text(json.dumps(report))
        work('sync',str(source));review('prepare',False) # changed order with physical work in review
        order.update(eligible=False,status='cancelled',hold_reason='cancelled');report['observed_at']+=1
        source.write_text(json.dumps(report));work('sync',str(source));review('prepare',False)
        print(f'{checks} bounded native/workbench comparisons and refusal controls; no preview mutated either input (two externally simulated changes withheld).')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--stock-test',type=lambda x:Path(x).resolve(),required=True)
    p.add_argument('--runner',type=lambda x:Path(x).resolve(),required=True);p.add_argument('--lua',default=shutil.which("lua5.4") or "lua")
    a=p.parse_args();run_test(a.stock_test,a.runner,a.lua)
