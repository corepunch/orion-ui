"""Approved, source-side hotel stay intents, not accounting entries or tax invoices.

Only invoked inside the existing authenticated company transaction. The native
hotel host supplies actual charges; fixed-path outbox records travel with sealed
snapshots/backups. No network, private guest data or destination book reads.
"""
import datetime
import hashlib
import json
import os
import re

COMMANDS={'folio.bind','folio.preview','folio.approve','folio.export'}
READS={'folio.preview','folio.export'}
COUNTRY={'DE':('de-2026','EUR'),'RU':('ru-2026','RUB')}
ID=re.compile(r'[A-Za-z0-9][A-Za-z0-9_.:-]{0,80}\Z')
COMPANY=re.compile(r'[a-f0-9]{32}\Z')
DIGEST=re.compile(r'[a-f0-9]{64}\Z')

def require(ok,msg):
    if not ok: raise ValueError(msg)

def fields(v,keys):
    require(isinstance(v,dict) and set(v)==set(keys.split()),'Unexpected or missing handoff fields')

def ident(v,pattern=ID):
    require(isinstance(v,str) and pattern.fullmatch(v),'Invalid source, destination or review reference')
    return v

def number(v,hi=2**31-1):
    require(type(v) is int and 0<v<=hi,'Expected a positive bounded integer')
    return v

def date(v):
    require(isinstance(v,str) and re.fullmatch(r'[0-9]{4}-[0-9]{2}-[0-9]{2}',v),'Invalid ISO calendar date')
    try: day=datetime.date.fromisoformat(v)
    except ValueError: raise ValueError('Invalid ISO calendar date') from None
    require(1900<=day.year<=2099,'Date outside supported range')
    return v

def canonical(x):
    return json.dumps(x,sort_keys=True,ensure_ascii=False,separators=(',',':'),allow_nan=False)

def sha(x):
    return hashlib.sha256(canonical(x).encode('utf-8')).hexdigest()

def load(path):
    if not path.is_file():raise ValueError('No matching bound source or approved handoff')
    require(path.stat().st_size<=128*1024,'Invalid handoff record size')
    return json.loads(path.read_bytes())

def once(path,value):
    require(not path.exists(),'Source is already bound or stay already has an approved handoff')
    path.parent.mkdir(mode=0o700,exist_ok=True)
    # Private staged copy only. Existing server seals/fsyncs/publishes it together
    # with the receipt and audit or discards it on failure.
    with os.fdopen(os.open(path,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600),'w',encoding='utf-8') as f:
        f.write(canonical(value)+'\n');f.flush();os.fsync(f.fileno())

def run(company,stage,payload,revision,request_id):
    """Return normal host response; refusal never publishes a staged record."""
    try: return {'ok':True,'result':route(company,stage,payload,revision,request_id)}
    except (ValueError,TypeError,KeyError) as err: return {'ok':False,'error':str(err)}

def route(company,stage,payload,revision,request_id):
    args,cmd=payload['args'],payload['command']
    folder=stage/'lodge-handoffs-v1'
    bindfile=folder/'binding.json'
    profile,currency=COUNTRY[company.config['country']]
    if cmd=='folio.bind':
        fields(args,'source_company supplier_ref destination_company book configuration')
        require(args['source_company']==company.company_id and args['configuration']==profile,'Wrong source or current country configuration')
        require(ident(args['destination_company'],COMPANY)!=company.company_id,'Destination must be a separate Ledger company')
        ident(args['book']);ident(args['supplier_ref'])
        binding=dict(args,version=1)
        once(bindfile,binding)
        return binding
    binding=load(bindfile)
    require(binding.get('source_company')==company.company_id and binding.get('configuration')==profile,'Binding does not match this company')
    stay=number(args.get('reservation_id'))
    path=folder/f'stay-{stay}.json'
    if cmd=='folio.export':
        fields(args,'reservation_id')
        saved=load(path)
        require(saved['intent_id']==f'lodge:{company.company_id}:stay:{stay}' and saved['binding']==binding,'Approved identity does not match')
        return saved
    fields(args,'reservation_id binding guest_ref counterparty_id party_evidence currency price_basis basis_evidence issue_date supply_date tax_date due_date nights'+(' preview_sha256 preview_request' if cmd=='folio.approve' else ''))
    require(cmd in ('folio.preview','folio.approve') and not path.exists(),'Stay already has an approved handoff')
    require(args['binding']==binding,'Review and submit the exact destination binding')
    require(args['currency']==currency and args['price_basis']=='gross','Only explicitly documented gross hotel tariff prices are supported')
    basis,party_evidence=ident(args['basis_evidence']),ident(args['party_evidence'])
    guest,party=number(args['guest_ref']),number(args['counterparty_id'])
    issue,supply,tax,due=(date(args[k]) for k in ('issue_date','supply_date','tax_date','due_date'))
    require(supply<=issue<=due and tax==supply,'Only same supply and reviewed tax date, then issue and due date are supported')
    native=company.runner(stage,{**payload,'command':'folio.charges','args':{'reservation_id':stay}})
    require(isinstance(native,dict) and native.get('ok') is True,str(native.get('error','Native stay was not available')) if isinstance(native,dict) else 'Invalid native stay')
    source=native['result']
    require(source['reservation_id']==stay and guest==source['guest_ref'] and source['country']==company.config['country'] and source['currency']==currency and
            supply==source['departure'],'Source guest, setting or completed-stay supply date differs')
    native_lines=source['nights']; rows=args['nights']
    require(isinstance(rows,list) and len(rows)==len(native_lines) and 1<=len(rows)<=31,'Review every actual night exactly once, in source order')
    result=[]
    for row,n in zip(rows,native_lines):
        fields(row,'night quantity_milli unit_minor item_id tax_code')
        require(date(row['night'])==n['night'] and number(row['quantity_milli'])==n['quantity_milli']==1000 and number(row['unit_minor'],100000000)==n['unit_minor'],
                'Reviewed night, quantity or unit price does not match the operational stay')
        ident(row['tax_code']);number(row['item_id'])
        result.append(dict(row))
    total=sum(x['unit_minor'] for x in result)
    require(total==source['total_minor'],'Reconcile reviewed total with native stay')
    intent={'version':1,'intent_id':f'lodge:{company.company_id}:stay:{stay}','binding':binding,'reservation_id':stay,'guest_ref':guest,'counterparty_id':party,'party_evidence':party_evidence,
            'currency':currency,'price_basis':'gross','basis_evidence':basis,'issue_date':issue,'supply_date':supply,'tax_date':tax,'due_date':due,
            'arrival':source['arrival'],'departure':source['departure'],'nights':result,'reviewed_minor':total,'source_revision':revision}
    stamp=sha(intent)
    if cmd=='folio.preview':return {'candidate':intent,'preview_sha256':stamp,'status':'review_required'}
    require(ident(args['preview_sha256'],DIGEST)==stamp,'Preview no longer matches the source, revision or proposed mapping')
    # A caller cannot turn a locally calculated digest into approval. The same
    # authenticated approver must have a successful, exact source preview receipt.
    preview_request=ident(args['preview_request'],re.compile(r'[A-Za-z0-9][A-Za-z0-9_.:-]{0,99}\Z'))
    row=company.db.execute('SELECT response FROM receipts WHERE actor=? AND request_id=?',(payload['actor'],preview_request)).fetchone()
    previous=json.loads(row[0]) if row else {}
    require(previous.get('ok') is True and previous.get('revision')==revision and
            previous.get('result')=={'candidate':intent,'preview_sha256':stamp,'status':'review_required'},
            'The approving operator must first review this exact current folio')
    approved=dict(intent,preview_request=preview_request,preview_sha256=stamp,status='approved_for_ledger_review',recorded_actor=payload['actor'],approval_revision=revision+1,
                  approval_request=request_id,approved_utc=datetime.datetime.now(datetime.timezone.utc).isoformat(timespec='seconds'))
    once(path,approved)
    return {'intent_id':approved['intent_id'],'reviewed_minor':total,'status':approved['status'],'approved_sha256':sha(approved)}
