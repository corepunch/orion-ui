-- Car service work order (Заказ-наряд).
-- Records labor (services) and spare parts for a vehicle, then posts a single
-- sales document: parts become document lines and labor becomes a manual journal
-- entry (Dt receivables / Kt labor-revenue account).
local orion   = require("orion")
local Model   = require("orion.model")
local ledger  = require("ledger")
local Plugins = require("orion.plugins")
local money   = Plugins.use("money", 1)

local Documents = Model:extend("ib.documents")
local Entries   = Model:extend("ib.entries")
local DocTypes  = Model:extend("cfg.doc_types")
local DocLines  = Model:extend("ib.doc_lines")

local round2 = money.round

-- Where each chart-of-accounts configuration keeps revenue and receivables.
local ACCOUNTS = {
    ["ru-2003"] = {revenue = "90.01", vat = "90.03", receivable = "62.01", labor_revenue = "90.01"},
    ["ru-2026"] = {revenue = "90.01", vat = "90.03", receivable = "62.01", labor_revenue = "90.01"},
    ["de-2003"] = {revenue = "8400",                 receivable = "1400"},
    ["de-2026"] = {revenue = "8400",                 receivable = "1400"},
}

local function accountId(code)
    local account = code and ledger.account(code)
    return account and account.id
end

local AutoService = {form = "autoservice", title = orion.tr("Work Order")}

-- ── Lifecycle ──────────────────────────────────────────────────────────────

function AutoService:init()
    local _, periodEnd = ledger.period()
    self.date           = periodEnd ~= "" and periodEnd or orion.today()
    self.counterparty_id = nil
    self.plate          = ""
    self.vin            = ""
    self.vehicle        = ""
    self.mileage        = nil
    -- Input-row defaults for the Services tab.
    self.svc_description = ""
    self.svc_hours       = 1
    self.svc_rate        = 0
    -- Input-row defaults for the Parts tab.
    self.part_item  = nil
    self.part_qty   = 1
    self.part_price = 0
    -- Row data (in-memory tables).
    self.services = {}
    self.parts    = {}
end

-- ── Internal helpers ───────────────────────────────────────────────────────

-- Copy all header and input-row values from the form back into self.
function AutoService:_sync(values)
    self.date            = values.date
    self.counterparty_id = values.counterparty
    self.plate           = values.plate   or ""
    self.vin             = values.vin     or ""
    self.vehicle         = values.vehicle or ""
    self.mileage         = values.mileage
    self.svc_description = values.svc_description or ""
    self.svc_hours       = values.svc_hours  or 1
    self.svc_rate        = values.svc_rate   or 0
    self.part_item       = values.part_item
    self.part_qty        = values.part_qty   or 1
    self.part_price      = values.part_price or 0
end

-- Labor subtotal and parts subtotal.
function AutoService:_totals()
    local labor, parts_total = 0, 0
    for _, s in ipairs(self.services) do labor       = labor       + (s.amount or 0) end
    for _, p in ipairs(self.parts)    do parts_total = parts_total + (p.amount or 0) end
    return labor, parts_total
end

-- Document comment that also serves as the deduplication key.
function AutoService:_comment()
    local id = self.plate ~= "" and self.plate or self.vin ~= "" and self.vin or nil
    if id then
        return string.format(orion.tr("Work order: %s, %s"), id, orion.formatDate(self.date))
    else
        return string.format(orion.tr("Work order: %s"), orion.formatDate(self.date))
    end
end

-- ── data() ─────────────────────────────────────────────────────────────────

function AutoService:data()
    local labor, parts_total = self:_totals()
    local grand = labor + parts_total
    return {
        values = {
            date             = self.date,
            counterparty     = self.counterparty_id,
            plate            = self.plate,
            vin              = self.vin,
            vehicle          = self.vehicle,
            mileage          = self.mileage,
            svc_description  = self.svc_description,
            svc_hours        = self.svc_hours,
            svc_rate         = self.svc_rate,
            part_item        = self.part_item,
            part_qty         = self.part_qty,
            part_price       = self.part_price,
            labor_total      = orion.formatNumber(labor,       2),
            parts_total      = orion.formatNumber(parts_total, 2),
            grand_total      = orion.formatNumber(grand,       2),
        },
        lists = {
            services = self.services,
            parts    = self.parts,
        },
        disabled = {
            post           = (#self.services == 0 and #self.parts == 0),
            remove_service = (#self.services == 0),
            remove_part    = (#self.parts    == 0),
        },
    }
end

-- ── Action methods ─────────────────────────────────────────────────────────

-- Recalculate all row amounts from stored hours/rate and qty/price.
function AutoService:calculate(values)
    self:_sync(values)
    for _, s in ipairs(self.services) do
        s.amount = round2((s.hours or 0) * (s.rate or 0))
    end
    for _, p in ipairs(self.parts) do
        p.amount = round2((p.quantity or 0) * (p.price or 0))
    end
end

-- Append a new labor line from the Services input row.
function AutoService:add_service(values)
    self:_sync(values)
    local desc  = self.svc_description
    local hours = self.svc_hours
    local rate  = self.svc_rate
    if not desc or desc == "" then
        orion.fail(orion.tr("Enter a service description."))
    end
    if not hours or hours <= 0 then
        orion.fail(orion.tr("Enter the number of hours."))
    end
    if not rate or rate <= 0 then
        orion.fail(orion.tr("Enter the hourly rate."))
    end
    table.insert(self.services, {
        id          = #self.services + 1,
        description = desc,
        hours       = hours,
        rate        = rate,
        amount      = round2(hours * rate),
    })
    self.svc_description = ""  -- clear description; keep hours and rate for the next line
end

-- Remove the last labor line.
function AutoService:remove_service(values)
    self:_sync(values)
    if #self.services == 0 then
        orion.fail(orion.tr("There are no services to remove."))
    end
    table.remove(self.services)
end

-- Append a new parts line from the Parts input row.
function AutoService:add_part(values)
    self:_sync(values)
    local item_id = self.part_item
    local qty     = self.part_qty
    local price   = self.part_price
    if not item_id then
        orion.fail(orion.tr("Choose an item from the catalog."))
    end
    if not qty or qty <= 0 then
        orion.fail(orion.tr("Enter the quantity."))
    end
    if not price or price < 0 then
        orion.fail(orion.tr("Enter the item price."))
    end
    table.insert(self.parts, {
        id       = #self.parts + 1,
        item_id  = item_id,
        quantity = qty,
        price    = price,
        amount   = round2(qty * price),
    })
    self.part_item  = nil  -- clear item selection; keep qty and price for the next line
    self.part_price = 0
end

-- Remove the last parts line.
function AutoService:remove_part(values)
    self:_sync(values)
    if #self.parts == 0 then
        orion.fail(orion.tr("There are no parts to remove."))
    end
    table.remove(self.parts)
end

-- Validate, create the sales document with lines and entries, and post it.
function AutoService:post(values)
    self:calculate(values)

    local date         = orion.assert(self.date,           orion.tr("Enter the date."))
    local counterparty = orion.assert(self.counterparty_id, orion.tr("Choose a customer."))

    local labor, parts_total = self:_totals()
    if labor == 0 and parts_total == 0 then
        orion.fail(orion.tr("Add at least one service or part."))
    end

    -- Prevent duplicate posting.
    local comment = self:_comment()
    local already = Documents:find{comment = comment}
    if already then
        orion.fail(string.format(
            orion.tr("This work order is already posted as %s."), already.number))
    end

    -- Find a sale document type; fall back to the first non-opening document type.
    local saleType = DocTypes:select(function(t) return t.form == "sale" end)[1]
    if not saleType then
        saleType = DocTypes:select(
            function(t) return t.form ~= nil and t.form ~= "operation" end)[1]
    end
    if not saleType then
        saleType = DocTypes:select(function(t) return t.form ~= nil end)[1]
    end
    orion.assert(saleType, orion.tr("No sale document type found in the configuration."))

    local cfg        = ACCOUNTS[ledger.configuration] or {}
    local receivable = ledger.account(cfg.receivable)
    local revenue    = ledger.account(cfg.labor_revenue or cfg.revenue)
    orion.assert(receivable, orion.tr("No receivables account configured."))
    orion.assert(revenue,    orion.tr("No revenue account configured."))

    Documents:transaction(function()
        local doc = orion.assert(Documents:create{
            doc_type_id      = saleType.id,
            date             = date,
            comment          = comment,
            counterparty_id  = counterparty,
        })

        -- Parts as document lines (picked up by the posting engine automatically).
        for _, part in ipairs(self.parts) do
            orion.assert(DocLines:create{
                document_id = doc.id,
                item_id     = part.item_id,
                quantity    = part.quantity,
                price       = part.price,
                amount      = part.amount,
            })
        end

        -- Labor as a manual journal entry: Dt receivables / Kt labor-revenue.
        if labor > 0 then
            local rcvIsCP  = receivable.analytics == "counterparties"
            local revIsCP  = revenue.analytics    == "counterparties"
            local vehicle_id = self.plate ~= "" and self.plate
                            or self.vin   ~= "" and self.vin
                            or nil
            local content = vehicle_id
                and string.format(orion.tr("Labor, %s"), vehicle_id)
                or  orion.tr("Labor charges")
            orion.assert(Entries:create{
                document_id        = doc.id,
                debit_id           = receivable.id,
                credit_id          = revenue.id,
                amount             = labor,
                debit_subconto_id  = rcvIsCP and counterparty or 0,
                credit_subconto_id = revIsCP and counterparty or 0,
                content            = content,
            })
        end

        orion.assert(ledger.post(doc.id))
    end)

    self.app.close(1)
end

return AutoService
