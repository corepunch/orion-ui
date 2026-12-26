local orion = require("orion")
local Remote = require("orion.remote")
local json = require("orion.json")
local request_countries = require("orion.ledger_jurisdictions")

local Ledger = {form = "remote_ledger", title = orion.tr("Ledger — Shared Company")}
local controls = {"post", "prepare_delete", "delete_draft", "load_draft", "update", "replace_lines", "reverse", "create", "add_line", "remove_line", "prepare_copy_lines", "copy_lines",
  "save_counterparty", "save_item", "prepare_close", "close_period", "type_id", "draft_party_id", "draft_date",
  "item_id", "vat_id", "quantity", "price", "document_date", "counterparty_id", "reversal_date", "reason",
  "name", "sku", "tax_id", "unit_id", "catalog_vat_id", "close_date", "load_catalog_entry", "update_catalog_entry"}
local inputs = {"type_id", "draft_party_id", "draft_date", "item_id", "vat_id", "quantity", "price",
  "document_date", "counterparty_id", "reversal_date", "reason", "name", "sku", "tax_id", "unit_id", "catalog_vat_id", "close_date", "history_document_id"}

-- Eligibility is never derived from location or VAT rate.  The operator
-- checks this once per new draft after reading the country-specific terms.
local reviewed = {
  GB={kind="gb_once_sent", note="Completed GB business service; ordinary accounting. The invoice was sent on the issue date. No earlier invoice, payment, special election or extension."},
  IE={kind="ie_table_meal", note="Irish restaurant sale to a registered business. One hot food-only table service; no drinks, takeaway, prepayment or discount. Ordinary invoice accounting."},
  NZ={kind="nz_b2b_tsi", note="Domestic NZD taxable service to a registered customer that disclosed its status; ordinary invoice basis. Same-day supply, issue and tax point. No advance, discount or buyer-created record. Use a service item and documented party details for the GST-inclusive band."},
  MT={kind="mt_it_support", note="Domestic Malta hourly, human-delivered on-site software support, EUR. Both businesses have distinct, documented Article 10 registrations. Same-day supply, issue and tax point; no earlier payment, discount, stock goods or special scheme."}
}
local review_inputs={"source_attested","source_reference","source_supply","source_tax","source_due"}
for _,k in ipairs(review_inputs) do inputs[#inputs+1]=k;controls[#controls+1]=k end
local function reset_review(self)
  self.fields.source_attested=false
  for _,k in ipairs({"source_reference","source_supply","source_tax","source_due"}) do self.fields[k]="" end
end

local function decimal_separator() return orion.formatNumber(1.5, 1):match("1(.-)5") or "." end
local function minor(value, fallback)
  if type(value) ~= "string" or not value:match("^-?%d+$") then return "~" .. orion.formatNumber(fallback or 0, 2) end
  local sign, digits = value:match("^(-?)(%d+)$")
  while #digits < 3 do digits = "0" .. digits end
  local separator = decimal_separator()
  return sign .. digits:sub(1, -3) .. separator .. digits:sub(-2)
end
local function milli(value, fallback)
  if type(value) ~= "string" or not value:match("^-?%d+$") then return "~" .. orion.formatNumber(fallback or 0, 3) end
  local sign, digits = value:match("^(-?)(%d+)$")
  while #digits < 4 do digits = "0" .. digits end
  return sign .. digits:sub(1, -4) .. decimal_separator() .. digits:sub(-3)
end
local function integer(value, message)
  return orion.assert(type(value) == "number" and math.type(value) == "integer" and value > 0 and value <= 2147483647 and value, message)
end
local function wire_scaled(value, places)
  if type(value) ~= "string" or not value:match("^%d+$") then return nil end
  while #value <= places do value = "0" .. value end
  return value:sub(1, -places - 1) .. "." .. value:sub(-places)
end
local function selected(value)
  return orion.assert(value, orion.tr("Select a document."))
end
local function decimal(value, message)
  orion.assert(type(value) == "string", message)
  local separator = decimal_separator()
  local whole, fraction
  if value:match("^%d+$") then return value end
  local position = value:find(separator, 1, true)
  if position then whole, fraction = value:sub(1, position - 1), value:sub(position + #separator) end
  orion.assert(whole and whole:match("^%d+$") and fraction:match("^%d+$"), message)
  return whole .. "." .. fraction
end
local function projection(source, rows, fields) return {source = "ledger_remote_cache." .. source, rows = rows, fields = fields} end

function Ledger:init()
  self.remote = Remote.new(self.app.handle, "ledger")
  self.fields = {draft_date = orion.today(), document_date = orion.today(), reversal_date = orion.today(),
                 close_date = orion.today(), quantity = "1" .. decimal_separator() .. "000", price = "0" .. decimal_separator() .. "00"}
  reset_review(self)
  self.lines, self.doc_offset, self.catalog_offset, self.journal_offset = {}, 0, 0, 0
  self.history_offset, self.posting_history_offset = 0, 0
  self.document_lines_document, self.document_lines_offset, self.document_lines_count = nil, 0, 0
  self.document_line_rows, self.document_lines_revision, self.copy_review = {}, nil, nil
  self.posting_history_document, self.revision_entries_revision = nil, nil
  self.revision_entries_offset, self.revision_entries_count = 0, 0
  self.revision_lines_revision, self.revision_lines_offset, self.revision_lines_count, self.revision_lines_available = nil, 0, 0, false
  self.next_line, self.role, self.connected, self.catalog_kind = 1, "", false, "items"
  self.closing_date, self.closing_revision = nil, nil
  self.catalog_rows, self.catalog_edit = {}, nil
  self.document_rows, self.draft_edit, self.delete_review = {}, nil, nil
  self.catalog_rows_revision, self.document_rows_revision = nil, nil
  self.notice, self.error = "", ""
end

function Ledger:remember(values)
  for _, name in ipairs(inputs) do if values[name] ~= nil then self.fields[name] = values[name] end end
  if self.closing_date and values.close_date ~= nil and values.close_date ~= self.closing_date then
    self.closing_date, self.closing_revision = nil, nil
  end
end

function Ledger:complete(result, err)
  local callback = self.pending_callback
  local state = self.remote:state()
  if err then
    if state.conflict then self.closing_date, self.closing_revision, self.catalog_edit, self.draft_edit, self.copy_review, self.delete_review = nil, nil, nil, nil, nil, nil end
    self.error = err
    self.notice = state.conflict and orion.tr("Data changed. Refresh before continuing.") or
      state.pending and orion.tr("The outcome is unknown. Retry the same request before making changes.") or ""
    if not state.pending then self.pending_callback = nil end
    return
  end
  self.pending_callback, self.error = nil, ""
  if callback then callback(result) elseif self.connected then self:load_documents(0) end
end

function Ledger:request(command, args, callback)
  orion.assert(self.connected, orion.tr("Connect to the shared company first."))
  local state = self.remote:state()
  orion.assert(not state.busy and not state.pending and not state.conflict, orion.tr("Resolve the pending request before changing the draft."))
  self.error = ""
  self.pending_callback = callback
  local ok, err = self.remote:submit(command, args, function(result, failure) self:complete(result, failure) end)
  if not ok then
    self.error = err or orion.tr("The request could not be started.")
    if not self.remote:state().pending then self.pending_callback = nil end
  end
end

function Ledger:connect(values)
  self:remember(values)
  reset_review(self) -- never reuse a prior book’s authorization or source reference
  self.closing_date, self.closing_revision = nil, nil
  self.catalog_edit = nil
  self.draft_edit, self.delete_review = nil, nil
  self.catalog_rows_revision, self.document_rows_revision = nil, nil
  self.document_lines_revision, self.copy_review = nil, nil
  local ok, err = self.remote:refresh(function(status, failure)
    if failure then self.connected, self.role, self.error = false, "", failure; return end
    -- Older RU/DE servers predate the optional explicit configuration field.
    -- The new profiles must always identify their actual installed rules.
    local expected=request_countries[status.country]
    if status.application ~= "ledger" or not expected or
       (status.configuration~=nil and status.configuration~=expected) or
       (reviewed[status.country] and status.configuration~=expected) then
      self.connected, self.role = false, ""
      self.error = orion.tr("This server is not a supported Ledger company.")
      return
    end
    self.connected, self.role, self.country, self.error = true, status.role or "", status.country, ""
    self.document_lines_document, self.document_lines_offset, self.document_lines_count = nil, 0, 0
    self.posting_history_document, self.posting_history_offset, self.posting_history_count = nil, 0, 0
    self.revision_entries_revision, self.revision_entries_offset, self.revision_entries_count = nil, 0, 0
    self.revision_lines_revision, self.revision_lines_offset, self.revision_lines_count, self.revision_lines_available = nil, 0, 0, false
    Remote.replace_many({projection("revision_lines", {}, {"id", "source_line_id", "item_id", "vat_rate_id", "quantity", "price", "total"}),
      projection("document_lines", {}, {"id", "item_id", "vat_rate_id", "quantity", "price", "total"}),
      projection("posting_history", {}, {"id", "recorded_utc", "actor", "action", "date", "number", "total"}),
      projection("revision_entries", {}, {"id", "date", "debit_id", "credit_id", "quantity", "amount", "content"})})
    if self.remote:state().pending then
      self.notice = orion.tr("The outcome is unknown. Retry the same request before making changes.")
    else
      self.notice = orion.tr("Connected. Amounts marked approximately use legacy storage.")
      self:load_documents(0)
    end
  end)
  if not ok then self.connected, self.role, self.error = false, "", err end
end

function Ledger:retry(values)
  self:remember(values)
  local ok, err = self.remote:retry(function(result, failure) self:complete(result, failure) end)
  if not ok then self.error = err end
end

function Ledger:load_documents(offset)
  self:request("documents.list", {offset = offset, limit = 200}, function(rows)
    local view = {}; self.document_rows, self.draft_edit, self.delete_review = {}, nil, nil
    self.document_rows_revision = self.remote:state().revision
    for _, row in ipairs(rows) do
      self.document_rows[row.id] = row
      view[#view + 1] = {id = row.id, date = row.date, number = row.number, correction_of = row.correction_of,
        kind = tostring(row.doc_type_id), party = tostring(row.counterparty_id), amount = minor(row.exact_money and row.amount_minor or nil, row.amount),
        posted = row.posted, state = row.posted and orion.tr("Posted") or orion.tr("Draft")}
    end
    Remote.replace_many({projection("documents", view, {"id", "date", "number", "correction_of", "kind", "party", "amount", "posted", "state"})})
    self.doc_offset, self.doc_count = offset, #rows
  end)
end
function Ledger:previous_documents(v) self:remember(v); self:load_documents(math.max(0, self.doc_offset - 200)) end
function Ledger:next_documents(v) self:remember(v); self:load_documents(self.doc_offset + 200) end

function Ledger:load_document_lines(document_id, offset)
  self:request("documents.lines", {document_id = document_id, offset = offset, limit = 200}, function(rows)
    self.document_line_rows, self.document_lines_revision, self.copy_review = rows, self.remote:state().revision, nil
    local view = {}
    for _, row in ipairs(rows) do
      view[#view + 1] = {id = row.id, item_id = row.item_id, vat_rate_id = row.vat_rate_id,
        quantity = milli(row.exact_money and row.quantity_milli or nil, row.quantity),
        price = minor(row.exact_money and row.price_minor or nil, row.price),
        total = minor(row.exact_money and row.total_minor or nil, row.total)}
    end
    Remote.replace_many({projection("document_lines", view, {"id", "item_id", "vat_rate_id", "quantity", "price", "total"})})
    self.document_lines_document, self.document_lines_offset, self.document_lines_count = document_id, offset, #rows
  end)
end
function Ledger:show_document_lines(v) self:remember(v); self:load_document_lines(selected(v.documents).id, 0) end
function Ledger:previous_document_lines(v) self:remember(v); self:load_document_lines(self.document_lines_document, math.max(0, self.document_lines_offset - 200)) end
function Ledger:next_document_lines(v) self:remember(v); self:load_document_lines(self.document_lines_document, self.document_lines_offset + 200) end

function Ledger:prepare_copy_lines(v)
  self:remember(v)
  local state = self.remote:state()
  orion.assert(self.connected and not state.busy and not state.pending and not state.conflict, orion.tr("Resolve the pending request before changing the draft."))
  local rows = self.document_line_rows
  orion.assert(self.document_lines_revision == self.remote:state().revision and self.document_lines_document and
    self.document_lines_offset == 0 and #rows > 0 and #rows <= 100, orion.tr("Show a complete document of at most 100 lines first."))
  local lines = {}
  for _, row in ipairs(rows) do
    local quantity, price = wire_scaled(row.quantity_milli, 3), wire_scaled(row.price_minor, 2)
    orion.assert(row.exact_money and quantity and price, orion.tr("Only exact saved lines can be copied."))
    lines[#lines + 1] = {item_id = integer(row.item_id, orion.tr("Invalid saved item ID.")),
      vat_rate_id = integer(row.vat_rate_id, orion.tr("Invalid saved VAT rate ID.")), quantity = quantity, price = price}
  end
  self.copy_review = {document_id = self.document_lines_document, revision = self.document_lines_revision, lines = lines}
end
function Ledger:copy_lines(v)
  self:remember(v)
  local state = self.remote:state()
  orion.assert(self.connected and not state.busy and not state.pending and not state.conflict, orion.tr("Resolve the pending request before changing the draft."))
  local review = self.copy_review
  orion.assert(review and review.revision == self.remote:state().revision, orion.tr("Review the lines again before copying."))
  self.lines = {}
  for _, row in ipairs(review.lines) do
    self.lines[#self.lines + 1] = {id = self.next_line, item_id = row.item_id, vat_rate_id = row.vat_rate_id, quantity = row.quantity, price = row.price}
    self.next_line = self.next_line + 1
  end
  self.copy_review = nil; self:publish_lines()
  self.notice = orion.tr("Saved lines copied to the staged draft.")
end

function Ledger:load_catalog(kind, offset)
  self:request("catalogs.list", {table = kind, offset = offset, limit = 200}, function(rows)
    local view = {}; self.catalog_rows = {}; self.catalog_edit = nil
    self.catalog_rows_revision = self.remote:state().revision
    for _, row in ipairs(rows) do
      self.catalog_rows[row.id] = row
      view[#view + 1] = {id = row.id, name = row.name or row.code or "", detail = tostring(row.code or row.sku or row.rate or row.tax_id or "")}
    end
    Remote.replace_many({projection("catalog", view, {"id", "name", "detail"})})
    self.catalog_kind, self.catalog_offset, self.catalog_count = kind, offset, #rows
  end)
end
for _, kind in ipairs({"doc_types", "vat_rates", "units", "items", "counterparties"}) do
  local action = kind == "doc_types" and "document_types" or kind
  Ledger[action] = function(self, values) self:remember(values); self:load_catalog(kind, 0) end
end
function Ledger:previous_catalog(v) self:remember(v); self:load_catalog(self.catalog_kind, math.max(0, self.catalog_offset - 200)) end
function Ledger:next_catalog(v) self:remember(v); self:load_catalog(self.catalog_kind, self.catalog_offset + 200) end

function Ledger:load_catalog_entry(v)
  self:remember(v)
  orion.assert(self.catalog_kind == "items" or self.catalog_kind == "counterparties", orion.tr("Choose items or counterparties first."))
  local selected_row = orion.assert(v.catalog, orion.tr("Select a catalog entry."))
  local row = orion.assert(self.catalog_rows_revision == self.remote:state().revision and self.catalog_rows[selected_row.id], orion.tr("Refresh the catalog first."))
  self.catalog_edit = {id = row.id, kind = self.catalog_kind, revision = self.remote:state().revision}
  self.fields.name = row.name or ""
  if self.catalog_kind == "items" then
    self.fields.sku, self.fields.unit_id, self.fields.catalog_vat_id = row.sku or "", row.unit_id, row.vat_rate_id
  else self.fields.tax_id = row.tax_id or "" end
end
function Ledger:update_catalog_entry(v)
  self:remember(v)
  local edit = self.catalog_edit
  orion.assert(edit and edit.revision == self.remote:state().revision, orion.tr("Select the catalog entry again before saving."))
  local fields = {name = orion.assert(v.name and v.name:match("%S") and v.name, orion.tr("Enter a name."))}
  if edit.kind == "items" then
    fields.sku = orion.assert(v.sku and v.sku:match("%S") and v.sku, orion.tr("Enter an SKU."))
    fields.unit_id = integer(v.unit_id, orion.tr("Enter a unit ID."))
    fields.vat_rate_id = integer(v.catalog_vat_id, orion.tr("Enter a VAT rate ID."))
  else fields.tax_id = v.tax_id or "" end
  self:request(edit.kind .. ".save", {id = edit.id, fields = fields}, function(result)
    self.catalog_edit = nil
    self.notice = string.format(orion.tr("Catalog entry %d updated."), result.id)
    self:load_catalog(edit.kind, self.catalog_offset)
  end)
end

function Ledger:load_journal(offset)
  self:request("journal.list", {offset = offset, limit = 200}, function(rows)
    local view = {}
    for _, row in ipairs(rows) do
      view[#view + 1] = {id = row.id, date = row.date, document_id = row.document_id,
        debit_id = row.debit_id, credit_id = row.credit_id, amount = minor(row.exact_money and row.amount_minor or nil, row.amount), content = row.content}
    end
    Remote.replace_many({projection("journal", view, {"id", "date", "document_id", "debit_id", "credit_id", "amount", "content"})})
    self.journal_offset, self.journal_count = offset, #rows
  end)
end
function Ledger:show_journal(v) self:remember(v); self:load_journal(0) end
function Ledger:previous_journal(v) self:remember(v); self:load_journal(math.max(0, self.journal_offset - 200)) end
function Ledger:next_journal(v) self:remember(v); self:load_journal(self.journal_offset + 200) end

function Ledger:load_posting_history(document_id, offset)
  self:request("documents.history", {document_id = document_id, offset = offset, limit = 200}, function(rows)
    local view = {}
    for _, row in ipairs(rows) do
      view[#view + 1] = {id = row.id, recorded_utc = row.recorded_utc, actor = row.actor, action = row.action,
        date = row.date, number = row.number, total = minor(row.exact_money and row.total_minor or nil, row.total)}
    end
    Remote.replace_many({projection("posting_history", view, {"id", "recorded_utc", "actor", "action", "date", "number", "total"}),
      projection("revision_entries", {}, {"id", "date", "debit_id", "credit_id", "quantity", "amount", "content"}),
      projection("revision_lines", {}, {"id", "source_line_id", "item_id", "vat_rate_id", "quantity", "price", "total"})})
    self.revision_lines_revision, self.revision_lines_offset, self.revision_lines_count, self.revision_lines_available = nil, 0, 0, false
    self.posting_history_document, self.posting_history_offset, self.posting_history_count = document_id, offset, #rows
    self.revision_entries_revision, self.revision_entries_offset, self.revision_entries_count = nil, 0, 0
  end)
end
function Ledger:show_posting_history(v)
  self:remember(v)
  self:load_posting_history(selected(v.documents).id, 0)
end
function Ledger:find_posting_history(v)
  self:remember(v)
  self:load_posting_history(integer(v.history_document_id, orion.tr("Enter a document ID.")), 0)
end
function Ledger:previous_posting_history(v) self:remember(v); self:load_posting_history(self.posting_history_document, math.max(0, self.posting_history_offset - 200)) end
function Ledger:next_posting_history(v) self:remember(v); self:load_posting_history(self.posting_history_document, self.posting_history_offset + 200) end

function Ledger:load_revision_entries(revision_id, offset)
  self:request("documents.history_entries", {revision_id = revision_id, offset = offset, limit = 200}, function(rows)
    local view = {}
    for _, row in ipairs(rows) do
      view[#view + 1] = {id = row.id, date = row.date, debit_id = row.debit_id, credit_id = row.credit_id,
        quantity = milli(row.exact_money and row.quantity_milli or nil, row.quantity),
        amount = minor(row.exact_money and row.amount_minor or nil, row.amount), content = row.content}
    end
    Remote.replace_many({projection("revision_entries", view, {"id", "date", "debit_id", "credit_id", "quantity", "amount", "content"})})
    self.revision_entries_revision, self.revision_entries_offset, self.revision_entries_count = revision_id, offset, #rows
  end)
end
function Ledger:show_revision_entries(v)
  self:remember(v)
  local revision = orion.assert(v.posting_history, orion.tr("Select a posting snapshot."))
  self:load_revision_entries(revision.id, 0)
end
function Ledger:previous_revision_entries(v) self:remember(v); self:load_revision_entries(self.revision_entries_revision, math.max(0, self.revision_entries_offset - 200)) end
function Ledger:next_revision_entries(v) self:remember(v); self:load_revision_entries(self.revision_entries_revision, self.revision_entries_offset + 200) end

function Ledger:load_revision_lines(revision_id, offset)
  self:request("documents.history_lines", {revision_id = revision_id, offset = offset, limit = 200}, function(result)
    local view = {}
    for _, row in ipairs(result.lines) do
      view[#view + 1] = {id = row.id, source_line_id = row.source_line_id, item_id = row.item_id, vat_rate_id = row.vat_rate_id,
        quantity = milli(row.quantity_milli), price = minor(row.price_minor), total = minor(row.total_minor)}
    end
    Remote.replace_many({projection("revision_lines", view, {"id", "source_line_id", "item_id", "vat_rate_id", "quantity", "price", "total"})})
    self.revision_lines_revision, self.revision_lines_offset, self.revision_lines_count, self.revision_lines_available = revision_id, offset, #view, result.available
  end)
end
function Ledger:show_revision_lines(v)
  self:remember(v)
  local revision = orion.assert(v.posting_history, orion.tr("Select a posting snapshot."))
  self:load_revision_lines(revision.id, 0)
end
function Ledger:previous_revision_lines(v) self:remember(v); self:load_revision_lines(self.revision_lines_revision, math.max(0, self.revision_lines_offset - 200)) end
function Ledger:next_revision_lines(v) self:remember(v); self:load_revision_lines(self.revision_lines_revision, self.revision_lines_offset + 200) end

function Ledger:load_history(offset)
  self:request("period.history", {offset = offset, limit = 200}, function(rows)
    Remote.replace_many({projection("period_history", rows, {"id", "previous_through", "closed_through", "recorded_utc", "actor"})})
    self.history_offset, self.history_count = offset, #rows
  end)
end
function Ledger:show_history(v) self:remember(v); self:load_history(0) end
function Ledger:previous_history(v) self:remember(v); self:load_history(math.max(0, self.history_offset - 200)) end
function Ledger:next_history(v) self:remember(v); self:load_history(self.history_offset + 200) end

function Ledger:publish_lines()
  local rows, separator = {}, decimal_separator()
  for _, line in ipairs(self.lines) do
    rows[#rows + 1] = {id = line.id, item_id = line.item_id, vat_rate_id = line.vat_rate_id,
      quantity = line.quantity:gsub("%.", separator), price = line.price:gsub("%.", separator)}
  end
  Remote.replace_many({projection("lines", rows, {"id", "item_id", "vat_rate_id", "quantity", "price"})})
end
function Ledger:add_line(v)
  local state = self.remote:state()
  orion.assert(not state.busy and not state.pending and not state.conflict, orion.tr("Resolve the pending request before changing the draft."))
  self:remember(v)
  self.copy_review = nil
  orion.assert(#self.lines < 100, orion.tr("A draft can contain at most 100 lines."))
  self.lines[#self.lines + 1] = {id = self.next_line, item_id = integer(v.item_id, orion.tr("Enter an item ID.")),
    vat_rate_id = integer(v.vat_id, orion.tr("Enter a VAT rate ID.")), quantity = decimal(v.quantity, orion.tr("Enter a quantity.")),
    price = decimal(v.price, orion.tr("Enter a unit price."))}
  self.next_line = self.next_line + 1
  self:publish_lines()
end
function Ledger:remove_line(v)
  local state = self.remote:state()
  orion.assert(not state.busy and not state.pending and not state.conflict, orion.tr("Resolve the pending request before changing the draft."))
  self:remember(v)
  self.copy_review = nil
  local row = orion.assert(v.lines, orion.tr("Select a draft line."))
  for i, line in ipairs(self.lines) do if line.id == row.id then table.remove(self.lines, i); break end end
  self:publish_lines()
end
function Ledger:line_arguments()
  orion.assert(#self.lines > 0, orion.tr("Add at least one line."))
  local lines = json.array({})
  for _, row in ipairs(self.lines) do lines[#lines + 1] = {item_id = row.item_id, vat_rate_id = row.vat_rate_id, quantity = row.quantity, price = row.price} end
  return lines
end
function Ledger:create(v)
  self:remember(v)
  local args = {doc_type_id = integer(v.type_id, orion.tr("Enter a document type ID.")),
    counterparty_id = integer(v.draft_party_id, orion.tr("Enter a counterparty ID.")),
    date = orion.assert(v.draft_date, orion.tr("Enter a valid document date.")), lines = self:line_arguments()}
  local route=reviewed[self.country]
  if route then
    orion.assert(v.source_attested==true,orion.tr("Review and confirm this supply before creating a draft."))
    orion.assert(type(v.source_reference)=="string" and v.source_reference:match("%S"),orion.tr("Enter the source reference you reviewed."))
    orion.assert(type(v.source_supply)=="string" and v.source_supply~="" and type(v.source_tax)=="string" and v.source_tax~="",orion.tr("Enter both the actual supply date and the tax point."))
    args.supply_facts={kind=route.kind,scheme="ordinary",reference=v.source_reference}
    args.supply_date,args.tax_date=v.source_supply,v.source_tax
    if type(v.source_due)=="string" and v.source_due~="" then args.due_date=v.source_due end
  end
  self:request("documents.create", args, function(result)
    reset_review(self)
    self.notice = string.format(orion.tr("Draft %d created."), result.document_id)
    self.lines = {}; self:publish_lines(); self:load_documents(0)
  end)
end
function Ledger:load_draft(v)
  self:remember(v)
  local selected_row = selected(v.documents)
  local row = orion.assert(self.document_rows_revision == self.remote:state().revision and self.document_rows[selected_row.id], orion.tr("Refresh the documents first."))
  orion.assert(not row.posted and (not row.correction_of or row.correction_of == 0), orion.tr("Select an editable draft."))
  self.draft_edit = {id = row.id, revision = self.remote:state().revision}
  self.fields.document_date, self.fields.counterparty_id = row.date, row.counterparty_id
end
function Ledger:update(v)
  self:remember(v); local edit = self.draft_edit
  orion.assert(edit and edit.revision == self.remote:state().revision, orion.tr("Select the draft again before saving."))
  self:request("documents.update", {document_id = edit.id, counterparty_id = integer(v.counterparty_id, orion.tr("Enter a counterparty ID.")),
    date = orion.assert(v.document_date, orion.tr("Enter a valid document date."))}, function()
      self.draft_edit = nil; self.notice = string.format(orion.tr("Draft %d updated."), edit.id); self:load_documents(self.doc_offset)
    end)
end
function Ledger:replace_lines(v)
  self:remember(v); local row = selected(v.documents)
  self:request("documents.replace_lines", {document_id = row.id, lines = self:line_arguments()}, function()
    if self.document_lines_document == row.id then
      self.document_lines_document, self.document_lines_offset, self.document_lines_count = nil, 0, 0
      Remote.replace_many({projection("document_lines", {}, {"id", "item_id", "vat_rate_id", "quantity", "price", "total"})})
    end
    self.notice = orion.tr("Draft lines replaced."); self:load_documents(self.doc_offset)
  end)
end
function Ledger:prepare_delete(v)
  self:remember(v)
  local row = selected(v.documents)
  local doc = orion.assert(self.document_rows_revision == self.remote:state().revision and self.document_rows[row.id], orion.tr("Refresh the documents first."))
  orion.assert(not doc.posted and (not doc.correction_of or doc.correction_of == 0) and doc.exact_money, orion.tr("Select an editable exact draft."))
  self.delete_review = {id = doc.id, revision = self.remote:state().revision}
end
function Ledger:delete_draft(v)
  self:remember(v)
  local review = self.delete_review
  orion.assert(review and review.revision == self.remote:state().revision, orion.tr("Review the draft again before deleting."))
  self:request("documents.delete", {document_id = review.id}, function()
    self.delete_review = nil
    if self.document_lines_document == review.id then
      self.document_lines_document, self.document_lines_offset, self.document_lines_count = nil, 0, 0
      Remote.replace_many({projection("document_lines", {}, {"id", "item_id", "vat_rate_id", "quantity", "price", "total"})})
    end
    self.notice = string.format(orion.tr("Draft %d deleted."), review.id); self:load_documents(self.doc_offset)
  end)
end
function Ledger:post(v)
  self:remember(v); local row = selected(v.documents)
  self:request("documents.post", {document_id = row.id}, function() self.notice = orion.tr("Document posted."); self:load_documents(self.doc_offset) end)
end
function Ledger:reverse(v)
  self:remember(v); local row = selected(v.documents)
  self:request("documents.reverse", {document_id = row.id, date = orion.assert(v.reversal_date, orion.tr("Enter a valid reversal date.")),
    reason = orion.assert(type(v.reason) == "string" and v.reason:match("%S") and v.reason, orion.tr("Enter a reason."))},
    function(result) self.notice = string.format(orion.tr("Reversal %d posted."), result.document_id); self:load_documents(0) end)
end
function Ledger:save_counterparty(v)
  self:remember(v)
  self:request("counterparties.save", {fields = {name = orion.assert(v.name and v.name:match("%S") and v.name, orion.tr("Enter a name.")),
    tax_id = v.tax_id or "", country_code = self.country}}, function(result)
      self.notice = string.format(orion.tr("Counterparty %d created."), result.id); self:load_catalog("counterparties", 0)
    end)
end
function Ledger:save_item(v)
  self:remember(v)
  self:request("items.save", {fields = {name = orion.assert(v.name and v.name:match("%S") and v.name, orion.tr("Enter a name.")),
    sku = orion.assert(v.sku and v.sku:match("%S") and v.sku, orion.tr("Enter an SKU.")),
    unit_id = integer(v.unit_id, orion.tr("Enter a unit ID.")), vat_rate_id = integer(v.catalog_vat_id, orion.tr("Enter a VAT rate ID."))}},
    function(result) self.notice = string.format(orion.tr("Item %d created."), result.id); self:load_catalog("items", 0) end)
end
function Ledger:prepare_close(v)
  self:remember(v)
  local date = orion.assert(v.close_date, orion.tr("Enter a valid close date."))
  self.closing_date, self.closing_revision = nil, nil
  self:request("period.preview_close", {date = date}, function(result)
    if self.fields.close_date ~= date then return end
    if result.blockers > 0 then
      self.notice = string.format(orion.tr("Cannot close: %d documents need attention; first document ID %d."), result.blockers, result.first_document_id)
    else
      self.closing_date, self.closing_revision = date, self.remote:state().revision
      self.notice = string.format(orion.tr("Review: close through %s. Confirm to continue."), orion.formatDate(date))
    end
  end)
end
function Ledger:close_period(v)
  self:remember(v)
  orion.assert(self.closing_date and self.closing_date == v.close_date and self.closing_revision == self.remote:state().revision,
    orion.tr("Review the close date first."))
  self:request("period.close", {date = self.closing_date}, function()
    self.notice = orion.tr("Accounting period closed."); self.closing_date, self.closing_revision = nil, nil; self:load_documents(0)
  end)
end
function Ledger:data()
  local state = self.remote:state()
  local blocked = state.busy or state.pending or state.conflict or not self.connected
  local readonly = self.role ~= "admin" and self.role ~= "accountant"
  local disabled = {connect = state.busy or (state.pending and not state.conflict), retry = state.busy or not state.pending}
  for _, name in ipairs(controls) do disabled[name] = blocked or readonly end
  disabled.close_period = blocked or self.role ~= "admin" or not self.closing_date or self.closing_revision ~= state.revision
  disabled.prepare_close = blocked or self.role ~= "admin"
  disabled.load_catalog_entry = blocked or readonly or (self.catalog_kind ~= "items" and self.catalog_kind ~= "counterparties")
  disabled.update_catalog_entry = blocked or readonly or not self.catalog_edit or self.catalog_edit.revision ~= state.revision
  disabled.delete_draft = blocked or readonly or not self.delete_review or self.delete_review.revision ~= state.revision
  disabled.update = blocked or readonly or not self.draft_edit or self.draft_edit.revision ~= state.revision
  disabled.prepare_copy_lines = blocked or readonly or not self.document_lines_document or self.document_lines_revision ~= state.revision
  disabled.copy_lines = blocked or readonly or not self.copy_review or self.copy_review.revision ~= state.revision
  for _, name in ipairs({"previous_documents", "next_documents", "previous_catalog", "next_catalog", "previous_journal", "next_journal",
                         "document_types", "vat_rates", "units", "items", "counterparties", "show_journal", "show_history", "show_posting_history", "show_document_lines", "show_revision_entries", "show_revision_lines", "find_posting_history", "history_document_id"}) do disabled[name] = blocked end
  disabled.previous_document_lines = blocked or not self.document_lines_document or self.document_lines_offset == 0
  disabled.next_document_lines = blocked or not self.document_lines_document or self.document_lines_count ~= 200
  disabled.previous_documents = blocked or self.doc_offset == 0
  disabled.previous_catalog = blocked or self.catalog_offset == 0
  disabled.previous_journal = blocked or self.journal_offset == 0
  disabled.next_documents = blocked or self.doc_count ~= 200
  disabled.next_catalog = blocked or self.catalog_count ~= 200
  disabled.next_journal = blocked or self.journal_count ~= 200
  disabled.previous_history = blocked or self.history_offset == 0
  disabled.next_history = blocked or self.history_count ~= 200
  disabled.previous_posting_history = blocked or not self.posting_history_document or self.posting_history_offset == 0
  disabled.next_posting_history = blocked or not self.posting_history_document or self.posting_history_count ~= 200
  disabled.previous_revision_lines = blocked or not self.revision_lines_revision or self.revision_lines_offset == 0
  disabled.next_revision_lines = blocked or not self.revision_lines_revision or self.revision_lines_count ~= 200
  disabled.previous_revision_entries = blocked or not self.revision_entries_revision or self.revision_entries_offset == 0
  disabled.next_revision_entries = blocked or not self.revision_entries_revision or self.revision_entries_count ~= 200
  local status = self.connected and string.format(orion.tr("Country: %s · Role: %s · Revision: %d"), self.country, self.role, state.revision or 0) or orion.tr("Not connected")
  local titles = {doc_types = "Document types", vat_rates = "VAT rates", units = "Units", items = "Items", counterparties = "Counterparties"}
  local route=self.connected and reviewed[self.country]
  -- Unsupported corrections must not appear usable on the narrow company routes.
  if route then disabled.reverse=true end
  local values = {review_note=route and orion.tr(route.note) or "",connection = status, notice = self.notice, error = self.error, catalog_title = orion.tr(titles[self.catalog_kind]),
    delete_review_title = self.delete_review and string.format(orion.tr("Delete draft ID %d and its lines? Confirm to continue."), self.delete_review.id) or orion.tr("Select an exact draft to review deletion."),
    draft_edit_title = self.draft_edit and string.format(orion.tr("Editing draft ID %d"), self.draft_edit.id) or orion.tr("Select a draft to edit its details."),
    catalog_edit_title = self.catalog_edit and string.format(orion.tr(self.catalog_edit.kind == "items" and "Editing item ID %d" or "Editing counterparty ID %d"), self.catalog_edit.id) or orion.tr("Select an item or counterparty to edit."),
    document_lines_title = self.document_lines_document and string.format(orion.tr("Lines for document ID %d"), self.document_lines_document) or orion.tr("Select a document and show its lines."),
    copy_lines_title = self.copy_review and string.format(orion.tr("Copy lines from document ID %d: %d saved, %d staged will be replaced."), self.copy_review.document_id, #self.copy_review.lines, #self.lines) or orion.tr("Review before replacing staged lines."),
    posting_history_title = self.posting_history_document and string.format(orion.tr("Posting history for document ID %d"), self.posting_history_document) or orion.tr("Select a document and show its posting history."),
    revision_lines_title = not self.revision_lines_revision and orion.tr("Select a posting snapshot to show its source lines.") or
      (self.revision_lines_available and string.format(orion.tr("Source lines for posting snapshot ID %d"), self.revision_lines_revision) or orion.tr("Source lines were not captured for this snapshot.")),
    revision_entries_title = self.revision_entries_revision and string.format(orion.tr("Entries for posting snapshot ID %d"), self.revision_entries_revision) or orion.tr("Select a posting snapshot to show its entries.")}
  for key, value in pairs(self.fields) do values[key] = value end
  return {values = values, disabled = disabled, hidden = {review_panel=not route}}
end
return Ledger
