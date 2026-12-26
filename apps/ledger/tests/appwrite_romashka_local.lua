-- Test-only local disk-backed baseline. Native schema/DB/posting/report code
-- performs accounting; this callback persists exactly its committed XML bytes.
-- Mock publication faults here only keep native test steps identical to v5.
-- luacheck: globals transport json
local path=assert(os.getenv('LEDGER_ROMASHKA_LOCAL_FILE'))
local revision,writes=0,0
local fault=''
local sequence_pending=nil
local function local_open()
  local f=assert(io.open(path,'rb'));local bytes=f:read('*a');f:close();return bytes
end
function rom_mock_start()end
function rom_mock_save(xml)
  if fault=='publish-failure' then error('local baseline withheld write') end
  if sequence_pending then assert(xml==sequence_pending);sequence_pending=nil;return end
  if revision>0 and local_open()==xml then return end
  local f=assert(io.open(path..'.pending','wb'));f:write(xml);f:close();assert(os.rename(path..'.pending',path))
  writes=writes+1;revision=revision+1
  if fault=='lost-publish' then sequence_pending=xml;fault='';error('local baseline withheld acknowledgement')end
end
function rom_mock_reset()writes=0 end
function rom_mock_fault(mode)fault=mode or '' end
function rom_mock_revisions()return revision end
function rom_mock_posts()return writes end
function rom_mock_summary(label)print(label..': local provider revision='..revision)end
function rom_mock_open()return local_open()end
-- Local baseline does not claim cloud concurrency; v5 separately exercises stale.
function rom_mock_capture_stale()end
function rom_mock_stale()end
rom_mock_compare,rom_mock_digest=assert(loadfile('apps/ledger/tests/appwrite_romashka_snapshot.lua'))()('apps/ledger/share',transport,json,rom_mock_open)
return true
