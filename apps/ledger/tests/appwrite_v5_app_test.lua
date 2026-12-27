-- luacheck: globals transport json
-- Portable native app module contract test through the actual Function mock.
-- XML and secure random are injected only at this test seam; native C witness
-- separately exercises real aw_parse_xml/aw_make_xml/aw_sha/provider persistence.
local share,disabled,root=arg[1],arg[2],arg[3]
json=assert(loadfile(root.."/share/lua/orion/json.lua"))()
local J=json
local calls,serial=0,0
local function bridge(req)
  io.write(J.encode(req),"\n");io.flush()
  local line=assert(io.read("*l"),"Mock Function bridge ended.")
  return J.decode(line)
end
transport={
  http=function(method,path,body)
    calls=calls+1
    local response=bridge({method=method,path=path,body=body})
    if response.drop then error("Dropped response.",0)end
    return response.code,response.raw,0
  end,
  sha=function(bytes)return bridge({sha=bytes}).digest end,
  id=function()serial=serial+1;return "synthetic-token-"..serial end,
  xmlParse=function(text)local x=J.decode(text);return x.root,x.tables end,
  xmlMake=function(meta,rows)return J.encode({root=meta,tables=rows})end,
}
local function load(dir,inspect)
  return assert(loadfile(root.."/apps/ledger/share/appwrite_v5.lua"))(dir,inspect)
end
assert(not pcall(load,disabled) and calls==0,"Disabled module made a request.")
local accounts,signup,demo=load(share,true)
assert(accounts and signup and not demo and calls==0,"Private examples must not enable public demos.")
local function preview(config)
  local f=assert(io.open(disabled.."/appwrite-v5.json","wb"))
  f:write(config);f:close()
  return load(disabled,true)
end
local settings={project_id="fixture-project",enabled=false,public_demo=true,function_id="ledger-v5",demo_function_id="ledger-demo",reviewed_example="ru-2026"}
local name
for _,invalid in ipairs({false,"","  ","bad\nname",string.rep("x",160)}) do
  settings.reviewed_example_name=invalid
  accounts,signup,demo,name=preview(J.encode(settings))
  assert(not accounts and not signup and not demo and not name and calls==0)
end
settings.reviewed_example_name='ООО "Ромашка"'
accounts,signup,demo,name=preview(J.encode(settings))
assert(not accounts and not signup and demo=="ru-2026" and name==settings.reviewed_example_name and calls==0)
settings.reviewed_example="nz-2026"
accounts,signup,demo,name=preview(J.encode(settings))
assert(not accounts and not signup and not demo and not name and calls==0)
settings.reviewed_example,settings.reviewed_example_name="de-2026","Musterfirma GmbH (DEMO)"
accounts,signup,demo,name=preview(J.encode(settings))
assert(not accounts and not signup and demo=="de-2026" and name==settings.reviewed_example_name and calls==0)
for _,invalid in ipairs({false,"","-prefix","bad\r\nInjected: true","a\0b",string.rep("x",37)}) do
  settings.project_id=invalid
  assert(not pcall(preview,J.encode(settings)) and calls==0)
end
settings.project_id="fixture-project"
settings.public_demo=false
settings.enabled=true
settings.signup=false
accounts,signup=preview(J.encode(settings))
assert(accounts and not signup)
settings.enabled=false
settings.signup=true
accounts,signup=preview(J.encode(settings))
assert(not accounts and signup)
settings.signup=false
settings.public_demo=true
assert(not pcall(preview,J.encode(settings)..string.rep(" ",1024)))
settings.demo_function_id=settings.function_id
assert(not pcall(preview,J.encode(settings)) and calls==0,"A shared endpoint must never enable a demo.")
local M=load(share);M.auth("example@example.invalid","test-only",true)
assert(M.owner()=="synthetic-a")
assert(M.exampleAvailable("ru-2026") and not M.exampleAvailable("de-2026"))
if arg[4]=="demo" then
  local initial=M.book("ru-2026","","demo")
  assert(M.demoActive())
  local x=J.decode(initial)
  x.tables.counterparties[1].name="Edited private demo supplier"
  bridge({drop="save"})
  assert(not pcall(M.save,J.encode(x)),"Expected ambiguous demo save response.")
  assert(M.save(J.encode(x))==2,"Exact demo save retry failed.")
  local prior=calls;assert(M.save(J.encode(x))==2 and calls==prior)
  local reopened=J.decode(M.book("ru-2026","","demo"))
  assert(reopened.tables.counterparties[1].name=="Edited private demo supplier")
  assert(M.demoActive())
  assert(not pcall(M.book,"ru-2026","Arbitrary book","open"))
  M.logout();assert(M.owner()==nil and not M.demoActive())
  io.write(J.encode({done=true}),"\n");io.flush()
  return
end
for _,profile in ipairs({"de-2026","gb-2026","ie-2026","mt-2026"})do
  local initial=M.book(profile,"Shared name","create")
  assert(M.save(initial)==1)
  local reopened=M.book(profile,"Shared name","open")
  assert(reopened==initial)
  assert(not pcall(M.book,profile,"Shared name","create"))
end
local permitted,why=pcall(M.book,"nz-2026","Unapproved offshore","create")
assert(not permitted and tostring(why):find("Inland Revenue authorization",1,true))
assert(not pcall(M.book,"nz-2026","Unapproved offshore","open"))
assert(not pcall(M.book,"de-2026","Wrong profile","example"))
assert(not pcall(M.book,"de-2026","Missing book","open"))
local initial=M.book("ru-2026","Romashka","example")
local x=J.decode(initial);local original=x.tables.counterparties[1].name
assert(original and original~="Reviewed supplier change")
x.tables.counterparties[1].name="Reviewed supplier change"
bridge({drop="save"})
assert(not pcall(M.save,J.encode(x)),"Expected ambiguous execution response.")
local changed=J.decode(J.encode(x));changed.tables.counterparties[1].name="A different unresolved value"
assert(not pcall(M.save,J.encode(changed)),"Different write reused pending token.")
assert(M.save(J.encode(x))==2,"Exact retry failed.")
local prior=calls;assert(M.save(J.encode(x))==2 and calls==prior,"No-op reached provider.")
assert(J.decode(M.book("ru-2026","Romashka","open")).tables.counterparties[1].name=="Reviewed supplier change")
M.logout();assert(M.owner()==nil)
assert(not pcall(M.book,"ru-2026","Romashka","open"))
io.write(J.encode({done=true}),"\n");io.flush()
