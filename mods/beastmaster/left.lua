-- Left behind (1.35.0): a reload of the script (its files changed, or it paused on an error) leaves in the world what it
-- had put there. The world's data names it, so the new script takes it out at its first step:
--   le <session> <entity> <x>,<y>,<z>   a mark that beasts guard (live.lua, pack.lua's posts) or a dummy's target
--                                       (grounds.lua): there while the id is at that place and is no creature
--   le <session> <entity> <SpawnTime>   a beast at home (home.lua), wherever it went: there while the id names the
--                                       player-side creature with that SpawnTime
-- Only in the same session of the world (emf.session_token): after another load of it the game has given the ids to
-- others, and it keeps neither marks nor beasts. (The beasts out are in the roster's v lines: pack.lua.)
-- M.new(env) where env has: marks() (a list of {id, x, y, z}), homes() (home.lua's objects), log(text).
local health_mod = require("health")
local M = {}
local L = {}
L.__index = L

local PLAYER_ALLY = 11
local SPOT_M = 0.5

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
	table.sort(lines)
	return table.concat(lines, "\n")
end

function L:load(text)
	self.list = {}
	local token = session()
	for of, id, what in (text or ""):gmatch("%f[^\n\0]le (%S+) (%d+) (%S+)") do
		local x, y, z = what:match("^(%-?[%d.]+),(%-?[%d.]+),(%-?[%d.]+)$")
		local e = { id = math.tointeger(tonumber(id)), stamp = math.tointeger(tonumber(what)), x = tonumber(x), y = tonumber(y), z = tonumber(z) }
		if of == token and e.id and (e.stamp or e.x and e.y and e.z) then self.list[#self.list + 1] = e end
	end
end

local function still(world, e)
	local x, y, z = world:position(e.id)
	if not x or world:get("PlayerState", e.id) then return false end
	local side = world:get("Faction", e.id)
	if e.stamp then
		local s = world:get("SpawnTime", e.id)
		return side ~= nil and side.faction == PLAYER_ALLY and s ~= nil and s.spawnTime == e.stamp
	end
	return side == nil and math.abs(x - e.x) < SPOT_M and math.abs(y - e.y) < SPOT_M and math.abs(z - e.z) < SPOT_M
end

-- Every step of the server world, before the parts that spawn: once after a load.
function L:step(world)
	local list = self.list
	if #list == 0 then return end
	self.list = {}
	local n = 0
	for _, e in ipairs(list) do
		if still(world, e) then
			health_mod.destroy(world, e.id)
			n = n + 1
		end
	end
	if n > 0 then self.env.log(n .. " of the beasts at home and marks from before a reload taken out") end
end

return M
