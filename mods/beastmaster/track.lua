-- Track (Beastmaster 1.30): a player's beast smells out a wild animal that can be tamed. The beast out that is nearest
-- to its owner looks as far as its loyalty lets it (M.reach); it picks the rarest kind there (M.rank), the nearest of
-- those, turns to it, and the animal has a marker for its owner (markers.lua, `scents`) until the player is within
-- FOUND_M of it, it is tamed or dead, it is LOST times the reach away, or TRACK_S passed. One scent per player.
-- M.new(env) where env has: now(world), setting(key), species_of(world, id) (a wild animal's species, nil for any other
-- creature), creatures(world, x, z, range) (the ids to look at), level(beast) (its loyalty) and tell(world, player, text).
local species = require("species")

local M = {}
local T = {}
T.__index = T

M.REACH_M, M.REACH_LEVEL_M = 60, 10  -- m at loyalty 1, and more for each level
M.TRACK_S = 180
M.AGAIN_S = 30
M.FOUND_M = 10
M.LOST = 2

local WAYS = { "north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west" }

function M.new(env)
	local t = setmetatable({ env = env }, T)
	t:reset()
	return t
end

function T:reset()
	self.scents = {}  -- account -> {id, species, text, until_t, reach, player}
	self.next_t = {}  -- account -> when the next try is allowed
	self.check_t = 0
end

-- How far a beast of loyalty `level` smells, in metres.
function M.reach(level)
	return M.REACH_M + M.REACH_LEVEL_M * (level - 1)
end

-- How rare a kind is: a legend 4, a coat or a rare snake 3, a pack's own animal 2, the game's 1.
function M.rank(sp)
	if sp.legend then return 4 end
	if sp.rare_of or sp.colour_of then return 3 end
	return (sp.pack or sp.wilds) and 2 or 1
end

-- The compass way from (x, z) to (tx, tz): the game's north is +z, its east +x.
function M.way(x, z, tx, tz)
	local a = math.deg(math.atan(tx - x, tz - z)) % 360
	return WAYS[math.floor(a / 45 + 0.5) % 8 + 1]
end

local function distance(world, id, x, y, z)
	local ex, ey, ez = world:position(id)
	if not ex then return nil end
	return math.sqrt((ex - x) ^ 2 + (ey - y) ^ 2 + (ez - z) ^ 2), ex, ez
end

-- Does species `sp` answer to the word the player typed ("fox", "white wolf")?
local function named(sp, kind)
	return sp.id == kind or species.word(sp):find(kind, 1, true) ~= nil
end

-- `out`: the player's beasts out as {id, beast}. Returns what to tell the player.
function T:start(world, player, account, out, kind)
	if not self.env.setting("track") then return "Tracking is off (the setting Beasts can track)." end
	local x, y, z = world:position(player)
	if not x then return "You are not in the world yet." end
	local id, b, near
	for _, o in ipairs(out) do
		local d = distance(world, o.id, x, y, z)
		if d and (not near or d < near) then id, b, near = o.id, o.beast, d end
	end
	if not b then return "Call a beast first: it does the tracking." end
	local now = self.env.now(world)
	local wait = (self.next_t[account] or 0) - now
	if wait > 0 then return string.format("%s needs a moment before it can track again (%d s).", b.name, math.ceil(wait)) end
	kind = kind and kind ~= "" and kind:lower() or nil
	local reach, best = M.reach(self.env.level(b)), nil
	for _, e in ipairs(self.env.creatures(world, x, z, reach)) do
		local d, ex, ez = distance(world, e, x, y, z)
		local sp = d and d <= reach and self.env.species_of(world, e)
		if sp and (not kind or named(sp, kind)) then
			local r = M.rank(sp)
			if not best or r > best.rank or (r == best.rank and d < best.d) then
				best = { id = e, species = sp, rank = r, d = d, x = ex, z = ez }
			end
		end
	end
	self.next_t[account] = now + M.AGAIN_S
	self.scents[account] = nil
	if not best then
		return string.format("%s smells %s within %d m.", b.name,
			kind and "no " .. kind or "nothing you could tame", reach)
	end
	self.scents[account] = { id = best.id, species = best.species, reach = reach, player = player,
		until_t = now + M.TRACK_S, text = (species.word(best.species):gsub("^%l", string.upper)), beast = b.name }
	local bx, by, bz = world:position(id)
	if bx and emf.teleport and not self.env.ridden(id) then
		emf.teleport(world, id, bx, by, bz, { yaw = math.deg(math.atan(best.x - bx, best.z - bz)) % 360 })
	end
	return string.format("%s has a scent: %s, %d m to the %s.", b.name, species.a(best.species), math.floor(best.d + 0.5),
		M.way(x, z, best.x, best.z))
end

-- Once a second: a scent that is over goes, and its player hears why when they did not end it themselves.
function T:step(world, present)
	local now = self.env.now(world)
	if now < self.check_t then return end
	self.check_t = now + 1
	for account, s in pairs(self.scents) do
		local player = present and present[account]
		local x, y, z
		if player then x, y, z = world:position(player) end
		local d = x and distance(world, s.id, x, y, z)
		if not player or not d or self.env.species_of(world, s.id) ~= s.species then
			self.scents[account] = nil  -- away, gone, dead or tamed
		elseif d <= M.FOUND_M then
			self.scents[account] = nil
		elseif d > s.reach * M.LOST or now >= s.until_t then
			self.scents[account] = nil
			self.env.tell(world, player, string.format("%s lost the scent.", s.beast))
		end
	end
end

return M
