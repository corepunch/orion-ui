-- luacheck: globals transport json rom_client_path rom_book_name
-- Test RPC over standard input/output only. Python owns the independent
-- in-memory reference server; this process supplies shipping native XML+SHA.
local J,T=json,transport
local share='apps/ledger/share'
local sequence=1
local live,stale
local function rpc(operation,request)
  local payload=J.encode(request)
  local e={o=operation};for k,v in pairs(request) do e[k]=v end
  local envelope=J.encode(e)
  io.write('ROMASHKA_RPC ',J.encode({operation=operation,request=request,body_bytes=#payload,envelope_bytes=#envelope,envelope=envelope}),'\n');io.flush()
  local reply=J.decode(assert(io.read('*l'),'Reference server disconnected'))
  if not reply.ok then error(reply.error,0) end
  if reply.value==J.null then return nil end
  return reply.value
end
T.call=rpc
local function open(mode)
  local argument=rom_client_path:gsub("client%.lua$","schema.json")
  local s=assert(loadfile(rom_client_path))()(argument,T,J)
  local xml=s.open(rom_book_name or 'ru-2026:Romashka native fixture',mode or 'open')
  return s,xml
end
function rom_mock_start()live=open('create');rpc('__reset',{})end
function rom_mock_save(xml)
  live.save(xml,'native-sequence-'..sequence)
  sequence=sequence+1
end
function rom_mock_reset()rpc('__reset',{})end
function rom_mock_fault(mode)rpc('__fault',{mode=mode or ''})end
function rom_mock_revisions()return rpc('__revisions',{})end
function rom_mock_posts()return rpc('__effective_writes',{})end
function rom_mock_summary(label)rpc('__summary',{label=label})end
function rom_mock_open()local _,xml=open();return xml end
function rom_mock_reopen_live()local s,xml=open();live=s;return xml end
function rom_mock_capture_stale()stale=open()end
function rom_mock_stale(xml)
  local previous=rom_mock_revisions();local writes=rom_mock_posts()
  local ok=pcall(stale.save,xml,'native-stale-writer')
  assert(not ok and rom_mock_posts()==writes and rom_mock_revisions()==previous,'stale writer must not stage or publish')
end
function rom_mock_torn()
  rpc("__torn",{})
  local ok,err=pcall(open)
  assert(not ok and tostring(err):find("409",1,true),"torn page must refuse to expose partial XML")
  rpc("__torn_complete",{})
end
rom_mock_compare,rom_mock_digest=assert(loadfile('apps/ledger/tests/appwrite_romashka_snapshot.lua'))()(share,T,J,rom_mock_open)
return true
