-- Fresh v5 native typed row provider, disabled until separately qualified.
-- Transport is injected authenticated RPC, never a privileged server API key.
return function(schema_path,T,J)
  local f=assert(io.open(schema_path,"rb"));local schema=J.decode(f:read("*a"));f:close()
  local A=J.array
  local schema_hash=T.sha(J.encode(schema))
  local name,book,revision,root,prior,ord,pending,demo_scope
  local function value(raw,kind)
    if kind=="integer" or kind=="int64" then
      if type(raw)=="string" then assert(raw:match("^[+-]?%d+$"),"Invalid integer.")end
      local n=tonumber(raw);assert(math.type(n)=="integer","Integer out of range.")
      if kind=="integer" then assert(n>=-2147483648 and n<=2147483647,"Integer out of range.")end
      return n
    elseif kind=="double" then
      local n=tonumber(raw);assert(n and n==n and math.abs(n)~=math.huge,"Invalid double.")
      -- Native binary64, not an arbitrary JSON integer. Preserve exact
      -- representability, render via the existing 17-digit JSON formatter.
      if math.type(n)=="integer" then
        local real=n+0.0;assert(real==n,"Inexact double integer.");n=real
      end
      if n==0 then return 0 end
      return n
    elseif kind=="boolean" then
      if raw==false or raw=="0" or raw=="false" then return false end
      if raw==true or raw=="1" or raw=="true" then return true end
      error("Invalid boolean.")
    end
    assert(type(raw)=="string","Invalid text field.");return raw
  end
  local function to_text(v,kind)
    if kind=="double" then return ("%.17g"):format(v) end
    if type(v)=="boolean" then return v and "1" or "0" end
    return tostring(v)
  end
  local function fields_for(meta)
    local version=schema.version
    assert(meta["orion-version"]==tostring(version),"Cloud requires the exact current native version.")
    for k in pairs(meta)do assert(k=="orion-version","Cloud migration metadata is not accepted.")end
    local fields={}
    for t,d in pairs(schema.tables)do if d.since<=version then
      fields[t]={};for k,v in pairs(d.fields)do if v.since<=version then fields[t][k]=v.type end end
    end end
    return fields
  end
  local function normalize(xml)
    local meta,raw=T.xmlParse(xml);local fields=fields_for(meta)
    local rows={}
    for t,list in pairs(raw)do
      local seen={};rows[t]=A();assert(fields[t],"Unknown native table.")
      for _,row in ipairs(list)do
        local r={};for k,v in pairs(row)do r[k]=value(v,assert(fields[t][k],"Unknown native field."))end
        assert(math.type(r.id)=="integer" and r.id>0 and not seen[r.id],"Invalid native row identity.")
        seen[r.id]=true;rows[t][#rows[t]+1]=r
      end
    end
    for t in pairs(fields)do assert(rows[t]~=nil,"Missing current native table.")end
    return meta,rows
  end
  local function xml(meta,rows)
    local fields=fields_for(meta);local all={}
    for t,list in pairs(rows)do
      all[t]=A();for _,r in ipairs(list)do
        local v={};for k,x in pairs(r)do v[k]=to_text(value(x,assert(fields[t][k])),fields[t][k])end
        all[t][#all[t]+1]=v
      end
    end
    for t in pairs(fields)do assert(all[t]~=nil,"Missing current native table.")end
    return T.xmlMake(meta,all)
  end
  local function initial_ord(rows)
    local result={}
    for t,list in pairs(rows)do
      result[t]={};for i,r in ipairs(list)do result[t][r.id]=i*1024 end
    end
    return result
  end
  local function order_for(old,rows,old_ord)
    local assigned={}
    for t,list in pairs(rows)do
      local positions,old_ids,new_ids={}, {},{}
      for _,r in ipairs(old[t] or {})do old_ids[r.id]=true end
      for _,r in ipairs(list)do new_ids[r.id]=true end
      local kept_old,kept_new=A(),A()
      for _,r in ipairs(old[t] or {})do if new_ids[r.id] then kept_old[#kept_old+1]=r.id end end
      for _,r in ipairs(list)do if old_ids[r.id] then kept_new[#kept_new+1]=r.id end end
      assert(J.encode(kept_old)==J.encode(kept_new),"Native reorder not qualified.")
      local previous=0
      for i,r in ipairs(list)do
        local existing=(old_ord[t] or {})[r.id]
        local n=existing
        if not n then
          local following=nil
          for j=i+1,#list do
            following=(old_ord[t] or {})[list[j].id]
            if following then break end
          end
          n=following and (previous+following)//2 or previous+1024
        end
        assert(n>previous and n<=2147483647,"Stable native order space exhausted.")
        positions[r.id]=n;previous=n
      end
      assigned[t]=positions
    end
    return assigned
  end
  local function patch(old,rows,old_ord,new_ord,fields)
    local p=A();local names={}
    for t in pairs(old)do names[t]=true end;for t in pairs(rows)do names[t]=true end
    local sorted={};for t in pairs(names)do sorted[#sorted+1]=t end;table.sort(sorted)
    for _,t in ipairs(sorted)do
      local before,after={},{}
      for _,v in ipairs(old[t] or {})do before[v.id]=v end
      for _,v in ipairs(rows[t] or {})do after[v.id]=v end
      local ids={};for id in pairs(before)do ids[id]=true end;for id in pairs(after)do ids[id]=true end
      local order={};for id in pairs(ids)do order[#order+1]=id end;table.sort(order)
      for _,id in ipairs(order)do
        local x,y=before[id],after[id]
        if not y then p[#p+1]=A({t,id,"d",{}})
        elseif not x then
          local v,zeros={ord=new_ord[t][id]},A()
          local field_names={};for k in pairs(fields[t])do if k~="id" then field_names[#field_names+1]=k end end;table.sort(field_names)
          for i,k in ipairs(field_names)do
            local z=y[k];local kind=fields[t][k]
            if z~=nil then
              local default=(kind=="string" or kind=="date") and "" or kind=="boolean" and false or 0
              -- Lua "and false or 0" selects 0, so handle booleans explicitly.
              if kind=="boolean" then default=false end
              if z==default then zeros[#zeros+1]=i else v[k]=z end
            end
          end
          if #zeros>0 then p[#p+1]=A({t,id,"c",v,zeros})else p[#p+1]=A({t,id,"c",v})end
        else
          local changes={}
          for k,v in pairs(y)do if k~="id" and x[k]~=v then changes[k]=v end end
          for k in pairs(x)do if y[k]==nil then changes[k]=J.null end end
          if next(changes) then p[#p+1]=A({t,id,"u",changes}) end
        end
      end
    end
    return p
  end
  local M={}
  local function read_book(result)
    book,revision,root=result.b,result.r,result.root
    assert(type(book)=="string" and math.type(revision)=="integer" and revision>0,"Invalid committed book.")
    if result.tables then
      for t,list in pairs(result.tables)do
        prior[t]=A();ord[t]={}
        for _,entry in ipairs(list)do prior[t][#prior[t]+1]=entry.v;ord[t][entry.v.id]=entry.o end
      end
    else
      assert(type(result.counts)=="table","Missing native table counts.")
      for t,count in pairs(result.counts)do
        assert(math.type(count)=="integer" and count>=0,"Invalid native row count.")
        prior[t]=A();ord[t]={}
        local after,last=nil,0
        while #prior[t]<count do
          local req={b=book,r=revision,t=t};if after then req.after=after end
          local page=T.call(demo_scope and "demo_page" or "page",req)
          assert(#page.rows>0 and #prior[t]+#page.rows<=count,"Incomplete native page.")
          for _,entry in ipairs(page.rows)do
            local id=entry.v.id
            assert(math.type(id)=="integer" and id>0 and not ord[t][id] and math.type(entry.o)=="integer" and entry.o>last,"Invalid native page order.")
            prior[t][#prior[t]+1]=entry.v;ord[t][id]=entry.o;after=id;last=entry.o
          end
        end
      end
    end
    return xml(root,prior)
  end
  function M.open(book_name,mode)
    name=book_name;pending=nil;book=nil;revision=0;prior={};ord={};root=nil;demo_scope=false
    if mode=="create" then
      local meta={["orion-version"]=tostring(schema.version)}
      local tables={};for t in pairs(fields_for(meta))do tables[t]=A()end
      local country=assert(book_name:match("^([a-z][a-z])%-[0-9][0-9][0-9][0-9]:"),"Exact canonical book profile required.")
      tables.organizations=A({{id="1",name="My Organization",country_code=country:upper()}})
      return T.xmlMake(meta,tables)
    end
    assert(mode=="open","Unsupported mode.")
    return read_book(T.call("open",{name=name}))
  end
  function M.open_demo(profile)
    name=nil;pending=nil;book=nil;revision=0;prior={};ord={};root=nil;demo_scope=true
    return read_book(T.call("demo_open",{config=profile}))
  end
  function M.save(bytes,token)
    assert(type(token)=="string" and #token>0,"Explicit idempotency token required.")
    local meta,rows=normalize(bytes);local assigned
    if revision==0 then assigned=initial_ord(rows)
    else
      assert(J.encode(meta)==J.encode(root),"Native schema changes require explicit fresh book qualification.")
      assigned=order_for(prior,rows,ord)
    end
    local op,request
    if revision==0 then assert(not demo_scope,"Demo must be opened by the server.");op="seed";request={name=name,t=token,snapshot={root=meta,tables=rows}}
    else
      local p=patch(prior,rows,ord,assigned,fields_for(meta))
      if #p==0 and not pending then return revision end
      op=demo_scope and "demo_save" or "save";request={b=book,r=revision,t=token,p=p}
      for _,change in ipairs(p)do if #change==5 then request.h=schema_hash;break end end
    end
    if pending then assert(pending==J.encode(request),"Previous save unresolved; reopen or retry exact pending state.")end
    pending=J.encode(request)
    local result=T.call(op,request)
    assert(math.type(result.r)=="integer" and result.r==revision+1 and type(result.b)=="string","Unconfirmed committed revision.")
    if book then assert(book==result.b,"Book identity changed.")end
    book,revision,root,prior,ord,pending=result.b,result.r,meta,rows,assigned,nil
    return revision
  end
  return M
end
