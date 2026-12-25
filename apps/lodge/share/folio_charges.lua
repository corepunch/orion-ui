-- Privacy-minimal evidence from the source stay. This is not an invoice.
local orion = require("orion")
local Hotel = require("hotel")
local plugins = require("orion.plugins")
local money, calendar = plugins.use("money", 1), plugins.use("calendar", 1)
local array = require("orion.json").array

return function(id)
  local r = orion.assert(Hotel.reservations.model:find(id), "Choose an existing stay.")
  orion.assert(r.status == "checked_out" and (r.group_id or 0) == 0,
    "Only a single checked-out stay is supported; group folios require separate review.")
  orion.assert(Hotel.valid_amount(r.rate) and Hotel.valid_amount(r.extras) and money.minor(r.extras) == 0,
    "Unitemized extras or an invalid base rate cannot be assigned a tax treatment.")
  local settings = orion.assert(Hotel.hotel_settings.model:all()[1], "Hotel country and currency must be configured.")
  local nights = calendar.between(r.arrival, r.departure)
  orion.assert(nights >= 1 and nights <= 31, "Select a stay of one to 31 actual nights.")
  -- An imported "paid" total is an opening balance, not proof of actual
  -- billable nights or settlement. Require the genuine reservation history.
  local Model, created = require("orion.model"), false
  for _, e in ipairs(Model:extend("lodge.reservation_history"):select({reservation_id = id})) do
    orion.assert(e.operation ~= "opening_balance", "A historical opening balance cannot support a reviewed folio.")
    if e.operation == "insert" then created = true end
  end
  orion.assert(created, "Original stay history is unavailable.")
  local overrides = {}
  for _, n in ipairs(Hotel.night_rates.model:select({reservation_id = id})) do
    orion.assert(not overrides[n.night] and n.night >= r.arrival and n.night < r.departure, "Ambiguous nightly override.")
    overrides[n.night] = n.amount_minor
  end
  local lines, total = array({}), 0
  for i = 0, nights - 1 do
    local day = calendar.add(r.arrival, i)
    local amount = overrides[day] or money.minor(r.rate)
    orion.assert(math.type(amount) == "integer" and amount > 0 and amount <= 100000000,
      "A complimentary, negative or unsupported night requires separate review.")
    lines[#lines + 1] = {night = day, quantity_milli = 1000, unit_minor = amount}
    total = total + amount
  end
  orion.assert(money.minor(Hotel.total(r)) == total and money.minor(Hotel.paid(r)) == total,
    "Reconcile all changes and payments before approving an accommodation handoff.")
  return {reservation_id = id, guest_ref = r.guest_id, arrival = r.arrival, departure = r.departure,
    country = settings.country, currency = settings.currency, nights = lines, total_minor = total}
end
