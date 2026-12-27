from pathlib import Path
from datetime import datetime,timezone
from copy import deepcopy
import hashlib,xml.etree.ElementTree as ET,os
from validated_worker import Worker,PIN,Refused,CAP
# Measure with only one allowed logical CPU (not a claim of Appwrite 0.5 vCPU).
if hasattr(os,'sched_getaffinity'):os.sched_setaffinity(0,{min(os.sched_getaffinity(0))})
module=Path('out/worker-probe.wasm').read_bytes();w=Worker(module,PIN)
post={'op':'post','document':1};issue={'op':'issue-original','document':1};cancel={'op':'cancel-unpaid','document':1,'event':'2027-01-18','reason':'Synthetic documented full cancellation','confirmed':True}
current=int(datetime(2027,1,7,23,tzinfo=timezone.utc).timestamp());later=int(datetime(2027,1,17,23,tzinfo=timezone.utc).timestamp());base=Path('out/nz-wasm-seed.xml').read_bytes()
args={'profile':'nz-2026','actor':'appwrite:synthetic-a','utc':current,'seed':1234567};passed=0
for desc,intent,raw,clock,expected in [('post',post,base,current,'post'),('issue',issue,Path('out/nz-wasm-post.xml').read_bytes(),current,'issue'),('cancel',cancel,Path('out/nz-wasm-issue.xml').read_bytes(),later,'correction')]:
 out,stats=w.execute(raw,intent,**{**args,'utc':clock});assert out==Path(f'out/nz-wasm-{expected}.xml').read_bytes();print(desc,stats)
def reject(fn,label,before=False):
 global passed
 count=w.calls
 try:fn()
 except (Refused,ValueError,ET.ParseError,OverflowError):pass
 else:raise AssertionError(label+' accepted')
 if before:assert w.calls==count,label+' entered guest'
 passed+=1;print('refused',label)
reject(lambda:Worker(module[:-1]+bytes([module[-1]^1]),PIN),'tampered module pin',True)
reject(lambda:Worker(module,'0'*64),'wrong approved pin',True)
reject(lambda:w.execute(base,post,**{**args,'profile':'de-2026'}),'wrong profile',True)
reject(lambda:w.execute(base,post,**{**args,'actor':'appwrite:forged'}),'forged actor',True)
reject(lambda:w.execute(base,post,**{**args,'utc':current-86400}),'prior civil day',True)
reject(lambda:w.execute(base,post,**{**args,'seed':0}),'missing trusted seed',True)
reject(lambda:w.execute(base,{**post,'gl':[]},**args),'extra financial caller fields',True)
reject(lambda:w.execute(base,{'op':'delete','document':1},**args),'unknown op',True)
reject(lambda:w.execute(b'x'*(CAP+1),post,**args),'oversized input',True)
reject(lambda:w.execute(b'<ib',post,**args),'malformed XML',True)
reject(lambda:w.execute(b'<!DOCTYPE ib [<!ENTITY x "x">]>'+base,post,**args),'DTD/entity declaration',True)
def mutated(raw,mut):
 r=ET.fromstring(raw);mut(r);return ET.tostring(r,encoding='utf-8')
for label,change in [('old-generation',lambda r:r.set('orion-version','10')),('history',lambda r:r.set('orion-history','10,11')),('missing-table',lambda r:r.remove(r.find('bank_allocations'))),('unknown-table',lambda r:ET.SubElement(r,'bad')),('duplicate-table',lambda r:r.append(deepcopy(r.find('entries')))),('bad-int64',lambda r:r.find('documents')[0].set('amount_minor','9223372036854775808'))]:
 reject(lambda change=change:w.execute(mutated(base,change),post,**args),label,True)
issued=Path('out/nz-wasm-issue.xml').read_bytes();cancelargs={**args,'utc':later};reject(lambda:w.execute(issued,{**cancel,'reason':'changed'},**cancelargs),'different event reason',True);reject(lambda:w.execute(issued,{**cancel,'confirmed':False},**cancelargs),'unconfirmed cancellation',True);reject(lambda:w.execute(issued,cancel,**{**cancelargs,'utc':later+86400}),'wrong cancellation day',True)
for label,change in [('bad-original-hash',lambda r:r.find('issued_originals')[0].set('sha256','0'*64)),('bad-captured-minor',lambda r:r.find('revision_entries')[0].set('amount_minor','1')),('bad-current-minor',lambda r:r.find('entries')[0].set('amount_minor','1')),('bad-source-tax',lambda r:r.find('documents')[0].set('vat_minor','1'))]:
 reject(lambda change=change:w.execute(mutated(issued,change),cancel,**cancelargs),label)
reject(lambda:w.execute(Path('out/nz-wasm-correction.xml').read_bytes(),cancel,**cancelargs),'duplicate cancelled original')
print('all',passed,'narrow application/graph/pin/time refusal cases passed; valid guest calls',w.calls)
