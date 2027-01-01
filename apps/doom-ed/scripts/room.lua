-- Light a room on first entry and dim it on subsequent visits.
local visited = {}
function enter_sector(index)
    set_sector_light(index, visited[index] and 144 or 240)
    visited[index] = true
end
