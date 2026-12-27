-- Pace (1.36.0): what need not be done at every step of the server world (60 a second) is done every EVERY_S: a tenth
-- of a second, less than anybody notices. Each entity has a turn of its own, so the work of many does not fall on one step.
-- One that was busy (P:busy) has a turn at every step for BUSY_S.
-- With slow steps (longer than EVERY_S) everything has its turn at every step.
-- M.slice(n, before, now, most): of a work that takes `n` things in a step of 1/60 s, how many in this one, `now` - `before`
-- seconds long: more in a slower one, at most `most` times as many. In a world's first step (`before` 0) `n`.
-- M.wait(n): s until the next try of what the game refused `n` times in a row (each refusal is a line in its log).
local M = {}
local P = {}
P.__index = P

M.EVERY_S = 0.095  -- six steps
M.BUSY_S = 2
local TURNS = 6

local WAITS = { 1, 5, 30, 60 }
function M.wait(n) return WAITS[math.max(1, math.min(n, #WAITS))] end

function M.new()
	return setmetatable({ at = {}, hot = {} }, P)
end

function M.slice(n, before, now, most)
	if before <= 0 then return n end
	return math.floor(n * math.max(1, math.min((now - before) * 60, most)))
end

-- Whether `id` (a whole number) has its turn at `now`; the first time at once.
function P:due(id, now)
	local at, hot = self.at[id], self.hot[id]
	if at and now < at and at - now <= M.EVERY_S and not (hot and now < hot) then return false end
	self.at[id] = now + (at and M.EVERY_S or M.EVERY_S * (id % TURNS + 1) / TURNS)
	return true
end

-- `id` has a turn at every step for BUSY_S from now.
function P:busy(id, now)
	self.hot[id] = now + M.BUSY_S
end

-- Nothing more is kept for the ids not in `ids` (id -> anything).
function P:keep(ids)
	for _, t in ipairs({ self.at, self.hot }) do
		for id in pairs(t) do
			if ids[id] == nil then t[id] = nil end
		end
	end
end

return M
