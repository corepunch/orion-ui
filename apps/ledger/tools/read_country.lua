-- Build/authoring bridge only. Config bytes are parsed as data, never executed.
local reader=assert(loadfile(arg[2],"t",_ENV))()
local json=assert(loadfile(arg[3],"t",_ENV))()
local f=assert(io.open(arg[1],"rb"))
local source=f:read(2*1024*1024+1) or "";f:close()
local data=reader.read(source,json.decode(io.read("*a")))
for _,rows in pairs(data) do setmetatable(rows,getmetatable(json.array())) end
io.write(json.encode(data))
