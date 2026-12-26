-- Real shipping v2 provider with isolated in-memory HTTP transport. This is a
-- request-amplification census, not a cloud connectivity or accounting test.
local share='apps/ledger/share';json=dofile('share/lua/orion/json.lua')
local rows, snapshots, revisions, sequence={},{},{},0
local xml_snapshots,xml_sequence={},0
local function xml_token(meta,all)
 xml_sequence=xml_sequence+1;local token=tostring(xml_sequence)
 xml_snapshots[token]={meta,all};return token
end
local calls, GET, POST=0,0,0
local function reset() calls,GET,POST=0,0,0 end
local function digest(s)
  -- deterministic mock only; production uses SHA-256
  local n=42;for i=1,#s do n=((n*33)~s:byte(i))&0xffffffff end
  return ('%08x'):format(n):rep(8)
end
local function reply(v)return 200,json.encode(v),0 end
local function decode(q)return json.decode((q:gsub('%%(%x%x)',function(x)return string.char(tonumber(x,16))end)))end
transport={
 sha=digest,id=function() sequence=sequence+1;return ('%032x'):format(sequence)end,
 wait=function()error('unexpected quota')end,
 xmlParse=function(s)local j=assert(xml_snapshots[s]);return j[1],j[2]end,
 xmlMake=xml_token,
 http=function(method,path,payload)
  calls=calls+1
  if method=='GET' then GET=GET+1 elseif method=='POST' then POST=POST+1 end
  if path=='/functions/ledger-namespace/executions' then return reply({status='completed',responseStatusCode=200,responseBody=json.encode({namespace=('a'):rep(64)})}) end
  if path=='/account' then return reply({['$id']='synthetic'})end
  if path:find('^/account/sessions/')then return reply({})end
  local t=assert(path:match('tables/([%w_]+)/rows'))
  if method=='POST' then
    local p=json.decode(payload)
    local k=t..':'..p.rowId
    if rows[k] then return 409,'{}',0 end
    local r=p.data;r['$id']=p.rowId;r['$permissions']=p.permissions;rows[k]=r
    if t=='book_revisions' then
      local a=revisions[r.book_key] or {};a[#a+1]=r;revisions[r.book_key]=a
    else
      local sk=t..':'..r.snapshot_id;local a=snapshots[sk] or {}
      assert(r.row_order==#a);a[#a+1]=r;snapshots[sk]=a
    end
    return reply(r)
  end
  local equal,limit,cursor
  for q in path:gmatch('queries%%5B%%5D=([^&]+)') do
    local v=decode(q)
    if v.method=='equal' then equal=v.values[1]
    elseif v.method=='limit' then limit=v.values[1]
    elseif v.method=='cursorAfter' then cursor=v.values[1]end
  end
  local result=json.array()
  if t=='book_revisions' then
    local a=revisions[equal] or {};if #a>0 then result[1]=a[#a]end
  else
    local a=snapshots[t..':'..equal] or {};local start=1
    if cursor then start=assert(rows[t..':'..cursor]).row_order+2 end
    for i=start,math.min(#a,start+limit-1)do result[#result+1]=a[i]end
  end
  return reply({rows=result})
 end
}
local function open(mode)
 local s=assert(loadfile(share..'/appwrite.lua'))(share)
 local x=s.login('de-2026','isolated census','none@example.invalid','synthetic',mode)
 return s,assert(xml_snapshots[x])
end
local n=tonumber(arg[1] or '10000')
assert(math.type(n)=='integer' and n>0)
local b={organizations={{id='1',name='Synthetic'}},documents={},doc_lines={},entries={},posting_revisions={},revision_lines={}}
local function append(i)
 local id=tostring(i)
 b.documents[i]={id=id,number='INV-'..id,date='2026-01-01',exact_money='1',posted='1',amount_minor='10000',vat_minor='2000',total_minor='12000'}
 b.doc_lines[i]={id=id,document_id=id,amount_minor='10000',vat_minor='2000',total_minor='12000'}
 for j=1,2 do local k=(i-1)*2+j;b.entries[k]={id=tostring(k),document_id=id,exact_money='1',amount_minor=j==1 and '10000' or '2000'}end
 b.posting_revisions[i]={id=id,document_id=id,action='post',exact_money='1',amount_minor='10000',vat_minor='2000',total_minor='12000'}
 b.revision_lines[i]={id=id,revision_id=id,source_line_id=id,amount_minor='10000',vat_minor='2000',total_minor='12000'}
end
local function xml()return xml_token({['orion-version']='8'},b)end
for i=1,n do append(i)end
local s=open('create');reset();s.save(xml())
print(('Initial %d invoices: GET=%d POST=%d total=%d'):format(n,GET,POST,calls))
assert(POST==6*n+2 and GET==1)
reset();local reopened,x=open('open')
print(('Reopen %d invoices (includes authentication): GET=%d POST=%d total=%d'):format(n,GET,POST,calls))
assert(#x[2].documents==n and #x[2].entries==2*n and x[2].documents[n].total_minor=='12000')
reset();reopened.save(xml());assert(GET==1 and POST==0)
print('Unchanged save: GET=1 POST=0')
append(n+1);reset();reopened.save(xml())
print(('Append just one invoice: GET=%d POST=%d total=%d'):format(GET,POST,calls))
assert(POST==6*(n+1)+1 and GET==1)
reset();local _,after=open('open')
assert(#after[2].documents==n+1 and #after[2].entries==2*(n+1))
print('Reopen after append preserves exact row counts/amounts. Mock only.')
