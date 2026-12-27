"""PROPOSED capability-only Appwrite Function probe. No deployment/config here."""
import time,resource,hashlib
from threading import Timer
import wasmtime as w

def main(context):
 # Ignore request and environment. No file/network/DB reads, no account, keys
 # or financial content. Install only the audited wheel/hash at build time.
 t=time.monotonic()
 c=w.Config();c.consume_fuel=True;c.epoch_interruption=True;c.parallel_compilation=False
 c.wasm_threads=False;c.wasm_memory64=False;c.wasm_multi_memory=False
 c.max_wasm_stack=1024*1024;c.memory_reservation=64*1024*1024
 c.memory_reservation_for_growth=0;c.memory_may_move=False
 e=w.Engine(c)
 wat='(module (memory (export "memory") 1 2048) (func (export "run") (result i32) i32.const 42) (func (export "spin") (loop br 0)) (func (export "grow") (param i32) (result i32) local.get 0 memory.grow) (func (export "bad") (result i32) i32.const 65536 i32.load))'
 if hashlib.sha256(wat.encode()).hexdigest()!='eed94c5028753c4e089ba8fb446c1ca42f34a8dd607405b38802ce6f658b922c':raise ValueError('WAT hash')
 raw=w.wat2wasm(wat)
 if len(raw)!=108 or hashlib.sha256(raw).hexdigest()!='2c3aed2612d55ae716db811d9c32788a9d9201667c60f1c8021f596fdde555f7':raise ValueError('Module hash')
 m=w.Module(e,raw)
 if m.imports or {a.name for a in m.exports}!={'memory','run','spin','grow','bad'}:raise ValueError('Capabilities')
 compiled=int((time.monotonic()-t)*1000)
 def fresh(fuel=100000):
  s=w.Store(e);s.set_limits(memory_size=64*1024*1024,table_elements=4096,instances=1,tables=1,memories=1);s.set_fuel(fuel);s.set_epoch_deadline(1)
  return s,w.Instance(s,m,[]).exports(s)
 t=time.monotonic();s,x=fresh();init=int((time.monotonic()-t)*1000)
 if x['run'](s)!=42 or x['grow'](s,1024)!=-1:raise ValueError('Arithmetic or memory growth failed')
 def trap(fn,code):
  try:fn()
  except w.Trap as err:
   if err.trap_code!=code:raise
  else:raise ValueError('Expected trap absent')
 trap(lambda:x['bad'](s),w.TrapCode.MEMORY_OUT_OF_BOUNDS)
 trap(lambda:x['spin'](s),w.TrapCode.OUT_OF_FUEL)
 s,x=fresh(1000000000);t=time.monotonic();timer=Timer(0.02,e.increment_epoch);timer.start()
 try:trap(lambda:x['spin'](s),w.TrapCode.INTERRUPT)
 finally:timer.cancel();timer.join()
 epoch_ms=round((time.monotonic()-t)*1000,1)
 if epoch_ms>1000:raise ValueError('Deadline exceeded')
 s,x=fresh()
 if x['run'](s)!=42 or x['grow'](s,1)!=1 or x['memory'].data_len(s)!=131072:raise ValueError('Fresh store or bounded ordinary growth failed')
 return context.res.json({'ok':True,'imports':0,'compile_ms':compiled,'init_ms':init,'epoch_ms':epoch_ms,'host_peak_kib':resource.getrusage(resource.RUSAGE_SELF).ru_maxrss,'limits':'fuel, timed epoch, grow, out-of-bounds, fresh store'})
