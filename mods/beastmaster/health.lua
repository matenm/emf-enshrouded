-- Tougher beasts: a species with health_mul (the bear: 2.5) keeps that many times the game's base health.
-- The game's Health attribute storage: [1] health, [2] min, [3] Health_Max_Base (the game sets it from the level),
-- [4] Health_Max_Adder, ..., [8] the maximum, which the game computes as base + adder (seen in game: a level-1 wolf with
-- base 34 and adder 51 had 85 of 85). So the adder is kept at (mul - 1) x base, also after the game rescales the base
-- for another level. (DynamicEnemyScaling.initialBaseMaxHealth stays 0 for these creatures, and writing it does
-- nothing.)
local pace = require("pace")

local M = {}
local H = {}
H.__index = H

local WAIT_S = 10  -- a beast not in the world this long after its spawn is dropped

local all = setmetatable({}, { __mode = "k" })  -- every health watch (M.destroy)

function M.new()
	local h = setmetatable({ watched = {}, pace = pace.new() }, H)
	all[h] = true
	return h
end

-- Entity `id` fell or leaves the world: the game may give the id to another creature at once.
function H:forget(id)
	self.watched[id] = nil
end

-- Takes creature `id` out of the world.
function M.destroy(world, id)
	for h in pairs(all) do h:forget(id) end
	return emf.destroy(world, id)
end

-- A new world (or a reload): entity ids from before mean nothing now.
function H:reset()
	self.watched, self.pace = {}, pace.new()
end

-- Watch a beast just put into the world: `mul` (a tamed beast's role and loyalty) or its species' health_mul (a wild
-- one). Watching it again changes its multiplier (a loyalty gained).
function H:watch(world, id, sp, mul)
	local m = mul or (sp and sp.health_mul)
	local w = self.watched[id]
	if w then
		w.mul = m or 1
		w.changed = true
	elseif m and m ~= 1 then
		self.watched[id] = { mul = m, until_s = world:tick() / 60 + WAIT_S }
	end
end

-- Every server step: ten times a second each (pace.lua), at once when its multiplier changed.
function H:step(world)
	if next(self.watched) == nil then return end
	local now = world:tick() / 60
	self.pace:keep(self.watched)
	for id, w in pairs(self.watched) do
		if not self.pace:due(id, now) and not w.changed then goto next_beast end
		w.changed = nil
		local h = world:position(id) and world:get("Health", id)
		if not h then
			if w.seen or now > w.until_s then self.watched[id] = nil end  -- gone (died, dismissed) or never came
		else
			w.seen = true
			local base = h.dataStorage[3]
			if base and base > 0 then
				local want = math.floor(base * (w.mul - 1) + 0.5)
				if h.dataStorage[4] ~= want then h.dataStorage[4] = want end
			end
		end
		::next_beast::
	end
end

return M
