-- Source-side only: no Ledger, network, invoices, stock or customer records.
local json=dofile('share/lua/orion/json.lua')
local Workshop=dofile('apps/ledger/share/addons/workshop/workshop.lua')
local fresh=function(v) return json.decode(json.encode(v)) end
local uuid='336e5868-9dd4-4eb6-84ef-68710ea447a9'
local other='336e5868-9dd4-4eb6-84ef-68710ea447a8'
local controls=0
local function source(o)
  local w=Workshop.open(json);local rev,clock=0,29937600
  local function event(name,args,delta)
    clock=clock+(delta or 1)
    local req={request_id='req-'..(rev+1),expected_revision=rev,actor='qa-operator',at_min=clock,command=name,args=args}
    local result,err=w.apply(req);assert(result,err);rev=result.revision;return req
  end
  local bind={source_uuid=o.uuid or uuid,book='Synthetic Workshop books',configuration=o.cfg or 'de-2026'}
  event('accounting.bind',bind)
  event('vehicle.register',{id='car',owner_ref='synthetic-company',make='QA',model='Sample',year=2020})
  event('resource.register',{id='worker',name='QA technician',kind='worker'})
  event('order.open',{id='repair-1',vehicle='car',complaint='Private complaint not exported'})
  local currency=o.currency or 'EUR'
  local lines=json.array({{kind='part',reference='pads',description='Brake pads',quantity=3,unit_minor=1999,billing_unit='piece'},
    {kind='labor',reference='repair',description='Installation',quantity=2,unit_minor=4000,billing_unit=(not o.legacy_unit) and (o.unit or 'job') or nil}})
  if o.extra then lines[#lines+1]={kind='labor',reference='second',description='Second task',quantity=1,unit_minor=1,billing_unit='job'} end
  local basis=o.basis or 'net'
  event('order.quote',{id='repair-1',currency=currency,price_basis=(not o.legacy_basis) and basis or nil,lines=lines})
  event('order.approve',{id='repair-1',estimate_version=1})
  event('order.schedule',{id='repair-1',start_min=clock+2,end_min=clock+150,resources=json.array({'worker'})})
  event('order.start',{id='repair-1'})
  local start=clock
  if o.minutes then
    event('time.log',{id='repair-1',entry='t',worker='worker',start_min=start,end_min=start+60,billable_min=60},65)
    event('time.correct',{id='repair-1',entry='t',replacement='t2',worker='worker',start_min=start,end_min=start+60,
      billable_min=o.minutes,reason='Agreed billable portion'})
  end
  if not o.missing_actual then event('parts.record',{id='repair-1',reference='pads',quantity=o.parts or 2,reason='Physically counted'}) end
  if not o.not_completed then event('order.complete',{id='repair-1',inspection='Private technician note not exported'}) end
  local approve={request_id='approve-final',actor='qa-accountant',expected_revision=rev,at_min=clock+1,command='order.approve_handoff',args={
    id='repair-1',source_uuid=bind.source_uuid,book=bind.book,configuration=bind.configuration,estimate_version=1,
    counterparty_id=9,currency=currency,price_basis=basis,issue_date='2026-12-22',supply_date='2026-12-21',tax_date='2026-12-21',due_date='2027-01-21',
    lines=json.array({{kind='labor',reference='repair',item_id=84,quantity_milli=o.qty or 1000,tax_code='standard',reason='Completed agreed work'},
      {kind='part',reference='pads',item_id=83,quantity_milli=(o.parts or 2)*1000,tax_code='standard',reason='One approved part not needed'}})}}
  if o.extra then table.insert(approve.args.lines,{kind='labor',reference='second',item_id=85,quantity_milli=1000,tax_code='standard'}) end
  return w,approve,bind
end
local function denied(w,r,why)
  local before=json.encode(w.journal());local old=json.encode(w.snapshot());local ok,err=w.apply(r)
  assert(not ok and type(err)=='string' and err:find(why,1,true),tostring(err)..' expected '..why)
  assert(json.encode(w.journal())==before and json.encode(w.snapshot())==old,'a refused review mutated its source');controls=controls+1
end
local function success(o,total)
  local w,r=source(o);assert(not pcall(w.approved_handoff,'repair-1'))
  local ok,err=w.apply(r);assert(ok,err);assert(ok.reviewed_minor==total and ok.status=='approved_for_ledger_review')
  local hand=w.approved_handoff('repair-1');local bytes=json.encode(hand)
  assert(hand.source_revision==ok.revision and hand.recorded_actor=='qa-accountant' and hand.approved_at_utc_min==r.at_min)
  assert(hand.price_basis==r.args.price_basis and hand.configuration==r.args.configuration and hand.currency==r.args.currency)
  assert(hand.lines[1].reference=='pads' and hand.lines[1].actual_part_quantity==(o.parts or 2))
  assert(hand.lines[2].reference=='repair' and hand.lines[2].reviewed_quantity_milli==r.args.lines[1].quantity_milli)
  assert(hand.counterparty_id==9 and hand.source_customer_ref=='synthetic-company' and hand.issue_date==r.args.issue_date and hand.tax_date==r.args.tax_date)
  assert(not bytes:find('Private technician',1,true) and not bytes:find('Private complaint',1,true) and not bytes:find('qa-operator',1,true))
  hand.lines[1].unit_minor=5;assert(json.encode(w.approved_handoff('repair-1'))==bytes)
  local replay=Workshop.open(json,fresh(w.journal()));local n=#replay.journal()
  assert(json.encode(replay.approved_handoff('repair-1'))==bytes and replay.apply(fresh(r)).revision==n and #replay.journal()==n)
  local changed=fresh(r);changed.args.lines[1].item_id=123;denied(replay,changed,'different data')
  changed=fresh(r);changed.request_id='reissue';changed.expected_revision=n;denied(replay,changed,'unapproved handoff')
  local rebind={request_id='rebind',expected_revision=n,at_min=r.at_min,actor='qa-accountant',command='accounting.bind',args={source_uuid=other,configuration='de-2026',book='Other'}}
  denied(replay,rebind,'already bound')
  return bytes,w.journal(),hand.intent_id
end
local bytes,journal,de=success({},7998) -- 2 actual x €19.99 + 1 job x €40.00 (net; no VAT invented)
local gross,_,ru=success({uuid=other,cfg='ru-2026',currency='RUB',basis='gross',unit='hour',minutes=45,qty=750},6998)
assert(ru~=de and json.decode(gross).billable_minutes==45 and de:find(uuid,1,true))
local same,_,different_shop=success({uuid=other},7998);assert(de~=different_shop and json.decode(same).source_order=='repair-1')
for _,c in ipairs({
  {{legacy_basis=true},'declare the reviewed'},{{legacy_unit=true},'billing unit'},{{missing_actual=true},'not recorded'},
  {{not_completed=true},'completed'},{{unit='hour',minutes=1,qty=17},'representable'},{{unit='hour',qty=500},'recorded billable'},
  {{unit='hour',minutes=30,qty=500,extra=true},'uniquely attributable'},{{unit='hour',minutes=30,qty=600},'recorded billable'},
  {{unit='job',qty=500},'whole quantity'},{{currency='USD'},'unsupported currency'}
}) do local w,r=source(c[1]);denied(w,r,c[2]) end
local w,r=source({})
for _,c in ipairs({{'source_uuid',other,'does not match'},{'source_uuid','not-a-uuid','UUIDv4'},{'book','Other','does not match'},
 {'configuration','gb-2026','does not match'},{'estimate_version',2,'does not match'},{'currency','RUB','unsupported currency'},
 {'price_basis','gross','declare the reviewed'},{'tax_date','2026-02-29','invalid tax date'},{'due_date','2026-11-30','date order'},
 {'supply_date','2027-01-01','date order'},{'counterparty_id',0,'counterparty ID'}}) do local rq=fresh(r);rq.args[c[1]]=c[2];denied(w,rq,c[3]) end
for _,c in ipairs({{1,'reason',nil,'review reason'},{1,'tax_code','', 'tax code'},{2,'quantity_milli',1000,'actual usage'},
 {1,'quantity_milli',3000,'quantity_milli'},{1,'item_id',0,'item ID'},{1,'reference','missing','missing review'}}) do
  local rq=fresh(r);rq.args.lines[c[1]][c[2]]=c[3];denied(w,rq,c[4])
end
local dup=fresh(r);dup.args.lines[2]=dup.args.lines[1];denied(w,dup,'duplicate review line')
local partial=fresh(r);table.remove(partial.args.lines,1);denied(w,partial,'review lines')
if arg[1] then
  assert(arg[2]);for _,v in ipairs({{arg[1],json.encode(journal)},{arg[2],bytes}}) do
    assert(not io.open(v[1],'rb'),'test output exists');local f=assert(io.open(v[1],'wb'));assert(f:write(v[2],'\n'));assert(f:close())
  end
end
print('Approved source handoff: DE 7998 net / RU 6998 gross, stable across replay; '..controls..' refusals left source unchanged.')
