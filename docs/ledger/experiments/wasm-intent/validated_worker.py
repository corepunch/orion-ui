"""Local standalone qualification only. No Appwrite or live host operations."""
from pathlib import Path
from datetime import datetime,timezone
from zoneinfo import ZoneInfo
from collections import Counter
from threading import Lock,Timer
import hashlib,resource,sys,time,os
import wasmtime as w
HERE=Path(__file__).resolve().parent
REFERENCE=Path(os.environ.get('LEDGER_WASM_REFERENCE_ROOT',str(HERE/'reference-src')))
sys.path[:0]=[str(REFERENCE/p)for p in ('apps/ledger/tests','apps/ledger/appwrite/normalized','apps/ledger/appwrite/identity')]
from schema import parse_native,current_cloud_root,schema_for
from trusted_native_intent_prototype_test import verify_new_graph,check_archive
PIN='81834c4335de28c087b641fac9cf9eaeea8637561668edd7b0fcb17253122138'
CAP=128*1024;MAX_MODULE=2*1024*1024;MAX_ROWS=256;FUEL=150_000_000;MEM=64*1024*1024
EXPECTED_EXPORTS={'memory','_initialize','input_ptr','output_ptr','error_ptr','intent_run'}
class Refused(ValueError):pass
class Worker:
 def __init__(self,module,expected_pin):
  if type(module) is not bytes or len(module)>MAX_MODULE or hashlib.sha256(module).hexdigest()!=expected_pin or expected_pin!=PIN:raise Refused('Unapproved module')
  c=w.Config();c.wasm_exceptions=True;c.consume_fuel=True;c.epoch_interruption=True;c.memory_reservation=MEM;c.memory_reservation_for_growth=0;c.memory_may_move=False;c.wasm_threads=False;c.wasm_memory64=False;c.wasm_multi_memory=False;c.max_wasm_stack=1024*1024;c.cranelift_nan_canonicalization=True;c.parallel_compilation=False
  t=time.monotonic();self.engine=w.Engine(c);self.module=w.Module(self.engine,module);self.compilation=time.monotonic()-t;self.lock=Lock();self.calls=0
  if self.module.imports or {x.name for x in self.module.exports}!=EXPECTED_EXPORTS:raise Refused('Unexpected host capability or export')
 def snapshot(self,raw):
  if type(raw) is not bytes or not 1<=len(raw)<=CAP:raise Refused('Input/output bound')
  try:
   snap=parse_native(raw);v=current_cloud_root(snap['root']);fields=schema_for(v)
   if set(snap['tables'])!=set(fields) or sum(map(len,snap['tables'].values()))>MAX_ROWS:raise ValueError('table/row bound')
  except (ValueError,TypeError,KeyError,OverflowError) as err:raise Refused('Invalid exact current native graph')from err
  return snap
 @staticmethod
 def bounds(memory,store,p,n):
  if type(p) is not int or type(n) is not int or n<0 or n>CAP or p<0 or p>memory.data_len(store) or n>memory.data_len(store)-p:raise Refused('Guest pointer/length outside bounds')
 def execute(self,raw,intent,*,profile,actor,utc,seed):
  before=self.snapshot(raw)
  if profile!='nz-2026' or actor!='appwrite:synthetic-a' or type(utc) is not int or type(seed) is not int or not 0<seed<(1<<63):raise Refused('Unqualified profile/actor/clock/seed')
  if type(intent) is not dict or intent.get('op') not in ('post','issue-original','cancel-unpaid') or type(intent.get('document')) is not int or not 1<=intent['document']<=2147483647:raise Refused('Unqualified intent')
  kind=intent['op'];doc_id=intent['document'];allowed={'op','document'}|({'event','reason','confirmed'}if kind=='cancel-unpaid'else set())
  if set(intent)!=allowed:raise Refused('Unexpected intent field')
  doc=[r for r in before['tables']['documents']if r['id']==doc_id]
  if len(doc)!=1:raise Refused('Missing exact source')
  doc=doc[0];day=datetime.fromtimestamp(utc,timezone.utc).astimezone(ZoneInfo('Pacific/Auckland')).date().isoformat()
  if kind=='post' and (doc['posted']or not doc['exact_money']or doc['doc_type_id']!=2):raise Refused('Unsupported draft')
  if kind!='cancel-unpaid' and doc['date']!=day:raise Refused('Civil day mismatch')
  if kind=='cancel-unpaid' and (intent['event']!='2027-01-18'or intent['event']!=day or intent['reason']!='Synthetic documented full cancellation'or intent['confirmed']is not True):raise Refused('Only exact reviewed synthetic cancellation')
  with self.lock:
   s=w.Store(self.engine);s.set_limits(memory_size=MEM,table_elements=4096,instances=1,tables=1,memories=1);s.set_fuel(FUEL);s.set_epoch_deadline(1);timer=Timer(2,self.engine.increment_epoch);timer.start()
   try:
    begin=time.monotonic();x=w.Instance(s,self.module,[]).exports(s);x['_initialize'](s);init=time.monotonic()-begin;memory=x['memory'];ptr=x['input_ptr'](s);self.bounds(memory,s,ptr,len(raw));memory.write(s,raw,ptr);self.calls+=1
    begin=time.monotonic();n=x['intent_run'](s,len(raw),{'post':1,'issue-original':2,'cancel-unpaid':3}[kind],doc_id,3 if kind=='issue-original'else 0,utc,seed);elapsed=time.monotonic()-begin
    if n<=0:raise Refused('Native intent refused')
    p=x['output_ptr'](s);self.bounds(memory,s,p,n);out=bytes(memory.read(s,p,p+n));stats={'compile_ms':round(self.compilation*1000,1),'init_ms':round(init*1000,1),'compute_ms':round(elapsed*1000,1),'linear_bytes':memory.data_len(s),'host_peak_kib':resource.getrusage(resource.RUSAGE_SELF).ru_maxrss,'fuel_used':FUEL-s.get_fuel(),'out_bytes':len(out)}
   except w.Trap as err:raise Refused('Confined guest trapped')from err
   finally:timer.cancel();timer.join()
  after=self.snapshot(out);changed={};new_tables={'post':{'entries','posting_revisions','revision_entries','revision_lines'},'issue-original':{'issued_originals','issued_original_chunks'},'cancel-unpaid':{'documents','entries','posting_revisions','revision_entries','reversal_links','issued_originals','issued_original_chunks'}}[kind]
  for table,rr in before['tables'].items():
   old={r['id']:r for r in rr};new={r['id']:r for r in after['tables'][table]}
   if list(old)!=[k for k in new if k in old] or not set(old)<=set(new):raise Refused('Deletion or reorder')
   for key,val in new.items():
    prior=old.get(key)
    if prior==val:continue
    if prior is None:
     if table not in new_tables or key<=max(old,default=0):raise Refused('Unexpected new row')
    elif kind!='post' or not ((table=='documents'and key==doc_id)or(table=='doc_lines'and prior['document_id']==doc_id))or set(prior)!=set(val):raise Refused('Protected row changed')
    changed[table,key]=val
  if not 1<=len(changed)<=99:raise Refused('Transaction bound')
  try:verify_new_graph(before,after,changed,intent,actor)
  except ValueError as err:raise Refused('Invalid native output graph')from err
  for (table,_),value in changed.items():
   if table in ('issued_originals','posting_revisions'):
    stamp='issued_utc' if table=='issued_originals'else 'recorded_utc'
    if datetime.fromisoformat(value[stamp].replace('Z','+00:00')).timestamp()!=utc or value['actor']!=actor:raise Refused('Trusted UTC or actor mismatch')
  return out,stats
