-- A conservative management view of the CURRENT posted general ledger as of
-- an entry booking date. It does not reconstruct historical database state or
-- claim that an unapplied credit belongs to a particular invoice.
local profiles={
  ["de-2026"]={currency="EUR",receivable="1400",payable="1600",sales={outgoing_invoice=true},purchases={incoming_invoice=true,expense_invoice=true}},
  ["gb-2026"]={currency="GBP"},["ie-2026"]={currency="EUR"},
  ["nz-2026"]={currency="NZD"},["mt-2026"]={currency="EUR"},
}
local bins={"not_due","days_1_30","days_31_60","days_61_90","days_over_90","unknown_due"}
local labels={"Not due / due today","1–30 days","31–60 days","61–90 days","Over 90 days","Unknown due date / non-invoice"}
local reasons={{"missing_party","Missing counterparty"},{"legacy_money","Legacy/non-native amount"},{"invalid_minor","Inconsistent minor units"},{"foreign_currency","Foreign/unsupported currency"},{"invalid_date","Invalid booking date"}}
local add=function(a,b)
  assert(math.type(a)=="integer" and math.type(b)=="integer" and a>=0 and b>=0 and a<=math.maxinteger-b,"Aging balance outside exact integer range")
  return a+b
end
local function ordinal(date)
  ledger.invoice.date(date,"Booking or due date")
  local y,m,d=date:match("^(%d%d%d%d)%-(%d%d)%-(%d%d)$");y,m,d=tonumber(y),tonumber(m),tonumber(d)
  local prev=y-1
  local months={0,31,59,90,120,151,181,212,243,273,304,334}
  local leap=(y%4==0 and (y%100~=0 or y%400==0)) and m>2 and 1 or 0
  return 365*prev+prev//4-prev//100+prev//400+months[m]+leap+d
end
local function day_bin(doc,types,wanted,cutoff,party,entry_date)
  local t=types[doc.doc_type_id]
  -- Imported/correction/opening/manual debits are not automatically dated as
  -- ordinary invoices. For an exact ordinary invoice require actual matching
  -- document, counterparty and due-date evidence.
  if not t or not wanted[t.code] or not doc.exact_money or doc.import_source~="" or doc.correction_of~=0 or
     doc.counterparty_id~=party or doc.date~=entry_date or not doc.due_date or doc.due_date=="" then return bins[6] end
  local ok,due=pcall(ordinal,doc.due_date)
  if not ok or doc.due_date<doc.date then return bins[6] end
  local n=cutoff-due
  if n<=0 then return bins[1] elseif n<=30 then return bins[2] elseif n<=60 then return bins[3] elseif n<=90 then return bins[4] else return bins[5] end
end
local function index(rows)
  local by={};for _,r in ipairs(rows) do assert(not by[r.id],"Duplicate ledger identity");by[r.id]=r end;return by
end
local function money(n)
  assert(math.type(n)=="integer" and n>=0)
  return string.format("%d.%02d",n//100,n%100)
end
local function escape(s) return (tostring(s):gsub("&","&amp;"):gsub("<","&lt;"):gsub(">","&gt;"):gsub('"',"&quot;")) end
local function render(result)
  local out={[[<!doctype html><html lang="en"><head><meta charset="utf-8"><title>Debt aging review</title><style>
body{font:13px system-ui,sans-serif;margin:26px;color:#18242e}h1{font-size:24px;color:#193b56}h2{font-size:17px;margin-top:24px}p{line-height:1.55}.small{color:#455a6b}table{border-collapse:collapse;width:100%;margin-bottom:20px}th,td{text-align:right;border-bottom:1px solid #d5dfe6;padding:6px;vertical-align:top}th:first-child,td:first-child{text-align:left}th{background:#edf3f7}.warn{color:#8f2f25;background:#fff2df} @page{size:A4 landscape;margin:9mm} @media print {body{margin:8px}table{page-break-inside:auto}tr{page-break-inside:avoid}thead{display:table-header-group}}
</style></head><body><h1>Debt aging review</h1>]]}
  out[#out+1]="<p><b>"..escape(result.organization).." • "..result.currency.." • booking cutoff "..result.as_of.."</b><br>"..escape(result.configuration).." · current posted ledger; not a historical snapshot, statutory filing or invoice allocation.</p>"
  out[#out+1]="<p class=\"small\">Each amount is from exact stored minor units only. Opposite movements reduce the net general-ledger balance, but their invoice allocation is not established by this report. Where both exist, each age band shows an independent possible range; do not sum range maxima. A blocked party has no reported net or aged amount; unassigned movements are never distributed to other parties. Unknown includes non-invoice and missing/invalid due dates.</p>"
  if #result.rows==0 then out[#out+1]="<p>No current posted movements on these accounts through the cutoff.</p>" end
  for _,side in ipairs({"receivable","payable"}) do
    local count=0;for _,p in ipairs(result.rows) do if p.direction==side then count=count+1 end end
    if count>0 then
      out[#out+1]="<h2>"..side:sub(1,1):upper()..side:sub(2).."s (account "..result.accounts[side]..")</h2><table><thead><tr><th>Counterparty / status</th><th>Gross trade movements</th><th>Offset-direction movements</th><th>Net ledger debt</th><th>Offset excess</th>"
      for _,title in ipairs(labels) do out[#out+1]="<th>"..title.."</th>" end
      out[#out+1]="</tr></thead><tbody>"
      for _,p in ipairs(result.rows) do if p.direction==side then
        local name=escape(p.name).."<br>Party #"..p.counterparty_id
        if p.status=="blocked" then
          local why={};for _,r in ipairs(reasons) do if p.reasons[r[1]] then why[#why+1]=r[2].." ("..p.reasons[r[1]]..")" end end
          local limited=p.unknown_movements>#p.unknown_entry_ids and " (first 32 known IDs)" or ""
          out[#out+1]="<tr class=\"warn\"><td>"..name.."</td><td colspan=\"10\">Review required: "..table.concat(why,"; ")..". Entry IDs: "..table.concat(p.unknown_entry_ids,", ")..limited.."</td></tr>"
        else
          out[#out+1]="<tr><td>"..name.."<br>"..(p.status=="range_required" and "Unattributed offset — ranges" or "Exact net bands").."</td>"
          for _,k in ipairs({"raised_minor","opposite_minor","net_due_minor","excess_minor"}) do out[#out+1]="<td>"..money(p[k]).."</td>" end
          for _,k in ipairs(bins) do
            local b=p.buckets[k];local text=money(b.minimum_minor)
            if b.minimum_minor~=b.maximum_minor then text=text.."–"..money(b.maximum_minor) end
            out[#out+1]="<td>"..text.."</td>"
          end
          out[#out+1]="</tr>"
        end
      end end
      out[#out+1]="</tbody></table>"
    end
  end
  out[#out+1]="<p class=\"small\">Read-only review. Reconcile unmatched credits, advances, reversals, contractual restrictions and actual invoice references before using these figures for collections or payment decisions.</p></body></html>"
  return table.concat(out,"\n")
end
return function(params)
  local as_of=ledger.invoice.date(params.as_of,"Aging cutoff date");local cutoff=ordinal(as_of)
  local cfg=assert(ledger.find("cfg","settings",1));local q=assert(profiles[cfg.code],"This configuration has no reviewed debt aging profile")
  assert(cfg.currency_code==q.currency,"Unexpected functional currency")
  local orgs=ledger.fetch("ib","organizations");assert(#orgs==1 and orgs[1].id==1,"Select a single reviewed organization")
  local result={format="html",configuration=cfg.code,currency=q.currency,as_of=as_of,organization=orgs[1].name,
    accounts={receivable=q.receivable or "1100",payable=q.payable or "2000"},rows={}}
  local wanted={receivable=q.sales or {sale=true},payable=q.purchases or {purchase=true}}
  local account_sides={};local types=index(ledger.fetch("cfg","doc_types"));local kinds=index(ledger.fetch("cfg","subconto_kinds"))
  local found={}
  for _,a in ipairs(ledger.fetch("cfg","accounts")) do
    for side,code in pairs(result.accounts) do
      -- No extra groups are inferred; dot descendants must use the same simple
      -- counterparty-only analytics and domestic currency treatment.
      if a.code==code or a.code:sub(1,#code+1)==code.."." then
        local kind=kinds[a.subconto_kind_id]
        assert(kind and kind.table=="counterparties" and not a.currency and a.subconto2_kind_id==0 and a.subconto3_kind_id==0,"Unsupported settlement-account analytics: "..a.code)
        account_sides[a.id]=side;if a.code==code then found[side]=true end
      end
    end
  end
  assert(found.receivable and found.payable,"Reviewed account groups missing")
  for side,w in pairs(wanted) do
    for code in pairs(w) do
      local matched=false
      for _,t in pairs(types) do if t.code==code and t.vat_book==(side=="receivable" and 1 or 2) and
          account_sides[side=="receivable" and t.debit_id or t.credit_id]==side and not t.settlement_reversal then matched=true end end
      assert(matched,"Reviewed invoice type/account changed: "..code)
    end
  end
  local docs=index(ledger.fetch("ib","documents"));local parties=index(ledger.fetch("ib","counterparties"));local groups={receivable={},payable={}}
  local function movement(e,doc,side,party,raising)
    local g=groups[side];local id=party or 0
    assert(math.type(id)=="integer" and id>=0,"Invalid counterparty ID")
    if not g[id] then
      assert(#result.rows<5000,"Too many counterparty groups for one complete aging review")
      local p={direction=side,counterparty_id=id,name=parties[id] and parties[id].name or "Unassigned counterparty",
        raised_minor=0,opposite_minor=0,unknown_movements=0,unknown_entry_ids={},reasons={},buckets={}}
      for _,b in ipairs(bins) do p.buckets[b]={gross_minor=0} end
      g[id]=p;result.rows[#result.rows+1]=p
    end
    local p=g[id]
    local bad=false
    local function refuse(code) p.reasons[code]=(p.reasons[code] or 0)+1;bad=true end
    if not parties[id] then refuse("missing_party") end
    if not e.exact_money then refuse("legacy_money")
    elseif math.type(e.amount_minor)~="integer" or e.amount_minor<0 or e.amount~=e.amount_minor/100 then refuse("invalid_minor") end
    if e.currency_id~=0 or e.source_currencies_set or doc.currency_id~=0 or e.debit_currency_id~=0 or e.credit_currency_id~=0 then refuse("foreign_currency") end
    if not pcall(ordinal,e.date) then refuse("invalid_date") end
    if bad then
      p.unknown_movements=p.unknown_movements+1
      if #p.unknown_entry_ids<32 then p.unknown_entry_ids[#p.unknown_entry_ids+1]=e.id end
      return
    end
    if raising then
      p.raised_minor=add(p.raised_minor,e.amount_minor)
      local b=day_bin(doc,types,wanted[side],cutoff,id,e.date)
      p.buckets[b].gross_minor=add(p.buckets[b].gross_minor,e.amount_minor)
    else p.opposite_minor=add(p.opposite_minor,e.amount_minor) end
  end
  for _,e in ipairs(ledger.fetch("ib","entries")) do
    local dr,cr=account_sides[e.debit_id],account_sides[e.credit_id]
    if dr or cr then
      local doc=assert(docs[e.document_id],"Settlement movement has no source document")
      if doc.posted and not e.source_inactive then
        -- An invalid booking date cannot be assigned a reliable cutoff.
        -- Treat it as uncertain even if its malformed text sorts after the date.
        if e.date<=as_of or not pcall(ordinal,e.date) then
          if dr then movement(e,doc,dr,e.debit_subconto_id,dr=="receivable") end
          if cr then movement(e,doc,cr,e.credit_subconto_id,cr=="payable") end
        end
      end
    end
  end
  table.sort(result.rows,function(a,b) if a.direction==b.direction then return a.counterparty_id<b.counterparty_id end;return a.direction>b.direction end)
  for _,p in ipairs(result.rows) do
    table.sort(p.unknown_entry_ids)
    if p.unknown_movements>0 then
      p.status="blocked";p.raised_minor=nil;p.opposite_minor=nil;p.buckets=nil
    else
      p.net_due_minor=math.max(p.raised_minor-p.opposite_minor,0)
      p.excess_minor=math.max(p.opposite_minor-p.raised_minor,0)
      p.status="exact_bands"
      for _,b in pairs(p.buckets) do
        -- Bounds on the aged portions of NET group balance, not an invoice
        -- allocation: every offset could fall in any compatible age band.
        b.minimum_minor=math.max(b.gross_minor-p.opposite_minor,0)
        b.maximum_minor=math.min(b.gross_minor,p.net_due_minor)
        if b.minimum_minor~=b.maximum_minor then p.status="range_required" end
      end
    end
  end
  result.document=render(result);return result
end
