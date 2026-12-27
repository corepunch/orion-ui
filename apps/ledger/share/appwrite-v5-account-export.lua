-- Disabled ordinary-account portability preview; native in-process streaming.
-- No editable local book, filesystem path, privileged credentials or subprocess.
return function(schema_path,T,J,call,write)
  local f=assert(io.open(schema_path,"rb"));local schema=J.decode(f:read("*a"));f:close()
  local A=J.array;local array_mt=getmetatable(A())
  local FORMAT="ledger-committed-account-v1"
  local MAX_BOOKS,MAX_PAGES,MAX_ROWS,MAX_BYTES=32,64,100000,256*1024*1024
  local parents={import_attachments={"import_attachment_chunks","attachment_id"},issued_originals={"issued_original_chunks","original_id"},supplier_originals={"supplier_original_chunks","original_id"}}
  local chunks={};for parent,pair in pairs(parents)do chunks[pair[1]]={parent,pair[2]} end
  local function require_(v,text) assert(v,text or "Invalid committed account archive.");return v end
  local function integer(v,min,max)return require_(math.type(v)=="integer" and v>=(min or 1) and v<=(max or 2147483647),"Invalid exact archive identity.") and v end
  local function hex(v,n)return type(v)=="string" and #v==n and v:match("^[0-9a-f]+$")~=nil end
  local function profile(v)return type(v)=="string" and v:match("^[a-z][a-z]%-[0-9][0-9][0-9][0-9]$")~=nil end
  local function object(v,keys)
    require_(type(v)=="table" and getmetatable(v)~=array_mt,"Invalid archive object.")
    if keys then
      local count=0;for k in pairs(v)do require_(keys[k],"Unexpected archive response field.");count=count+1 end
      local expected=0;for k in pairs(keys)do require_(v[k]~=nil,"Missing archive response field.");expected=expected+1 end
      require_(count==expected)
    end
    return v
  end
  local function array(v,max)
    require_(type(v)=="table" and getmetatable(v)==array_mt and #v<=max,"Invalid bounded archive array.")
    local count=0;for k in pairs(v)do integer(k,1,#v);count=count+1 end;require_(count==#v);return v
  end
  local function nonempty(v)return type(v)=="string" and v:match("%S")~=nil end
  local function select_fields(row,names)
    local result={};for k in names:gmatch("%S+")do result[k]=row[k] end;return result
  end
  local function grouped(groups,id,value)
    if id then groups[id]=groups[id] or {};groups[id][#groups[id]+1]=value end
  end
  local fields={};for t,d in pairs(schema.tables)do if d.since<=schema.version then
    fields[t]={};for k,v in pairs(d.fields)do if v.since<=schema.version then fields[t][k]=v end end
  end end
  local function valid_root(root)
    object(root,{["orion-version"]=true});require_(root["orion-version"]==tostring(schema.version),"Wrong native archive generation.")
  end
  local function validate_row(t,row)
    object(row);local info=require_(fields[t]);integer(row.id)
    for k,v in pairs(row)do
      local field=require_(info[k],"Unknown native archive field.");local kind=field.type
      if kind=="integer" then integer(v,-2147483648,2147483647)
      elseif kind=="int64" then require_(math.type(v)=="integer","Invalid exact native int64.")
      elseif kind=="double" then
        require_(type(v)=="number" and v==v and math.abs(v)~=math.huge,"Invalid binary64.")
        if math.type(v)=="integer" then require_(v+0.0==v,"Inexact native double.") end
      elseif kind=="boolean" then require_(type(v)=="boolean","Invalid native boolean.")
      else
        require_((kind=="date" or kind=="string") and type(v)=="string" and #v<field.length,"Invalid bounded native text.")
        for _,c in utf8.codes(v)do require_(c==9 or c==10 or c==13 or (c>=32 and c<=0xd7ff) or (c>=0xe000 and c<=0xfffd) or (c>=0x10000 and c<=0x10ffff),"Invalid native XML text.")end
        if kind=="date" and v~="" then require_(T.validDate(v),"Invalid native date.")end
      end
    end
  end
  local function membership()
    local result=A();local seen,seen_cursor={},{};local after
    for _=1,MAX_PAGES do
      local response=object(call("account_export_list",after and {after=after} or {}),{books=true,next=true})
      local list=array(response.books,8)
      for _,b in ipairs(list)do
        object(b,{b=true,r=true,profile=true});require_(hex(b.b,32) and profile(b.profile));integer(b.r)
        require_(not seen[b.b] and #result<MAX_BOOKS,"Duplicate or excessive committed books.")
        seen[b.b]=true;result[#result+1]=b
      end
      if response.next==J.null then require_(#list==0,"Missing terminating membership page.");return result end
      local cursor=response.next;require_(type(cursor)=="string","Invalid membership cursor.")
      local bid,sig=cursor:match("^v1%.([0-9a-f]+)%.([0-9a-f]+)$")
      require_(hex(bid,32) and hex(sig,64) and not seen_cursor[cursor],"Invalid or repeated membership cursor.")
      seen_cursor[cursor]=true;after=cursor
    end
    error("Account membership exceeds the qualified archive bound.",0)
  end
  local function same_post(d,r)
    if not d or not r or d.posted~=true or d.exact_money~=true or r.exact_money~=true or r.lines_captured~=true or r.action~="post" or r.document_id~=d.id then return false end
    for k in ("doc_type_id amount_minor vat_minor total_minor number date"):gmatch("%S+")do if d[k]==nil or d[k]~=r[k] then return false end end
    return true
  end
  local function archive_witness(book_profile)
    local states={import_attachments={},issued_originals={},supplier_originals={}}
    local docs,revs,party,rev_docs,links,issued,suppliers,hashes,sources={},{},{},{},{},{},{},{},{}
    local entries,rev_entries,lines,rev_lines={},{},{},{}
    local source_memory=0
    local function supplier_post(d,r)
      for _,group in ipairs({entries[d.id] or {},rev_entries[r.id] or {}})do
        if #group~=2 then return nil end
        local net,tax=false,false
        for _,e in ipairs(group)do
          if e.exact_money~=true or (e.currency_id or 0)~=0 or e.source_inactive==true or e.source_currencies_set==true or e.credit_id~=12 or e.credit_subconto_id~=d.counterparty_id or e.date~=d.date or math.type(e.amount_minor)~="integer" or e.amount~=e.amount_minor/100.0 then return nil end
          if e.debit_id==30 and e.amount_minor==d.amount_minor and not net then net=true
          elseif e.debit_id==11 and e.amount_minor==d.vat_minor and not tax then tax=true else return nil end
        end
        if not net or not tax then return nil end
      end
      local a,b=lines[d.id] or {},rev_lines[r.id] or {};if #a~=1 or #b~=1 then return nil end;a,b=a[1],b[1]
      if b.source_line_id~=a.id or a.vat_rate_id~=1 or b.vat_rate_id~=1 then return nil end
      for k in ("item_id quantity_milli price_minor amount_minor vat_minor total_minor"):gmatch("%S+")do if a[k]==nil or a[k]~=b[k] then return nil end end
      for k in ("amount_minor vat_minor total_minor"):gmatch("%S+")do if a[k]~=d[k] then return nil end end
      return b
    end
    local W={}
    function W.row(t,v)
      if t=="documents" then docs[v.id]=select_fields(v,"id posted exact_money doc_type_id amount_minor vat_minor total_minor number date correction_of counterparty_id currency_id import_source supply_kind tax_scheme supply_date tax_date due_date")
      elseif t=="posting_revisions" then revs[v.id]=select_fields(v,"id document_id exact_money lines_captured action doc_type_id amount_minor vat_minor total_minor number date counterparty_id");grouped(rev_docs,v.document_id,v.id)
      elseif t=="counterparties" then party[v.id]=true
      elseif t=="reversal_links" then grouped(links,v.reversal_id,{v.original_id,v.revision_id})
      elseif t=="entries" or t=="revision_entries" then grouped(t=="entries" and entries or rev_entries,t=="entries" and v.document_id or v.revision_id,select_fields(v,"debit_id credit_id credit_subconto_id amount_minor exact_money currency_id source_inactive source_currencies_set amount date"))
      elseif t=="doc_lines" or t=="revision_lines" then grouped(t=="doc_lines" and lines or rev_lines,t=="doc_lines" and v.document_id or v.revision_id,select_fields(v,"id source_line_id item_id vat_rate_id quantity_milli price_minor amount_minor vat_minor total_minor")) end
      if parents[t] then
        local reason=t=="import_attachments" and (v.unavailable or "") or "";require_(type(reason)=="string")
        local unavailable=reason~="";integer(v.size,0,math.maxinteger)
        require_(unavailable or hex(v.sha256,64),"Invalid retained original digest.")
        require_(not states[t][v.id],"Duplicate original.")
        local state={size=v.size,sha=v.sha256,unavailable=unavailable,bytes=0,ordinal=0,hash=T.hashBegin()}
        if t~="import_attachments" then
          local d,r=docs[v.document_id],revs[v.posting_revision_id]
          require_(v.size>0 and v.size<=1024*1024 and same_post(d,r),"Invalid exact original posting identity.")
          if t=="issued_originals" then
            require_(not issued[d.id] and v.configuration==book_profile and math.type(v.form_id)=="integer" and v.form_id>0 and hex(v.template_sha256,64),"Invalid issued metadata.")
            for k in ("form_name filename issued_utc document_number document_date"):gmatch("%S+")do require_(nonempty(v[k]),"Missing issued metadata.")end
            require_(v.document_number==d.number and v.document_date==d.date,"Issued original document identity changed.")
            issued[d.id]={r.id,v.configuration,d.correction_of or 0}
          else
            local source=J.encode({v.supplier_vat,v.source_number});local rv=rev_docs[d.id] or {}
            require_(book_profile=="de-2026" and not suppliers[d.id] and party[v.counterparty_id] and v.counterparty_id==d.counterparty_id and #rv==1 and rv[1]==r.id and d.doc_type_id==16 and (d.currency_id or 0)==0 and (d.import_source or "")=="" and (d.correction_of or 0)==0 and d.supply_kind=="de_consultancy" and d.tax_scheme=="ordinary" and d.supply_date==d.date and d.tax_date==d.date and v.issue_date==d.date and v.due_date==d.due_date,"Invalid supplier original identity.")
            for k in ("amount_minor vat_minor total_minor"):gmatch("%S+")do require_(math.type(d[k])=="integer" and d[k]>0) end
            for k in ("recorded_utc source_number supplier_vat supplier_name buyer_vat buyer_name item_name"):gmatch("%S+")do require_(nonempty(v[k]),"Missing supplier metadata.")end
            require_(v.supplier_vat~=v.buyer_vat and not hashes[v.sha256] and not sources[source],"Duplicate supplier source.")
            state.line=require_(supplier_post(d,r),"Invalid exact supplier posting and revision lines.");state.receipt=v;state.parts={}
            suppliers[d.id]=true;hashes[v.sha256]=true;sources[source]=true
          end
        elseif not unavailable then require_(v.size<=8*1024*1024,"Import attachment exceeds native bound.")end
        states[t][v.id]=state
      elseif chunks[t] then
        local rel=chunks[t];local state=states[rel[1]][v[rel[2]]]
        require_(state and not state.unavailable and math.type(v.ordinal)=="integer" and v.ordinal==state.ordinal,"Invalid or out-of-order original chunk.")
        local expected=math.min(1533,state.size-state.bytes);require_(expected>0 and type(v.data)=="string")
        local bytes=T.blobDecode(v.data,expected);T.hashUpdate(state.hash,bytes);state.bytes=state.bytes+#bytes;state.ordinal=state.ordinal+1
        if state.parts then
          source_memory=source_memory+#bytes;require_(source_memory<=8*1024*1024,"Too many interleaved supplier sources.")
          state.parts[#state.parts+1]=bytes
          if state.bytes==state.size then
            local source=table.concat(state.parts);T.supplierSource(source,state.receipt,state.line)
            source_memory=source_memory-#source;state.parts=nil;state.receipt=nil;state.line=nil
          end
        end
      end
    end
    function W.finish()
      for id,v in pairs(issued)do
        if v[3]>0 then local source=issued[v[3]];local refs=links[id] or {}
          require_(source and source[2]==v[2] and #refs==1 and refs[1][1]==v[3] and refs[1][2]==source[1],"Invalid issued correction source identity.")end
      end
      local result={}
      for t,rows in pairs(states)do local n=0
        for _,s in pairs(rows)do n=n+1
          if s.unavailable then require_(s.bytes==0 and s.ordinal==0)
          else require_(s.bytes==s.size and T.hashFinish(s.hash)==s.sha and not s.parts,"Incomplete or changed retained original.")end
        end
        result[t]=n
      end
      require_(source_memory==0);return result
    end
    return W
  end
  local table_order,archive_order,chunk_order={},{},{}
  for t in pairs(fields)do local list=parents[t] and archive_order or chunks[t] and chunk_order or table_order;list[#list+1]=t end
  table.sort(table_order);table.sort(archive_order);table.sort(chunk_order)
  for _,list in ipairs({archive_order,chunk_order})do for _,t in ipairs(list)do table_order[#table_order+1]=t end end
  local whole=T.hashBegin();local summaries=A();local total_rows,total_bytes=0,0
  local function emit(record,manifest,book_hash)
    local raw=J.encode(record).."\n";total_bytes=total_bytes+#raw;require_(total_bytes<=MAX_BYTES,"Account archive byte bound exceeded.")
    T.hashUpdate(whole,raw);if book_hash then T.hashUpdate(book_hash,raw)end;write(raw,manifest==true)
  end
  local before=membership();local schema_hash=T.sha(J.encode(schema))
  emit({type="header",format=FORMAT,scope="committed_cloud_books_only",schema_sha256=schema_hash})
  for _,member in ipairs(before)do
    local b,r,p=member.b,member.r,member.profile
    local meta=object(call("account_export_open",{b=b,r=r}),{b=true,r=true,profile=true,root=true,counts=true})
    require_(meta.b==b and meta.r==r and meta.profile==p,"Book changed; restart account archive.");valid_root(meta.root)
    object(meta.counts);local count=0
    for t,n in pairs(meta.counts)do require_(fields[t],"Unexpected native table count.");count=count+integer(n,0,MAX_ROWS) end
    for t in pairs(fields)do require_(meta.counts[t]~=nil,"Missing current native table.")end
    require_(meta.counts.organizations==1 and total_rows+count<=MAX_ROWS,"Account row bound or organization mismatch.")
    local witness=archive_witness(p);local book_hash=T.hashBegin();local book_rows=0
    emit({type="book",b=b,r=r,profile=p,root=meta.root,counts=meta.counts},false,book_hash)
    for _,t in ipairs(table_order)do
      emit({type="table",name=t,count=meta.counts[t]},false,book_hash)
      local seen,after,last,n={},nil,0,0
      while true do
        local req={b=b,r=r,t=t,after=after};local rows=array(object(call("account_export_page",req),{rows=true}).rows,24)
        if #rows==0 then break end
        for _,entry in ipairs(rows)do
          object(entry,{o=true,v=true});local order=integer(entry.o);local v=entry.v;validate_row(t,v)
          if t=="organizations" then require_(v.country_code==p:sub(1,2):upper(),"Wrong own organization profile.")end
          require_(not seen[v.id] and order>last and n<meta.counts[t],"Duplicate, unordered or excess native row.")
          seen[v.id]=true;last=order;after=v.id;n=n+1;book_rows=book_rows+1;total_rows=total_rows+1
          witness.row(t,v);emit({type="row",table=t,order=order,value=v},false,book_hash)
        end
      end
      require_(n==meta.counts[t],"Incomplete native table archive.")
    end
    local summary={b=b,r=r,profile=p,rows=book_rows,sha256=T.hashFinish(book_hash),archives=witness.finish()}
    local ending={type="book_end"};for k,v in pairs(summary)do ending[k]=v end;emit(ending);summaries[#summaries+1]=summary
  end
  require_(J.encode(membership())==J.encode(before),"Committed membership or revision changed; discard account archive.")
  emit({type="manifest",format=FORMAT,scope="committed_cloud_books_only",schema_sha256=schema_hash,books=summaries,rows=total_rows,book_count=#before},true)
  return T.hashFinish(whole)
end
