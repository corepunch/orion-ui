"""Reconcile one eligible offline marketplace order with one explicitly selected local book, read-only."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import re
import shutil
import xml.etree.ElementTree as ET

HERE=Path(__file__).resolve().parent
SCHEMA="orion-marketplace-native-stock-review-v1"
LIMIT=131072

def require(value,msg):
    if not value: raise ValueError(msg)

def digest(path):
    require(path.is_file(),"existing file required; refusing to create a workspace or book")
    sha=hashlib.sha256()
    with path.open('rb') as f:
        for chunk in iter(lambda:f.read(1024*1024),b''):sha.update(chunk)
    return sha.hexdigest()

def unique(pairs):
    out={}
    for k,v in pairs:
        require(k not in out,"duplicate JSON key");out[k]=v
    return out

def decode(raw):
    require(len(raw)<=LIMIT,"review exceeds the size limit")
    return json.loads(raw,object_pairs_hook=unique)

def strict(row,keys):
    require(isinstance(row,dict) and set(row)==set(keys),"unexpected or missing reviewed mapping field")

def command(args,data=None):
    run=subprocess.run(args,input=data,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=60)
    if run.returncode:
        # Keep diagnostics useful without echoing private company rows or source payloads.
        detail=run.stderr.decode(errors='replace').strip().splitlines()[-1:]
        raise ValueError("review refused: "+(detail[0].split(": ")[-1][:180] if detail else "native command failed"))
    return decode(run.stdout)

def snapshot(a):
    profiles=ET.parse(a.share/'configurations/index.xml').findall('./configurations/configuration')
    require(any(x.get('code')==a.config for x in profiles) and re.fullmatch(r'[a-z]{2}-[0-9]{4}',a.config),'unknown active country configuration')
    book=a.book.resolve()/'infobase.xml';state=a.workspace.resolve()/'state.json'
    b,w=digest(book),digest(state)
    source=command([a.lua,str(HERE/'marketplace_workbench.lua'),str(state.parent),'stock-review',a.order])
    require(source['schema']=='orion-stock-order-review-v1' and source['order_id']==a.order,"unexpected source output")
    require(1<=len(source['lines'])<=128,"a review needs 1–128 complete source lines")
    header={'format':SCHEMA,'configuration':a.config,'scope':source['scope'],'order_id':a.order,
            'source_revision':source['revision'],'pick_epoch':source['pick_epoch'],'observed_at':source['observed_at'],
            'workspace_sha256':w,'book_sha256':b}
    if a.action=='prepare':
        result={**header,'lines':[{'source':line,'mapping':{'item_id':None,'book_sku':None,'warehouse_id':None,
                'warehouse_name':None,'unit_id':None,'unit_code':None,'base_units_milli_per_sold_unit':None,
                'hold':{'status':'unknown'}}} for line in source['lines']]}
    else:
        require(a.binding and a.runner,"review requires --binding and --runner")
        require(a.binding.stat().st_size<=LIMIT,"binding exceeds limit")
        binding=decode(a.binding.read_bytes());strict(binding,[*header,'lines'])
        require(all(type(binding[k]) is type(v) and binding[k]==v for k,v in header.items()),"stale or different seller, order, configuration or book snapshot")
        lines=binding['lines']; require(type(lines) is list and len(lines)==len(source['lines']),"missing or extra reviewed line")
        for review,actual in zip(lines,source['lines']):
            strict(review,['source','mapping'])
            # bool/int compare equal in Python; serialized typed values must also match.
            require(json.dumps(review['source'],sort_keys=True)==json.dumps(actual,sort_keys=True),"reviewed source line changed")
            m=review['mapping'];strict(m,['item_id','book_sku','warehouse_id','warehouse_name','unit_id','unit_code','base_units_milli_per_sold_unit','hold'])
            for k in ('item_id','warehouse_id','unit_id'):
                require(type(m[k]) is int and 0<m[k]<=2147483647,"explicit positive native record IDs required")
            for k in ('book_sku','warehouse_name','unit_code'):
                require(type(m[k]) is str and 0<len(m[k])<=128 and m[k].isprintable(),"explicit native names/codes required")
            require(type(m['base_units_milli_per_sold_unit']) is int and m['base_units_milli_per_sold_unit']==1000,"only explicitly verified one-to-one units are supported")
            h=m['hold'];require(type(h) is dict,"explicit hold declaration required")
            if h.get('status')=='unknown': strict(h,['status'])
            else:
                strict(h,['status','id','source_key'])
                require(h['status']=='operator-linked' and type(h['id']) is int and 0<h['id']<=2147483647
                        and isinstance(h['source_key'],str) and 1<=len(h['source_key'])<=159 and
                        all(33<=ord(c)<=126 for c in h['source_key']),"invalid protected hold link")
        query=json.dumps({'configuration':a.config,'lines':lines},ensure_ascii=False).encode()
        require(len(query)<=LIMIT,"review exceeds native query limit")
        actual=command([str(a.runner.resolve()),'--data',str(book.parent),'--config',a.config,
                        '--share',str(a.share.resolve()),'--script',str(HERE/'marketplace_stock_query.lua')],query)
        result={**header,'groups':actual['groups'],'lines':actual['lines'],'authority':'read-only comparison; no availability promise, reservation or shipment'}
    # Do not publish a comparison after a source scan, changed mapping or
    # native save raced the separate read-only processes.
    require(b==digest(book) and w==digest(state),"inputs changed during review; discard and prepare again")
    return result

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('action',choices=['prepare','review'])
    for k in ('workspace','book'):p.add_argument('--'+k,type=Path,required=True)
    p.add_argument('--order',required=True);p.add_argument('--config',required=True)
    p.add_argument('--lua',default=shutil.which('lua5.4') or shutil.which('lua54') or 'lua',help='exact-integer Lua interpreter; prefers lua5.4');p.add_argument('--share',type=Path,default=HERE.parent/'share')
    p.add_argument('--runner',type=Path);p.add_argument('--binding',type=Path)
    try:out=snapshot(p.parse_args())
    except (OSError,ValueError,KeyError,TypeError,ET.ParseError,subprocess.TimeoutExpired) as e:
        print(str(e),file=sys.stderr);return 1
    print(json.dumps(out,ensure_ascii=False,indent=2));return 0

if __name__=='__main__':raise SystemExit(main())
