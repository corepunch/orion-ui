-- Private process boundary for the optional calendar CLI. Only read an
-- explicitly selected work journal and emit the minimal safe projection.
local function query()
  local root=assert(arg[0]:match('^(.*)apps/ledger/tools/workshop_calendar_query%.lua$'))
  local json=dofile(root..'share/lua/orion/json.lua')
  local Workshop=dofile(root..'apps/ledger/share/addons/workshop/workshop.lua')
  assert(#arg>=3 and #arg<=19)
  local f=assert(io.open(arg[1],'rb'),'cannot open workshop journal')
  local raw=f:read(1048577); f:close(); assert(raw and #raw<=1048576,'invalid journal size')
  local w=Workshop.open(json,json.decode(raw))
  local ids
  if #arg>3 then ids=json.array();for i=4,#arg do ids[#ids+1]=arg[i] end end
  return json.encode(w.calendar(tonumber(arg[2]),tonumber(arg[3]),ids))
end
local ok,result=pcall(query)
if not ok then
  -- A malformed journal can contain private text. Never print raw input or a traceback.
  io.stderr:write('Unable to verify the selected journal, interval or resource IDs.\n');os.exit(1)
end
assert(io.write(result,'\n') and io.flush())
