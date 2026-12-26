-- Exercises the shipping Lua provider, with local-only requests and quota/failure injection.
local share='apps/ledger/share';json=dofile('share/lua/orion/json.lua')
local rows,fail,lost,limited,delays={},nil,false,false,0
local missing_archive = false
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
    if missing_archive and (t=="issued_originals" or t=="issued_original_chunks") then return 404,"{}",0 end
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

-- v3 is activated only by an original with a payload. The frozen v2 reader
-- below is the actual released 371a536f provider, not an approximation.
local function table_count(t)
  local n=0;for _ in pairs(t)do n=n+1 end;return n
end
local version2=assert(loadfile("apps/ledger/tests/fixtures/appwrite-v2.lua"))(share)
version2.login("de-2026","Original archive","old@example.com","test","create")
version2.save(fixture("Before issue"))
local candidate=open("open","Original archive")
local headcount=table_count(rows)
candidate.save(fixture("Before issue"))
assert(table_count(rows)==headcount,"ordinary v2 save must still be a no-op")
local function issued(org,part,append)
  local snapshot=json.decode(fixture(org));snapshot[1]["orion-version"]="10";snapshot[1]["orion-history"]="8,9,10"
  snapshot[2].documents={{id="17",number="QA-17",date="2026-03-10",posted="1",exact_money="1",doc_type_id="1",amount_minor="400",vat_minor="76",total_minor="476"}}
  snapshot[2].posting_revisions={{id="2",document_id="17",number="QA-17",date="2026-03-10",action="post",exact_money="1",lines_captured="1",doc_type_id="1",amount_minor="400",vat_minor="76",total_minor="476"}}
  snapshot[2].issued_originals={{id="1",document_id="17",posting_revision_id="2",form_id="9",size="4",
    sha256=hex(part and "WXYZ" or "ABCD"),template_sha256=hex("template"),configuration="de-2026",
    filename="QA-17.html",document_number="QA-17",document_date="2026-03-10",issued_utc="2026-03-10T12:00:00Z"}}
  snapshot[2].issued_original_chunks={{id="1",original_id="1",ordinal="0",data=part or "QUJDRA=="}}
  if append then
    snapshot[2].documents[2]={id="18",number="QA-18",date="2026-03-11",posted="1",exact_money="1",doc_type_id="1",amount_minor="400",vat_minor="76",total_minor="476"}
    snapshot[2].posting_revisions[2]={id="3",document_id="18",number="QA-18",date="2026-03-11",action="post",exact_money="1",lines_captured="1",doc_type_id="1",amount_minor="400",vat_minor="76",total_minor="476"}
    snapshot[2].issued_originals[2]={id="2",document_id="18",posting_revision_id="3",form_id="9",size="4",sha256=hex("EFGH"),
      template_sha256=hex("template"),configuration="de-2026",filename="QA-18.html",document_number="QA-18",document_date="2026-03-11",issued_utc="2026-03-11T12:00:00Z"}
    snapshot[2].issued_original_chunks[2]={id="2",original_id="2",ordinal="0",data="RUZHSA=="}
  end
  return json.encode(snapshot)
end
missing_archive=true;assert(not pcall(candidate.save,issued("Before issue")))
assert(table_count(rows)==headcount,"unprovisioned archive must fail before staging")
missing_archive=false
fail="issued_original_chunks";assert(not pcall(candidate.save,issued("Before issue")))
fail=nil
local _,still_v2=open("open","Original archive")
assert(still_v2[1]["orion-version"]=="8","partial v3 stages remain unreachable")
candidate.save(issued("Before issue"))
local v3,new=open("open","Original archive")
assert(new[1]["orion-version"]=="10" and new[2].issued_original_chunks[1].data=="QUJDRA==")
local count=table_count(rows)
assert(not pcall(version2.save,fixture("Old stale save")) and table_count(rows)==count)
local old_reopen=assert(loadfile("apps/ledger/tests/fixtures/appwrite-v2.lua"))(share)
assert(not pcall(old_reopen.login,"de-2026","Original archive","old@example.com","test","open"))
assert(table_count(rows)==count,"legacy v2 reopen rejects new manifest without writing")
assert(not pcall(v3.save,issued("Changed","V1hZWg==")) and table_count(rows)==count)
assert(not pcall(v3.save,fixture("Downgrade")) and table_count(rows)==count)
local altered_source=json.decode(issued("Changed"));altered_source[2].documents[1].amount_minor="401"
assert(not pcall(v3.save,json.encode(altered_source)) and table_count(rows)==count,"matching exact posting amounts are required before staging")
altered_source=json.decode(issued("Changed"));altered_source[2].posting_revisions[1].doc_type_id="2"
assert(not pcall(v3.save,json.encode(altered_source)) and table_count(rows)==count,"matching original document type is required")
v3.save(issued("Changed"))
local _,after=open("open","Original archive")
assert(after[2].organizations[1].name=="Changed" and after[2].issued_original_chunks[1].data=="QUJDRA==")
print("Issued-original generation: missing table preflight, failed-stage recovery, v2 writer/reader refusal, immutable bytes and ordinary v3 edits passed.")
local function archived_rows()
  local n=0;for k in pairs(rows)do if k:match("^issued_original")then n=n+1 end end;return n
end
local before=archived_rows();v3.save(issued("Changed",nil,true));assert(archived_rows()==before+2,"new issue must append one header and one payload chunk without recreating prior bytes")
local final,contents=open("open","Original archive")
assert(#contents[2].issued_originals==2 and #contents[2].issued_original_chunks==2 and contents[2].issued_original_chunks[1].data=="QUJDRA==" and contents[2].issued_original_chunks[2].data=="RUZHSA==")
assert(not pcall(final.save,issued("Changed")),"cannot remove a previously published segment")
print("Additional archive issuance appends only new immutable segments; both originals reopen.")

local losing=open("create","Lost first issue")
losing.save(fixture("Synthetic lost issue"))
lost=true
assert(not pcall(losing.save,issued("Synthetic lost issue")))
local _,restored=open("open","Lost first issue")
assert(restored[1]["orion-version"]=="10" and restored[2].issued_original_chunks[1].data=="QUJDRA==")
local saved_count=table_count(rows)
assert(not pcall(losing.save,issued("Synthetic changed issue","V1hZWg==")))
assert(table_count(rows)==saved_count)
losing.save(issued("Synthetic lost issue"))
assert(table_count(rows)==saved_count,"identical retry after a lost v3 acknowledgement must not stage again")
-- Corrupted ACL on a committed row is not silently accepted.
local revision
for k,row in pairs(rows)do
  if k:match("^book_revisions:") and row.revision==2 and json.decode(row.manifest).v==3 then
    -- Match the lost-ack book by its unique organization snapshot.
    local m=json.decode(row.manifest);local id=m.tables.organizations.id
    for rk,r in pairs(rows)do
      if rk:match("^organizations:") and r.snapshot_id==id and r.name=="Synthetic lost issue" then revision=row;break end
    end
  end
end
assert(revision)
local manifest=json.decode(revision.manifest)
local target
for k,row in pairs(rows)do
  if k:match("^issued_original_chunks:") and row.snapshot_id==manifest.tables.issued_original_chunks.id then target=row;break end
end
assert(target)
local acl=target["$permissions"];target["$permissions"]=json.array({acl[1],'update("user:synthetic")'})
assert(not pcall(open,"open","Lost first issue"));target["$permissions"]=acl
assert(table_count(rows)==saved_count)
print("Lost acknowledgement on first v3 commit recovers exactly once; unexpected archive row ACL is rejected.")

-- Forward compatibility witness only; no v4 deployment or native client change.
-- Both real current and frozen v2 Lua providers see an unknown-version head.
local legacy_current=open("create","Future segmented protocol")
legacy_current.save(fixture("V2 predecessor"))
local legacy_frozen=assert(loadfile("apps/ledger/tests/fixtures/appwrite-v2.lua"))(share)
legacy_frozen.login("de-2026","Future segmented protocol","old@example.com","test","open")
local bookkey
for k,row in pairs(rows) do
  if k:match("^book_revisions:") and row.revision==1 then
    local m=json.decode(row.manifest)
    if m.tables.organizations then
      for rk,r in pairs(rows)do
        if rk:match("^organizations:") and r.snapshot_id==m.tables.organizations.id and r.name=="V2 predecessor" then bookkey=row.book_key;break end
      end
    end
  end
end
assert(bookkey)
local rid=hex(json.encode(json.array({bookkey,2}))):sub(1,36)
rows["book_revisions:"..rid]={['$id']=rid,['$permissions']=json.array({'read("user:synthetic")'}),
  book_key=bookkey,revision=2,manifest=json.encode({v=4,root={["orion-version"]="8"},tables={}})}
local v4_count=table_count(rows)
assert(not pcall(open,"open","Future segmented protocol"))
local reopen_frozen=assert(loadfile("apps/ledger/tests/fixtures/appwrite-v2.lua"))(share)
assert(not pcall(reopen_frozen.login,"de-2026","Future segmented protocol","old@example.com","test","open"))
assert(not pcall(legacy_current.save,fixture("Stale V3 writer")))
assert(not pcall(legacy_frozen.save,fixture("Stale V2 writer")))
assert(table_count(rows)==v4_count,"unknown-version head must not be overwritten")
print("Current and frozen native Lua readers and stale writers reject simulated v4 head without writing.")
