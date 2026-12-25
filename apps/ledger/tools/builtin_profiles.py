"""Plan pinned first-party service packages, or activate one local *deployment* lock.

No external code, network, accounting books or Appwrite credentials are used.
"""
import argparse,hashlib,json,os,re,sys,tempfile
from pathlib import Path
APP=Path(__file__).resolve().parents[1]
PUBLISHER='org.corepunch'
ID=re.compile(r'ledger\.[a-z][a-z0-9_]{0,40}\Z')
VERSION=re.compile(r'(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\Z')
def require(test,reason):
    if not test:raise ValueError(reason)
def canonical(o):return json.dumps(o,sort_keys=True,separators=(',',':'),ensure_ascii=True)
def digest(b):return hashlib.sha256(b).hexdigest()
def pairs(values):
    out={}
    for k,v in values:
        require(k not in out,'duplicate JSON field');out[k]=v
    return out
def prepare(release,root):
    require(set(release)=={'api','publisher','version','packages','shared','profiles'} and
            type(release['api']) is int and release['api']==1 and release['publisher']==PUBLISHER and VERSION.fullmatch(release['version']),'unsupported first-party release')
    assets={};packages={}
    def source(row,allowed):
        name=row['source'];require(re.fullmatch(r'[a-z][a-z0-9_]*',name) and name not in assets,'invalid or duplicate source')
        require(name==allowed,'source not bound to package ID')
        path=root/('service.lua' if name=='service' else f'business/{name}.lua')
        require(not path.is_symlink() and path.is_file(),'expected regular shipped source')
        body=path.read_bytes();require(len(body)<=128*1024 and digest(body)==row['sha256'],'unreviewed source digest: '+name)
        body.decode('utf-8');assets[name]=body
    for shared in release['shared']:
        require(set(shared)=={'source','sha256'} and shared['source'] in {'service','registry','catalog_write'},'invalid shared source')
        source(shared,shared['source'])
    require(set(assets)=={'service','registry','catalog_write'},'incomplete trusted bootstrap')
    for p in release['packages']:
        require(set(p)=={'id','version','publisher','source','sha256','dependencies','conflicts'} and ID.fullmatch(p['id']) and p['id'] not in packages and
                p['publisher']==PUBLISHER and VERSION.fullmatch(p['version']),'untrusted/duplicate package or version')
        require(isinstance(p['dependencies'],dict) and isinstance(p['conflicts'],list),'invalid dependencies/conflicts')
        require(len(set(p['conflicts']))==len(p['conflicts']) and p['id'] not in p['conflicts'],'duplicate or self conflict')
        source(p,p['id'].split('.')[1]);packages[p['id']]=p
    for p in packages.values():
        for dep,version in p['dependencies'].items():
            require(dep in packages and VERSION.fullmatch(version) and packages[dep]['version']==version,'missing or incompatible pinned dependency')
        require(all(c in packages for c in p['conflicts']),'unknown conflict')
    # Validate *all* nodes, including dormant ones; a cycle never ships.
    def closure(roots):
        ordered=[];state={}
        def visit(id):
            require(id in packages,'unknown package')
            if state.get(id)==2:return
            require(state.get(id)!=1,'cyclic package closure');state[id]=1
            for dep in sorted(packages[id]['dependencies']):visit(dep)
            ordered.append(id);state[id]=2
        for id in sorted(roots):visit(id)
        return ordered
    closure(packages)
    pins={}
    for profile in release['profiles']:
        require(set(profile)=={'id','roots','access'} and ID.fullmatch(profile['id']) and profile['id'] not in pins and
                profile['access'] in {'standard','read'} and isinstance(profile['roots'],dict) and profile['roots'],'bad profile')
        for id,version in profile['roots'].items():
            require(id in packages and version==packages[id]['version'],'profile pin mismatch')
        order=closure(profile['roots']);enabled=set(order)
        for id in order:require(not enabled.intersection(packages[id]['conflicts']),'conflicting enabled packages')
        rows=[{k:packages[id][k] for k in ('id','source','publisher','version','sha256','dependencies')} for id in order]
        # Selector includes the full exact closure and the trusted bootstrap identity.
        pins[profile['id']]=(canonical(dict(api=1,profile=profile['id'],publisher=PUBLISHER,
            release=release['version'],access=profile['access'],roots=sorted(profile['roots']),packages=rows,
            shared={r['source']:r['sha256'] for r in release['shared']}))+'\n').encode()
    require(all(len(row)<8192 for row in pins.values()),'shipped pin exceeds native selector limit')
    require('ledger.accounting' in pins,'no default profile')
    return assets,pins
def compiled(assets,profiles):
    def lit(b):
        # C adjacent source lines, octal for non-ASCII; no UCN/surrogate or escape ambiguity.
        return '\n'.join('"'+''.join(chr(x) if 32<=x<=126 and x not in (34,63,92) else '\\%03o'%x for x in line)+'"' for line in b.splitlines(keepends=True))
    out=['/* Generated exclusively from reviewed built-ins; do not edit. */','#ifndef LEDGER_BUSINESS_BUNDLE_H','#define LEDGER_BUSINESS_BUNDLE_H',
         'typedef struct { const char *name; const char *text; int read_only; } ledger_builtin_t;']
    for name,rows in [('sources',assets),('profiles',profiles)]:
        out.append('static const ledger_builtin_t ledger_builtin_'+name+'[] = {')
        out.extend('{'+json.dumps(k)+',\n'+lit(v)+','+str(int(name=='profiles' and json.loads(v)['access']=='read'))+'},' for k,v in sorted(rows.items()))
        out.append('{NULL,NULL,0}};')
    return '\n'.join(out+['#endif',''])
def activate(path,data,expected,pins):
    require(path.parent.is_dir(),'missing activation directory')
    # An activation is compare-and-swap between cooperating operator tools.
    # No automatic selection if the file disappears or becomes invalid.
    guard=path.with_name(path.name+'.writer');fd=os.open(guard,os.O_EXCL|os.O_CREAT|os.O_WRONLY,0o600);os.close(fd);tmp=None
    try:
        require(not path.is_symlink(),'refuse symlink selector')
        if not path.exists():require(expected=='absent','missing previous selector')
        else:
            require(path.is_file() and path.stat().st_size<=65536,'unexpected existing file')
            old=path.read_bytes();require(old in pins.values(),'existing file is not a selector from this release')
            require(expected==digest(old),'previous selector digest changed')
        with tempfile.NamedTemporaryFile(dir=path.parent,delete=False) as f:
            tmp=Path(f.name);f.write(data);f.flush();os.fsync(f.fileno())
        os.replace(tmp,path);tmp=None
    finally:
        if tmp:tmp.unlink(missing_ok=True)
        guard.unlink()
def main():
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--catalog',type=Path,default=APP/'share/business/shipped.json')
    sub=a.add_subparsers(dest='command',required=True)
    s=sub.add_parser('header');s.add_argument('dest',type=Path)
    s=sub.add_parser('plan');s.add_argument('profile')
    s=sub.add_parser('activate');s.add_argument('profile');s.add_argument('dest',type=Path);s.add_argument('--expect',required=True,help='absent or SHA-256 of current selector')
    args=a.parse_args();assets,pins=prepare(json.loads(args.catalog.read_text(),object_pairs_hook=pairs),args.catalog.parent.parent)
    if args.command=='header':
        args.dest.parent.mkdir(parents=True,exist_ok=True);args.dest.write_text(compiled(assets,pins))
    else:
        require(args.profile in pins,'unknown shipped profile');body=pins[args.profile]
        if args.command=='activate':activate(args.dest,body,args.expect,pins);print(digest(body))
        else:sys.stdout.buffer.write(body)
if __name__=='__main__':
    try:main()
    except (ValueError,TypeError,KeyError,OSError) as exc:sys.exit(f'Ledger package preflight: {exc}')
