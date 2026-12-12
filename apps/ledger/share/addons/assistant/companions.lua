local ledger = require('ledger')
local companions = {'Tally', 'Quill', 'Pip', 'Dot'}

function companions.current()
  local id = ledger.assistantIndex()
  return companions[id] and id or 1
end

function companions.model(id)
  return 'assets/'..companions[id]:lower()..'.mdl'
end

return companions
