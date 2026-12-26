-- Compare all typed native XML fields, preserving per-table row order. The
-- native XML serializer and Lua storage may spell an equivalent double differently.
return function(share,T,J,open)
  local f=assert(io.open(share..'/ledger_appwrite_schema.json','rb'));local schema=J.decode(f:read('*a'));f:close()
  local function normalized(bytes,ignore_clock)
    local root,tables=T.xmlParse(bytes);local out={}
    for t,fields in pairs(schema) do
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
    assert(normalized(open())==normalized(xml),'native typed snapshots differ after reopen')
  end
  local function digest(xml)
    print('native canonical content fingerprint '..T.sha(normalized(xml,true)))
  end
  return compare,digest
end
