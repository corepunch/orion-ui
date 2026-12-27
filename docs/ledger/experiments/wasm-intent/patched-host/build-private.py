if not __debug__:
    raise RuntimeError("Private QA requires normal Python, not -O")
import os,sys,pathlib,tarfile,hashlib,subprocess,json,zipfile,shutil
root=pathlib.Path(sys.argv[1]).resolve(); inp=root/'inputs'; target=sys.argv[2]; label=sys.argv[3]; assert label in ('clean-a','clean-b','clean-c','clean-d','clean-g','clean-h'); dest=root/label; dest.mkdir(); src=dest/'src'; src.mkdir();

# Explicitly pinned receipt roots and host tool executables.
for filename,digest in {'binding-tree-receipt.json': '46b5804bee07563cfc06d689b8f083a0ed56348f40cd72f818c086bff9f11c76', 'build-wheel-receipt.json': '5ed7cb1647d2fe6cd27a52346a1123e673ccbe14962077916efcb5657838cbb7'}.items():
 assert hashlib.sha256((inp/filename).read_bytes()).hexdigest()==digest
# Content pins (same host toolchain required; not a hermetic compiler build).
for executable,digest in [(sys.executable,'ffa91f4fb142089dcfe1b2b874ce8641ef1a6f55c2505b8a81ca687ed7b8e796'),(shutil.which('gcc'),'a23ecab8ff08f09ad8c80602c2c5df7f49e09c25905cb8975902e101bf72635f'),(shutil.which('cpp'),'2c9c820b88db48c4bbbc67e9f2e0c3e140cbc2794302cbd6b7468f7f5891f9ff'),(subprocess.check_output(['gcc','-print-prog-name=cc1'],text=True).strip(),'02675980109a4a5496cddf67d5286de57942759edc830deaa525e36f9a2a0291')]:
 assert hashlib.sha256(pathlib.Path(executable).resolve().read_bytes()).hexdigest()==digest

assert target in ('musl','glibc'); core=inp/('core51.0.2-'+target+'.tar.xz'); expected={'musl':'1d2414bf12c5fee444c7e65a2d700a9deb7ad85e8d873c2d7ca2beffdbce33e8','glibc':'f3ba9833ebf8de262d21e1fa0c3ad584911d4525719d17c4ad912edf3efdfd72'}[target]
assert hashlib.sha256(core.read_bytes()).hexdigest()==expected
assert hashlib.sha256((inp/'binding.tar.gz').read_bytes()).hexdigest()=='2f6f79cf5dcbeae7344e702f8524fd2df7c9eef70a2992519ece309f56437169'; assert json.loads((inp/'binding-tree-receipt.json').read_text())['commit']=='8202959f035a131d208b81ef1809e7c6347eee3c'
with tarfile.open(inp/'binding.tar.gz') as t:
 for m in t:
  if '/' not in m.name: continue
  m.name=m.name.split('/',1)[1]; assert m.isfile() or m.isdir(); t.extract(m,src,filter='data')
# Deliberate private name/static version; upstream Python module remains unchanged.
p=src/'pyproject.toml'; t=p.read_text(); t=t.replace('    "setuptools-git-versioning>=2.0,<3",\n',''); t=t.replace('name = "wasmtime"','name = "ledger-qa-wasmtime"',1).replace('dynamic = [\n    "version",\n]','version = "51.0.2+corepunch.qa1"',1); t=t.split('[tool.setuptools-git-versioning]')[0]; t=t.replace('description = "A WebAssembly runtime powered by Wasmtime"','description = "PRIVATE Ledger QA build: upstream wasmtime-py 51.0.0 bindings regenerated for Wasmtime core 51.0.2; not an upstream release"'); p.write_text(t)
# Preserve official downloader, but exact local pinned bytes rather than network.
p=src/'ci/download-wasmtime.py'; t=p.read_text(); t=t.replace('WASMTIME_VERSION = "v51.0.0"','WASMTIME_VERSION = "v51.0.2"'); old='    with urllib.request.urlopen(url) as f:\n        contents = f.read()'; new=f'    import hashlib, os\n    contents = Path(os.environ["LEDGER_QA_C_API"]).read_bytes()\n    if hashlib.sha256(contents).hexdigest() != {expected!r}:\n        raise ValueError("Pinned upstream C API SHA256 mismatch")'; assert old in t; p.write_text(t.replace(old,new));
# Official build backend's existing downloader followed by its official generator.
p=src/'ci/_custom_build/backend.py'; t=p.read_text(); old='    return build_meta_orig.build_wheel(wheel_directory, config_settings, metadata_directory)'; assert old in t; p.write_text(t.replace(old,'    subprocess.run([sys.executable, "ci/cbindgen.py"], check=True)\n'+old));
# Add explicit provenance file packaged into private wheel, no ambiguous official version.
prov={'distribution':'ledger-qa-wasmtime','version':'51.0.2+corepunch.qa1','binding_commit':'8202959f035a131d208b81ef1809e7c6347eee3c','core_commit':'64d947f7a7e9d4f7e57514242653738f63d19dce','core_version':'51.0.2','core_archive_sha256':expected,'platform':target,'not_official_upstream_wheel':True}; (src/'wasmtime/ledger_qa_provenance.json').write_text(json.dumps(prov,sort_keys=True)+'\n'); p=src/'pyproject.toml'; p.write_text(p.read_text().replace('    "py.typed",','    "py.typed",\n    "ledger_qa_provenance.json",'))
# Fresh build dependency tree populated from explicitly verified wheels (no executable pip scripts).
deps=dest/'deps'; deps.mkdir(); rec=json.loads((inp/'build-wheel-receipt.json').read_text());
for info in rec.values():
 f=inp/info['filename']; assert hashlib.sha256(f.read_bytes()).hexdigest()==info['sha256'];
 with zipfile.ZipFile(f) as z:
  for n in z.namelist():
   assert not pathlib.PurePosixPath(n).is_absolute() and '..' not in pathlib.PurePosixPath(n).parts
   if '.data/' in n: continue
   z.extract(n,deps)
# Fixed env/cwd; use official backend hook directly, no dependency resolver/network.
out=dest/'out'; out.mkdir(); env={'PATH':'/usr/bin:/bin','PYTHONPATH':str(deps)+':'+str(src/'ci/_custom_build'),'HOME':str(dest),'SOURCE_DATE_EPOCH':'1797530400','PYTHONHASHSEED':'0','TZ':'UTC','LC_ALL':'C.UTF-8','LEDGER_QA_C_API':str(core),'PYTHONDONTWRITEBYTECODE':'1'}
plat={'musl':'musllinux_1_2_x86_64','glibc':'manylinux1-x86_64'}[target]; command=[sys.executable,'-c','import backend,sys; print(backend.build_wheel(sys.argv[1], {"--build-option":["--plat-name",sys.argv[2]]}))',str(out),plat];
with (dest/'build.log').open('w') as log: subprocess.run(command,cwd=src,env=env,stdout=log,stderr=subprocess.STDOUT,check=True)
wheel=next(out.glob('*.whl')); print(wheel.name,hashlib.sha256(wheel.read_bytes()).hexdigest(),wheel.stat().st_size); print('bindings sha',hashlib.sha256((src/'wasmtime/_bindings.py').read_bytes()).hexdigest());
