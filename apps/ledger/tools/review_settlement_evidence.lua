-- Only the existing offline calculator; no native book, bank or writable API.
if type(math.type)~="function" or type(utf8)~="table" then
  io.stderr:write("LEDGER_EXACT_LUA_UNAVAILABLE\n");os.exit(2)
end
local root=assert(arg[0]:match("^(.*)apps/ledger/tools/review_settlement_evidence%.lua$"))
local json=dofile(root.."share/lua/orion/json.lua")
ledger={}
dofile(root.."apps/ledger/share/stdplugs/30-invoices.lua")
dofile(root.."apps/ledger/share/stdplugs/35-settlement-review.lua")
local raw=io.read(2097153);assert(raw and #raw<=2097152,"bounded input required")
local input=json.decode(raw)
-- The shared evaluator accepts ordinary Lua arrays, not a JSON tagged array.
local rows={};for i,event in ipairs(input.events) do rows[i]=event end
local review=ledger.invoice.review_settlements(input.snapshot,rows)
io.write(json.encode({paid_minor=review.paid_minor,applied_minor=review.applied_minor,
  outstanding_minor=review.outstanding_minor,advance_minor=review.advance_minor}),"\n")
