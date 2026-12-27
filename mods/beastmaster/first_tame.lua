-- A player's first beast (1.34; the setting first_tame): until they have had one of their own (a pack beast does not
-- count) an accident does not take it from them.
--   A wild beast that can be tamed by defeat and is within taming range (and REACH_M more) of such a player cannot fall
--   under SLIVER of its health: the game's own minimum in its Health storage ([2], as tame.lua's guard writes it), set
--   before the blow, since a hit is only told of after it was dealt. From the moment it is down there it has HOLD_S: it
--   cannot fall and does not fight players, and the player is told to tame it. Then it can fall like any other, and is
--   never held again; the player gets no such help for GAP_S more, so the rest of its pack can be fought.
--   Never a boss, a legend (only food wins one over) or a small critter (rats are everywhere). A hit from anyone else ends
--   it for that beast: nobody else's fight is held up for longer than that hit.
--   While they feed a beast, the feeding window is WINDOW times as long.
-- M.new(env) where env has: setting(key), now(world), tell(world, player, text), players(world) (account -> entity),
-- creatures(world, x, z, range) (census.lua's), kinds(account) (the kinds of beast they have had: kind -> true), species_of(world, id), boss(world,
-- id), calm(world, id) (it stops fighting players), taming(id) (a taming channel has it), host(player) (they play on this
-- game: the keys in the settings are theirs).
local species = require("species")
local words = require("words")

local M = {}
local F = {}
F.__index = F

M.SLIVER = 0.05
M.REACH_M = 4
M.HOLD_S = 12
M.GAP_S = 60
M.WINDOW = 3
local LOOK_S = 0.5  -- between two looks for beasts near

function M.new(env)
	local f = setmetatable({ env = env }, F)
	f:reset()
	return f
end

-- A new world (or a reload): entity ids from before mean nothing now.
function F:reset()
	self.held = {}   -- beast entity -> {floor, old (the game's minimum), sp, near = {account = true}, by, since, told}
	self.done = {}   -- beast entity -> true: it had its time, or someone else fights it
	self.wait = {}   -- account -> no other beast is held for them until then
	self.next_t = 0
end

-- Whether `player` gets the help: the setting is on and they have had no beast of their own.
function F:novice(world, player)
	if not self.env.setting("first_tame") then return false end
	local account = world:get("PlayerState", player) and world:account(player)
	if not account then return false end
	for kind in pairs(self.env.kinds(account)) do
		if not species.is_carrier(kind) then return false end
	end
	return true
end

-- How many times as long `player`'s feeding window is.
function F:window(world, player)
	return self:novice(world, player) and M.WINDOW or 1
end

-- The beast's own minimum health back (only while ours is still there).
function F:let_go(world, id)
	local h = self.held[id]
	self.held[id] = nil
	local c = h and world:position(id) and world:get("Health", id)
	if c and c.dataStorage and c.dataStorage[2] == h.floor then c.dataStorage[2] = h.old end
end

local function hold(self, world, id, sp)
	local cur, max = emf.health(world, id)
	local c = world:get("Health", id)
	if not (cur and max and cur > 0 and max > 0 and c and c.dataStorage) then return nil end
	local floor = math.max(1, math.floor(max * M.SLIVER))
	local old = c.dataStorage[2]
	if old == floor then old = 0 end  -- ours, from before a reload of the script
	self.held[id] = { floor = math.min(floor, cur), old = old, sp = sp }
	return self.held[id]
end

-- The beasts near the players who get the help: held from now on; the others let go.
local function look(self, world, now)
	local near = {}
	local reach = self.env.setting("tame_range_m") + M.REACH_M
	for account, player in pairs(self.env.players(world)) do
		local x, y, z = world:position(player)
		if x and self:novice(world, player) then
			for _, id in ipairs(self.env.creatures(world, x, z, reach)) do
				local bx, by, bz = world:position(id)
				if bx and (bx - x) ^ 2 + (by - y) ^ 2 + (bz - z) ^ 2 <= reach * reach and not self.done[id] then
					local h = self.held[id]
					if h and h.since or now >= (self.wait[account] or 0) then
						near[id] = near[id] or {}
						near[id][account] = true
					end
				end
			end
		end
	end
	for id, accounts in pairs(near) do
		local h = self.held[id]
		if not self.env.taming(id) then
			local sp = self.env.species_of(world, id)
			if not sp or sp.small or sp.legend or self.env.boss(world, id) then
				h = nil
			else
				h = h or hold(self, world, id, sp)
			end
		end
		if h then h.near = accounts else near[id] = nil end
	end
	for id in pairs(self.held) do
		if not near[id] then self:let_go(world, id) end
	end
	for id in pairs(self.done) do
		if not world:position(id) then self.done[id] = nil end  -- the game gives ids out again
	end
end

-- Every step of the server world.
function F:step(world)
	local now = self.env.now(world)
	if now >= self.next_t or now < self.next_t - LOOK_S then
		self.next_t = now + LOOK_S
		look(self, world, now)
	end
	for id, h in pairs(self.held) do
		local c = world:position(id) and world:get("Health", id)
		local cur = c and c.dataStorage and emf.health(world, id)
		if not cur or cur <= 0 then
			self.held[id] = nil
		else
			if not h.since and cur <= h.floor then
				h.since = now
				for account in pairs(h.near) do self.wait[account] = now + M.HOLD_S + M.GAP_S end
			end
			if h.since and h.by and not h.told and world:position(h.by) then  -- (the hit can be told of after the health is down)
				h.told = true
				local say = words.of(h.by, world:account(h.by))
				local it = { kind = species.word(h.sp, say), key = self.env.setting("wheel_key"), n = M.HOLD_S }
				self.env.tell(world, h.by, self.env.host(h.by)
					and say("The {kind} is beaten: stop hitting it, hold {key} and choose Tame. For {n} s it cannot fall.", it)
					or say("The {kind} is beaten: stop hitting it, open the beast wheel and choose Tame. For {n} s it cannot fall.", it))
			end
			if h.since and now - h.since >= M.HOLD_S and not self.env.taming(id) then
				self.done[id] = true
				self:let_go(world, id)
			else
				if c.dataStorage[2] ~= h.floor then c.dataStorage[2] = h.floor end  -- the game may write it back
				if h.since and not self.env.taming(id) then self.env.calm(world, id) end  -- what cannot fall does not bite
			end
		end
	end
end

-- A hit on a held beast: from a player who gets the help, or its end.
function F:on_hit(world, source, target)
	local h = self.held[target]
	if not h or not source or source == 0 or source == target then return end
	if self:novice(world, source) then
		h.by = source
	else
		self.done[target] = true
		self:let_go(world, target)
	end
end

return M
