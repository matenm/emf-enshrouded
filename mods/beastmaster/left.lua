-- Left behind (1.35.0): a reload of the script (its files changed, or it paused on an error) leaves in the world what it
-- had put there. The world's data names it, so the new script takes it out at its first step:
--   le <session> <entity> <x>,<y>,<z>   a mark that beasts guard (live.lua, pack.lua's posts) or a dummy's target
--                                       (grounds.lua): there while the id is at that place and is no creature
--   le <session> <entity> <SpawnTime>   a beast at home (home.lua), wherever it went: there while the id names the
--                                       player-side creature with that SpawnTime
--   le <session> <entity> new,<kind>,<x>,<y>,<z>,<guards>,<game time|0>   a beast out that was spawned a moment ago
--                                       (pack.lua), its SpawnTime not read yet: there while the id names a player-side
--                                       creature on that kind's animation graph within NEW_M of the place that guards
--                                       whom it was told to and, when the game's time was known, spawned then
--   le <session> <entity> held,<faction|0>,<amount>,<SpawnTime>   a wild animal held by a taming (tame.lua): `amount` is what
--                                       we added to its movement, `faction` its own when it is on our side for the time.
--                                       It stays, and gets both back. With ,<minimum>,<floor> after it (1.37.1) also the
--                                       game's own minimum health, while the floor we wrote is there; one just tamed has
--                                       such a line too, with nothing else to give back
-- Only in the same session of the world (emf.session_token): after another load of it the game has given the ids to
-- others, and it keeps neither marks nor beasts. (The beasts out are in the roster's v lines: pack.lua.)
-- M.new(env) where env has: marks() (a list of {id, x, y, z}), homes() (home.lua's objects), out() (pack.lua's beasts
-- out: entity id -> {born = {species, x, y, z, guard, at}, nil once its SpawnTime is saved}), let_go(world,
-- gone) (pack.lua's), tamings() (a list of {id, faction or nil, amount, stamp, floor and
-- old or nil}: tame.lua), log(text).
local added = require("added")
local health_mod = require("health")
local species = require("species")
local M = {}
local L = {}
L.__index = L

local PLAYER_ALLY = 11
local SPOT_M = 0.5
local NEW_M = 30     -- how far one spawned a moment ago may have gone
local NEW_NS = 3e9   -- how far its SpawnTime may be from the time kept

function M.new(env)
	return setmetatable({ env = env, list = {} }, L)
end

local function session()
	return emf.session_token and emf.session_token():match("^%S+$")
end

function L:serialize()
	local lines, token = {}, session()
	if not token then return "" end
	for _, m in ipairs(self.env.marks()) do
		lines[#lines + 1] = string.format("le %s %d %.2f,%.2f,%.2f", token, m.id, m.x, m.y, m.z)
	end
	for _, home in ipairs(self.env.homes()) do
		for id, e in pairs(home.ids) do
			if e.stamp then lines[#lines + 1] = string.format("le %s %d %d", token, id, e.stamp) end
		end
	end
	for _, h in ipairs(self.env.tamings()) do
		lines[#lines + 1] = string.format("le %s %d held,%d,%.4f,%d", token, h.id, h.faction or 0, h.amount, h.stamp)
			.. (h.floor and string.format(",%d,%d", h.old, h.floor) or "")
	end
	for id, e in pairs(self.env.out()) do
		local b = e.born
		if b then
			lines[#lines + 1] = string.format("le %s %d new,%s,%.2f,%.2f,%.2f,%d,%d", token, id, b.species, b.x, b.y, b.z, b.guard, b.at)
		end
	end
	table.sort(lines)
	return table.concat(lines, "\n")
end

function L:load(text)
	self.list = {}
	local token = session()
	for of, id, what in (text or ""):gmatch("%f[^\n\0]le (%S+) (%d+) (%S+)") do
		local x, y, z = what:match("^(%-?[%d.]+),(%-?[%d.]+),(%-?[%d.]+)$")
		local e = { id = math.tointeger(tonumber(id)), stamp = math.tointeger(tonumber(what)), x = tonumber(x), y = tonumber(y), z = tonumber(z) }
		local kind, nx, ny, nz, guard, at = what:match("^new,([^,]+),(%-?[%d.]+),(%-?[%d.]+),(%-?[%d.]+),(%d+),(%d+)$")
		if kind then
			e.kind, e.x, e.y, e.z = species.by_id(kind), tonumber(nx), tonumber(ny), tonumber(nz)
			e.guard, e.at = math.tointeger(tonumber(guard)), math.tointeger(tonumber(at))
			if not (e.kind and e.guard and e.at) then e.x = nil end
		end
		local side, amount, stamp, more = what:match("^held,(%d+),(%-?[%d.]+),(%d+)(.*)$")
		if side then
			e.side, e.amount, e.stamp = math.tointeger(tonumber(side)), tonumber(amount), math.tointeger(tonumber(stamp))
			if not (e.side and e.amount) then e.stamp = nil end
			local old, floor = more:match("^,(%-?%d+),(%-?%d+)$")
			e.old, e.floor = math.tointeger(tonumber(old)), math.tointeger(tonumber(floor))
		end
		if of == token and e.id and (e.stamp or e.x and e.y and e.z) then self.list[#self.list + 1] = e end
	end
end

-- Whether `e.id` is surely the creature spawned as `e` (a new line): one that says otherwise in anything stays.
local function newborn(world, e, x, y, z)
	local side, g = world:get("Faction", e.id), world:template("AnimationGraphResourceComponent2", e.id)
	local ai = world:get("DynamicEnemy01BehaviorState", e.id)
	if not (side and side.faction == PLAYER_ALLY and g and ai) or ai.guardEntityId ~= e.guard then return false end
	local graph = tostring(g.animationGraph):lower()
	if graph ~= e.kind.graph and graph ~= e.kind.also then return false end
	if (x - e.x) ^ 2 + (y - e.y) ^ 2 + (z - e.z) ^ 2 > NEW_M * NEW_M then return false end
	local s = world:get("SpawnTime", e.id)
	return e.at == 0 or not s or s.spawnTime <= 0 or math.abs(s.spawnTime - e.at) <= NEW_NS
end

local function still(world, e)
	local x, y, z = world:position(e.id)
	if not x or world:get("PlayerState", e.id) then return false end
	if e.kind then return newborn(world, e, x, y, z) end
	local side = world:get("Faction", e.id)
	if e.stamp then
		local s = world:get("SpawnTime", e.id)
		return side ~= nil and side.faction == PLAYER_ALLY and s ~= nil and s.spawnTime == e.stamp
	end
	return side == nil and math.abs(x - e.x) < SPOT_M and math.abs(y - e.y) < SPOT_M and math.abs(z - e.z) < SPOT_M
end

-- An animal a taming held gets its movement, its own minimum health and its own side back.
local function free(world, e)
	local s = world:position(e.id) and world:get("SpawnTime", e.id)
	if not s or s.spawnTime ~= e.stamp then return end
	local m = world:get("Movement", e.id)
	if m and m.dataStorage then added.off({ added = e.amount }, m.dataStorage, 2) end
	local h = e.old and e.floor and world:get("Health", e.id)
	if h and h.dataStorage and h.dataStorage[2] == e.floor then h.dataStorage[2] = e.old end
	local f = e.side > 0 and world:get("Faction", e.id)
	if f and f.faction == PLAYER_ALLY then f.faction = e.side end
end

-- Every step of the server world, before the parts that spawn: once after a load.
function L:step(world)
	local list = self.list
	if #list == 0 then return end
	self.list = {}
	local n, bodies = 0, {}
	for _, e in ipairs(list) do
		if e.side then
			free(world, e)
		elseif still(world, e) then
			health_mod.destroy(world, e.id)
			n = n + 1
			if e.kind then bodies[e.id] = true end
		end
	end
	self.env.let_go(world, bodies)
	if n > 0 then self.env.log(n .. " of the beasts and marks from before a reload taken out") end
end

return M
