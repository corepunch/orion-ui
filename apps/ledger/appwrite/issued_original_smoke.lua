-- Test-only real HTTPS bridge: the shipping providers do the actual manifest,
-- namespace, checksum and revision decisions. The bridge points every database
-- request strictly at one disposable DB; the runtime itself stays fixed-origin.
local root=assert(arg[1]);local J=dofile(root..'/share/lua/orion/json.lua')
local function rpc(kind,...)
  io.write(J.encode(J.array({kind,...})),"\n");io.flush()
  local reply=J.decode(assert(io.read("*l"),"QA bridge closed"))
  if not reply[1]then error(reply[2],0)end
  return reply[2]
end
local function hex(s)return(s:gsub(".",function(c)return("%02x"):format(c:byte())end))end
local share=root..'/apps/ledger/share'
local function client(old,name,mode)
  local token=rpc("new",name)
  local transport={
    http=function(method,path,payload)
      local r=rpc("http",token,method,path,payload or "")
      return r[1],r[2],r[3]
    end,
    sha=function(s)return rpc("sha",hex(s))end,
    id=function()return rpc("random")end,
    wait=function(second)rpc("wait",second)end,
    xmlParse=function(text)local d=J.decode(text);return d[1],d[2]end,
    xmlMake=function(meta,rows)return J.encode(J.array({meta,rows}))end,
  }
  local globals=setmetatable({transport=transport,json=J},{__index=_G})
  local module=assert(loadfile(old and root.."/apps/ledger/tests/fixtures/appwrite-v2.lua" or root.."/apps/ledger/tests/fixtures/appwrite-legacy/appwrite.lua","t",globals))(share)
  local content=module.login("de-2026","Original QA","synthetic@example.com","synthetic",mode or "open")
  return module,J.decode(content)
end
local function fixture(org,n)
  local doc,rev,originals,chunks=J.array(),J.array(),J.array(),J.array()
  for i=1,math.max(1,n) do
    local day="2026-03-"..(10+i);local number="QA-"..i
    doc[i]={id=tostring(i),number=number,date=day,posted="1",exact_money="1",doc_type_id="1",amount_minor="400",vat_minor="76",total_minor="476"}
    rev[i]={id=tostring(i),document_id=tostring(i),number=number,date=day,action="post",exact_money="1",lines_captured="1",doc_type_id="1",amount_minor="400",vat_minor="76",total_minor="476"}
    local value=i==1 and"ABCD"or"EFGH"
    originals[i]={id=tostring(i),document_id=tostring(i),posting_revision_id=tostring(i),form_id="9",size="4",sha256=rpc("sha",hex(value)),
      template_sha256=rpc("sha",hex("synthetic template")),configuration="de-2026",filename=number..".xml",document_number=number,document_date=day,issued_utc=day.."T12:00:00Z"}
    chunks[i]={id=tostring(i),original_id=tostring(i),ordinal="0",data=i==1 and"QUJDRA=="or"RUZHSA=="}
  end
  local tables={organizations=J.array({{id="1",name=org}}),documents=doc,posting_revisions=rev}
  local meta={["orion-version"]=n>0 and"10"or"8"}
  if n>0 then meta["orion-history"]="8,9";tables.issued_originals=originals;tables.issued_original_chunks=chunks end
  return J.encode(J.array({meta,tables}))
end
local old=client(true,"owner","create")
old.save(fixture("Synthetic organization",0))
local fresh,loaded=client(false,"owner","open")
assert(loaded[1]["orion-version"]=="8")
local before=rpc("revisions")
fresh.save(fixture("Synthetic organization",0))
assert(rpc("revisions")==before,"ordinary v2 must not republish")
assert(not pcall(fresh.save,fixture("Synthetic organization",1)),"missing archive tables must refuse first issue")
assert(rpc("revisions")==before,"no committed v3 revision while schema absent")
rpc("provision_archive")
fresh.save(fixture("Synthetic organization",1))
local v3,c=client(false,"owner","open")
assert(c[1]["orion-version"]=="10" and c[2].issued_original_chunks[1].data=="QUJDRA==")
local count=rpc("revisions")
assert(not pcall(old.save,fixture("Stale",0)),"stale released v2 writer accepted")
assert(not pcall(client,true,"owner","open"),"released v2 reader accepted v3")
assert(not pcall(client,false,"unrelated","open"),"unrelated user read owner's book")
assert(rpc("revisions")==count)
rpc("acl_proof")
local archive_count=rpc("archive_rows")
v3.save(fixture("Synthetic organization",2))
assert(rpc("archive_rows")==archive_count+2,"another issue duplicated old original bytes")
local final,d=client(false,"owner","open")
assert(d[2].issued_original_chunks[1].data=="QUJDRA==" and d[2].issued_original_chunks[2].data=="RUZHSA==")
local bad=J.decode(fixture("Master edit",2));bad[2].issued_original_chunks[1].data="V1hZWg==";bad[2].issued_originals[1].sha256=rpc("sha",hex("WXYZ"))
assert(not pcall(final.save,J.encode(bad)),"valid altered original unexpectedly overwritten")
assert(not pcall(final.save,fixture("Master edit",0)),"v3 downgraded")
local after=rpc("archive_rows");final.save(fixture("Master edit",2));assert(rpc("archive_rows")==after)
rpc("reference_recovery")
rpc("complete")
