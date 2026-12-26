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
local schemas = {
  [2] = J.decode(read(legacy .. '/ledger_appwrite_schema.json')),
  [3] = J.decode(read(legacy .. '/ledger_appwrite_schema_v3.json')),
}
local function format_schema(v, root)
  local model = schemas[v]
  assert(model and root and root['orion-version'] == (v==2 and '8' or '10'),'Unsupported cloud format.')
  for k in pairs(root) do assert(k=='orion-version' or k=='orion-history','Unknown Ledger root attribute.')end
  return model
end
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
local function checksum(model_fields,rows)
  local parts={'ledger-rows-v2;'}
  local function token(v)parts[#parts+1]=#v..':';parts[#parts+1]=v end
  for _,row in ipairs(rows) do
    local fields={};for k in pairs(row)do fields[#fields+1]=k end;table.sort(fields)
    token(tostring(#fields))
    for _,k in ipairs(fields)do
      token(k);local v=row[k];local kind=model_fields[k]
      token(kind=='double' and string.pack('>d',v==0 and 0 or v) or to_text(v,kind))
    end
  end
  return T.sha(table.concat(parts))
end
-- Binary originals have an independent SHA-256 inside the immutable row
-- snapshots. Validate a complete archive before any v3 publish or exposure.
local alphabet='ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/'
local digits={}
for i=1,#alphabet do digits[alphabet:byte(i)]=i-1 end
local function decode_chunk(s)
  assert(type(s)=='string' and #s>0 and #s<=2044 and #s%4==0,'Invalid original chunk size.')
  local bytes={}
  for i=1,#s,4 do
    local a,b,c,d=s:byte(i,i+3)
    a,b=digits[a],digits[b]
    c=c==61 and -1 or digits[c];d=d==61 and -1 or digits[d]
    assert(a and b and c and d and (c>=0 or d<0) and
      ((c>=0 and d>=0) or i+3==#s) and (c>=0 or b%16==0) and
      (d>=0 or c<0 or c%4==0),'Invalid original base64.')
    bytes[#bytes+1]=string.char(a*4+b//16)
    if c>=0 then bytes[#bytes+1]=string.char((b%16)*16+c//4)end
    if d>=0 then bytes[#bytes+1]=string.char((c%4)*64+d)end
  end
  return table.concat(bytes)
end
local function verify_archive(all)
  local function index(rows)
    local result={}
    for _,r in ipairs(rows)do
      assert(math.type(r.id)=='integer' and r.id>0 and not result[r.id],'Invalid original record identity.')
      result[r.id]=r
    end
    return result
  end
  local originals=index(all.issued_originals)
  assert(next(originals),'Empty issued-original generation.')
  local docs,posts=index(all.documents),index(all.posting_revisions)
  local owned,groups={},{}
  for original_id,r in pairs(originals)do
    local doc,rev=docs[r.document_id],posts[r.posting_revision_id]
    assert(doc and doc.posted and doc.exact_money and rev and rev.document_id==doc.id and rev.action=='post' and
       rev.exact_money and rev.lines_captured and r.document_number==doc.number and r.document_date==doc.date and
       r.document_number==rev.number and r.document_date==rev.date and not owned[doc.id],'Invalid issued posting identity.')
    for _,field in ipairs({'doc_type_id','amount_minor','vat_minor','total_minor'})do
      assert(math.type(doc[field])=='integer' and math.type(rev[field])=='integer' and doc[field]==rev[field],
        'Issued posting amounts or document type no longer match their source.')
    end
    assert(doc.doc_type_id>0,'Invalid issued document type.')
    assert(math.type(r.form_id)=='integer' and r.form_id>0 and math.type(r.size)=='integer' and r.size>0 and r.size<=1048576 and
       type(r.sha256)=='string' and #r.sha256==64 and r.sha256:match('^[a-f0-9]+$') and
       type(r.template_sha256)=='string' and #r.template_sha256==64 and r.template_sha256:match('^[a-f0-9]+$') and
       type(r.configuration)=='string' and #r.configuration>0 and type(r.filename)=='string' and #r.filename>0 and
       type(r.issued_utc)=='string' and #r.issued_utc==20,'Invalid original metadata.')
    owned[doc.id]=true;groups[original_id]={}
  end
  for _,c in pairs(index(all.issued_original_chunks))do
    local a=originals[c.original_id]
    assert(a and math.type(c.ordinal)=='integer' and c.ordinal>=0 and c.ordinal*1533<a.size,'Invalid original chunk owner or ordinal.')
    local list=groups[a.id];local n=c.ordinal+1
    assert(not list[n],'Duplicate original chunk.')
    local bytes=decode_chunk(c.data)
    assert(#bytes==math.min(a.size-c.ordinal*1533,1533),'Invalid original chunk length.')
    list[n]=bytes
  end
  for original_id,a in pairs(originals)do
    local list=groups[original_id]
    for n=1,(a.size+1532)//1533 do assert(list[n],'Missing original chunk.')end
    assert(T.sha(table.concat(list))==a.sha256,'Issued original bytes failed their integrity check.')
  end
end
local function normalize(xml)
  local root,raw=T.xmlParse(xml);local version=root['orion-version']=='8' and 2 or root['orion-version']=='10' and 3
  local schema=format_schema(version,root)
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
  if version==3 then verify_archive(all)end
  return root,all,version,schema
end
local function is_archive_table(t) return t=='issued_originals' or t=='issued_original_chunks'end
local function load_rows(t,fields,entry,part)
    assert(entry,'Incomplete manifest.')
    assert(math.type(entry.count)=='integer' and entry.count>=0,'Invalid row count.')
    if entry.parts then
      assert(is_archive_table(t) and not part and not entry.id and #entry.parts>0,'Invalid archive segments.')
      local list={}
      for _,segment in ipairs(entry.parts)do
        assert(segment.count>0 and not segment.parts,'Invalid nested archive segment.')
        local rows=load_rows(t,fields,segment,true)
        for _,r in ipairs(rows)do list[#list+1]=r end
      end
      assert(#list==entry.count and checksum(fields,list)==entry.sha,'Archive segment integrity check failed.')
      return list
    end
    assert(type(entry.id)=='string','Invalid snapshot ID.')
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
    assert(#list==entry.count and checksum(fields,list)==entry.sha,'Snapshot integrity check failed.')
    return list
end
local function load_book()
  revision,manifest=head()
  if not manifest then return T.xmlMake({['orion-version']='8'},{organizations={{id='1',name='My Organization'}}})end
  local schema=format_schema(manifest.v,manifest.root);local all={}
  for t in pairs(manifest.tables)do assert(schema[t],'Unknown cloud table.')end
  for t,fields in pairs(schema) do
    all[t]=load_rows(t,fields,manifest.tables[t])
  end
  if manifest.v==3 then verify_archive(all)end
  for t,list in pairs(all)do
    for _,item in ipairs(list)do for k,v in pairs(item)do item[k]=to_text(v,schema[t][k])end end
  end
  return T.xmlMake(manifest.root,all)
end

-- Original metadata and payload are append-only even at the provider boundary.
-- Existing committed rows are content checked before admitting new snapshots.
local function preserve_originals(model,tables,actual,v)
  local bases={}
  if not actual or actual.v~=3 then return bases end
  assert(v==3,'Issued originals cannot be downgraded.')
  for _,t in ipairs({'issued_originals','issued_original_chunks'})do
    local fields=model[t]
    local prev=assert(actual.tables[t],'Missing issued archive.')
    if checksum(fields,tables[t])~=prev.sha then
      local old=load_rows(t,fields,prev)
      assert(#tables[t]>#old,'Issued originals cannot be changed or deleted.')
      for i,row in ipairs(old)do
        local now=tables[t][i]
        assert(now and checksum(fields,{now})==checksum(fields,{row}),'Issued originals cannot be changed, deleted or reordered.')
      end
      bases[t]=#old
    end
  end
  return bases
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
  local root,tables,v,schema=normalize(xml);local current,actual=head()
  if pending and current==revision+1 and J.encode(actual)==J.encode(pending) then
    assert(J.encode(actual.root)==J.encode(root),'Previous save reached Appwrite; reopen first.')
    assert(actual.v==v,'Previous save reached Appwrite; reopen first.')
    for t,rows in pairs(tables)do assert(checksum(schema[t],rows)==actual.tables[t].sha,'Previous save reached Appwrite; reopen first.')end
    manifest,revision,pending=actual,current,nil
  end
  if current~=revision or (actual and J.encode(actual)~=J.encode(manifest)) then err('Another session saved a newer revision. Reopen the book; nothing was overwritten.')end
  local bases=preserve_originals(schema,tables,manifest,v)
  if v==3 and (not manifest or manifest.v==2) then
    for _,t in ipairs({"issued_originals","issued_original_chunks"})do
      local ready=pcall(find,t,{query("equal","snapshot_id",{T.id()}),query("limit",nil,{1})})
      assert(ready,"Private issued originals are not enabled or currently unavailable. No issue was staged.")
    end
  end
  local nextman={root=root,v=v,tables={}}
  for t,rows in pairs(tables)do
    local sha=checksum(schema[t],rows);local prev=manifest and manifest.tables[t]
    if prev and prev.sha==sha then nextman.tables[t]=prev
    else
      local snapshot=T.id();local start=(bases[t] or 0)+1
      if bases[t] and prev then
        local suffix={};for i=start,#rows do suffix[#suffix+1]=rows[i]end
        local parts=J.array()
        for _,segment in ipairs(prev.parts or {prev})do parts[#parts+1]=segment end
        parts[#parts+1]={id=snapshot,count=#suffix,sha=checksum(schema[t],suffix)}
        nextman.tables[t]={parts=parts,count=#rows,sha=sha}
      else
        nextman.tables[t]={id=snapshot,count=#rows,sha=sha}
      end
      for i=start,#rows do
        local row=rows[i]
        row.snapshot_id=snapshot;row.row_order=i-start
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
function M.owner() return authenticated and account or nil end
function M.logout() if authenticated then authenticated=false;request('DELETE','/account/sessions/current')end end
return M
