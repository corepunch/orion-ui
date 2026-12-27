if not __debug__:
    raise RuntimeError("Private QA requires normal Python, not -O")
import ast, pathlib, hashlib, json, shutil, tarfile, zipfile, sys
root=pathlib.Path(sys.argv[1]).resolve(); base=pathlib.Path(sys.argv[2]).resolve(); module=pathlib.Path(sys.argv[3]).resolve(); zone=pathlib.Path(sys.argv[4]).resolve(); code=base/'docs/ledger/experiments/wasm-intent'; H=lambda b:hashlib.sha256(b).hexdigest(); F=lambda p:H(p.read_bytes())
profile=sys.argv[5]; receipt_pin=sys.argv[6]; assert len(receipt_pin)==64; assert profile in ('musl','glibc'); target=root/('host-package-'+profile); target.mkdir(); (target/'wheels').mkdir(); (target/'fixtures').mkdir();
known={base/'apps/ledger/appwrite/normalized/schema.py':'596a8ac20cfa09dd77140aa26ccb7de88818e3fc576f25640a6f02c1ee257adc',base/'apps/ledger/appwrite/normalized/schema.json':'f3272bca2de8e9f2d6705416eb16bd88181a8c6e388456c04e42c9fac4548d91',base/'apps/ledger/appwrite/normalized/store.py':'0e808fc5ffa3ce77e6e38d12c3e4201e08feecaa84ccb43128e0a03344e4ea68',base/'apps/ledger/tests/trusted_native_intent_prototype_test.py':'d168e983cee86c4ae5d7aed2e4a208967a721a8b99cc107d3b8e5d56ae5be5a2',code/'validated_worker.py':'4336bc5dd398afd1913364cc0c76a7582832618ccb0417c15eb43d82f96b5aab',code/'verify_worker.py':'f0f6e8f781f54c4160fae20397767ffd35626ad329a4d4fb4ed7e71939c71a09',code/'benign_host_probe.py':'af155fe3156e29239b54e6042f0d0f0415bf5e53f5cb38f3a0c6551780f5df4a',code/'fixtures/nz-current11-synthetic.xml':'cbc6e6a613c6f16be162fa474975398daa7a8c317a95325c9205720b684b2d37',module:'27acbf624d971e59fdc0c42f8f233ad9ea9c55d7cf59e48ed0b4d4bb928cf5c3'}
assert all(F(p)==v for p,v in known.items());
for src,dst in [(base/'apps/ledger/appwrite/normalized/schema.py','schema.py'),(base/'apps/ledger/appwrite/normalized/schema.json','schema.json'),(code/'fixtures/nz-current11-synthetic.xml','fixtures/seed.xml'),(module,'worker.wasm')]: shutil.copyfile(src,target/dst)
# Only reviewed, actually needed pure graph functions; no full provider/test imports.
def extract(p,names):
 s=p.read_text(); funcs={n.name:ast.get_source_segment(s,n) for n in ast.parse(s).body if isinstance(n,ast.FunctionDef)}; return '\n\n'.join(funcs[n] for n in names)+'\n'
graph='"""Verbatim pure graph helpers from reviewed #483 parent source; no provider imports."""\nimport hashlib,base64\nfrom collections import Counter\nPROFILE="nz-2026"\n\n'+extract(base/'apps/ledger/appwrite/normalized/store.py',['integer'])+extract(base/'apps/ledger/tests/trusted_native_intent_prototype_test.py',['rows','one','check_archive','movement','same_movements','verify_capture','verify_new_graph']); (target/'graph.py').write_text(graph)
# Fixed public TZif avoids hosted/system timezone variation; only synthetic Jan2027 dates.
tz=zone; assert F(tz)=='8000e3a323e8fd0212414e9426b020707a771c368ca0e151747f9ddb7b814b27'; shutil.copyfile(tz,target/'fixtures/Auckland.tzif')
worker=(code/'validated_worker.py').read_text(); start=worker.index('REFERENCE='); end=worker.index('CAP=',start); worker=worker[:start]+'''from schema import parse_native,current_cloud_root,schema_for
from graph import verify_new_graph,check_archive
with (HERE/'fixtures/Auckland.tzif').open('rb') as zone_file:
 CIVIL_ZONE=ZoneInfo.from_file(zone_file,key='Pacific/Auckland')
PIN='27acbf624d971e59fdc0c42f8f233ad9ea9c55d7cf59e48ed0b4d4bb928cf5c3'
'''+worker[end:]; worker=worker.replace('ZoneInfo(\'Pacific/Auckland\')','CIVIL_ZONE').replace('resource,sys,time,os','resource,time'); (target/'validated_worker.py').write_text(worker)
benign=(code/'benign_host_probe.py').read_text().replace('def main(context):','def run():').replace('return context.res.json({','return {').replace("'fresh store'})","'fresh store'}")
# Exact final return structure without using actual context.
benign=benign.replace("'limits':'fuel, timed epoch, grow, out-of-bounds, fresh store'})","'limits':'fuel, timed epoch, grow, out-of-bounds, fresh store'}"); ast.parse(benign); (target/'benign.py').write_text(benign)
# No fixture output files: valid operations and all 25 controls use fixed in-memory bytes. Exact independent native oracle hashes.
s=(code/'verify_worker.py').read_text(); split=s.index('def reject('); controls=s[split:]; controls=controls.replace("global passed","nonlocal passed").replace("passed+=1;print('refused',label)","passed+=1").replace("issued=Path('out/nz-wasm-issue.xml').read_bytes()","issued=outputs['issue']").replace("Path('out/nz-wasm-correction.xml').read_bytes()","outputs['correction']"); controls=controls[:controls.index("print('all'")]; controls=controls.replace("if before:assert w.calls==count,label+' entered guest'","if before and w.calls!=count:raise ValueError('Refusal entered guest')");
header='''"""Fixed synthetic-only test borrowed from exact reviewed #483, no caller input."""
from datetime import datetime,timezone
from copy import deepcopy
import hashlib,xml.etree.ElementTree as ET
from pathlib import Path
from validated_worker import Worker,PIN,Refused,CAP
HERE=Path(__file__).resolve().parent

def run():
 module=(HERE/'worker.wasm').read_bytes(); w=Worker(module,PIN)
 post={'op':'post','document':1};issue={'op':'issue-original','document':1};cancel={'op':'cancel-unpaid','document':1,'event':'2027-01-18','reason':'Synthetic documented full cancellation','confirmed':True}
 current=int(datetime(2027,1,7,23,tzinfo=timezone.utc).timestamp());later=int(datetime(2027,1,17,23,tzinfo=timezone.utc).timestamp());base=(HERE/'fixtures/seed.xml').read_bytes()
 args={'profile':'nz-2026','actor':'appwrite:synthetic-a','utc':current,'seed':1234567};passed=0
 outputs={}; results={}; raw=base
 for name,intent,clock,pin,size in (
  ('post',post,current,'0a28a0713ac6f6b9b7238eac190339131677d2a8abc098ae079b3ad86f053939',7740),
  ('issue',issue,current,'d12845c6191d1e353e8fa510dd3fc4065c0fe5eb079359c8a39eb0cdd7c5bd19',11499),
  ('correction',cancel,later,'1c2dd12fe70cc51aef25d12404b34ccb500fc6787fa5d1b850132422f72dc4e2',17904)):
  raw,stats=w.execute(raw,intent,**{**args,'utc':clock}); digest=hashlib.sha256(raw).hexdigest()
  if digest!=pin or len(raw)!=size:raise ValueError('Independent native oracle mismatch')
  outputs[name]=raw;results[name]={'sha256':digest,**stats}
'''; s=header+'\n'.join(' '+line if line else '' for line in controls.splitlines())+'''\n if passed!=25:raise ValueError('Refusal count differs')
 return {'oracle_matches':results,'refusals':passed,'worker_calls':w.calls,'module_sha256':PIN,'imports':0}
'''; ast.parse(s); (target/'fixed_worker_case.py').write_text(s)
# Exact private wheel and full reviewed receipt, no credentials.
wheel=next((root/('clean-c' if profile=='musl' else 'clean-h')/'out').glob('*.whl')); wheel_sha=F(wheel); lib_sha={'musl':'f0929962d8c0e5b5be221f59c3326dd30d9dabb0449efb7f183fc4a89530a986','glibc':'96045a782800c9ac6e3cfcd1fc7892961e16adde90919922d99c7a6a2c0f6520'}[profile]; assert wheel_sha=={'musl':'f1760ffb5f2837ec52e8696d16e6edfa33ca4900442eae834c56a797087eca2c','glibc':'e137d0594c7d950c9c4eb4d340246e1c81b8d7058d5f7e26e12ba3798d56d278'}[profile]; shutil.copyfile(wheel,target/'wheels'/wheel.name)
receipt=root/'reproducibility-receipt.json'; assert F(receipt)==receipt_pin; shutil.copyfile(receipt,target/'reproducibility-receipt.json')
(target/'requirements.txt').write_text(f'./wheels/{wheel.name} --hash=sha256:{wheel_sha}\n')
pins={str(p.relative_to(target)):F(p) for p in sorted(target.rglob('*')) if p.is_file()};
main='''"""PRIVATE fixed Appwrite capability + synthetic NZ worker QA. No client/auth/DB/real data."""
import hashlib,importlib.metadata,platform,resource,sys,time
from pathlib import Path
HERE=Path(__file__).resolve().parent
PINS=__PINS__

def check(condition):
 if not condition:raise ValueError('Pinned qualification check failed')

def main(context):
 # The request, environment, user and system credentials are never read.
 t=time.monotonic(); stage='platform'
 try:
  check(sys.platform=='linux' and platform.machine()=='x86_64' and sys.version_info[:2]==(3,12))
  __PLATFORM__
  stage='pins'
  for name,pin in PINS.items():check(hashlib.sha256((HERE/name).read_bytes()).hexdigest()==pin)
  check(importlib.metadata.version('ledger-qa-wasmtime')=='51.0.2+corepunch.qa1')
  sys.path.insert(0,str(HERE));import wasmtime
  check(hashlib.sha256((Path(wasmtime.__file__).resolve().parent/'linux-x86_64/_libwasmtime.so').read_bytes()).hexdigest()==__LIBPIN__)
  stage='benign';import benign; b=benign.run();check(b['ok'] and b['imports']==0)
  stage='synthetic_worker';import fixed_worker_case; r=fixed_worker_case.run();check(r['refusals']==25 and len(r['oracle_matches'])==3)
  elapsed=round((time.monotonic()-t)*1000,1);peak=resource.getrusage(resource.RUSAGE_SELF).ru_maxrss
  check(elapsed<26000 and peak<448*1024)
  return context.res.json({'ok':True,'mode':'fixed-synthetic-qa-only','private_runtime':'51.0.2+corepunch.qa1','runtime':__RUNTIME__,'benign':b,'worker':r,'main_ms':elapsed,'peak_kib':peak})
 except Exception as exc:
  return context.res.json({'ok':False,'stage':stage,'error_class':type(exc).__name__})
'''; main=main.replace('__PINS__',repr(pins)).replace('__LIBPIN__',repr(lib_sha)).replace('__PLATFORM__',"check(Path('/etc/alpine-release').is_file())" if profile=='musl' else "check(not Path('/etc/alpine-release').is_file())").replace('__RUNTIME__',repr('python-3.12-linux-x86_64-alpine' if profile=='musl' else 'python-3.12-linux-x86_64-glibc-private-local')); ast.parse(main); (target/'main.py').write_text(main)
# Clean deterministic USTAR and fixed mtime, no metadata/xattrs, source receipt.
import gzip
out=root/f'fixed-host-{profile}.tar.gz'; files={str(p.relative_to(target)):F(p) for p in sorted(target.rglob('*')) if p.is_file()}
with out.open('wb') as f, gzip.GzipFile(filename='',mode='wb',fileobj=f,mtime=0) as gz, tarfile.open(fileobj=gz,mode='w',format=tarfile.USTAR_FORMAT) as tar:
 for n in files:
  p=target/n; ti=tar.gettarinfo(str(p),arcname=n); ti.uid=ti.gid=0;ti.uname=ti.gname='';ti.mode=0o644;ti.mtime=0
  with p.open('rb') as r: tar.addfile(ti,r)
(root/f'host-package-{profile}-receipt.json').write_text(json.dumps({'profile':profile,'archive_sha256':F(out),'archive_bytes':out.stat().st_size,'files':files,'upstream_sources':{str(k.relative_to(base) if base in k.parents else pathlib.Path('worker.wasm')):v for k,v in known.items()},'tzdata':'2026c public system TZif','scope':'fixed synthetic QA only, no user/caller or DB/keys; private wheel not upstream'},indent=2,sort_keys=True)+'\n');print(profile,F(out),out.stat().st_size,len(files),flush=True)
