-- The trial of the day (trials.lua): one of M.LIST for everybody in the world, the next one at each dawn. It is open to who
-- has won a trial, runs at the strength of the highest one they won and gives EXTRA more points. An entry has:
--   name, text: how the player reads it
--   kinds:      only these animals come (each has a wolf or a boar: every level meets them)
--   part, size, health: this part of the animals, this much bigger and tougher; health_one: in a
--               wave of one animal on other days too
--   alone:      for one beast, against one animal at a time, `grows` more health in each wave and for each stronger trial; the
--               extra is lost when another beast of its owner, one not told to Stay, bites too
--   hands_off:  the extra is lost when the player hits an animal
--   pause:      s between two waves
-- Kept with the world: "td <dawns seen>". The game itself counts no days.
local mark = require("words").mark

local M = {}
local D = {}
D.__index = D

M.EXTRA = 1 / 3
M.LIST = {
	{ name = mark("Wolf pack"), text = mark("only wolves come"), kinds = { "wolf" } },
	{ name = mark("Giants"), text = mark("half as many, but huge and tough"), part = 0.5, size = 1.25, health = 2, health_one = 1.4 },
	{ name = mark("One alone"), text = mark("one beast against one animal at a time, each tougher than the last"), alone = true, grows = 0.1 },
	{ name = mark("No rest"), text = mark("the waves come right after each other"), pause = 2 },
	{ name = mark("Boar herd"), text = mark("only boars come"), kinds = { "boar" } },
	{ name = mark("Hands off"), text = mark("you do not strike, your beasts do it all"), hands_off = true },
}
local DAWN, SET_BACK_H = 6, 6  -- as home.lua's: a clock that goes back by less than SET_BACK_H by day was set back

function M.new() return setmetatable({ day = 0 }, D) end

function D:reset() self.day, self.last = 0, nil end

-- A line of the save, when it is this one's.
function D:load(line)
	local n = math.tointeger(tonumber(line:match("^td (%d+)$")))
	if n then self.day = n end
end

function D:serialize() return self.day > 0 and string.format("td %d", self.day) or nil end

function D:rule() return M.LIST[self.day % #M.LIST + 1] end

-- Once a second. True when a day began.
function D:step(world)
	local h = emf.time_of_day and emf.time_of_day(world)
	local last = self.last
	self.last = h
	if not (h and last and h >= DAWN and (last < DAWN or last - h >= SET_BACK_H)) then return false end
	self.day = self.day + 1
	return true
end

-- The points a beast earns more, on top of `points`.
function M.extra(points) return points > 0 and math.max(1, math.floor(points * M.EXTRA + 0.5)) or 0 end

-- The health of an animal in wave `wave` of trial `level`, against a wild one. `fewer`: than on other days.
function M.tough(rule, wave, level, fewer)
	if rule.alone then return 1 + rule.grows * (wave + level - 2) end
	return rule.health and (fewer and rule.health or rule.health_one) or 1
end

-- Why a hit on an animal of a trial with `rule` costs its extra, or nil. `mine`: the player's own; `other`: their beast (not in the
-- trial, not on Stay) that bit.
function M.spoils(say, rule, mine, other)
	if rule.hands_off and mine then return say("You struck") end
	if rule.alone and other then return say("{name} joined in", { name = other.name }) end
end

return M
