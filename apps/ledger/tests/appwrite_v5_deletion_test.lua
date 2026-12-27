-- Run with a temporary share fixture containing normalized client/schema and an enabled v5 config.
local share,root=...
json=assert(loadfile(root.."/share/lua/orion/json.lua"))()
local binding=string.rep("a",64)
local receipt=string.rep("b",36)
local account={["$id"]="synthetic-account",email="synthetic@example.invalid"}
local pending,behavior=false,nil
local writes,logouts,login_count=0,0,0

local function response(result,status)
  return 201,json.encode({status="completed",responseStatusCode=status,
    responseBody=json.encode({result=result})})
end
transport={
  http=function(method,path,payload)
    if path=="/account/sessions/email" then
      local credentials=json.decode(payload)
      assert(credentials.email==account.email)
      login_count=login_count+1
      if credentials.password=="invalid" then return 401,"" end
      assert(credentials.password=="synthetic-password")
      return 201,"{}"
    end
    if path=="/account" then return 200,json.encode(account) end
    if path=="/account/sessions/current" then
      assert(method=="DELETE")
      logouts=logouts+1
      return 204,""
    end
    assert(path=="/functions/ledger-v5/executions" and method=="POST")
    local request=json.decode(payload)
    assert(request.async==false and request.method=="POST")
    local command=json.decode(request.body)
    if command.o=="account_deletion_preview" then
      if pending then return response({state="pending_review",request_id=receipt,policy_version="synthetic-r1"},200) end
      return response({state="confirmation_required",account_binding=binding,policy_version="synthetic-r1"},200)
    end
    assert(command.o=="request_account_deletion" and command.confirmed==true
      and command.policy_version=="synthetic-r1" and command.account_binding==binding)
    writes=writes+1
    if behavior=="denied" then return response({},403) end
    if behavior=="unresolved" then return response({},503) end
    pending=true
    if behavior=="lost" then error("Lost acknowledgement") end
    return response({state="pending_review",request_id=receipt,policy_version="synthetic-r1"},202)
  end,
  sha=function()return string.rep("0",64)end,
}
local function load(policy)
  local file=assert(io.open(share.."/appwrite-v5.json","wb"))
  file:write(json.encode({enabled=true,project_id="synthetic-project",function_id="ledger-v5",deletion_policy=policy}))
  file:close()
  return assert(loadfile(root.."/apps/ledger/share/appwrite_v5.lua"))(share)
end
for _,policy in ipairs({"", "wrong policy", string.rep("x",65), true}) do
  local disabled=load(policy)
  disabled.auth(account.email,"synthetic-password")
  assert(not disabled.accountDeletionAvailable())
  assert(disabled.accountDeletionPreview()=="refused")
end
local app=load("synthetic-r1")
assert(not app.accountDeletionAvailable())
app.auth(account.email,"synthetic-password")
assert(app.accountDeletionAvailable())
assert(app.accountDeletionPreview(true)=="ready")
assert(app.requestAccountDeletion("synthetic-password")=="refused")
local state,detail=app.accountDeletionPreview()
assert(state=="ready" and detail=="synthetic-r1")
assert(app.requestAccountDeletion("invalid")=="reauth_failed" and writes==0)
behavior="denied"
assert(app.requestAccountDeletion("synthetic-password")=="refused" and writes==1)
behavior="unresolved"
assert(app.requestAccountDeletion("synthetic-password")=="unconfirmed" and writes==2)
behavior="lost"
state,detail=app.requestAccountDeletion("synthetic-password")
assert(state=="pending" and detail==receipt and writes==3)
state,detail=app.accountDeletionPreview(true)
assert(state=="pending" and detail==receipt)
assert(app.requestAccountDeletion("synthetic-password")=="refused" and writes==3)
app.logout()
assert(not app.accountDeletionAvailable() and logouts==5 and login_count==9)
local second=load("synthetic-r1")
pending=false
second.auth(account.email,"synthetic-password")
assert(second.accountDeletionPreview()=="ready")
behavior="direct"
state,detail=second.requestAccountDeletion("synthetic-password")
assert(state=="pending" and detail==receipt and writes==4)
print("Deletion adapter: capability, recent authentication, rejection, ambiguous response and pending receipt.")
