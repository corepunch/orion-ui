-- Exercises the shipping Lua provider, with local-only requests and quota/failure injection.
local share='apps/ledger/share';json=dofile('share/lua/orion/json.lua')
local rows,fail,lost,limited,delays={},nil,false,false,0
local sequence, template_reads=0,0
local function hex(s)
  -- A deterministic test double only. The native bridge uses platform SHA-256.
  local n=42;for i=1,#s do n=((n*33)~s:byte(i))&0xffffffff end
  return ('%08x'):format(n):rep(8)
end
local function body(v)return 200,json.encode(v),0 end
local function unpackq(q)return json.decode((q:gsub('%%(%x%x)',function(x)return string.char(tonumber(x,16))end)))end
transport={
  sha=hex,id=function()sequence=sequence+1;return ('%032x'):format(sequence)end,
  wait=function()delays=delays+1 end,
  xmlMake=function(meta,all)return json.encode({meta,all})end,
  xmlParse=function(text)local d=json.decode(text);return d[1],d[2]end,
  http=function(method,path,payload)
    local p=payload and json.decode(payload) or {};local t=path:match('tables/([%w_]+)/rows')
    if path=='/functions/ledger-namespace/executions' then return body({status='completed',responseStatusCode=200,responseBody=json.encode({namespace=('a'):rep(64)})}) end
    if path=='/account' then return body({['$id']='synthetic'})end
    if path:find('^/account/sessions/')then return body({})end
    assert(t,path)
    if t=='example_templates' then
      assert(method=='GET');template_reads=template_reads+1
      return 404,'{}',0  -- retired SHARED fixture only; private rows still exist
    end
    if method=='POST' then
      if limited then limited=false;return 429,'{}',1 end
      if fail==t then return 503,'{}',0 end
      local k=t..':'..p.rowId
      if rows[k]then return 409,'{}',0 end
      p.data['$id']=p.rowId;p.data['$permissions']=p.permissions;rows[k]=p.data
      if lost and t=='book_revisions'then lost=false;error('lost acknowledgement',0)end
      return body(p.data)
    end
    local qs={};for q in path:gmatch('queries%%5B%%5D=([^&]+)')do qs[#qs+1]=unpackq(q)end
    local out=json.array();for k,r in pairs(rows)do if k:match('^'..t..':')then out[#out+1]=r end end
    for _,q in ipairs(qs)do
      if q.method=='equal'then for i=#out,1,-1 do if out[i][q.attribute]~=q.values[1]then table.remove(out,i)end end
      elseif q.method=='orderAsc'then table.sort(out,function(a,b)return a[q.attribute]<b[q.attribute]end)
      elseif q.method=='orderDesc'then table.sort(out,function(a,b)return a[q.attribute]>b[q.attribute]end)end
    end
    for _,q in ipairs(qs)do if q.method=='cursorAfter'then while #out>0 and table.remove(out,1)['$id']~=q.values[1]do end end end
    for _,q in ipairs(qs)do if q.method=='limit'then while #out>q.values[1]do table.remove(out)end end end
    return body({rows=out})
  end
}
local function open(mode,name,config)
  local s=assert(loadfile(arg[1] or share..'/appwrite.lua'))(share)
  local content=s.login(config or 'de-2026',name or 'Fictional','none@example.com','test',mode or 'open')
  return s,json.decode(content)
end
local function fixture(name)
  local es=json.array();for i=1,28 do es[i]={id=tostring(i),amount_minor=tostring(9007199254740993+i),amount='1.125'}end
  return json.encode({{['orion-version']='8'},{organizations={{id='1',name=name}},entries=es,period_locks={{id='1'}},posting_revisions={{id='2'}}}})
end
local a=open('create');local stale=open('create')
assert(not pcall(open));limited=true;a.save(fixture('A'));assert(delays==1)
assert(not pcall(open,'create'));assert(not pcall(open,'open','Wrong'))
assert(not pcall(open,'open','Fictional','ru-2026'))
local b,snap=open();assert(#snap[2].entries==28 and snap[2].entries[28].amount_minor=='9007199254741021')
assert(not pcall(stale.save,fixture('other')))
fail='book_revisions';assert(not pcall(b.save,fixture('B')));local _,unchanged=open();assert(unchanged[2].organizations[1].name=='A')
fail=nil;lost=true;assert(not pcall(b.save,fixture('B')))
assert(not pcall(b.save,fixture('wrong after lost ack')))
b.save(fixture('B'));local _,updated=open();assert(updated[2].organizations[1].name=='B')
local revisions=0;for k in pairs(rows)do if k:match('^book_revisions:')then revisions=revisions+1 end end
assert(revisions==2);a.logout();b.logout();stale.logout()
print('native provider: exact int64, pagination, period/revision rows, rate-limit, stale saves, partial writes and lost acknowledgement passed')

-- Backwards compatibility: run this exact same witness against the previous shipped provider.
-- A template lookup is not part of opening a private revision. A failed example request
-- must not seed an empty book, publish a revision, or shadow an existing customer's name.
for _,profile in ipairs({'ru-2003','de-2003'})do
  local original=open('create','Existing private historical example',profile)
  original.save(fixture('Preserved'))
  local writes,reads=sequence,template_reads
  local success,why=pcall(open,'example','Missing shared sample',profile)
  assert(not success and tostring(why):find('404',1,true) and template_reads==reads+1 and sequence==writes)
  assert(not pcall(open,'open','Missing shared sample',profile))
  local _,restored=open('open','Existing private historical example',profile)
  assert(restored[2].organizations[1].name=='Preserved' and #restored[2].entries==28)
  assert(sequence==writes and template_reads==reads+1)
end
print('Retired template returns 404 before writes; both original private books reopen, unchanged, without any template lookup.')
