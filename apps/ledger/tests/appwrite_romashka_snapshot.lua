-- Compare all typed native XML fields, preserving per-table row order. The
-- native XML serializer and Lua storage may spell an equivalent double differently.
return function(share,T,J,open)
  local local_schema=os.getenv('LEDGER_ROMASHKA_TEST_SCHEMA') or 'apps/ledger/appwrite/normalized/schema.json'
  local f=assert(io.open(local_schema,'rb'));local schema=J.decode(f:read('*a'));f:close()
  local function normalized(bytes,ignore_clock)
    local root,tables=T.xmlParse(bytes);local out={}
    local version=assert(tonumber(root['orion-version']));assert(version==schema.version,'non-current native root')
    local typed={}
    for t,d in pairs(schema.tables) do typed[t]={};for k,v in pairs(d.fields) do typed[t][k]=v.type end end
    for t,fields in pairs(typed) do
      out[t]=J.array()
      for _,row in ipairs(tables[t] or {}) do
        local item={}
        for k,v in pairs(row) do
          local kind=assert(fields[k])
          if ignore_clock and k=="recorded_utc" then assert(v:match("^%d%d%d%d%-%d%d%-%d%dT%d%d:%d%d:%d%dZ$"),"invalid independent audit timestamp")
          elseif kind=='integer' or kind=='int64' or kind=='double' then item[k]=assert(tonumber(v))
          elseif kind=='boolean' then item[k]=(v=='1' or v=='true')
          else item[k]=v end
        end
        out[t][#out[t]+1]=item
      end
    end
    return J.encode(J.array({root,out}))
  end
  local function compare(xml)
    local reopened=open()
    assert(normalized(reopened)==normalized(xml),'native typed snapshots differ after reopen')
    do
      local _,a=T.xmlParse(reopened);local _,b=T.xmlParse(xml)
      for t in pairs(a) do assert(b[t]~=nil,'unexpected native table after reopen')end
      for t in pairs(b) do assert(a[t]~=nil,'missing native table after reopen')end
    end
  end
  local captured=false
  local function digest(xml)
    local evidence=os.getenv('LEDGER_ROMASHKA_TEST_CAPTURE')
    if evidence and not captured then
      local root,raw=T.xmlParse(xml);local _,tables=table.unpack(J.decode(normalized(xml,false)))
      assert(root['orion-version']==tostring(schema.version) and not root['orion-history'],'reviewed fixture must be fresh current version')
      for t in pairs(tables) do assert(raw[t]~=nil,'missing current table in fresh native materialization: '..t) end
      local out=assert(io.open(evidence,'wb'));out:write(J.encode({root=root,tables=tables}));out:close()
      local materialized=assert(os.getenv('LEDGER_ROMASHKA_TEST_MATERIALIZED'));out=assert(io.open(materialized,'wb'));out:write(xml);out:close();captured=true
    end
    print('native canonical content fingerprint '..T.sha(normalized(xml,true)))
  end
  return compare,digest
end
