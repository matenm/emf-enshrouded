-- Census: the players in the world (account -> entity) and its creatures (the entities with a Faction), found by looking
-- at the world's entities a slice at a time, so that no call looks at all of them at once. A big world has 100 000
-- entities and more (a small test world already 24 000), and a look at each takes a fraction of a microsecond, which
-- adds up: the Lua host pauses a mod whose call runs longer than 250 ms (seen in a player's world on Kiln, 1.22). Before
-- 1.23 Beastmaster looked at every entity of the world for the players once a second and at each hit on a beast, and
-- for monsters, sleeping beasts and targets in several other places, now and then in the same step.
--   A pass looks at every entity once, SLICE entities per step, and begins at most once every EVERY_S seconds. A world of
-- at most SLICE entities is looked at whole whenever it is asked (under a millisecond there, and what is new counts at
-- once, as before).
--   Since 1.34.0 it is the one place that copies the world's list of ids (a copy of 100 000 ids is work by itself), and
-- a creature is filed under the square of the map it stood on, so that who looks for one near a place reads the few
-- near it instead of all of them.
--   players(world) is the last pass's players and the ones that joined since (emf.on_player_joined; the host's own
-- player, emf.local_player()), each checked to be a player still: one who left is gone at once, one who came is there
-- after the next pass at the latest. creatures(world) is the last pass's list: an id in it may name nothing any more,
-- or another entity (the game gives ids out again), so the caller checks what it reads; a creature that came since
-- the pass began counts after the next one. creatures(world, x, z, range): only those that can be within `range` metres
-- of (x, z) now (SLACK_M more than that of where the pass saw them, or FAST_M for each second since; the caller
-- measures); creatures_by(world, points, range): near any of `points` ({x, z} each), each creature once.
--   ids(world, since) is a list of every entity copied at time `since` or later (a search of its own, a slice a step:
-- stable.lua, idle.lua), creatures_since(world, since) the creatures of a pass whose copy is that new; nil while there is
-- none yet (a second or two in a big world).
-- M.new(env) where env has now(world) (seconds).
local M = {}
local C = {}
C.__index = C

M.SMALL = 3000  -- a world of at most this many entities is looked at whole
M.SLICE = 1500  -- entities looked at per step in a bigger one (one component read each, a creature's position besides)
M.EVERY_S = 1   -- seconds: a new pass begins at most this often
M.PLAYER_MAX = 1023  -- players have the lowest entity ids (world:account knows no higher one)
M.CELL_M = 64   -- metres: the side of a square of the map
M.SLACK_M = 40  -- metres a creature may have gone since a pass saw it (two seconds and a half at a gallop)
M.FAST_M = 16   -- metres a second at a gallop: past SLACK_M when the list is older (a very big world, slow steps)
M.OLD_S = 30    -- seconds: no list counts as older (a clock that jumps would have every square of the map looked up)
local FAR = 1e7 -- metres: a position past this is none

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
	self.cells = {}       -- them by the square they stood on: x -> z -> ids (squares counted from the origin)
	self.nowhere = {}     -- the ones without a position then
	self.copy = nil       -- the last copy of the world's ids: {ids, at}
	self.list_at = nil    -- when the copy behind `list` was made
	self.walk = nil       -- the pass under way: {ids, at, i, players, creatures, cells, nowhere}
	self.next_pass = 0
	self.size = nil       -- the world's entities at the last pass
	self.passes = 0
end

local function square(v) return math.floor(v / M.CELL_M) end

-- A new pass: the world's ids copied now.
local function begin(self, world)
	local now = self.env.now(world)
	self.copy = { ids = world:entities(), at = now }
	return { ids = self.copy.ids, at = now, i = 1, players = {}, creatures = {}, cells = {}, nowhere = {} }
end

local function look(world, id, w)
	if id <= M.PLAYER_MAX and world:get("PlayerState", id) then
		local account = world:account(id)
		if account then w.players[account] = id end
	elseif world:get("Faction", id) then
		w.creatures[#w.creatures + 1] = id
		local x, _, z = world:position(id)
		local list = w.nowhere
		if x and math.abs(x) < FAR and math.abs(z) < FAR then
			local cx, cz = square(x), square(z)
			local column = w.cells[cx]
			if not column then
				column = {}
				w.cells[cx] = column
			end
			list = column[cz]
			if not list then
				list = {}
				column[cz] = list
			end
		end
		list[#list + 1] = id
	end
end

local function finish(self, w)
	self.found, self.list, self.size = w.players, w.creatures, #w.ids
	self.cells, self.nowhere, self.list_at = w.cells, w.nowhere, w.at
	self.walk = nil
	self.passes = self.passes + 1
	for account, id in pairs(self.found) do
		if self.joined[account] == id then self.joined[account] = nil end  -- the pass knows them now
	end
end

-- The whole world at once (a small one).
function C:whole(world)
	local w = begin(self, world)
	for _, id in ipairs(w.ids) do look(world, id, w) end
	finish(self, w)
end

-- Every step of the server world: the next slice of the pass under way, or a new pass once EVERY_S passed.
function C:step(world)
	local now = self.env.now(world)
	if not self.walk then
		if now < self.next_pass then return end
		self.next_pass = now + M.EVERY_S
		self.walk = begin(self, world)
	end
	local w = self.walk
	local last = #w.ids <= M.SMALL and #w.ids or math.min(#w.ids, w.i + M.SLICE - 1)
	for k = w.i, last do look(world, w.ids[k], w) end
	w.i = last + 1
	if w.i > #w.ids then finish(self, w) end
end

-- A small world (or one not passed yet that turns out small) is looked at whole now.
function C:fresh(world)
	if self.size == nil then  -- no pass yet: the first one begins now, and ends now when the world is small
		if not self.walk then
			self.next_pass = self.env.now(world) + M.EVERY_S
			self.walk = begin(self, world)
		end
		local w = self.walk
		if #w.ids <= M.SMALL then
			for k = w.i, #w.ids do look(world, w.ids[k], w) end
			w.i = #w.ids + 1
			finish(self, w)
		end
	elseif self.size <= M.SMALL then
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

-- The creatures of the squares within range + SLACK_M of (x, z), after those in `out`; `had`: squares not taken again.
local function around(self, world, x, z, range, out, had)
	if not (x and z and math.abs(x) < FAR and math.abs(z) < FAR) then return end
	local age = self.list_at and math.min(self.env.now(world) - self.list_at, M.OLD_S) or 0
	local r = range + math.max(M.SLACK_M, age * M.FAST_M)
	for cx = square(x - r), square(x + r) do
		local column = self.cells[cx]
		if column then
			for cz = square(z - r), square(z + r) do
				local list = column[cz]
				if list and not (had and had[list]) then
					if had then had[list] = true end
					table.move(list, 1, #list, #out + 1, out)
				end
			end
		end
	end
end

-- The creatures (entities with a Faction) as the last pass saw them; with a place, only those that can be within `range`
-- metres of it.
function C:creatures(world, x, z, range)
	self:fresh(world)
	if not range then return self.list end
	local out = table.move(self.nowhere, 1, #self.nowhere, 1, {})
	around(self, world, x, z, range, out)
	return out
end

-- The creatures that can be within `range` metres of one of `points` ({x, z} each), each once.
function C:creatures_by(world, points, range)
	self:fresh(world)
	local out, had = table.move(self.nowhere, 1, #self.nowhere, 1, {}), {}
	for _, p in ipairs(points) do around(self, world, p[1], p[2], range, out, had) end
	return out
end

-- Every entity's id, copied at time `since` or later; nil while there is no copy that new (the next pass makes one).
function C:ids(world, since)
	if self.size and self.size <= M.SMALL then return world:entities() end
	return self.copy and self.copy.at >= since and self.copy.ids or nil
end

-- The creatures of a pass whose copy of the ids was made at `since` or later; nil while there is none.
function C:creatures_since(world, since)
	self:fresh(world)
	return self.list_at and self.list_at >= since and self.list or nil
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
