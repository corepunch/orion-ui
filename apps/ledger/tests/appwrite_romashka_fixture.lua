-- Fresh native v11 accounting oracle on the checked-in authored synthetic data.
-- No disk-backed book, old cloud model or network. A test runner may capture
-- exact materialized bytes for a server-reviewed synthetic fixture pin.
-- luacheck: globals transport json
local T,J=transport,json
local f=assert(io.open(os.getenv('LEDGER_ROMASHKA_TEST_SCHEMA') or 'apps/ledger/appwrite/normalized/schema.json','rb'))
local schema=J.decode(f:read('*a'));f:close()
local revision,current=0,nil
function rom_fixture_authored_seed(xml)
  local _,tables=T.xmlParse(xml)
  for t in pairs(schema.tables)do if not tables[t]then tables[t]=J.array()end end
  return T.xmlMake({['orion-version']=tostring(schema.version)},tables)
end
function rom_mock_start()end
function rom_mock_save(xml)current=xml;revision=revision+1 end
function rom_mock_revisions()return revision end
function rom_mock_summary(label)print(label..': current native fixture revision='..revision)end
function rom_mock_open()return assert(current)end
rom_mock_compare,rom_mock_digest=assert(loadfile('apps/ledger/tests/appwrite_romashka_snapshot.lua'))()('apps/ledger/share',T,J,rom_mock_open)
return true
