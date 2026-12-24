-- The game hours that pass (emf.time_of_day), for what goes on by the game's clock (training.lua, breeding.lua). A night
-- slept through counts its hours; a jump of more than MAX_JUMP_H (a clock set back, or set far ahead by a command)
-- counts nothing.
local M = {}
local C = {}
C.__index = C
M.MAX_JUMP_H = 12

function M.new() return setmetatable({}, C) end
function C:reset() self.last = nil end

-- Game hours since the last call (0 the first time or without a clock).
function C:hours(world)
	local h = emf.time_of_day and emf.time_of_day(world)
	if not h then return 0 end
	local last = self.last
	self.last = h
	if not last then return 0 end
	local d = h - last
	if d < 0 then d = d + 24 end
	return d <= M.MAX_JUMP_H and d or 0
end

return M
