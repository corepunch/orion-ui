-- Actual shipping wrapper for secondary independent client sessions. Primary
-- auth, book open, save and logout go through native public C entrypoints.
-- luacheck: globals transport json rom_segmented_client
local J,T=json,transport
local share=rom_segmented_client
local sequence=0
local stale
local function rpc(operation,request)
  io.write('ROMASHKA_RPC ',J.encode({operation=operation,request=request}),'\n');io.flush()
  local reply=J.decode(assert(io.read('*l'),'Reference server disconnected'))
  if not reply.ok then error(reply.error,0)end
  if reply.value==J.null then return nil end
  return reply.value
end
local function open()
  sequence=sequence+1
  local session='native-secondary-'..sequence
  local bridge={sha=T.sha,id=T.id,xmlParse=T.xmlParse,xmlMake=T.xmlMake,http=function(method,path,body)
    local value=rpc('__http',{session=session,method=method,path=path,body=body})
    return value.code,value.raw,value.retry
  end}
  transport=bridge
  local wrapper=assert(loadfile(share..'/appwrite_v5.lua'))(share)
  transport=T
  wrapper.auth('native@example.invalid','qa-only-password',false)
  assert(wrapper.owner()=='native-test-owner')
  return wrapper,wrapper.book('ru-2026','Romashka native fixture','open')
end
function rom_mock_start()rpc('__reset',{})end
function rom_mock_reset()rpc('__reset',{})end
function rom_mock_fault(mode)rpc('__fault',{mode=mode or ''})end
function rom_mock_revisions()return rpc('__revisions',{})end
function rom_mock_http_total()return rpc('__http_total',{})end
function rom_mock_posts()return rpc('__effective_writes',{})end
function rom_mock_summary(label)rpc('__summary',{label=label})end
function rom_mock_open()local m,xml=open();m.logout();assert(not m.owner());return xml end
function rom_mock_capture_stale()stale=open()end
function rom_mock_stale(xml)
  local previous=rom_mock_revisions();local writes=rom_mock_posts()
  local ok,err=pcall(stale.save,xml)
  assert(not ok and tostring(err):find('conflicting cloud revision',1,true) and rom_mock_posts()==writes and rom_mock_revisions()==previous,'stale wrapper must not publish')
  stale.logout();assert(not stale.owner());stale=nil
end
function rom_mock_shutdown()rpc('__sessions_closed',{})end
rom_mock_compare,rom_mock_digest=assert(loadfile('apps/ledger/tests/appwrite_romashka_snapshot.lua'))()('apps/ledger/share',T,J,rom_mock_open)
return true
