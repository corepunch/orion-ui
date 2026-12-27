if not __debug__:
    raise RuntimeError("Private QA requires normal Python, not -O")
import sys,pathlib,subprocess,json,hashlib,tarfile,zipfile,csv,base64,io
p=pathlib.Path(sys.argv[1]).resolve(); H=lambda b:hashlib.sha256(b).hexdigest(); F=lambda f:H(pathlib.Path(f).read_bytes()); artifacts={}
for label in ['clean-c','clean-d','clean-h']:
 w=next((p/label/'out').glob('*.whl')); target='glibc' if label=='clean-h' else 'musl'
 with zipfile.ZipFile(w) as z:
  assert len(z.namelist())==len(set(z.namelist())); names=set(z.namelist()); rec=next(n for n in names if n.endswith('/RECORD')); rows=list(csv.reader(io.StringIO(z.read(rec).decode()))); assert {r[0] for r in rows}==names
  member_pins={}
  for n,h,size in rows:
   assert not pathlib.PurePosixPath(n).is_absolute() and '..' not in pathlib.PurePosixPath(n).parts
   if n==rec: assert h==size==''; continue
   b=z.read(n); assert h=='sha256='+base64.urlsafe_b64encode(hashlib.sha256(b).digest()).decode().rstrip('=') and int(size)==len(b); member_pins[n]=H(b)
  lib=z.read('wasmtime/linux-x86_64/_libwasmtime.so');
  with tarfile.open(p/'inputs'/('core51.0.2-'+target+'.tar.xz')) as t:
   a=next(m for m in t if m.name.endswith('/lib/libwasmtime.so') and '/min/' not in m.name); assert lib==t.extractfile(a).read()
  artifacts[label]={'wheel':w.name,'sha256':F(w),'bytes':w.stat().st_size,'record_verified':True,'members':member_pins,'core_lib_sha256':H(lib),'bindings_sha256':H(z.read('wasmtime/_bindings.py'))}
assert artifacts['clean-c']==artifacts['clean-d']; assert artifacts['clean-c']['sha256']=='f1760ffb5f2837ec52e8696d16e6edfa33ca4900442eae834c56a797087eca2c'; assert artifacts['clean-h']['sha256']=='e137d0594c7d950c9c4eb4d340246e1c81b8d7058d5f7e26e12ba3798d56d278'
args=['-std=c99','-I./wasmtime/include','-D__attribute__(x)=','-D__asm__(x)=','-D__asm(x)=','-D__volatile__(x)=','-D_Static_assert(x, y)=','-Dstatic_assert(x, y)=','-D__restrict=','-D__restrict__=','-D__extension__=','-D__inline__=','-D__signed=','-D__builtin_va_list=int']; src=p/'clean-c/src'; cc=['gcc',*args]; env={'PATH':'/usr/bin:/bin','LC_ALL':'C.UTF-8'}; deps=subprocess.check_output([*cc,'-M','./wasmtime/include/wasmtime.h'],cwd=src,env=env).decode().replace('\\\n',' ').split()[1:]; header_hashes={x:F(src/x) for x in sorted(set(deps))}; preproc=subprocess.check_output([*cc,'-E','./wasmtime/include/wasmtime.h'],cwd=src,env=env); execs={}
for command in [sys.executable,'/usr/bin/gcc','/usr/bin/cpp',subprocess.check_output(['gcc','-print-prog-name=cc1'],text=True).strip()]:
 f=pathlib.Path(command).resolve(); execs[f.name]=F(f)
receipt={'source_tree':json.loads((p/'inputs/binding-tree-receipt.json').read_text()),'input_tar_sha256':{f.name:F(f) for f in (p/'inputs').glob('core*.tar.xz')},'build_wheels':json.loads((p/'inputs/build-wheel-receipt.json').read_text()),'private_build_driver_sha256':F(pathlib.Path(__file__).with_name('build-private.py')),'toolchain':{'python':sys.version,'gcc':subprocess.check_output(['gcc','--version'],text=True).splitlines()[0],'exec_sha256':execs,'preprocessor_input_header_sha256':header_hashes,'preprocessed_output_sha256':H(preproc),'SOURCE_DATE_EPOCH':'1797530400','PYTHONHASHSEED':'0','TZ':'UTC'},'artifacts':artifacts,'scope':'Same cloud host reproducibility only; no musl execution or production qualification.'}
(p/'reproducibility-receipt.json').write_text(json.dumps(receipt,sort_keys=True,indent=2)+'\n'); print('receipt SHA',F(p/'reproducibility-receipt.json'),'header deps',len(header_hashes),'preprocess hash',H(preproc),'records all verified')
