-- Restricted country-configuration data reader. Never load/execute the input as Lua.
-- Grammar: return { table = { { field = scalar, ... }, ... }, ... }. Names are
-- identifiers; scalars are quoted UTF-8 strings, finite decimal numbers or booleans.
local M = {}
function M.read(source, schema, chart_only)
  assert(type(source) == "string" and #source <= 2 * 1024 * 1024 and utf8.len(source), "invalid configuration size or UTF-8")
  local pos, size, rows = 1, #source, 0
  local function fail(msg) error(("configuration byte %d: %s"):format(pos, msg), 0) end
  local function ws()
    while pos <= size do
      local c = source:byte(pos)
      if c == 32 or c == 9 or c == 10 or c == 13 then pos = pos + 1
      elseif source:sub(pos,pos+1) == "--" then pos = (source:find("\n",pos+2,true) or size) + 1
      else break end
    end
  end
  local function take(c)
    ws()
    if source:sub(pos,pos+#c-1) ~= c then return false end
    pos = pos + #c
    return true
  end
  local function must(c) if not take(c) then fail("expected " .. c) end end
  local function name()
    ws()
    local s, e = source:find("^[a-z_][a-z0-9_]*",pos)
    if s ~= pos or e-s > 95 then fail("expected identifier") end
    pos = e+1
    return source:sub(s,e)
  end
  local escapes={n="\n",r="\r",t="\t",['"']='"',["\\"]="\\"}
  local function scalar()
    ws()
    if take('"') then
      local chunks, first = {}, pos
      while pos <= size do
        local c=source:sub(pos,pos)
        if c=='"' then chunks[#chunks+1]=source:sub(first,pos-1);pos=pos+1;return table.concat(chunks)
        elseif c=="\\" then
          chunks[#chunks+1]=source:sub(first,pos-1);pos=pos+1
          local v=escapes[source:sub(pos,pos)]
          if not v then fail("invalid string escape") end
          chunks[#chunks+1]=v;pos=pos+1;first=pos
        elseif c:byte()<32 then fail("control byte in string")
        else pos=pos+1 end
      end
      fail("unterminated string")
    end
    if take("true") then return true end
    if take("false") then return false end
    ws()
    local s,e=source:find("^-?%d+%.?%d*[eE][+-]?%d+",pos)
    if s~=pos then s,e=source:find("^-?%d+%.?%d*",pos) end
    if s~=pos or e-s>100 then fail("expected literal, not executable Lua") end
    local v=tonumber(source:sub(s,e))
    if not v or v~=v or v==math.huge or v==-math.huge then fail("invalid or nonfinite number") end
    pos=e+1;return v
  end
  local function check_value(t,k,v,f)
    local n=f.kind
    if n=="boolean" then return type(v)=="boolean" end
    if n=="integer" then return math.type(v)=="integer" and v>=-2147483648 and v<=2147483647 end
    if n=="int64" then return math.type(v)=="integer" end
    if n=="float" or n=="double" then return type(v)=="number" and (n=="double" or math.abs(v)<=3.4028234e38) end
    if type(v)~="string" or v:find("%z") then return false end
    if n=="date" then
      if v=="" then return true end
      local y,m,d=v:match("^(%d%d%d%d)%-(%d%d)%-(%d%d)$");y,m,d=tonumber(y),tonumber(m),tonumber(d)
      if not y or m<1 or m>12 then return false end
      local leap = y%4==0 and (y%100~=0 or y%400==0)
      local days={31,leap and 29 or 28,31,30,31,30,31,31,30,31,30,31}
      return d>=1 and d<=days[m]
    end
    if n=="string" then return #v<f.length end
    fail("unknown declared field type " .. t .. "." .. k)
  end
  local function block(entry)
    must("{")
    if take("}") then return end
    while true do
      entry()
      if take("}") then return end
      must(",");if take("}") then return end
    end
  end
  must("return")
  local result={}
  block(function()
    local t=name();local fields=schema[t]
    if chart_only and t~="accounts" and t~="subconto_kinds" then fail("not an archived chart table") end
    if not fields or result[t] then fail("unknown or repeated table " .. t) end
    must("=")
    local list,ids={},{}
    result[t]=list
    block(function()
      rows=rows+1;if rows>50000 then fail("too many rows") end
      local row={}
      block(function()
        local k=name();local f=fields[k]
        if not f or row[k]~=nil then fail("unknown or repeated field " .. t .. "." .. k) end
        must("=");local v=scalar()
        if not check_value(t,k,v,f) then fail("wrong type/range/width for " .. t .. "." .. k) end
        row[k]=v
      end)
      if math.type(row.id)~="integer" or row.id<1 or ids[row.id] then fail("missing or duplicate positive id in " .. t) end
      ids[row.id]=true;list[#list+1]=row
    end)
  end)
  ws();if pos<=size then fail("unexpected content after return table") end
  if chart_only then
    if not result.accounts or #result.accounts==0 or not result.subconto_kinds then fail("incomplete recovery chart") end
    return result
  end
  if not result.settings or #result.settings~=1 or result.settings[1].id~=1 then fail("one settings row (id=1) required") end
  local opts=result.import_options
  if not opts or #opts~=1 or opts[1].id~=1 then fail("one import_options row (id=1) required") end
  for k in pairs(schema.import_options) do if opts[1][k]==nil then fail("explicit import flag required: " .. k) end end
  local statement_currency={["de-2026"]="EUR",["gb-2026"]="GBP",["ie-2026"]="EUR",["mt-2026"]="EUR"}
  local profile=result.settings[1]
  if opts[1].camt053_v08_preview and (not statement_currency[profile.code] or statement_currency[profile.code]~=profile.currency_code) then
    fail("unsupported profile or currency for camt.053 V08 preview")
  end
  -- Validate references before a package can be selected. A scanner can
  -- propose evidence updates; dates or unlinked URLs alone cannot grant a rule.
  local refs = {}
  for _, r in ipairs(result.regulations or {}) do refs[r.id]=r end
  local classes = {}
  for _,c in ipairs(result.vat_class_windows or {}) do
    for _,k in ipairs({"activity","scope","valid_from","reviewed_through","reviewed_on"}) do
      if not c[k] or not c[k]:match("%S") then fail("missing vat_class_windows." .. k) end
    end
    local evidence=refs[c.source_id];local rate
    for _,r in ipairs(result.vat_rates or {}) do if r.id==c.vat_rate_id then rate=r end end
    if not evidence or not evidence.url or not evidence.url:match("^https://[%w%.%-]+/") or
       not rate or c.valid_from>c.reviewed_through or
       (rate.valid_from and rate.valid_from>c.valid_from) or
       (rate.valid_to and rate.valid_to<c.reviewed_through) then fail("invalid VAT classification window/rate/source") end
    for _,other in ipairs(classes) do
      if c.activity==other.activity and c.valid_from<=other.reviewed_through and other.valid_from<=c.reviewed_through then
        fail("overlapping VAT classification windows")
      end
    end
    classes[#classes+1]=c
  end
  local windows = {}
  for _, w in ipairs(result.workflow_reviews or {}) do
    for _, k in ipairs({"code","family","scope","valid_from","reviewed_through","reviewed_on"}) do
      if not w[k] or not w[k]:match("%S") then fail("missing workflow_reviews." .. k) end
    end
    if w.valid_from>w.reviewed_through then fail("invalid workflow review window") end
    -- These are mutually exclusive versions of a particular workflow family.
    for _, other in ipairs(windows) do
      if w.family==other.family and w.valid_from<=other.reviewed_through and other.valid_from<=w.reviewed_through then
        fail("overlapping workflow review windows")
      end
    end
    windows[#windows+1]=w
    if w.exclusive_form_id then
      local form
      for _,f in ipairs(result.print_forms or {}) do if f.id==w.exclusive_form_id then form=f;break end end
      if not form or (form.doc_type_id or 0)<=0 or (form.valid_from and form.valid_from>w.valid_from) or
         (form.valid_to and form.valid_to<w.reviewed_through) then fail("invalid workflow issue form") end
      for _, other in ipairs(windows) do
        if other~=w and other.exclusive_form_id and other.valid_from<=w.reviewed_through and w.valid_from<=other.reviewed_through then
          for _,f in ipairs(result.print_forms) do
            if f.id==other.exclusive_form_id and f.doc_type_id==form.doc_type_id then fail("ambiguous mandatory output") end
          end
        end
      end
    end
    if not w.rate_source_id then fail("missing workflow rate source") end
    for _, k in ipairs({"rate_source_id","form_source_id","period_source_id"}) do
      if w[k] then
        local r=refs[w[k]]
        if not r or not r.url or not r.url:match("^https://[%w%.%-]+/") then fail("invalid workflow source: " .. k) end
      end
    end
  end
  local evidence_by_workflow={}
  for _,e in ipairs(result.supply_evidence_reviews or {}) do
    local w;for _,r in ipairs(windows) do if r.id==e.workflow_id then w=r end end
    local src=refs[e.source_id]
    if not w or evidence_by_workflow[w.id] or e.currency~=result.settings[1].currency_code or
       not src or not src.url or not src.url:match("^https://[%w%.%-]+/") or
       math.type(e.seller_registration_above_minor)~="integer" or e.seller_registration_above_minor<0 or
       math.type(e.buyer_identification_above_minor)~="integer" or
       e.buyer_identification_above_minor<=e.seller_registration_above_minor then
      fail("invalid supply-evidence thresholds, currency, workflow or source")
    end
    evidence_by_workflow[w.id]=true
  end
  return result
end
return M
