-- Opt-in, unshipped protocol-4 client. Requires an authenticated injected RPC
-- transport; never opens HTTP, loads credentials, or falls back to v2 storage.
return function(share,T,J)
  local f=assert(io.open(share.."/ledger_appwrite_schema.json","rb"))
  local schema=J.decode(f:read("*a"));f:close()
  local A=J.array
  local ROWS,MAX_BYTES=128,192*1024
  local book,revision,current_root,current_manifest,current_rows
  local pending
  local function value(raw,kind)
    if kind=="integer" or kind=="int64" then
      if type(raw)=="string" then assert(raw:match("^[+-]?%d+$"),"Invalid integer.")end
      local n=tonumber(raw);assert(math.type(n)=="integer","Integer out of range.")
      if kind=="integer" then assert(n>=-2147483648 and n<=2147483647,"Integer out of range.")end
      return n
    elseif kind=="double" then local n=tonumber(raw);assert(n and n==n and math.abs(n)~=math.huge,"Invalid double.");return n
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
  local function digest(table_name,rows)
    local fields=assert(schema[table_name]);local parts={"ledger-rows-v2;"}
    local function token(v)parts[#parts+1]=#v..":";parts[#parts+1]=v end
    for _,row in ipairs(rows)do
      local keys={};for k in pairs(row)do keys[#keys+1]=k end;table.sort(keys)
      token(tostring(#keys))
      for _,k in ipairs(keys)do
        token(k);local v=row[k];local kind=assert(fields[k],"Unknown field.")
        token(kind=="double" and string.pack(">d",v==0 and 0 or v) or to_text(v,kind))
      end
    end
    return T.sha(table.concat(parts))
  end
  local function known_root(root)
    assert(root["orion-version"]=="8","Unsupported native schema for prototype.")
    for k,v in pairs(root)do assert((k=="orion-version" or k=="orion-history") and type(v)=="string","Invalid native schema metadata.")end
  end
  local function call(op,data)
    data.book=assert(book)
    return T.call(op,data)
  end
  local function proposal(xml)
    local root,raw=T.xmlParse(xml);known_root(root)
    for t in pairs(raw)do assert(schema[t],"Unknown native table.") end
    local manifest,segments,refs,by_id={},{},A(),{}
    local names={};for t in pairs(schema)do names[#names+1]=t end;table.sort(names)
    for _,t in ipairs(names)do
      local order,descs,buckets,seen=A(),A(),{},{}
      by_id[t]={}
      for _,row in ipairs(raw[t] or {})do
        local v={};for k,val in pairs(row)do v[k]=value(val,assert(schema[t][k],"Unknown native field."))end
        local id=v.id;assert(math.type(id)=="integer" and id>0 and not seen[id],"Invalid native row identity.")
        seen[id]=true;order[#order+1]=id;by_id[t][id]=v
        local bucket=(id-1)//ROWS
        buckets[bucket]=buckets[bucket] or {};buckets[bucket][#buckets[bucket]+1]=v
      end
      local ids={};for bucket in pairs(buckets)do ids[#ids+1]=bucket end;table.sort(ids)
      for _,bucket in ipairs(ids)do
        local rows=buckets[bucket];table.sort(rows,function(a,b)return a.id<b.id end)
        local part=A();local bytes=2
        local function flush()
          if #part==0 then return end
          local hash=digest(t,part);descs[#descs+1]={hash=hash,count=#part,bucket=bucket}
          local key=t..":"..hash
          if not segments[key] then
            segments[key]={table=t,hash=hash,rows=part}
            refs[#refs+1]={table=t,hash=hash}
          end
        end
        for _,v in ipairs(rows)do
          local row_bytes=#J.encode(v);assert(row_bytes+2<=MAX_BYTES,"Native row exceeds segment size.")
          if #part>0 and bytes+1+row_bytes>MAX_BYTES then flush();part=A();bytes=2 end
          bytes=bytes+row_bytes+(#part>0 and 1 or 0);part[#part+1]=v
        end
        flush()
      end
      manifest[t]={segments=descs,order=order}
    end
    return root,manifest,segments,refs,by_id
  end
  local function reconstruct(record)
    assert(record.v==4 and record.revision==revision and type(record.manifest)=="table","Unsupported or incorrect committed manifest.")
    known_root(record.root)
    for t in pairs(record.manifest)do assert(schema[t],"Unknown cloud table.")end
    local all,typed={},{}
    for t,fields in pairs(schema)do
      local desc=assert(record.manifest[t],"Missing cloud table.")
      local rows,ordered={},A();typed[t]={}
      for _,ref in ipairs(desc.segments)do
        local list=call("segment",{revision=revision,table=t,hash=ref.hash})
        assert(#list==ref.count and #list<=ROWS and digest(t,list)==ref.hash,"Corrupted cloud segment.")
        for _,row in ipairs(list)do
          local id=row.id
          assert(math.type(id)=="integer" and id>0 and not rows[id] and (id-1)//ROWS==ref.bucket,"Invalid cloud row identity.")
          local item,typed_row={},{};for k,v in pairs(row)do typed_row[k]=value(v,assert(fields[k]));item[k]=to_text(typed_row[k],fields[k])end
          typed[t][id]=typed_row
          rows[id]=item
        end
      end
      for _,id in ipairs(desc.order)do
        assert(rows[id],"Invalid native row order.");ordered[#ordered+1]=rows[id];rows[id]=nil
      end
      assert(not next(rows),"Incomplete native row order.")
      all[t]=ordered
    end
    current_root,current_manifest,current_rows=record.root,record.manifest,typed
    return T.xmlMake(record.root,all)
  end
  local function patch_manifest(before,after)
    local patch={}
    for t,desc in pairs(after)do
      local old=assert(before[t]);local old_buckets,new_buckets,ids={},{},{}
      for _,ref in ipairs(old.segments)do old_buckets[ref.bucket]=old_buckets[ref.bucket] or A();local a=old_buckets[ref.bucket];a[#a+1]=ref;ids[ref.bucket]=true end
      for _,ref in ipairs(desc.segments)do new_buckets[ref.bucket]=new_buckets[ref.bucket] or A();local a=new_buckets[ref.bucket];a[#a+1]=ref;ids[ref.bucket]=true end
      local keys={};for id in pairs(ids)do keys[#keys+1]=id end;table.sort(keys)
      local buckets=A()
      for _,id in ipairs(keys)do
        local a,b=old_buckets[id] or A(),new_buckets[id] or A()
        if J.encode(a)~=J.encode(b)then buckets[#buckets+1]={bucket=id,segments=b}end
      end
      local old_set,new_set={},{}
      for _,id in ipairs(old.order)do old_set[id]=true end
      for _,id in ipairs(desc.order)do new_set[id]=true end
      local remove,insert,retained_old,retained_new=A(),A(),A(),A()
      for _,id in ipairs(old.order)do
        if new_set[id] then retained_old[#retained_old+1]=id else remove[#remove+1]=id end
      end
      local anchor=0
      for _,id in ipairs(desc.order)do
        if old_set[id] then retained_new[#retained_new+1]=id else insert[#insert+1]={id=id,after=anchor}end
        anchor=id
      end
      assert(J.encode(retained_new)==J.encode(retained_old),"Reordering existing native rows requires explicit qualification.")
      if #buckets>0 or #remove>0 or #insert>0 then
        patch[t]={buckets=buckets}
        if #remove>0 or #insert>0 then patch[t].order={remove=remove,insert=insert}end
      end
    end
    return patch
  end
  local M={}
  function M.open(name,mode)
    assert(mode=="create" or mode=="open","Unsupported operation.")
    book=name;pending=nil;current_manifest=nil;current_root=nil;current_rows={}
    revision=call("head",{})
    assert(math.type(revision)=="integer" and revision>=0,"Invalid head.")
    if mode=="create" then
      assert(revision==0,"Book already exists.")
      return T.xmlMake({["orion-version"]="8"},{organizations={{id="1",name="My Organization"}}})
    end
    assert(revision>0,"Book not found.")
    return reconstruct(call("manifest",{revision=revision}))
  end
  function M.save(xml,token)
    assert(book and revision~=nil and type(token)=="string" and #token>0,"Explicit idempotency token required.")
    local root,manifest,segments,refs,new_rows=proposal(xml)
    if pending then
      assert(token==pending.token and J.encode(root)==J.encode(pending.root) and J.encode(manifest)==J.encode(pending.manifest),"Previous save unresolved; reopen or retry exact pending state.")
    elseif current_manifest and J.encode(manifest)==J.encode(current_manifest) and J.encode(root)==J.encode(current_root) then return revision end
    local status=call("status",{token=token})
    if not status then
      local missing,unknown=A(),A()
      local previous={}
      for t,desc in pairs(current_manifest or {})do
        for _,ref in ipairs(desc.segments)do previous[t..":"..ref.hash]=true end
      end
      for _,ref in ipairs(refs)do
        if not previous[ref.table..":"..ref.hash] then unknown[#unknown+1]=ref end
      end
      for i=1,#unknown,128 do
        local part=A();for j=i,math.min(i+127,#unknown)do part[#part+1]=unknown[j] end
        for _,r in ipairs(call("missing",{expected=revision,refs=part}))do
          missing[#missing+1]=assert(segments[r.table..":"..r.hash],"Server requested unknown segment.")
        end
      end
      for i=1,#missing,4 do
        local part=A()
        for j=i,math.min(i+3,#missing)do
          local segment=missing[j]
          local remove,changes,base_hashes=A(),A(),A()
          local old=current_rows[segment.table] or {}
          local bucket=(segment.rows[1].id-1)//ROWS
          local keep={}
          for _,row in ipairs(segment.rows)do
            keep[row.id]=true
            if not old[row.id] or digest(segment.table,{old[row.id]})~=digest(segment.table,{row}) then
              changes[#changes+1]=row
            end
          end
          for id in pairs(old)do if (id-1)//ROWS==bucket and not keep[id]then remove[#remove+1]=id end end
          table.sort(remove)
          if current_manifest then
            for _,ref in ipairs(current_manifest[segment.table].segments)do
              if ref.bucket==bucket then base_hashes[#base_hashes+1]=ref.hash end
            end
          end
          part[#part+1]={table=segment.table,hash=segment.hash,bucket=bucket,base_hashes=base_hashes,remove_ids=remove,changes=changes}
        end
        assert(call("stage_delta",{expected=revision,segments=part}),"Stage failed.")
      end
    end
    pending={token=token,root=root,manifest=manifest}
    local committed
    if current_manifest then
      committed=call("commit_patch",{expected=revision,token=token,patch=patch_manifest(current_manifest,manifest),root=root})
    else
      committed=call("commit",{expected=revision,token=token,manifest=manifest,root=root})
    end
    assert(committed==revision+1,"Unexpected committed revision.")
    revision,current_root,current_manifest,current_rows,pending=committed,root,manifest,new_rows,nil
    return revision
  end
  return M
end
