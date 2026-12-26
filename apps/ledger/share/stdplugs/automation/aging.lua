-- A conservative management view of the CURRENT posted general ledger as of
-- an entry booking date. It does not reconstruct historical database state or
-- claim that an unapplied credit belongs to a particular invoice.
local profiles={
  ["de-2026"]={currency="EUR",receivable="1400",payable="1600",sales={outgoing_invoice=true},purchases={incoming_invoice=true,expense_invoice=true,consultancy_purchase=true}},
  ["gb-2026"]={currency="GBP"},["ie-2026"]={currency="EUR"},
  ["nz-2026"]={currency="NZD"},["mt-2026"]={currency="EUR"},
}
local bins={"not_due","days_1_30","days_31_60","days_61_90","days_over_90","unknown_due"}
local labels={"Not due / due today","1–30 days","31–60 days","61–90 days","Over 90 days","Unknown due date / non-invoice"}
local reasons={{"missing_party","Missing counterparty"},{"legacy_money","Legacy/non-native amount"},{"invalid_minor","Inconsistent minor units"},{"foreign_currency","Foreign/unsupported currency"},{"invalid_date","Invalid booking date"},{"allocation_integrity","Bank allocation/reversal evidence is incomplete or inconsistent"}}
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
  out[#out+1]="<p><b>"..escape(result.organization).." • "..result.currency.." • booking cutoff "..result.as_of.."</b><br>"..escape(result.configuration).." · current posted ledger; not a historical snapshot or statutory filing.</p>"
  if result.orphan_allocation then out[#out+1]="<p class=\"warn\">Review required: an allocation row has no posting revision. Invoice-level allocation reconciliation is not complete.</p>" end
  out[#out+1]="<p class=\"small\">Each amount is from exact stored minor units only. Opposite movements without a verified invoice allocation reduce the net general-ledger balance but do not identify an invoice; where both exist, each age band shows an independent possible range. Do not sum range maxima. Verified local bank allocations are matched to their exact invoice and posting revision, with the report cutoff applied to the payment and any linked reversal. Invoice balances below show the balance after those verified allocations; any other unmatched offset remains a range. A blocked party has no reported net or aged amount; unassigned movements are never distributed to other parties. Unknown includes non-invoice and missing/invalid due dates.</p>"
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
          out[#out+1]="<tr class=\"warn\"><td>"..name.."</td><td colspan=\"11\">Review required: "..table.concat(why,"; ")..". Entry IDs: "..table.concat(p.unknown_entry_ids,", ")..limited.."</td></tr>"
        else
          local status=p.status=="range_required" and "Unattributed offset — ranges" or p.status=="allocation_exact" and "Exact verified bank allocations" or "Exact net bands"
          out[#out+1]="<tr><td>"..name.."<br>"..status.."</td>"
          for _,k in ipairs({"raised_minor","opposite_minor","net_due_minor","excess_minor"}) do out[#out+1]="<td>"..money(p[k]).."</td>" end
          for _,k in ipairs(bins) do
            local b=p.buckets[k];local text=money(b.minimum_minor)
            if b.minimum_minor~=b.maximum_minor then text=text.."–"..money(b.maximum_minor) end
            out[#out+1]="<td>"..text.."</td>"
          end
          out[#out+1]="</tr>"
          if p.invoice_lines and #p.invoice_lines>0 then
            out[#out+1]="<tr><td colspan=\"11\"><table><thead><tr><th>Invoice</th><th>Invoice date</th><th>Due date</th><th>Age band</th><th>Gross</th><th>Verified bank allocations at cutoff</th><th>Balance after verified allocations</th></tr></thead><tbody>"
            for _,line in ipairs(p.invoice_lines) do
              out[#out+1]="<tr><td>#"..line.document_id.." · "..escape(line.number).."</td><td>"..escape(line.date).."</td><td>"..escape(line.due_date or "").."</td><td>"..escape(line.bucket_label).."</td><td>"..money(line.gross_minor).."</td><td>"..money(line.allocated_minor).."</td><td>"..money(line.balance_minor).."</td></tr>"
            end
            out[#out+1]="</tbody></table></td></tr>"
          end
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
  -- Allocation facts are accepted only from a complete, internally
  -- consistent posting snapshot; no FIFO inference is made from ledger totals.
  local exact_bank_profiles={
    ["de-2026"]={in_code="bank_in_allocated",sales="outgoing_invoice",bank="1200",kind="services",issued_form=9},
    ["gb-2026"]={in_code="bank_in",out_code="bank_out",flex_dates=true},
    ["ie-2026"]={in_code="bank_in",out_code="bank_out",kind="ie_mgmt"},
    ["nz-2026"]={in_code="bank_in",out_code="bank_out",kind="nz_b2b_tsi"},
    ["mt-2026"]={in_code="bank_in",out_code="bank_out",kind="mt_it_support"},
  }
  local bank_policy=exact_bank_profiles[cfg.code]
  local allocation_by_side_party={receivable={},payable={}}
  local bank_documents={};local bank_reversals={}
  local all_entries=ledger.fetch("ib","entries");local entries_by_doc={}
  for _,e in ipairs(all_entries) do entries_by_doc[e.document_id]=entries_by_doc[e.document_id] or {};table.insert(entries_by_doc[e.document_id],e) end
  local account_by_id=index(ledger.fetch("cfg","accounts"))
  local revisions={};local revision_entries={};local revision_allocations={};local reversal_links={}
  if bank_policy then
    revisions=index(ledger.fetch("ib","posting_revisions"));revision_entries=ledger.fetch("ib","revision_entries")
    local ok,rows=pcall(ledger.fetch,"ib","revision_bank_allocations")
    if ok and type(rows)=="table" then revision_allocations=rows end
    reversal_links=ledger.fetch("ib","reversal_links")
  end
  local definite_issued={}
  if bank_policy and bank_policy.issued_form and #revision_allocations>0 then
    local ok,originals=pcall(ledger.fetch,"ib","issued_originals")
    local lines=ledger.fetch("ib","revision_lines")
    local standard={}
    for _,line in ipairs(lines) do
      if line.vat_rate_id~=1 or line.amount_minor<=0 or line.vat_minor<=0 then standard[line.revision_id]=false
      elseif standard[line.revision_id]==nil then standard[line.revision_id]=true end
    end
    if ok and type(originals)=="table" then
      local seen={}
      for _,original in ipairs(originals) do
        local doc=docs[original.document_id]
        if doc and not seen[original.document_id] and original.form_id==bank_policy.issued_form and
            original.configuration==cfg.code and original.document_date==doc.date and
            original.document_number==doc.number and standard[original.posting_revision_id] then
          definite_issued[original.document_id]=original.posting_revision_id
        else definite_issued[original.document_id]=nil end
        seen[original.document_id]=true
      end
    end
  end
  local latest_revision={};for _,rev in pairs(revisions) do if not latest_revision[rev.document_id] or latest_revision[rev.document_id].id<rev.id then latest_revision[rev.document_id]=rev end end
  local rev_entries_by={};for _,e in ipairs(revision_entries) do rev_entries_by[e.revision_id]=rev_entries_by[e.revision_id] or {};table.insert(rev_entries_by[e.revision_id],e) end
  local allocations_by={};for _,a in ipairs(revision_allocations) do allocations_by[a.revision_id]=allocations_by[a.revision_id] or {};table.insert(allocations_by[a.revision_id],a) end
  local orphan_allocation=false;for _,a in ipairs(revision_allocations) do if not revisions[a.revision_id] then orphan_allocation=true end end
  local links_by_original={};local reverse_docs_by_original={}
  for _,link in ipairs(reversal_links) do
    links_by_original[link.original_id]=links_by_original[link.original_id] or {};table.insert(links_by_original[link.original_id],link)
  end
  for _,doc in pairs(docs) do if doc.correction_of and doc.correction_of>0 and doc.posted then reverse_docs_by_original[doc.correction_of]=reverse_docs_by_original[doc.correction_of] or {};table.insert(reverse_docs_by_original[doc.correction_of],doc) end end
  local bank_payments={}
  if bank_policy then
    for _,rev in pairs(revisions) do
      local payment=docs[rev.document_id]
      local type=payment and types[payment.doc_type_id]
      local incoming=type and type.code==bank_policy.in_code
      local outgoing=type and type.code==bank_policy.out_code
      if (incoming or outgoing) and payment and payment.posted and latest_revision[rev.document_id]==rev and rev.action=="post" and
          rev.date>="2027-01-01" and rev.date<="2027-12-31" and
          (not pcall(ordinal,rev.date) or rev.date<=as_of) then
        local side=incoming and "receivable" or "payable"
        local actual_entries=entries_by_doc[rev.document_id] or {}
        local party=payment.counterparty_id or rev.counterparty_id or 0
        if #actual_entries==1 then party=incoming and actual_entries[1].credit_subconto_id or actual_entries[1].debit_subconto_id end
        local key=side..":"..tostring(party or 0)
        local state=bank_payments[key] or {invalid=false,amount_minor=0};bank_payments[key]=state
        bank_documents[rev.document_id]=key
        local rows=allocations_by[rev.id] or {};local total=0;local valid=rev.action=="post" and payment and payment.posted and
          rev.exact_money and payment.exact_money and rev.lines_captured and rev.doc_type_id==payment.doc_type_id and
          rev.date==payment.date and rev.number==payment.number and rev.total_minor==payment.total_minor and
          rev.bank_transaction~="" and rev.bank_transaction==payment.bank_transaction and type.form=="bank_payment" and type.base=="total" and type.exact_money and
          pcall(ordinal,rev.date) and
          math.type(rev.total_minor)=="integer" and rev.total_minor>0 and party and party>0 and party==payment.counterparty_id and rev.counterparty_id==party and
          rev.date>="2027-01-01" and rev.date<="2027-12-31" and payment.currency_id==0 and (payment.tax_scheme=="" or payment.tax_scheme=="ordinary")
        local expected_bank=bank_policy.bank or "1000"
        local matched_entry=false
        if #actual_entries==1 then
          local e=actual_entries[1];local settlement=incoming and e.credit_id or e.debit_id
          local settlement_party=incoming and e.credit_subconto_id or e.debit_subconto_id
          local bank_id=incoming and e.debit_id or e.credit_id;local bank_chart
          bank_chart=account_by_id[bank_id]
          local snapshots=rev_entries_by[rev.id] or {};local snap=snapshots[1]
          matched_entry=e.exact_money and not e.source_inactive and pcall(ordinal,e.date) and e.amount_minor==rev.total_minor and e.currency_id==0 and e.date==rev.date and
            account_sides[settlement]==side and settlement_party==party and bank_chart and bank_chart.code==expected_bank and
            #snapshots==1 and snap.exact_money and snap.amount_minor==e.amount_minor and snap.date==e.date and
            snap.debit_id==e.debit_id and snap.credit_id==e.credit_id and snap.debit_subconto_id==e.debit_subconto_id and snap.credit_subconto_id==e.credit_subconto_id
        end
        valid=valid and matched_entry and #rows>0
        local payment_allocs={};local seen_invoice={}
        for _,a in ipairs(rows) do
          local invoice=docs[a.invoice_id];local invoice_rev=revisions[a.invoice_revision_id]
          local invoice_type=invoice and types[invoice.doc_type_id]
          local eligible_code=incoming and (bank_policy.sales or "sale") or "purchase"
          local invoice_entries=invoice and entries_by_doc[invoice.id] or {}
          local ok=invoice and invoice_rev and invoice.posted and invoice.exact_money and pcall(ordinal,invoice.date) and latest_revision[a.invoice_id]==invoice_rev and
            invoice_rev.lines_captured and invoice_rev.action=="post" and invoice_rev.document_id==invoice.id and
            invoice_rev.doc_type_id==invoice.doc_type_id and invoice_rev.date==invoice.date and invoice_rev.number==invoice.number and
            invoice_rev.total_minor==invoice.total_minor and invoice_type and invoice_type.form=="document" and invoice_type.exact_money and invoice_type.code==eligible_code and
            invoice.counterparty_id==party and invoice.currency_id==0 and (invoice.tax_scheme=="" or invoice.tax_scheme=="ordinary") and
            invoice.date<rev.date or false
          if bank_policy.kind then ok=ok and invoice.supply_kind==bank_policy.kind end
          if not bank_policy.flex_dates then ok=ok and invoice.tax_date==invoice.date and invoice.supply_date==invoice.date end
          if bank_policy.issued_form then
            ok=ok and definite_issued[a.invoice_id]==a.invoice_revision_id and
              invoice.date>="2027-01-01" and invoice.date<="2027-12-31" and invoice.discount_terms=="" and
              invoice.advance_invoice_refs==""
          end
          ok=ok and invoice.import_source=="" and invoice.correction_of==0
          local invoice_side=incoming and "receivable" or "payable";local invoice_party=invoice and invoice.counterparty_id or 0
          local invoice_account=incoming and invoice_type and invoice_type.debit_id or invoice_type and invoice_type.credit_id
          local expected_control=false;local control_total=0
          if ok and invoice_rev and invoice_account and account_sides[invoice_account]==invoice_side then
            expected_control=true
            local snapshots=rev_entries_by[invoice_rev.id] or {};local snap_total=0;local snap_count=0;local actual_count=0
            for _,ie in ipairs(invoice_entries) do
              local control=incoming and ie.debit_id or ie.credit_id;local subject=incoming and ie.debit_subconto_id or ie.credit_subconto_id
              if control==invoice_account then
                if ie.source_inactive or not ie.exact_money or ie.currency_id~=0 or ie.date~=invoice.date or subject~=invoice_party or math.type(ie.amount_minor)~="integer" or ie.amount_minor<0 then expected_control=false
                else control_total=add(control_total,ie.amount_minor);actual_count=actual_count+1 end
              end
            end
            for _,ie in ipairs(snapshots) do
              local control=incoming and ie.debit_id or ie.credit_id;local subject=incoming and ie.debit_subconto_id or ie.credit_subconto_id
              if control==invoice_account then
                if not ie.exact_money or ie.currency_id~=0 or ie.date~=invoice.date or subject~=invoice_party or math.type(ie.amount_minor)~="integer" or ie.amount_minor<0 then expected_control=false
                else snap_total=add(snap_total,ie.amount_minor);snap_count=snap_count+1 end
              end
            end
            expected_control=expected_control and control_total==invoice_rev.total_minor and snap_total==control_total and snap_count>0 and snap_count==actual_count
          end
          ok=ok and expected_control and math.type(a.amount_minor)=="integer" and a.amount_minor>0 and a.invoice_revision_id==invoice_rev.id and not seen_invoice[a.invoice_id]
          if ok then
            seen_invoice[a.invoice_id]=true
            total=add(total,a.amount_minor);payment_allocs[#payment_allocs+1]=a
          else valid=false end
        end
        if total~=rev.total_minor then valid=false end
        local linked=links_by_original[rev.document_id] or {}
        local reverse_docs=reverse_docs_by_original[rev.document_id] or {}
        local active=true
        if #linked>0 then
          local link=linked[1];local reverse=docs[link.reversal_id];local reverse_entries=reverse and entries_by_doc[reverse.id] or {}
          local reverse_revision=reverse and latest_revision[reverse.id]
          local reverse_snapshots=reverse_revision and rev_entries_by[reverse_revision.id] or {}
          bank_reversals[link.reversal_id]=key
          active=false
          if #linked~=1 or #reverse_docs~=1 or not reverse or not actual_entries[1] or reverse~=reverse_docs[1] or link.revision_id~=rev.id or
              reverse.correction_of~=rev.document_id or not reverse.posted or not pcall(ordinal,reverse.date) or reverse.date<rev.date or #reverse_entries~=1 or
              not reverse_revision or reverse_revision.action~="post" or not reverse_revision.exact_money or not reverse_revision.lines_captured or
              reverse_revision.document_id~=reverse.id or reverse_revision.doc_type_id~=reverse.doc_type_id or reverse_revision.date~=reverse.date or
              reverse_revision.total_minor~=rev.total_minor or #reverse_snapshots~=1 then valid=false
          else
            local re=reverse_entries[1];local original_entry=actual_entries[1]
            local snap=reverse_snapshots[1]
            local reversal_ok=re.exact_money and not re.source_inactive and reverse.date>=rev.date and re.amount_minor==rev.total_minor and re.date==reverse.date and
              re.debit_id==original_entry.credit_id and re.credit_id==original_entry.debit_id and
              re.debit_subconto_id==original_entry.credit_subconto_id and re.credit_subconto_id==original_entry.debit_subconto_id and
              snap.exact_money and snap.amount_minor==re.amount_minor and snap.date==re.date and snap.debit_id==re.debit_id and
              snap.credit_id==re.credit_id and snap.debit_subconto_id==re.debit_subconto_id and snap.credit_subconto_id==re.credit_subconto_id
            if not reversal_ok then valid=false elseif reverse.date>as_of then active=true end
          end
        elseif #reverse_docs>0 then valid=false end
        for _,reverse in ipairs(reverse_docs) do bank_reversals[reverse.id]=key end
        if valid and active and rev.date<=as_of then
          for _,a in ipairs(payment_allocs) do
            local invoices=allocation_by_side_party[side][party] or {};allocation_by_side_party[side][party]=invoices
            invoices[a.invoice_id]=add(invoices[a.invoice_id] or 0,a.amount_minor)
          end
          state.amount_minor=add(state.amount_minor,rev.total_minor)
        end
        if not valid then state.invalid=true end
      end
    end
    -- A 2027 exact bank document without a current immutable posting snapshot
    -- is still an allocation integrity failure. Its control movement is omitted
    -- from the ordinary range calculation and the affected party is blocked.
    for _,doc in pairs(docs) do
      local t=types[doc.doc_type_id]
      if doc.posted and t and t.form=="bank_payment" and (t.code==bank_policy.in_code or t.code==bank_policy.out_code) and
          doc.date>="2027-01-01" and doc.date<="2027-12-31" and (not pcall(ordinal,doc.date) or doc.date<=as_of) and not bank_documents[doc.id] then
        local side=t.code==bank_policy.in_code and "receivable" or "payable";local party=doc.counterparty_id or 0;local key=side..":"..tostring(party)
        local state=bank_payments[key] or {invalid=false,amount_minor=0};bank_payments[key]=state;state.invalid=true;bank_documents[doc.id]=key
      end
    end
  end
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
      local invoices=allocation_by_side_party[side][id]
      local bank_state=bank_payments[side..":"..tostring(id)]
      local inv_type=types[doc.doc_type_id]
      local invoice_candidate=bank_state and doc.exact_money and doc.currency_id==0 and doc.import_source=="" and doc.correction_of==0 and
        doc.date==e.date and (cfg.code=="gb-2026" or doc.tax_date==doc.date and doc.supply_date==doc.date) and (doc.tax_scheme=="" or doc.tax_scheme=="ordinary") and
        inv_type and wanted[side][inv_type.code]
      if bank_policy and bank_policy.kind then invoice_candidate=invoice_candidate and doc.supply_kind==bank_policy.kind end
      if invoice_candidate then
        p.invoice_lines_by_doc=p.invoice_lines_by_doc or {}
        local line=p.invoice_lines_by_doc[doc.id]
        if not line then line={document_id=doc.id,number=doc.number,date=doc.date,due_date=doc.due_date,bucket=b,bucket_label=labels[({not_due=1,days_1_30=2,days_31_60=3,days_61_90=4,days_over_90=5,unknown_due=6})[b]],gross_minor=0,allocated_minor=invoices and invoices[doc.id] or 0};p.invoice_lines_by_doc[doc.id]=line end
        line.gross_minor=add(line.gross_minor,e.amount_minor)
      end
    else p.opposite_minor=add(p.opposite_minor,e.amount_minor) end
  end
  for _,e in ipairs(all_entries) do
    local dr,cr=account_sides[e.debit_id],account_sides[e.credit_id]
    if dr or cr then
      local doc=assert(docs[e.document_id],"Settlement movement has no source document")
      if bank_documents[doc.id] or bank_reversals[doc.id] then goto continue_movement end
      if doc.posted and not e.source_inactive then
        -- An invalid booking date cannot be assigned a reliable cutoff.
        -- Treat it as uncertain even if its malformed text sorts after the date.
        if e.date<=as_of or not pcall(ordinal,e.date) then
          if dr then movement(e,doc,dr,e.debit_subconto_id,dr=="receivable") end
          if cr then movement(e,doc,cr,e.credit_subconto_id,cr=="payable") end
        end
      end
    end
    ::continue_movement::
  end
  for key,state in pairs(bank_payments) do
    local side,party_text=key:match("^(%a+):(%d+)$");local party=tonumber(party_text);local g=groups[side]
    if g and party and not g[party] then
      assert(#result.rows<5000,"Too many counterparty groups for one complete aging review")
      local p={direction=side,counterparty_id=party,name=parties[party] and parties[party].name or "Unassigned counterparty",
        raised_minor=0,opposite_minor=0,unknown_movements=0,unknown_entry_ids={},reasons={},buckets={}}
      for _,b in ipairs(bins) do p.buckets[b]={gross_minor=0} end
      g[party]=p;result.rows[#result.rows+1]=p
    end
  end
  table.sort(result.rows,function(a,b) if a.direction==b.direction then return a.counterparty_id<b.counterparty_id end;return a.direction>b.direction end)
  for _,p in ipairs(result.rows) do
    table.sort(p.unknown_entry_ids)
    if orphan_allocation then p.reasons.allocation_integrity=1;p.unknown_movements=p.unknown_movements+1 end
    local bank_state=bank_payments[p.direction..":"..tostring(p.counterparty_id)]
    if bank_state then
      if bank_state.invalid then p.reasons.allocation_integrity=1;p.unknown_movements=p.unknown_movements+1 end
      p.bank_allocated_minor=bank_state.amount_minor or 0
      p.opposite_minor=add(p.opposite_minor,p.bank_allocated_minor)
    else p.bank_allocated_minor=0 end
    local invoices=p.invoice_lines_by_doc
    if invoices then
      p.invoice_lines={};local allocated_by_bucket={};local invoice_detail_minor=0
      for _,line in pairs(invoices) do
        if line.allocated_minor>line.gross_minor then p.reasons.allocation_integrity=1;p.unknown_movements=p.unknown_movements+1 end
        line.balance_minor=math.max(line.gross_minor-line.allocated_minor,0)
        invoice_detail_minor=add(invoice_detail_minor,line.gross_minor)
        allocated_by_bucket[line.bucket]=(allocated_by_bucket[line.bucket] or 0)+line.allocated_minor
        p.invoice_lines[#p.invoice_lines+1]=line
      end
      table.sort(p.invoice_lines,function(a,b)return a.document_id<b.document_id end)
      p.allocated_by_bucket=allocated_by_bucket;p.invoice_detail_minor=invoice_detail_minor
    end
    if p.unknown_movements>0 then
      p.status="blocked";p.raised_minor=nil;p.opposite_minor=nil;p.buckets=nil;p.invoice_lines=nil;p.invoice_lines_by_doc=nil
    else
      p.net_due_minor=math.max(p.raised_minor-p.opposite_minor,0)
      p.excess_minor=math.max(p.opposite_minor-p.raised_minor,0)
      local unattributed=math.max(p.opposite_minor-p.bank_allocated_minor,0)
      p.status="exact_bands"
      for _,name in ipairs(bins) do
        local b=p.buckets[name]
        -- Bounds on the aged portions of NET group balance, not an invoice
        -- allocation: every offset could fall in any compatible age band.
        b.minimum_minor=math.max(b.gross_minor-(p.allocated_by_bucket and p.allocated_by_bucket[name] or 0)-unattributed,0)
        b.maximum_minor=math.min(math.max(b.gross_minor-(p.allocated_by_bucket and p.allocated_by_bucket[name] or 0),0),p.net_due_minor)
        if b.minimum_minor~=b.maximum_minor then p.status="range_required" end
      end
      if p.invoice_lines and p.invoice_detail_minor==p.raised_minor and unattributed==0 then p.status="allocation_exact" end
    end
  end
  result.orphan_allocation=orphan_allocation
  result.document=render(result);return result
end
