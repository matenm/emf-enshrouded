-- Census: the players in the world (account -> entity) and its creatures (the entities with a Faction), found by looking
-- at the world's entities a slice at a time, so that no call looks at all of them at once. A big world has 100 000
-- entities and more (a small test world already 24 000), and a look at each takes a fraction of a microsecond, which
-- adds up: the Lua host pauses a mod whose call runs longer than 250 ms (seen in a player's world on Kiln, 1.22). Before
-- 1.23 Beastmaster looked at every entity of the world for the players once a second and at each hit on a beast, and
-- for monsters, sleeping beasts and targets in several other places, now and then in the same step.
--   A pass looks at every entity once, SLICE entities per step, and begins at most once every EVERY_S seconds. A world of
-- at most SLICE entities is looked at whole whenever it is asked (under a millisecond there, and what is new counts at
-- once, as before).
--   players(world) is the last pass's players and the ones that joined since (emf.on_player_joined; the host's own
-- player, emf.local_player()), each checked to be a player still: one who left is gone at once, one who came is there
-- after the next pass at the latest. creatures(world) is the last pass's list: an id in it may name nothing any more,
-- or another entity (the game gives ids out again), so the caller checks what it reads; a creature that came since
-- the pass began counts after the next one.
-- M.new(env) where env has now(world) (seconds).
local M = {}
local C = {}
C.__index = C

M.SLICE = 3000  -- entities looked at per step (two component reads each)
M.EVERY_S = 1   -- seconds: a new pass begins at most this often

function M.new(env)
	local c = setmetatable({ env = env }, C)
	c:reset()
	return c
end

-- A new world (or a reload): nothing known.
function C:reset()
	self.found = {}       -- account -> player entity, as the last pass saw them
	self.joined = {}      -- account -> player entity, joined since (their own event)
	self.list = {}        -- the creatures of the last pass
	self.walk = nil       -- the pass under way: {ids, i, players, creatures}
	self.next_pass = 0
	self.size = nil       -- the world's entities at the last pass
	self.passes = 0
end

local function look(world, id, w)
	if world:get("PlayerState", id) then
		local account = world:account(id)
		if account then w.players[account] = id end
	elseif world:get("Faction", id) then
		w.creatures[#w.creatures + 1] = id
	end
end

local function finish(self, w)
	self.found, self.list, self.size = w.players, w.creatures, #w.ids
	self.walk = nil
	self.passes = self.passes + 1
	for account, id in pairs(self.found) do
		if self.joined[account] == id then self.joined[account] = nil end  -- the pass knows them now
	end
end

-- The whole world at once (a small one).
function C:whole(world)
	local w = { ids = world:entities(), players = {}, creatures = {} }
	for _, id in ipairs(w.ids) do look(world, id, w) end
	finish(self, w)
end

-- Every step of the server world: the next slice of the pass under way, or a new pass once EVERY_S passed.
function C:step(world)
	local now = self.env.now(world)
	if not self.walk then
		if now < self.next_pass then return end
		self.next_pass = now + M.EVERY_S
		self.walk = { ids = world:entities(), i = 1, players = {}, creatures = {} }
	end
	local w = self.walk
	local last = math.min(#w.ids, w.i + M.SLICE - 1)
	for k = w.i, last do look(world, w.ids[k], w) end
	w.i = last + 1
	if w.i > #w.ids then finish(self, w) end
end

-- A small world (or one not passed yet that turns out small) is looked at whole now.
function C:fresh(world)
	if self.size == nil then  -- no pass yet: the first one begins now, and ends now when the world is small
		if not self.walk then
			self.next_pass = self.env.now(world) + M.EVERY_S
			self.walk = { ids = world:entities(), i = 1, players = {}, creatures = {} }
		end
		local w = self.walk
		if #w.ids - w.i + 1 <= M.SLICE then
			for k = w.i, #w.ids do look(world, w.ids[k], w) end
			w.i = #w.ids + 1
			finish(self, w)
		end
	elseif self.size <= M.SLICE then
		self:whole(world)
	end
end

local function is_player(world, id, account)
	return id ~= nil and world:get("PlayerState", id) ~= nil and world:account(id) == account
end

-- account -> player entity for every player in the world now.
function C:players(world)
	self:fresh(world)
	local out = {}
	for account, id in pairs(self.found) do
		if is_player(world, id, account) then out[account] = id end
	end
	for account, id in pairs(self.joined) do
		if not out[account] and is_player(world, id, account) then out[account] = id end
	end
	local me = emf.local_player and emf.local_player()
	local mine = me and me ~= 0 and world:get("PlayerState", me) and world:account(me)
	if mine and not out[mine] then out[mine] = me end
	return out
end

-- The entity of the player with `account` in the world now, or nil.
function C:player(world, account)
	return self:players(world)[account]
end

-- The creatures (entities with a Faction) as the last pass saw them.
function C:creatures(world)
	self:fresh(world)
	return self.list
end

-- A pass went over the whole world since the last reset (its creatures are known).
function C:ready()
	return self.passes > 0
end

-- emf.on_player_joined / on_player_left
function C:on_joined(account, id)
	if account and id then self.joined[account] = id end
end

function C:on_left(account)
	if account then
		self.joined[account] = nil
		self.found[account] = nil
	end
end

return M
