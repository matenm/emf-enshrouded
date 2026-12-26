-- The buildings of one kind a world has (the Training Grounds, the Breeding Den): kept with the world by place, so that
-- what beasts do there goes on while nobody is near. A building's key is "x,y,z" to 0.1 m, from where it was first
-- known: one found again within SAME_M of a known one is that one (places come rounded differently from a joined
-- player's report). One that a player within SEE_M has not seen for GONE_S was taken down; only a player counts whose game tells which
-- buildings it shows (the host's, or one with Beastmaster), and only after its first SETTLE_S (it still streams in),
-- counted anew when it fast travels. And only
-- after a look at the whole world that did not find it either (stable.lua: S:sure).
-- Kept as lines "<letter> <x> <y> <z> <qx> <qy> <qz> <qw>" (or "-" for no turn).
-- M.new(letter, env) where env has: found() (the ones found now, {x, y, z, q}), present() (account -> player entity),
-- sure(since) (optional): whether the world was searched for them from end to end since then.
local wire = require("wire")

local M = {}
local K = {}
K.__index = K

local SAME_M = 1   -- m
local SEE_M = 30   -- m: a player this near a known one would see it
local GONE_S = 30  -- s
local SETTLE_S = 45  -- s: a game shows its world and has told of it (stable.lua's own SETTLE_S, and the loading before it)
local JUMP_M = 20    -- m between two checks (a second): faster than anything runs, a fast travel; the place streams in anew

function M.new(letter, env)
	local k = setmetatable({ letter = letter, env = env }, K)
	k:reset()
	return k
end

function K:reset()
	self.by_key = {}   -- key -> {x, y, z, q}
	self.missing = {}  -- key -> since when a player near it did not see it
	self.since = {}    -- player entity -> since when it is in the world, or where a fast travel put it
	self.stood = {}    -- player entity -> {x, y, z} at the last check
end

function M.key(g)
	return string.format("%.1f,%.1f,%.1f", g.x, g.y, g.z)
end

-- "x, y, z" of a key, rounded, for the replies.
function M.where(key)
	local x, y, z = key:match("^(%-?[%d.]+),(%-?[%d.]+),(%-?[%d.]+)$")
	x, y, z = tonumber(x), tonumber(y), tonumber(z)
	if not (x and y and z) then return key end
	return string.format("%d, %d, %d", math.floor(x + 0.5), math.floor(y + 0.5), math.floor(z + 0.5))
end

function K:load(text)
	self:reset()
	for line in (text or ""):gmatch("[^\r\n]+") do
		local x, y, z, rest = line:match("^" .. self.letter .. " (%S+) (%S+) (%S+) (.+)$")
		x, y, z = tonumber(x), tonumber(y), tonumber(z)
		if x and y and z then
			local g = { x = x, y = y, z = z }
			local qx, qy, qz, qw = rest:match("^(%S+) (%S+) (%S+) (%S+)$")
			qx, qy, qz, qw = tonumber(qx), tonumber(qy), tonumber(qz), tonumber(qw)
			if qx and qy and qz and qw then g.q = { x = qx, y = qy, z = qz, w = qw } end
			self.by_key[M.key(g)] = g
		end
	end
end

-- The known ones, {x, y, z, q, key}, sorted by key.
function K:list()
	local out = {}
	for k, g in pairs(self.by_key) do out[#out + 1] = { x = g.x, y = g.y, z = g.z, q = g.q, key = k } end
	table.sort(out, function(a, b) return a.key < b.key end)
	return out
end

function K:serialize()
	local lines = {}
	for _, g in ipairs(self:list()) do
		local q = g.q and string.format("%.4f %.4f %.4f %.4f", g.q.x, g.q.y, g.q.z, g.q.w) or "-"
		lines[#lines + 1] = string.format("%s %.1f %.1f %.1f %s", self.letter, g.x, g.y, g.z, q)
	end
	return table.concat(lines, "\n")
end

function K:at(key)
	return self.by_key[key]
end

-- The key of building `g` ({x, y, z}): a known one's within SAME_M, else its own.
function K:key_of(g)
	for k, kg in pairs(self.by_key) do
		if (kg.x - g.x) ^ 2 + (kg.y - g.y) ^ 2 + (kg.z - g.z) ^ 2 <= SAME_M * SAME_M then return k end
	end
	return M.key(g)
end

-- The key of the nearest within `within` metres of (x, y, z) that `free(key)` takes, or nil; and of the nearest of them
-- free or not (nil when none is that near). One that is missing (a player beside it does not see it) counts only when
-- there is no other that near.
function K:nearest(x, y, z, within, free)
	local best, best_d, any, any_d
	local near, there = {}, false  -- key -> its distance squared; whether one of them is not missing
	for k, g in pairs(self.by_key) do
		local d = (g.x - x) ^ 2 + (g.y - y) ^ 2 + (g.z - z) ^ 2
		if d <= within * within then
			near[k] = d
			there = there or not self.missing[k]
		end
	end
	for k, d in pairs(near) do
		if not (there and self.missing[k]) then
			if not any_d or d < any_d then any, any_d = k, d end
			if (not best_d or d < best_d) and free(k) then best, best_d = k, d end
		end
	end
	return best, any
end

-- The ones found now join the known ones; one that was taken down leaves them, and gone(key) runs. True when anything
-- changed (to be saved).
function K:refresh(world, now, gone)
	local found, changed = {}, false
	for _, g in ipairs(self.env.found() or {}) do
		local k = self:key_of(g)
		found[k] = true
		if not self.by_key[k] then
			changed = true
			self.by_key[k] = { x = g.x, y = g.y, z = g.z, q = g.q }
		elseif g.q and not self.by_key[k].q then
			self.by_key[k].q = g.q
			changed = true
		end
	end
	local since, stood, seers = {}, {}, {}
	for _, player in pairs(self.env.present() or {}) do
		since[player] = self.since[player] or now
		local x, y, z = world:position(player)
		local old = self.stood[player]
		stood[player] = x and { x, y, z } or old
		if x and old and (x - old[1]) ^ 2 + (y - old[2]) ^ 2 + (z - old[3]) ^ 2 > JUMP_M * JUMP_M then since[player] = now end
		if now - since[player] >= SETTLE_S and (player == emf.local_player() or wire.peer(world, player)) then
			seers[#seers + 1] = player
		end
	end
	self.since, self.stood = since, stood
	for _, g in ipairs(self:list()) do
		local k = g.key
		if found[k] then
			self.missing[k] = nil
		else
			local near = false
			for _, player in ipairs(seers) do
				local px, py, pz = world:position(player)
				if px and (px - g.x) ^ 2 + (py - g.y) ^ 2 + (pz - g.z) ^ 2 <= SEE_M * SEE_M then near = true end
			end
			if not near then
				self.missing[k] = nil
			elseif not self.missing[k] then
				self.missing[k] = now
			elseif now - self.missing[k] >= GONE_S and (not self.env.sure or self.env.sure(self.missing[k])) then
				self.by_key[k], self.missing[k] = nil, nil
				gone(k)
				changed = true
			end
		end
	end
	return changed
end

return M
