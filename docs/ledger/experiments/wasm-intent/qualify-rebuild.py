"""Offline qualification only. Explicit fixed source/rebuild pins; no publication."""
from pathlib import Path
from datetime import datetime,timezone
from tempfile import TemporaryDirectory
import hashlib,os,sys,runpy
H=Path(__file__).resolve().parent
if len(sys.argv)!=3:raise SystemExit('usage: qualify-rebuild.py REBUILT_MODULE EXACT_BASE_SOURCE')
module=Path(sys.argv[1]).resolve();reference=Path(sys.argv[2]).resolve()
os.environ['LEDGER_WASM_REFERENCE_ROOT']=str(reference)
if hasattr(os,'sched_getaffinity'):os.sched_setaffinity(0,{min(os.sched_getaffinity(0))})
import validated_worker as v
# Separate, explicit audited reproducible qualification pin, not runtime acceptance.
v.PIN='27acbf624d971e59fdc0c42f8f233ad9ea9c55d7cf59e48ed0b4d4bb928cf5c3'
raw=module.read_bytes()
worker=v.Worker(raw,v.PIN)
seed=(H/'fixtures/nz-current11-synthetic.xml').read_bytes()
args={'profile':'nz-2026','actor':'appwrite:synthetic-a','seed':1234567}
utc=lambda d:int(datetime(2027,1,d,23,tzinfo=timezone.utc).timestamp())
witnesses=[
 ('post',{'op':'post','document':1},utc(7),'0a28a0713ac6f6b9b7238eac190339131677d2a8abc098ae079b3ad86f053939'),
 ('issue',{'op':'issue-original','document':1},utc(7),'d12845c6191d1e353e8fa510dd3fc4065c0fe5eb079359c8a39eb0cdd7c5bd19'),
 ('correction',{'op':'cancel-unpaid','document':1,'event':'2027-01-18','reason':'Synthetic documented full cancellation','confirmed':True},utc(17),'1c2dd12fe70cc51aef25d12404b34ccb500fc6787fa5d1b850132422f72dc4e2')]
with TemporaryDirectory(prefix='ledger-wasm-qualification-') as tmp:
 os.chdir(tmp);out=Path('out');out.mkdir();(out/'worker-probe.wasm').write_bytes(raw)
 (out/'nz-wasm-seed.xml').write_bytes(seed)
 data=seed
 for name,intent,t,pin in witnesses:
  data,stats=worker.execute(data,intent,utc=t,**args)
  if hashlib.sha256(data).hexdigest()!=pin:raise ValueError('Oracle byte pin differs: '+name)
  (out/('nz-wasm-'+name+'.xml')).write_bytes(data)
  print('Pinned native oracle match',name,stats)
 runpy.run_path(str(H/'verify_worker.py'),run_name='__main__')
