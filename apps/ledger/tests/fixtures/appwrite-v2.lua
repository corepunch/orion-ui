-- luacheck: globals transport json
-- Optional cloud-only persistence. The host supplies fixed-origin HTTPS, a RAM-only
-- cookie jar, native XML, secure random IDs, and SHA-256. Never accept a server key.
local share = ...
local legacy=share:gsub("/share$","/tests/fixtures/appwrite-legacy")
local T, J = transport, json
local function read(path)
  local f = assert(io.open(path, 'rb'), 'Packaged Ledger resource missing.')
  local bytes = f:read('*a'); f:close(); return bytes
end
local schema = J.decode(read(legacy .. '/ledger_appwrite_schema.json'))
local M = {}
local account, acl, key, revision, manifest, pending, authenticated, namespace
local function err(s) error(s, 0) end
local function request(method,path,body)
  local encoded=body and J.encode(body) or nil
  local code,raw,retry=T.http(method,path,encoded)
  local deadline=os.time()+145
  while code==429 and path:sub(1,10)=='/tablesdb/' do
    local wait=retry>0 and retry or 61
    if wait>121 or os.time()+wait>=deadline then break end
    T.wait(wait);code,raw,retry=T.http(method,path,encoded)
  end
  if code<200 or code>=300 then
    -- Never echo the user's response body, account email, records, tokens, or request.
    return nil,code
  end
  return #raw>0 and J.decode(raw) or true
end
local function check(method,path,body)
  local obj,code=request(method,path,body)
  if not obj then err('Appwrite returned HTTP '..code..'.') end
  return obj
end
local function id(parts) return T.sha(J.encode(J.array(parts))):sub(1,36) end
local function query(method,field,values)
  return {method=method,attribute=field,values=values and J.array(values) or nil}
end
local function pct(s)return (s:gsub('[^%w%-_%.~]',function(c)return ('%%%02X'):format(c:byte())end))end
local function path(t)return '/tablesdb/ledger/tables/'..t..'/rows' end
local function find(t,queries)
  local params={};for _,v in ipairs(queries)do params[#params+1]='queries%5B%5D='..pct(J.encode(v)) end
  return check('GET',path(t)..'?'..table.concat(params,'&')).rows
end
local function own(r)
  if not r or not r['$permissions'] or #r['$permissions']~=1 or r['$permissions'][1]~=acl then err('Unexpected cloud row permissions.') end
  return r
end
local function head()
  local r=find('book_revisions',{query('equal','book_key',{key}),query('orderDesc','revision'),query('limit',nil,{1})})[1]
  if not r then return 0,nil end
  own(r);if r['$id']~=id({key,r.revision}) or math.type(r.revision)~='integer' or r.revision<1 then err('Invalid revision identity.') end
  return r.revision,J.decode(r.manifest)
end
local function value(raw,kind)
  if kind=='integer' or kind=='int64' then
    if type(raw)=='string' then assert(raw:match('^[+-]?%d+$'),'Invalid integer.')end
    local n=tonumber(raw);assert(math.type(n)=='integer','Integer out of range.');return n
  elseif kind=='double' then local n=tonumber(raw);assert(n and n==n and math.abs(n)~=math.huge,'Invalid double.');return n
  elseif kind=='boolean' then
    if raw==false or raw=='0' or raw=='false' then return false end
    if raw==true or raw=='1' or raw=='true' then return true end
    err('Invalid boolean.')
  end
  assert(type(raw)=='string','Invalid text field.');return raw
end
local function to_text(v,kind)
  if kind=='double' then return ('%.17g'):format(v) end
  if type(v)=='boolean' then return v and '1' or '0' end
  return tostring(v)
end
-- Stable across C/Lua/Python: length-prefixed UTF-8 bytes, binary64 doubles,
-- decimal int64s. JSON reader/writer number prettification does not affect integrity.
local function checksum(t,rows)
  local parts={'ledger-rows-v2;'}
  local function token(v)parts[#parts+1]=#v..':';parts[#parts+1]=v end
  for _,row in ipairs(rows) do
    local fields={};for k in pairs(row)do fields[#fields+1]=k end;table.sort(fields)
    token(tostring(#fields))
    for _,k in ipairs(fields)do
      token(k);local v=row[k];local kind=schema[t][k]
      token(kind=='double' and string.pack('>d',v==0 and 0 or v) or to_text(v,kind))
    end
  end
  return T.sha(table.concat(parts))
end
local function normalize(xml)
  local root,raw=T.xmlParse(xml);assert(root['orion-version']=='8','Unsupported Ledger version.')
  for k in pairs(root)do assert(k=='orion-version' or k=='orion-history','Unknown Ledger root attribute.')end
  local all={};for t in pairs(schema) do all[t]=J.array() end
  for t,rows in pairs(raw)do
    assert(schema[t],'Unknown Ledger table.');local ids={}
    for _,row in ipairs(rows)do
      local item={}
      for k,v in pairs(row)do item[k]=value(v,assert(schema[t][k],'Unknown Ledger field.')) end
      assert(item.id and not ids[item.id],'Invalid or duplicate native ID.');ids[item.id]=true
      all[t][#all[t]+1]=item
    end
  end
  return root,all
end
local function load_book()
  revision,manifest=head()
  if not manifest then return T.xmlMake({['orion-version']='8'},{organizations={{id='1',name='My Organization'}}})end
  assert(manifest.v==2,'Unsupported cloud format.');local all={}
  for t in pairs(manifest.tables)do assert(schema[t],'Unknown cloud table.')end
  for t,fields in pairs(schema) do
    local entry=assert(manifest.tables[t],'Incomplete manifest.')
    assert(math.type(entry.count)=='integer' and entry.count>=0,'Invalid row count.')
    local list,cursor={},nil
    while #list<entry.count do
      local qs={query('equal','snapshot_id',{entry.id}),query('orderAsc','row_order'),query('limit',nil,{24})}
      if cursor then qs[#qs+1]=query('cursorAfter',nil,{cursor})end
      local page=find(t,qs);assert(#page>0,'Incomplete snapshot.')
      for _,r in ipairs(page)do
        own(r);assert(r.snapshot_id==entry.id and r.row_order==#list,'Invalid snapshot ordering.')
        local item={};for k,kind in pairs(fields)do if r[k]~=nil and r[k]~=J.null then item[k]=value(r[k],kind)end end
        list[#list+1]=item;cursor=r['$id']
      end
    end
    assert(#list==entry.count and checksum(t,list)==entry.sha,'Snapshot integrity check failed.')
    for _,item in ipairs(list)do for k,v in pairs(item)do item[k]=to_text(v,fields[k])end end
    all[t]=list
  end
  return T.xmlMake(manifest.root,all)
end
function M.auth(email,password,signup)
  if signup then check('POST','/account',{userId='unique()',email=email,password=password})end
  check('POST','/account/sessions/email',{email=email,password=password});authenticated=true
  account=check('GET','/account')['$id']
  local exec=check('POST','/functions/ledger-namespace/executions',{async=false,method='POST'})
  assert(exec.status=='completed' and exec.responseStatusCode==200,'Private namespace service unavailable.')
  local ns=J.decode(exec.responseBody).namespace
  assert(type(ns)=='string' and #ns==64 and ns:match('^[a-f0-9]+$'),'Invalid private namespace.')
  acl='read("user:'..account..'")';namespace=ns
end
function M.book(config,name,mode)
  assert(namespace and authenticated,"Sign in to open a book.")
  assert(mode=="open" or mode=="create" or mode=="signup" or mode=="example","Unknown cloud book action.")
  if #name<1 or #name>256 or name:find('%c')then err('Enter a nonempty book name without control characters.')end
  key=id({'book-v2',namespace,config,name});pending=nil
  local xml=load_book()
  if mode=='open' then
    if revision==0 then err('No private book with this name and configuration exists. Nothing was created.')end
    return xml
  end
  if revision~=0 then err('That private book already exists. Choose a new name.')end
  if mode~='example' then return xml end
  assert(type(config)=='string' and config:match('^[a-z][a-z]%-[0-9][0-9][0-9][0-9]$'),'Invalid example configuration.')
  local r=check('GET',path('example_templates')..'/'..config)
  assert(#r['$permissions']==1 and r['$permissions'][1]=='read("users")' and r.config==config and
         T.sha(r.source)==r.sha256 and r.source==read(share..'/configurations/'..config..'/demo.xml'),'Example does not match the shipped fixture.')
  return r.source
end
function M.login(config,name,email,password,mode)
  M.auth(email,password,mode=="signup");return M.book(config,name,mode)
end
function M.save(xml)
  local root,tables=normalize(xml);local current,actual=head()
  if pending and current==revision+1 and J.encode(actual)==J.encode(pending) then
    assert(J.encode(actual.root)==J.encode(root),'Previous save reached Appwrite; reopen first.')
    for t,rows in pairs(tables)do assert(checksum(t,rows)==actual.tables[t].sha,'Previous save reached Appwrite; reopen first.')end
    manifest,revision,pending=actual,current,nil
  end
  if current~=revision or (actual and J.encode(actual)~=J.encode(manifest)) then err('Another session saved a newer revision. Reopen the book; nothing was overwritten.')end
  local nextman={root=root,v=2,tables={}}
  for t,rows in pairs(tables)do
    local sha=checksum(t,rows);local prev=manifest and manifest.tables[t]
    if prev and prev.sha==sha then nextman.tables[t]=prev
    else
      local snapshot=T.id();nextman.tables[t]={id=snapshot,count=#rows,sha=sha}
      for i,row in ipairs(rows)do
        row.snapshot_id=snapshot;row.row_order=i-1
        check('POST',path(t),{rowId=T.id(),data=row,permissions=J.array({acl})})
      end
    end
  end
  if manifest and J.encode(manifest)==J.encode(nextman)then return end
  pending=nextman
  local row,code=request('POST',path('book_revisions'),{rowId=id({key,revision+1}),data={book_key=key,revision=revision+1,manifest=J.encode(nextman)},permissions=J.array({acl})})
  if not row then
    if code~=409 then err('Cloud publish failed (HTTP '..code..').')end
    local nr,nm=head()
    if nr~=revision+1 or not nm or J.encode(nm)~=J.encode(pending)then err('Concurrent change; the committed book was not overwritten.')end
  end
  revision,manifest,pending=revision+1,nextman,nil
end
function M.logout() if authenticated then authenticated=false;request('DELETE','/account/sessions/current')end end
return M
