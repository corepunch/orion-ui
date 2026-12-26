-- luacheck: globals json transport
-- HTTP-only fake; the test's C host supplies the shipping native XML, SHA and
-- random-ID functions. No JSON/XML conversion stub and no real endpoint.
local J,T=json,transport
local share='apps/ledger/share'
local rows={}
local calls={gets=0,posts=0,table_posts={},body_bytes=0}
local fault,live,stale
local function body(v)return 200,J.encode(v),0 end
local function unquote(s)return (s:gsub('%%(%x%x)',function(x)return string.char(tonumber(x,16))end))end
local function reset() calls={gets=0,posts=0,table_posts={},body_bytes=0} end
local function count(t)local n=0;for _ in pairs(t)do n=n+1 end;return n end
local function revision_count()
  local n=0;for k in pairs(rows) do if k:match('^book_revisions:')then n=n+1 end end;return n
end
T.http=function(method,path,payload)
  local p=payload and J.decode(payload) or {}
  if path=='/functions/ledger-namespace/executions' then
    return body({status='completed',responseStatusCode=200,responseBody=J.encode({namespace=('a'):rep(64)})})
  end
  if path=='/account' then return body({['$id']='synthetic-romashka-owner'}) end
  if path:find('^/account/sessions/')then return body({})end
  local t=assert(path:match('tables/([%w_]+)/rows'),path)
  if method=='POST' then
    calls.posts=calls.posts+1;calls.table_posts[t]=(calls.table_posts[t] or 0)+1;calls.body_bytes=calls.body_bytes+#(payload or "")
    if fault=='publish-failure' and t=='book_revisions' then return 503,'{}',0 end
    assert(p.data and p.rowId and #p.permissions==1 and p.permissions[1]=='read("user:synthetic-romashka-owner")')
    local k=t..':'..p.rowId
    if rows[k]then return 409,'{}',0 end
    p.data['$id']=p.rowId;p.data['$permissions']=p.permissions;rows[k]=p.data
    if fault=='lost-publish' and t=='book_revisions'then fault=nil;error('mock lost commit acknowledgement',0)end
    return body(p.data)
  end
  assert(method=='GET');calls.gets=calls.gets+1
  local qs={};for q in path:gmatch('queries%%5B%%5D=([^&]+)')do qs[#qs+1]=J.decode(unquote(q))end
  local out=J.array();for k,r in pairs(rows)do if k:match('^'..t..':')then out[#out+1]=r end end
  for _,q in ipairs(qs)do
    if q.method=='equal'then for i=#out,1,-1 do if out[i][q.attribute]~=q.values[1]then table.remove(out,i)end end
    elseif q.method=='orderAsc'then table.sort(out,function(a,b)return a[q.attribute]<b[q.attribute]end)
    elseif q.method=='orderDesc'then table.sort(out,function(a,b)return a[q.attribute]>b[q.attribute]end)end
  end
  for _,q in ipairs(qs)do if q.method=='cursorAfter'then while #out>0 and table.remove(out,1)['$id']~=q.values[1]do end end end
  for _,q in ipairs(qs)do if q.method=='limit'then while #out>q.values[1]do table.remove(out)end end end
  return body({rows=out})
end
T.wait=function()error('unexpected quota wait in offline fixture',0)end
local function open(mode)
  local s=assert(loadfile(share:gsub('/share$','/tests/fixtures/appwrite-legacy')..'/appwrite.lua'))(share)
  local xml=s.login('ru-2026','Romashka native fixture','none@example.com','test',mode or 'open')
  return s,xml
end
function rom_mock_start()live=open('create');reset()end
function rom_mock_save(xml)live.save(xml)end
function rom_mock_reset()reset()end
function rom_mock_fault(mode)fault=mode end
function rom_mock_revisions()return revision_count()end
function rom_mock_posts()return calls.posts end
function rom_mock_summary(label)
  print(('%s: GET=%d POST=%d JSON_body_bytes=%d physical_rows=%d revisions=%d'):format(label,calls.gets,calls.posts,calls.body_bytes,count(rows),revision_count()))
end
function rom_mock_open()
  local s,xml=open();s.logout();return xml
end
function rom_mock_capture_stale()stale=open()end
function rom_mock_stale(xml)
  local previous=revision_count();local posts=calls.posts
  local ok=pcall(stale.save,xml)
  assert(not ok and calls.posts==posts and revision_count()==previous,'stale writer must not stage or publish')
  stale.logout()
end
rom_mock_compare,rom_mock_digest=assert(loadfile('apps/ledger/tests/appwrite_romashka_snapshot.lua'))()(share,T,J,rom_mock_open)
return true
