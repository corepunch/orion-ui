-- Review exact stored domestic taxable invoice rows against their native
-- posting evidence. A reconciliation is not a tax return or legal rate review.
local profiles={
  ["de-2026"]={country="DE",currency="EUR",sales={outgoing_invoice=true},purchases={incoming_invoice=true,consultancy_purchase=true},tax_accounts={"1571","1576","1771","1776"},review_accounts={"1780"}},
  ["gb-2026"]={country="GB",currency="GBP"},["ie-2026"]={country="IE",currency="EUR"},
  ["nz-2026"]={country="NZ",currency="NZD"},["mt-2026"]={country="MT",currency="EUR"},
}
local function must(ok,reason) if not ok then error(reason,0) end end
local function sum(a,b)
  must(math.type(a)=="integer" and math.type(b)=="integer" and a>=0 and b>=0 and a<=math.maxinteger-b,"Minor-unit sum outside supported range")
  return a+b
end
local function minor(row,field)
  local n=row[field.."_minor"]
  must(math.type(n)=="integer" and n>=0 and row[field]==n/100,"Inconsistent exact stored amount")
  return n
end
local function key(...) return table.concat({...},":") end
local function index(rows)
  local map={};for _,r in ipairs(rows) do must(not map[r.id],"Duplicate native record ID");map[r.id]=r end;return map
end
local function grouped(rows,field)
  local map={};for _,r in ipairs(rows) do local id=r[field];map[id]=map[id] or {};map[id][#map[id]+1]=r end;return map
end
local function equal(a,b,fields)
  for _,f in ipairs(fields) do if a[f]~=b[f] then return false end end;return true
end
local function integer_multiset(rows,signature)
  local map={};for _,r in ipairs(rows) do local k=signature(r);map[k]=(map[k] or 0)+1 end;return map
end
local function same(a,b)
  for k,v in pairs(a) do if b[k]~=v then return false end end
  for k,v in pairs(b) do if a[k]~=v then return false end end
  return true
end
local line_fields={"item_id","vat_rate_id","quantity","price","amount","vat","total","quantity_milli","price_minor","amount_minor","vat_minor","total_minor",
 "commodity_code","origin_code","origin_name","customs_reference","tracking_unit_code","tracking_unit_name","tracking_quantity","tracking_value","is_traceable"}
local entry_fields={"debit_id","credit_id","debit_subconto_id","credit_subconto_id","debit_subconto2_id","debit_subconto3_id","credit_subconto2_id","credit_subconto3_id",
 "debit_tax_set","debit_tax_minor","debit_permanent_minor","debit_temporary_minor","credit_tax_set","credit_tax_minor","credit_permanent_minor","credit_temporary_minor",
 "currency_id","date","quantity","currency_amount","amount","content","exact_money","amount_minor","quantity_milli"}
local function signature(e)
  local s={};for _,f in ipairs(entry_fields) do local v=tostring(e[f]);s[#s+1]=#v..":"..v end;return table.concat(s,"|")
end
-- Compare a reversal with the inverse of the actual original. The posting
-- date and journal narration legitimately differ; the signed accounting
-- dimensions, exact amount and quantity must not.
local inverse_field={debit_id="credit_id",credit_id="debit_id"}
for _,suffix in ipairs({"subconto_id","subconto2_id","subconto3_id","tax_set","tax_minor","permanent_minor","temporary_minor"}) do
  inverse_field["debit_"..suffix]="credit_"..suffix
  inverse_field["credit_"..suffix]="debit_"..suffix
end
local function movement_signature(e,invert)
  local s={}
  for _,f in ipairs(entry_fields) do
    if f~="date" and f~="content" then
      local v=tostring(e[invert and inverse_field[f] or f]);s[#s+1]=#v..":"..v
    end
  end
  return table.concat(s,"|")
end
local revision_fields={"doc_type_id","number","date","amount_minor","vat_minor","total_minor","amount","vat","total"}
local function matching_native_post(d,revs)
  must(#revs==1,"Missing or ambiguous posting revision")
  local rev=revs[1]
  must(rev.action=="post" and rev.exact_money and rev.lines_captured and rev.recorded_utc~="" and equal(d,rev,revision_fields),
      "Original posting revision differs from document")
  return rev
end
local function is_exact_domestic_entry(e,d)
  return e.exact_money and not e.source_inactive and not e.source_currencies_set and e.currency_id==0 and
    e.debit_currency_id==0 and e.credit_currency_id==0 and e.date==d.date
end
local function totals()return {documents=0,net_minor=0,vat_minor=0,gross_minor=0} end
local function accrue(x,n,v,g)
  x.net_minor=sum(x.net_minor,n);x.vat_minor=sum(x.vat_minor,v);x.gross_minor=sum(x.gross_minor,g)
end
local function money(v) return string.format("%d.%02d",v//100,v%100) end
local function esc(v)return (tostring(v):gsub("&","&amp;"):gsub("<","&lt;"):gsub(">","&gt;"):gsub('"',"&quot;")) end
local function render(r)
  local out={[[<!doctype html><html lang="en"><head><meta charset="utf-8"><title>Exact tax reconciliation</title><style>
body{font:13px system-ui,sans-serif;margin:26px;color:#18242e}h1{font-size:24px;color:#193b56}h2{font-size:17px;margin-top:24px}p{line-height:1.55}.small{color:#455a6b}table{border-collapse:collapse;width:100%;margin-bottom:20px}th,td{text-align:right;border-bottom:1px solid #d5dfe6;padding:6px;vertical-align:top}th:first-child,td:first-child{text-align:left}th{background:#edf3f7}.warn{color:#8f2f25;background:#fff2df;padding:12px}.ok{color:#284b39;background:#ebf3ee;padding:10px}@page{size:A4 landscape;margin:9mm}@media print{body{margin:8px}tr{page-break-inside:avoid}thead{display:table-header-group}}
</style></head><body><h1>Exact ]]..r.tax_name..[[ reconciliation — review only</h1>]]}
  out[#out+1]="<p><b>"..esc(r.organization).." • "..r.currency.." • "..r.period_from.." through "..r.period_to.."</b><br>"..r.configuration.." · current posted native records; not a historical database snapshot.</p>"
  if #r.omissions>0 then out[#out+1]="<p class=\"warn\"><b>INCOMPLETE — "..#r.omissions.." omitted or unreconciled document(s) / source identities.</b> Do not use these amounts as a tax liability or filing total. Review the source IDs below.</p>"
  else out[#out+1]="<p class=\"ok\">No unmatched records found in the selected, supported scope. This is still a restricted working paper, not statutory completeness or filing approval.</p>" end
  out[#out+1]="<p>Only current posted, exact domestic taxable invoices with matching original posting line and entry snapshots are included. Displayed rate IDs are the recorded native identifiers; no tax rate is calculated again from the current catalog. Tax-period and booking-period totals differ legitimately when the recorded dates differ.</p>"
  out[#out+1]="<table><thead><tr><th rowspan=\"2\">Book · stored rate ID</th><th colspan=\"4\">By recorded tax date</th><th colspan=\"4\">By GL booking date</th></tr><tr><th>Docs</th><th>Net</th><th>Tax</th><th>Gross</th><th>Docs</th><th>Net</th><th>Tax</th><th>Gross</th></tr></thead><tbody>"
  for _,b in ipairs(r.groups) do
    out[#out+1]="<tr><td>"..(b.book==1 and "Outgoing" or "Incoming").." · #"..b.vat_rate_id.."</td>"
    for _,v in ipairs({b.tax,b.booking}) do out[#out+1]="<td>"..v.documents.."</td><td>"..money(v.net_minor).."</td><td>"..money(v.vat_minor).."</td><td>"..money(v.gross_minor).."</td>" end
    out[#out+1]="</tr>"
  end
  if #r.groups==0 then out[#out+1]="<tr><td colspan=\"9\">No qualified exact source rows for this period.</td></tr>" end
  out[#out+1]="</tbody></table><h2>Qualified original posting references</h2><table><thead><tr><th>Document / snapshot</th><th>Book</th><th>Tax date</th><th>Booking date</th><th>Tax scope</th><th>Booking scope</th><th>Net</th><th>Tax</th><th>Gross</th></tr></thead><tbody>"
  for _,d in ipairs(r.documents) do out[#out+1]="<tr><td>"..esc(d.number).." (#"..d.id..") · revision #"..d.revision_id.."</td><td>"..(d.book==1 and "Out" or "In").."</td><td>"..d.tax_date.."</td><td>"..d.booking_date.."</td><td>"..(d.tax_in_period and "Included" or "Outside").."</td><td>"..(d.booking_in_period and "Included" or "Outside").."</td><td>"..money(d.net_minor).."</td><td>"..money(d.vat_minor).."</td><td>"..money(d.gross_minor).."</td></tr>" end
  out[#out+1]="</tbody></table>"
  if #r.corrections>0 then
    out[#out+1]=[[<h2>Verified linked accounting reversals — not credit notes</h2><p>The posting and its inverse reconcile. Neither the reversal booking date nor the original rate ID establishes a legal adjustment period. Original invoice totals are shown unchanged in their recorded period; no reversal is netted into the tax or GL subtotal.</p><table><thead><tr><th>Original / revision</th><th>Original tax date</th><th>Reversal / revision</th><th>Reversal booking</th><th>Recorded rate ID</th><th>Original net</th><th>Original tax</th><th>Original gross</th></tr></thead><tbody>]]
    for _,c in ipairs(r.corrections) do
      for _,b in ipairs(c.rates) do
        out[#out+1]="<tr><td>"..esc(c.original_number).." (#"..c.original_id..") · #"..c.original_revision_id..
          "</td><td>"..c.original_tax_date.."</td><td>"..esc(c.reversal_number).." (#"..c.reversal_id..") · #"..c.reversal_revision_id..
          "</td><td>"..c.reversal_booking_date.."</td><td>#"..b.vat_rate_id.."</td><td>"..money(b.net_minor)..
          "</td><td>"..money(b.vat_minor).."</td><td>"..money(b.gross_minor).."</td></tr>"
      end
    end
    out[#out+1]="</tbody></table>"
  end
  if #r.omissions>0 then
    out[#out+1]="<h2>Excluded or unmatched source identities</h2><table><thead><tr><th>Document</th><th>Recorded tax date</th><th>Booking date</th><th>Reason</th></tr></thead><tbody>"
    for _,d in ipairs(r.omissions) do
      local detail=esc(d.reason)
      if #d.entry_ids>0 then detail=detail.."<br>Unreconciled tax-account GL IDs: "..table.concat(d.entry_ids,", ")..(d.unmatched_entries>#d.entry_ids and " (first 32 known IDs)" or "") end
      out[#out+1]="<tr class=\"warn\"><td>"..esc(d.number).." (#"..d.id..")</td><td>"..esc(d.tax_date).."</td><td>"..esc(d.booking_date).."</td><td>"..detail.."</td></tr>"
    end
    out[#out+1]="</tbody></table>"
  end
  out[#out+1]="<p class=\"small\">No deduction, exemption, statutory correction, refund, foreign exchange or government submission is inferred. Reconcile all omitted documents, tax-account adjustments and actual legal eligibility with the original evidence before preparing a return.</p></body></html>"
  return table.concat(out,"\n")
end
return function(params)
  local first=ledger.invoice.date(params.date_from,"Start of review")
  local last=ledger.invoice.date(params.date_to,"End of review")
  must(first<=last,"Period starts after it ends")
  local function date_ok(v)return pcall(ledger.invoice.date,v,"Recorded date") end
  local function within(v)return date_ok(v) and v>=first and v<=last end
  local cfg=assert(ledger.find("cfg","settings",1));local q=profiles[cfg.code];must(q,"This configuration has no reviewed exact tax paper")
  must(cfg.currency_code==q.currency,"Functional currency changed")
  local orgs=ledger.fetch("ib","organizations");must(#orgs==1 and orgs[1].id==1,"Select a single reviewed organization")
  local org=orgs[1];local parties=index(ledger.fetch("ib","counterparties"));local types=index(ledger.fetch("cfg","doc_types"));local rates=index(ledger.fetch("cfg","vat_rates"));local account=index(ledger.fetch("cfg","accounts"));
  local tax_accounts={};for _,code in ipairs(q.tax_accounts or {"1200","2100"}) do
    local found=false;for id,a in pairs(account) do if a.code==code then found=true;tax_accounts[id]=true elseif a.code:sub(1,#code+1)==code.."." then tax_accounts[id]=true end end
    must(found,"Reviewed tax account missing: "..code)
  end
  local coverage={};for id in pairs(tax_accounts) do coverage[id]=true end
  for _,code in ipairs(q.review_accounts or {}) do
    for id,a in pairs(account) do if a.code==code or a.code:sub(1,#code+1)==code.."." then coverage[id]=true end end
  end
  local allowed={[1]=q.sales or {sale=true},[2]=q.purchases or {purchase=true}}
  local r={format="html",configuration=cfg.code,currency=cfg.currency_code,tax_name=q.country=="NZ" and "GST" or "VAT",organization=org.name,period_from=first,period_to=last,
    groups={},documents={},omissions={},corrections={}}
  local docs=ledger.fetch("ib","documents");local doc_by=index(docs);local lines=grouped(ledger.fetch("ib","doc_lines"),"document_id");local live=grouped(ledger.fetch("ib","entries"),"document_id")
  local revisions=grouped(ledger.fetch("ib","posting_revisions"),"document_id");local captured=grouped(ledger.fetch("ib","revision_lines"),"revision_id");local saved=grouped(ledger.fetch("ib","revision_entries"),"revision_id")
  local links=ledger.fetch("ib","reversal_links")
  local original_links=grouped(links,"original_id");local reversal_links=grouped(links,"reversal_id")
  local claimed_reversals={}
  for _,d in ipairs(docs) do
    if d.correction_of>0 and d.posted then
      local a=claimed_reversals[d.correction_of] or {};claimed_reversals[d.correction_of]=a;a[#a+1]=d
    end
  end
  local function want_account(rate,t,book,tax)
    local a=0
    if t.auto_accounts then a=book==1 and (tax and rate.output_tax_id or rate.revenue_id) or (tax and rate.input_tax_id or rate.expense_id) end
    if a==0 then a=book==1 and (tax and t.vat_credit_id or t.credit_id) or (tax and t.vat_debit_id or t.debit_id) end
    must(a>0 and account[a],"Posting-account mapping changed")
    if tax then must(tax_accounts[a],"Posted tax account not in the reviewed scope") end
    return a
  end
  local function verify(d,t)
    must(allowed[t.vat_book] and allowed[t.vat_book][t.code] and t.form=="document" and t.base=="net" and not t.settlement_reversal and (t.cost_debit_id==0 or t.cost_credit_id==0),"Unsupported document type or accounting policy")
    must(d.correction_of==0 and not reversal_links[d.id],"Correction document cannot be counted as an original invoice")
    must(d.import_source=="" and d.exact_money,"Legacy/imported or non-exact document")
    must(d.currency_id==0 and d.tax_scheme=="ordinary","Foreign currency or unsupported tax scheme")
    local party=parties[d.counterparty_id];must(org.country_code==q.country and party and party.country_code==q.country,"Domestic party evidence incomplete")
    must(date_ok(d.tax_date) and date_ok(d.date),"Missing or invalid explicit tax/booking date")
    local rev=matching_native_post(d,revisions[d.id] or {})
    local ls,cs=lines[d.id] or {},captured[rev.id] or {};must(#ls>0 and #ls==#cs,"Original line snapshot missing or incomplete")
    local current=index(ls);local seen={};local per_rate={};local expected={};local net,tax,gross=0,0,0;local book=t.vat_book
    local function expect(dr,cr,n)
      must(dr>0 and cr>0 and account[dr] and account[cr],"Unknown posting accounts")
      if n>0 then local k=key(dr,cr,n);expected[k]=(expected[k] or 0)+1 end
    end
    for _,l in ipairs(cs) do
      local src=current[l.source_line_id];must(src and not seen[l.source_line_id] and equal(src,l,line_fields),"Original line snapshot differs from live line")
      seen[l.source_line_id]=true
      local rate=rates[l.vat_rate_id];must(rate and rate.rate>0,"Unsupported zero/exempt/missing recorded rate")
      local amount,vat,total=minor(l,"amount"),minor(l,"vat"),minor(l,"total")
      must(amount>0 and total==sum(amount,vat) and math.type(l.quantity_milli)=="integer" and l.quantity_milli>0 and math.type(l.price_minor)=="integer" and l.price_minor>0 and l.quantity==l.quantity_milli/1000 and l.price==l.price_minor/100,"Invalid exact original line basis")
      net=sum(net,amount);tax=sum(tax,vat);gross=sum(gross,total)
      local b=per_rate[l.vat_rate_id] or totals();per_rate[l.vat_rate_id]=b;accrue(b,amount,vat,total)
      local na=want_account(rate,t,book,false);local ta=want_account(rate,t,book,true)
      if book==1 then expect(t.debit_id,na,amount);expect(t.vat_debit_id,ta,vat)
      else expect(na,t.credit_id,amount);expect(ta,t.vat_credit_id,vat) end
    end
    must(net==minor(d,"amount") and tax==minor(d,"vat") and gross==minor(d,"total") and gross==sum(net,tax),"Header totals do not reconcile to original posting lines")
    local actual=live[d.id] or {};local snap=saved[rev.id] or {}
    must(#actual>0 and #actual==#snap,"Missing or incomplete original GL evidence")
    for _,e in ipairs(actual) do
      must(is_exact_domestic_entry(e,d),"Inexact, foreign or mismatched actual GL movement")
      must(minor(e,"amount")>0 and (book==1 and e.debit_subconto_id==d.counterparty_id or book==2 and e.credit_subconto_id==d.counterparty_id),"GL amount or settlement-party identity mismatch")
    end
    must(same(integer_multiset(actual,signature),integer_multiset(snap,signature)),"Current GL differs from original posting snapshot")
    must(same(expected,integer_multiset(actual,function(e)return key(e.debit_id,e.credit_id,e.amount_minor) end)),"Stored lines do not reconcile to recorded net and tax GL pairs")
    return {id=d.id,number=d.number,revision_id=rev.id,book=book,tax_date=d.tax_date,booking_date=d.date,
      tax_in_period=within(d.tax_date),booking_in_period=within(d.date),net_minor=net,vat_minor=tax,gross_minor=gross,rates=(function() local out={};for id,b in pairs(per_rate) do b.vat_rate_id=id;out[#out+1]=b end;table.sort(out,function(a,b)return a.vat_rate_id<b.vat_rate_id end);return out end)()}
  end
  local function check_reversal(d,v)
    local links_for=original_links[d.id] or {}
    local claimed=claimed_reversals[d.id] or {}
    local link=links_for[1];local reverse=claimed[1]
    must(#links_for==1 and #claimed==1 and #(reversal_links[reverse.id] or {})==1 and reverse.id==link.reversal_id
      and link.revision_id==v.revision_id and not original_links[reverse.id],"Missing, ambiguous or mismatched native reversal link")
    local t=types[reverse.doc_type_id]
    must(t and t.form=="operation" and t.vat_book==0 and reverse.exact_money and reverse.import_source==""
      and reverse.currency_id==0 and reverse.bank_account_id==0 and date_ok(reverse.date) and reverse.date>=d.date,
      "Unsupported reversal document or booking date")
    local rev=matching_native_post(reverse,revisions[reverse.id] or {})
    local actual=live[reverse.id] or {};local snap=saved[rev.id] or {};local orig=live[d.id] or {}
    must(#(lines[reverse.id] or {})==0 and #(captured[rev.id] or {})==0 and #actual==#orig and #actual==#snap,
      "Mismatched original/reversal movement counts")
    for _,e in ipairs(actual) do
      must(is_exact_domestic_entry(e,reverse) and minor(e,"amount")>0,"Invalid actual reversal movement")
    end
    must(same(integer_multiset(actual,signature),integer_multiset(snap,signature)) and
      same(integer_multiset(actual,movement_signature),integer_multiset(orig,function(e)return movement_signature(e,true) end)),
      "Reversal GL is not the exact inverse of the original posting")
    return {original_id=d.id,original_number=v.number,original_tax_date=v.tax_date,original_revision_id=v.revision_id,
      reversal_id=reverse.id,reversal_number=reverse.number,reversal_revision_id=rev.id,reversal_booking_date=reverse.date,
      rates=v.rates}
  end
  local known_corrections={}
  local function verify_with_reversal(d,t)
    local v=verify(d,t)
    if original_links[d.id] or claimed_reversals[d.id] then
      local c=check_reversal(d,v)
      must(#r.corrections<10000,"Too many linked reversals for one complete working paper")
      known_corrections[c.reversal_id]=true;r.corrections[#r.corrections+1]=c
    end
    return v
  end
  local by_id,omitted,groups={},{},{}
  local function omit(id,d,reason)
    if omitted[id] then return omitted[id] end
    must(#r.omissions<10000,"Too many source omissions for one complete working paper")
    local row={id=id,number=d and d.number or "Missing source document",tax_date=d and d.tax_date or "",booking_date=d and d.date or "",reason=tostring(reason),unmatched_entries=0,entry_ids={}}
    omitted[id]=row;r.omissions[#r.omissions+1]=row;return row
  end
  for _,d in ipairs(docs) do
    if d.posted then
      local t=types[d.doc_type_id]
      if t and t.vat_book~=0 and (within(d.tax_date) or within(d.date) or not date_ok(d.tax_date) or not date_ok(d.date)) then
        local ok,v=pcall(verify_with_reversal,d,t)
        if ok then
          must(#r.documents<10000,"Too many qualified documents for one complete working paper")
          by_id[d.id]=v;r.documents[#r.documents+1]=v
          for _,b in ipairs(v.rates) do
            local id=b.vat_rate_id;local k=key(v.book,id);local g=groups[k]
            if not g then g={book=v.book,vat_rate_id=id,tax=totals(),booking=totals()};groups[k]=g;r.groups[#r.groups+1]=g end
            for _,side in ipairs({"tax","booking"}) do if v[side.."_in_period"] then local x=g[side];x.documents=x.documents+1;accrue(x,b.net_minor,b.vat_minor,b.gross_minor) end end
          end
        else omit(d.id,d,type(v)=="string" and not v:match("^.-:%d+: ") and v or "Malformed or unsupported native posting evidence") end
      end
    end
  end
  -- Surface the source even when only the later reversal falls in the
  -- selected period. A valid inverse is still an unresolved tax adjustment.
  for _,reverse in ipairs(docs) do
    if reverse.posted and reverse.correction_of>0 and within(reverse.date) and not known_corrections[reverse.id] then
      local d=doc_by[reverse.correction_of]
      local t=d and d.posted and types[d.doc_type_id]
      if t and t.vat_book~=0 and not omitted[d.id] then pcall(verify_with_reversal,d,t) end
    end
  end
  for _,c in ipairs(r.corrections) do
    omit(c.reversal_id,doc_by[c.reversal_id],"Verified inverse posting; separate statutory correction evidence and date required")
  end
  -- A posted VAT-account movement not covered by one of the reconciled
  -- original documents cannot disappear from the booking-side coverage check.
  for id,es in pairs(live) do
    local d=doc_by[id]
    for _,e in ipairs(es) do
      if (not d or d.posted) and not e.source_inactive and (within(e.date) or not date_ok(e.date)) and (coverage[e.debit_id] or coverage[e.credit_id]) and not by_id[id] then
        local o=omit(id,d,"Unmatched or unsupported tax-account GL movement");o.unmatched_entries=o.unmatched_entries+1
        if #o.entry_ids<32 then o.entry_ids[#o.entry_ids+1]=e.id end
      end
    end
  end
  table.sort(r.groups,function(a,b)return a.book==b.book and a.vat_rate_id<b.vat_rate_id or a.book<b.book end)
  table.sort(r.documents,function(a,b)return a.id<b.id end);table.sort(r.omissions,function(a,b)return a.id<b.id end)
  table.sort(r.corrections,function(a,b)return a.reversal_id<b.reversal_id end)
  for _,o in ipairs(r.omissions) do table.sort(o.entry_ids) end
  r.status=#r.omissions>0 and "incomplete" or "qualified_scope_review_only"
  r.document=render(r);return r
end
