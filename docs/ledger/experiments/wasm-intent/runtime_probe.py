import ctypes, random, time, threading
from pathlib import Path
import wasmtime as w
# Deliberately only three deterministic deny-only WASI descriptor imports used
# by the current libc stdio object; no real descriptor/stdio calls or WASI context.
DENY={('wasi_snapshot_preview1','fd_close'):(('i32',),('i32',)),('wasi_snapshot_preview1','fd_seek'):(('i32','i64','i32','i32'),('i32',)),('wasi_snapshot_preview1','fd_write'):(('i32','i32','i32','i32'),('i32',))}
def engine():
 c=w.Config();c.consume_fuel=True;c.epoch_interruption=True;c.memory_reservation=16*1024*1024;c.memory_reservation_for_growth=0;c.memory_may_move=False;c.wasm_threads=False;c.wasm_memory64=False;c.wasm_multi_memory=False;c.max_wasm_stack=256*1024;c.cranelift_nan_canonicalization=True
 return w.Engine(c)
e=engine()
def instantiate(source,allowed=DENY,fuel=1_000_000):
 m=w.Module(e,source);l=w.Linker(e)
 for i in m.imports:
  ty=i.type
  sig=(tuple(map(str,ty.params)),tuple(map(str,ty.results))) if isinstance(ty,w.FuncType) else None
  assert (i.module,i.name) in allowed and sig==allowed[(i.module,i.name)],f'denied import {i.module}/{i.name}'
  l.define_func(i.module,i.name,ty,lambda *args:8)
 s=w.Store(e);s.set_fuel(fuel);s.set_limits(memory_size=16*1024*1024,table_elements=4096,instances=1,tables=1,memories=1);s.set_epoch_deadline(1)
 i=l.instantiate(s,m);return s,i.exports(s)
lo=-(1<<63);hi=(1<<63)-1
m=ctypes.CDLL(str(Path('out/money-native.so').resolve()))
for name,argc in [('money_mul_div',3),('money_add',2)]:
 f=getattr(m,name);f.argtypes=[ctypes.c_int64]*argc+[ctypes.POINTER(ctypes.c_int64)];f.restype=ctypes.c_bool
s,x=instantiate(Path('out/money.wasm').read_bytes(),fuel=100_000_000);x['_initialize'](s)
rng=random.Random(23419);values=[lo,lo+1,-2**62,-2**53-1,-10001,-101,-1,0,1,7,101,10001,2**53+1,2**62,hi-1,hi];cases=0;okcases=0
for a,b,d in [(a,b,d)for a in values for b in values for d in (1,2,3,100,1000,hi,0,-1)]+[(rng.randrange(lo,hi),rng.randrange(lo,hi),rng.randrange(1,hi))for _ in range(500)]:
 out=ctypes.c_int64(777);native=m.money_mul_div(a,b,d,ctypes.byref(out));res=x['test_mul'](s,a,b,d);assert bool(res)==native and x['result_value'](s)==out.value
 cases+=1;okcases+=native
for a in values:
 for b in values:
  out=ctypes.c_int64(777);native=m.money_add(a,b,ctypes.byref(out));res=x['test_add'](s,a,b);assert bool(res)==native and x['result_value'](s)==out.value;cases+=1;okcases+=native
print('Exact native shared money.c parity',cases,'cases',okcases,'successful, including int64 extrema and >2^53; fuel remaining',s.get_fuel())
# Test representative attempted host capability imports rejected before linkage.
for name in ['path_open','sock_accept','sock_send','environ_get','proc_exit','clock_time_get','random_get']:
 try:instantiate(f'(module (import "wasi_snapshot_preview1" "{name}" (func)))')
 except AssertionError:pass
 else:raise AssertionError('unsafe import accepted')
for val in ['(module (import "wasi_snapshot_preview1" "fd_write" (func)))','(module (import "env" "host_secret" (global i64)))']:
 try:instantiate(val)
 except AssertionError:pass
 else:raise AssertionError('bad signature/type accepted')
print('9 prohibited import/signature probes rejected before any guest executes')
# Native linear memory bound, OOB pointer, infinite-loop fuel, separate state.
s,x=instantiate('(module (memory (export "memory") 1) (func (export "grow") (result i32) i32.const 257 memory.grow) (func (export "oob") (result i32) i32.const 65535 i32.load) (func (export "loop") (loop $x br $x)))',{},fuel=10000)
assert x['grow'](s)==-1
for n in ['oob','loop']:
 try:x[n](s)
 except w.Trap:pass
 else:raise AssertionError(n+' did not trap')
s1,x1=instantiate('(module (memory (export "memory") 1))',{});s2,x2=instantiate('(module (memory (export "memory") 1))',{});x1['memory'].write(s1,b'secret',0);assert x2['memory'].read(s2,0,6)==b'\0'*6
# Epoch trap uses short monotonic host timer; no guest callback can block it.
s,x=instantiate('(module (func (export "loop") (loop $x br $x)))',{},fuel=2**63-1);t=threading.Timer(.05,e.increment_epoch);t.start();begin=time.monotonic()
try:x['loop'](s)
except w.Trap:assert time.monotonic()-begin<1
else:raise AssertionError('epoch failed')
finally:t.cancel();t.join()
print('memory.grow cap, out-of-bounds trap, fuel and epoch interruption, fresh store isolation all verified')
