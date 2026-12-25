"""Local company-service deployment data. No network, secrets or executable module paths."""
import hashlib
import json
import re
import subprocess

PROFILED = 'ledger.profiled.v1'  # Older hosts reject rather than silently default to full accounting.
SHA = re.compile(r'[0-9a-f]{64}\Z')
ID = re.compile(r'ledger\.[a-z][a-z0-9_]{0,40}\Z')
SEMVER = re.compile(r'(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\Z')

def require(truth, msg):
    if not truth: raise ValueError(msg)

def application(config):
    if not isinstance(config,dict): raise ValueError('invalid company configuration')
    name = config.get('application')
    if name == PROFILED:
        require('business_profile' in config,'profiled company is missing its deployment lock')
        return 'ledger'
    require('business_profile' not in config,'profile on unsupported company configuration')
    return name

def parse(raw):
    require(isinstance(raw,str) and 0<len(raw.encode('utf-8'))<8192,'invalid company selector size')
    pin=json.loads(raw)
    require(isinstance(pin,dict) and set(pin)=={'api','profile','publisher','release','access','roots','packages','shared'} and
            type(pin['api']) is int and pin['api']==1 and pin['publisher']=='org.corepunch' and
            isinstance(pin['profile'],str) and ID.fullmatch(pin['profile']) and isinstance(pin['release'],str) and
            SEMVER.fullmatch(pin['release']) and pin['access'] in ('standard','read'),'invalid company selector identity')
    require(isinstance(pin['packages'],list) and 1<=len(pin['packages'])<=64,'invalid company package closure')
    names=set()
    for row in pin['packages']:
        require(isinstance(row,dict) and set(row)=={'id','source','publisher','version','sha256','dependencies'} and
                isinstance(row['id'],str) and ID.fullmatch(row['id']) and row['id'] not in names and
                row['source']==row['id'].split('.')[1] and row['publisher']==pin['publisher'] and
                isinstance(row['version'],str) and SEMVER.fullmatch(row['version']) and
                isinstance(row['sha256'],str) and SHA.fullmatch(row['sha256']) and
                isinstance(row['dependencies'],dict) and row['dependencies'].keys()<=names,'malformed company package')
        names.add(row['id'])
    require(isinstance(pin['roots'],list) and all(isinstance(n,str) and n in names for n in pin['roots']) and
            isinstance(pin['shared'],dict) and set(pin['shared'])=={'service','registry','catalog_write'} and
            all(isinstance(v,str) and SHA.fullmatch(v) for v in pin['shared'].values()),'invalid company selector closure')
    # The binary produces one canonical ASCII spelling. No field or conflicting duplicate survives comparison.
    require(raw==json.dumps(pin,sort_keys=True,separators=(',',':'),ensure_ascii=True)+'\n','selector is not canonical')
    return pin

def native_match(executable,raw):
    pin=parse(raw)
    try:
        p=subprocess.run([str(executable),'--print-business-profile',pin['profile']],capture_output=True,timeout=10)
    except (OSError,subprocess.SubprocessError) as e:
        raise ValueError('native Ledger profile verification unavailable') from e
    require(p.returncode==0 and p.stdout==raw.encode('ascii'),'selected native Ledger does not contain this exact release')
    return pin

def get(config, company_id, executable=None):
    if application(config)!='ledger' or config['application']!=PROFILED: return None
    b=config['business_profile']
    require(isinstance(b,dict) and set(b)=={'company_id','generation','sha256','lock'} and b['company_id']==company_id and
            isinstance(company_id,str) and re.fullmatch(r'[0-9a-f]{32}',company_id) and
            type(b['generation']) is int and 1<=b['generation']<=2**31-1,'profile belongs to another or invalid company')
    p=parse(b['lock'])
    require(b['sha256']==hashlib.sha256(b['lock'].encode('ascii')).hexdigest(),'company profile checksum mismatch')
    if executable: native_match(executable,b['lock'])
    return p

def receipt(config):
    b=config.get('business_profile')
    return f"{b['generation']}:{b['sha256']}" if b else 'unpinned'

def allows(pin,command,reads):
    if not pin or command=='capabilities.list': return True
    if pin['access']=='read' and command not in reads: return False
    if command=='maintenance.upgrade': return 'ledger.documents' in {p['id'] for p in pin['packages']}
    return 'ledger.'+command.split('.')[0] in {p['id'] for p in pin['packages']}
