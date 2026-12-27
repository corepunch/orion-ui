-- luacheck: globals transport json
-- Ledger's only active cloud provider. Authenticated Function execution, never
-- privileged tables or an old snapshot backend. Local mode never loads this.
local share,inspect = ...
local T,J = transport,json
local function read(path)
  local f=assert(io.open(path,"rb"),"Packaged cloud configuration is missing.")
  local bytes=f:read(1025);f:close()
  assert(bytes and #bytes<=1024,"Invalid cloud service configuration.")
  return bytes
end
local config=J.decode(read(share.."/appwrite-v5.json"))
local login,signup=config.enabled==true,config.signup==true
assert(login or signup or config.public_demo==true,"Cloud books are not enabled in this build. Please try again when cloud service is available.")
local function valid_id(id)
  return type(id)=="string" and #id<=36 and id:match("^[A-Za-z0-9][A-Za-z0-9._%-]*$")
end
assert(valid_id(config.project_id) and valid_id(config.function_id),"Invalid cloud service configuration.")
local endpoint="/functions/"..config.function_id.."/executions"
local demo_endpoint
if config.public_demo==true then
  assert(valid_id(config.demo_function_id) and config.demo_function_id~=config.function_id,
         "Invalid public demo service configuration.")
  demo_endpoint="/functions/"..config.demo_function_id.."/executions"
end
-- Welcome uses the same validated deployment settings as the live session.
local demo_profile,demo_name=config.reviewed_example,config.reviewed_example_name
local demo_ready=demo_endpoint and (demo_profile=="ru-2026" or demo_profile=="de-2026")
  and type(demo_name)=="string" and #demo_name<160 and demo_name:find("%S") and not demo_name:find("%c")
if inspect then return login,signup,demo_ready and demo_profile,demo_ready and demo_name,config.deletion_policy=="synthetic-r1" end
local account,authenticated,active_name,save_token,pending_create,active_demo,guest
local function request(method,path,body)
  local code,raw=T.http(method,path,body and J.encode(body) or nil)
  if type(code)~="number" or code<200 or code>=300 then return nil,code end
  if #raw==0 then return true,code end
  local ok,obj=pcall(J.decode,raw)
  if not ok or type(obj)~="table" then error("Cloud service response was not confirmed. Reopen or retry the exact save.",0)end
  return obj,code
end
local function check(method,path,body)
  local result,code=request(method,path,body)
  if not result then error("Appwrite returned HTTP "..tostring(code)..".",0)end
  return result
end
local function failure(status,reason)
  if status==403 and reason=="storage_authorization_unverified" then
    return "New Zealand cloud record storage is unavailable until applicable Inland Revenue authorization is verified. No book was created or changed."
  elseif guest and (status==401 or status==403) then
    return "This demo session is no longer available. Open a new demo company to start again."
  end
  local text={
    [400]="This cloud operation is not supported or its data was invalid. Reopen before editing.",
    [401]="Your cloud session expired. Sign in again.",
    [403]="Access to this private cloud book was denied.",
    [404]="No private book with this name and configuration exists. Nothing was created.",
    [409]="A newer or conflicting cloud revision exists. Reopen the book; nothing was overwritten.",
    [413]="The operation exceeds the qualified cloud size limit.",
    [429]="Cloud request limit reached. Retry the exact operation later.",
    [503]="Cloud publication was not confirmed. Reopen or retry the exact pending state."
  }
  return text[status] or "Cloud execution did not confirm the operation. Reopen or retry the exact pending state."
end
local function execute(op,body)
  assert(authenticated,"Sign in to open a cloud book.")
  local payload={o=op};for k,v in pairs(body)do payload[k]=v end
  local result,status=request("POST",guest and demo_endpoint or endpoint,{async=false,method="POST",body=J.encode(payload)})
  if not result then return nil,status end
  if type(result)~="table" or result.status~="completed" or math.type(result.responseStatusCode)~="integer" then return nil,503 end
  status=result.responseStatusCode
  if status~=200 then
    local ok,envelope=pcall(J.decode,result.responseBody or "")
    return nil,status,ok and type(envelope)=="table" and envelope.error or nil
  end
  if type(result.responseBody)~="string" then return nil,503 end
  local ok,envelope=pcall(J.decode,result.responseBody)
  if not ok or type(envelope)~="table" or type(envelope.result)~="table" then return nil,503 end
  return envelope.result,200
end
local function rpc(op,body)
  local result,status,reason=execute(op,body)
  if not result then error(failure(status,reason),0)end
  return result
end
local factory=assert(loadfile(share.."/appwrite-v5-client.lua"))()
local client=factory(share.."/appwrite-v5-schema.json",{
  xmlParse=T.xmlParse,xmlMake=T.xmlMake,sha=T.sha,call=rpc
},J)
local M={}
function M.auth(email,password,register)
  assert((register and signup) or (not register and login),
         register and "Account registration is not enabled in this build." or "Private cloud sign-in is not enabled in this build.")
  if register then check("POST","/account",{userId="unique()",email=email,password=password})end
  check("POST","/account/sessions/email",{email=email,password=password})
  authenticated=true
  local obj=check("GET","/account")
  account=obj["$id"]
  assert(type(account)=="string" and #account>0,"Invalid account response.")
end
function M.guestAuth(profile)
  assert(demo_ready and demo_profile==profile,"A public cloud demo is not enabled for this configuration.")
  check("POST","/account/sessions/anonymous",{})
  authenticated=true
  local obj=check("GET","/account")
  local session=check("GET","/account/sessions/current")
  assert(type(obj["$id"])=="string" and #obj["$id"]>0 and obj.email=="" and obj.phone=="" and session.provider=="anonymous" and session.userId==obj["$id"],"Invalid anonymous session.")
  account=obj["$id"];guest=true
end
function M.exampleAvailable(profile)
  return config.reviewed_example==profile and (config.public_demo~=true or guest==true)
end
function M.book(profile,name,mode)
  assert(authenticated,"Sign in to open a cloud book.")
  assert(type(profile)=="string" and profile:match("^[a-z][a-z]%-[0-9][0-9][0-9][0-9]$"),"Invalid book configuration.")
  if mode=="demo" then
    assert(M.exampleAvailable(profile),"A reviewed cloud demo is not enabled for this configuration.")
    active_name=nil;active_demo=false;save_token=nil;pending_create=false
    local bytes=client.open_demo(profile)
    active_name="private-demo";active_demo=true
    return bytes
  end
  assert(not guest,"Guest sessions can only open the reviewed demo.")
  active_demo=false
  assert(type(name)=="string" and #name>=1 and #name<=256 and not name:find("%c") and name:match("%S"),"Enter a nonempty book name.")
  local key=profile..":"..name
  active_name=key;save_token=nil;pending_create=false
  if mode=="open" then return client.open(key,"open")end
  assert(mode=="create" or mode=="signup" or mode=="example","Unknown cloud book action.")
  local prior,status,reason=execute("open",{name=key})
  if prior then error("That private cloud book already exists. Choose Open.",0)end
  if status~=404 then error(failure(status,reason),0)end
  if mode=="example" then
    assert(M.exampleAvailable(profile),"A reviewed cloud example is not enabled for this configuration.")
    -- Stable seed-intent token allows exact seed recovery after a failed
    -- first response, without deriving ownership from the client.
    rpc("example",{name=key,t=T.sha("ledger-demo-v5:"..key),config=profile})
    return client.open(key,"open")
  end
  pending_create=true
  return client.open(key,"create")
end
function M.save(bytes)
  assert(active_name,"No cloud book session.")
  -- Retained until confirmed. The client also retains exact request content,
  -- so a changed snapshot cannot reuse an ambiguous token.
  save_token=save_token or (pending_create and T.sha("ledger-empty-v5:"..active_name) or T.id())
  local revision=client.save(bytes,save_token)
  save_token=nil;pending_create=false
  return revision
end
function M.accountExportAvailable()
  return config.enabled==true and config.account_export_preview==true and authenticated==true and guest~=true and active_demo~=true
end
function M.exportAccount(write)
  assert(M.accountExportAvailable(),"Committed account archive is unavailable in this build or session.")
  assert(type(write)=="function","Explicit native archive writer required.")
  local export=assert(loadfile(share.."/appwrite-v5-account-export.lua"))()
  return export(share.."/appwrite-v5-schema.json",T,J,rpc,write)
end
function M.owner()return authenticated and account or nil end
function M.demoActive()return authenticated and active_demo==true end
function M.logout()
  local was=authenticated;authenticated=false;account=nil;active_name=nil;save_token=nil;pending_create=false;active_demo=false;guest=false
  if was then request("DELETE","/account/sessions/current")end
end
local function valid_policy(policy)
  return type(policy)=="string" and #policy<=64 and policy:match("^[A-Za-z0-9][A-Za-z0-9._%-]*$")~=nil
end

function M.accountDeletionAvailable()
  return login and authenticated==true and guest~=true and active_demo~=true
    and valid_policy(config.deletion_policy)
end

local function deletion_rpc(payload)
  local ok,execution,status=pcall(request,"POST",endpoint,{async=false,method="POST",body=J.encode(payload)})
  if not ok then return nil,503 end
  if not execution then return nil,status or 503 end
  if type(execution)~="table" or execution.status~="completed" then return nil,503 end
  local code=execution.responseStatusCode
  local decoded,envelope=pcall(J.decode,execution.responseBody or "")
  if not decoded or type(envelope)~="table" or type(code)~="number" then return nil,503 end
  return type(envelope.result)=="table" and envelope.result or nil,code
end

local function deletion_receipt(value)
  if type(value)=="table" and value.state=="pending_review" and valid_policy(value.policy_version)
    and type(value.request_id)=="string" and #value.request_id==36 and value.request_id:match("^[0-9a-f]+$") then
    return value.request_id
  end
end

local function deletion_preview()
  local result,status=deletion_rpc({o="account_deletion_preview"})
  if status~=200 then return nil,nil,status end
  local receipt=deletion_receipt(result)
  if receipt then return nil,receipt end
  if not result or result.state~="confirmation_required" or result.policy_version~=config.deletion_policy
    or type(result.account_binding)~="string" or #result.account_binding~=64
    or not result.account_binding:match("^[0-9a-f]+$") then return nil,nil,409 end
  return result.account_binding
end

local deletion_binding,deletion_email
function M.accountDeletionPreview(status_only)
  deletion_binding,deletion_email=nil,nil
  if not M.accountDeletionAvailable() then return "refused" end
  local binding,receipt,status=deletion_preview()
  if receipt then return "pending",receipt end
  if not binding then return status==503 and "unconfirmed" or "refused" end
  if status_only then return "ready",config.deletion_policy end
  local ok,actor=pcall(check,"GET","/account")
  if not ok or type(actor)~="table" or actor["$id"]~=account or type(actor.email)~="string" or actor.email=="" then
    return "refused"
  end
  deletion_binding,deletion_email=binding,actor.email
  return "ready",config.deletion_policy
end

-- Native code switches to an isolated in-memory cookie jar before calling this.
function M.requestAccountDeletion(password)
  if not M.accountDeletionAvailable() or not deletion_binding or not deletion_email then return "refused" end
  local login_ok=pcall(check,"POST","/account/sessions/email",{email=deletion_email,password=password})
  if not login_ok then
    pcall(request,"DELETE","/account/sessions/current")
    return "reauth_failed"
  end
  local function submit()
    local actor=check("GET","/account")
    if type(actor)~="table" or actor["$id"]~=account then return "refused" end
    local binding,receipt,status=deletion_preview()
    if receipt then return "pending",receipt end
    if binding~=deletion_binding then return status==503 and "unconfirmed" or "refused" end
    local result,code=deletion_rpc({o="request_account_deletion",policy_version=config.deletion_policy,
      account_binding=deletion_binding,confirmed=true})
    receipt=code==202 and deletion_receipt(result)
    if receipt then return "pending",receipt end
    if code>=400 and code<500 then return "refused" end
    -- A committed fence can outlive a lost execution acknowledgement.
    local _,observed=deletion_preview()
    if observed then return "pending",observed end
    return "unconfirmed"
  end
  local ok,state,receipt=pcall(submit)
  pcall(request,"DELETE","/account/sessions/current")
  if not ok then return "unconfirmed" end
  return state,receipt
end

return M,config.project_id
