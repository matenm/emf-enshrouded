-- Census: the players in the world (account -> entity) and its creatures (the entities with a Faction), found by looking
-- at the world's entities a slice at a time, so that no call looks at all of them at once. A big world has 100 000
-- entities and more (a small test world already 24 000), and a look at each takes a fraction of a microsecond, which
-- adds up: the Lua host pauses a mod whose call runs longer than 250 ms (seen in a player's world on Kiln, 1.22). Before
-- 1.23 Beastmaster looked at every entity of the world for the players once a second and at each hit on a beast, and
-- for monsters, sleeping beasts and targets in several other places, now and then in the same step.
--   A pass goes over every id once, spread over SPREAD_S (at most SLICE ids and SLICE calls a step of 1/60 s; more in a
-- slower one), and begins at most once every EVERY_S seconds. A world of at most SMALL entities is looked at whole
-- whenever it is asked (under a millisecond there, and what is new counts at once, as before).
--   Since 1.36.0 a pass asks the game only about the ids it does not know: nearly all of a world is props, which never
-- become creatures. The game lists its entities by their place in its table, so two lists a second apart are the same but
-- for what came and went: a pass goes along the list of the one before, and an id that stands where it stood then is what
-- it was (only the ones that are no props are written down: `special`). An id not found there is asked about; when the
-- order is new altogether that is all of them, as before 1.36.0. Each pass asks anew about one id in GROUPS, so an id the
-- game gave out again between two passes is known for what it is GROUPS passes later at most. An id is a prop once two
-- passes in a row saw it as one.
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
-- none yet (a second or two in a big world). search(world, since, last, nth, keep) is ids for a search made again and
-- again, which need not look at everything each time.
-- M.new(env) where env has now(world) (seconds).
local M = {}
local C = {}
C.__index = C

M.SMALL = 3000  -- a world of at most this many entities is looked at whole
M.SLICE = 1500  -- ids gone over per step of 1/60 s in a bigger one at most, and calls into the game for them
M.SPREAD_S = 0.5  -- seconds a pass is spread over (the first one goes as fast as SLICE allows)
M.CALLS = 600   -- calls into the game per step of 1/60 s at most in a later pass
M.LONGER = 10   -- a slower step has up to so many times as much
M.GROUPS = 4    -- a pass asks anew about one id in so many (a power of two)
M.NEAR = 32     -- entries of the last list an id is looked for from where the pass stands in it
M.LOOKUPS = 8   -- times a pass looks for one in the whole list at most
M.ARRIVED_S = 300  -- seconds an arrival is remembered (search)
M.ARRIVED_MAX = 20000  -- and so many at most
M.LATE_S = 5    -- seconds after its arrival a thing may still get a part of it: a search looks at it once more
M.WHOLE_EVERY = 2  -- one search in so many looks at the whole world (search)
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
	self.walk = nil       -- the pass under way: {ids, at, i, n, group, j, calls, players, creatures, cells, nowhere, special}
	self.prev = nil       -- a big world's list as the last pass went over it
	self.special = {}     -- the ids in it that are no props: id -> CREATURE or ONCE
	self.other = nil      -- and what one that is not in there was: PROP, after the first pass ONCE
	self.arrived = {}     -- id -> when the copy was made that had it first
	self.arrivals = 0
	self.arrived_from = nil  -- arrivals are known since then
	self.last_step = nil
	self.next_pass = 0
	self.size = nil       -- the world's entities at the last pass
	self.passes = 0
end

local function square(v) return math.floor(v / M.CELL_M) end

-- What an id was: a prop, a creature, or a prop seen once (a low id stays that: it may become a player).
local PROP, CREATURE, ONCE = 0, 1, 2

-- A new pass: the world's ids copied now. In a big world (`w.n`: its number) it goes by what the pass before found.
local function begin(self, world)
	local now = self.env.now(world)
	self.copy = { ids = world:entities(), at = now }
	local w = { ids = self.copy.ids, at = now, i = 1, calls = 0, players = {}, creatures = {}, cells = {}, nowhere = {} }
	if #w.ids > M.SMALL then
		w.n = self.passes + 1
		w.group, w.special, w.j, w.missed, w.miss_at, w.lookups = w.n % M.GROUPS, {}, 1, 0, 0, 0
	end
	return w
end

-- Entity `id`, which was a `was` in the last pass (nil: not in it, or not known).
local function look(self, world, id, w, was)
	if id <= M.PLAYER_MAX then
		w.calls = w.calls + 1
		if world:get("PlayerState", id) then
			local account = world:account(id)
			if account then w.players[account] = id end
			if w.n then w.special[id] = ONCE end
			return
		end
	end
	local creature
	if was == CREATURE and id & M.GROUPS - 1 ~= w.group then
		creature = true
	else
		w.calls = w.calls + 1
		creature = world:get("Faction", id) ~= nil
	end
	if w.n and self.prev then
		if not was then
			if not self.arrived[id] then self.arrivals = self.arrivals + 1 end
			self.arrived[id] = w.at
		end
		if creature then
			w.special[id] = CREATURE
		elseif not was or id <= M.PLAYER_MAX then
			w.special[id] = ONCE
		end
	elseif w.n and creature then
		w.special[id] = CREATURE
	end
	if creature then
		w.calls = w.calls + 1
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

-- The place of `id`, the pass's `k`th, in the last pass's list, when it does not stand at `j` there: a few entries went
-- (it is near), or a long run of them (looked for everywhere, seldom: at the 32nd, 64th, 128th .. miss in a row, and
-- LOOKUPS times in a pass at most: a list all in pieces is asked about instead). Nil: it is new, or as good as new.
local function place(prev, w, id, j, k)
	for n = j + 1, math.min(j + M.NEAR, #prev) do
		if prev[n] == id then return n end
	end
	w.missed = w.miss_at == k - 1 and w.missed + 1 or 1
	w.miss_at = k
	if w.missed >= M.NEAR and w.missed & w.missed - 1 == 0 and w.lookups < M.LOOKUPS then
		w.lookups = w.lookups + 1
		for n = 1, #prev do
			if prev[n] == id then return n end
		end
	end
	return nil
end

local function finish(self, w)
	self.found, self.list, self.size = w.players, w.creatures, #w.ids
	self.cells, self.nowhere, self.list_at = w.cells, w.nowhere, w.at
	self.walk = nil
	self.passes = self.passes + 1
	if w.n then
		self.other = self.prev and PROP or ONCE
		self.prev, self.special = w.ids, w.special
		self.arrived_from = self.arrived_from or w.at
		for id, at in pairs(self.arrived) do
			if w.at - at > M.ARRIVED_S or at > w.at then self.arrived[id], self.arrivals = nil, self.arrivals - 1 end
		end
		self.arrived_from = math.min(math.max(self.arrived_from, w.at - M.ARRIVED_S), w.at)
		if self.arrivals > M.ARRIVED_MAX then self.arrived, self.arrivals, self.arrived_from = {}, 0, w.at end
	else
		self.prev, self.special = nil, {}
		self.arrived, self.arrivals, self.arrived_from = {}, 0, nil
	end
	for account, id in pairs(self.found) do
		if self.joined[account] == id then self.joined[account] = nil end  -- the pass knows them now
	end
end

-- The whole world at once (a small one).
function C:whole(world)
	local w = begin(self, world)
	for _, id in ipairs(w.ids) do look(self, world, id, w) end
	finish(self, w)
end

-- Every step of the server world: the next slice of the pass under way, or a new pass once EVERY_S passed.
function C:step(world)
	local now = self.env.now(world)
	local dt = self.last_step and now > self.last_step and now - self.last_step or 1 / 60
	self.last_step = now
	if not self.walk then
		if now < self.next_pass then return end
		self.next_pass = now + M.EVERY_S
		self.walk = begin(self, world)
	end
	local w = self.walk
	local ids, i, last = w.ids, w.i, #w.ids
	local prev, slice, most = self.prev, nil, nil
	if w.n then
		local longer = math.max(1, math.min(dt * 60, M.LONGER))
		slice, most = math.floor(M.SLICE * longer), M.SLICE * longer  -- (a whole number: a loop over fractions is slower)
		if prev then slice, most = math.min(slice, math.ceil(last * dt / M.SPREAD_S)), M.CALLS * longer end
		last, w.calls = math.min(last, i + slice - 1), 0
	end
	if w.n and prev then
		local j, calls, group, mask, special, other, get = w.j, 0, w.group, M.GROUPS - 1, self.special, self.other, world.get
		local props = other == PROP
		for k = i, last do  -- (this loop runs over the whole world once a second: nearly every id takes the first way out)
			local id = ids[k]
			local at = prev[j] == id and j or place(prev, w, id, j, k)
			local was
			if at then
				j = at + 1
				was = special[id]
				if not was and props then
					if id & mask ~= group then goto next_id end
					calls = calls + 1
					if not get(world, "Faction", id) then
						if calls + w.calls >= most then last = k break end
						goto next_id
					end
				end
				was = was or other
			end
			look(self, world, id, w, was)
			if calls + w.calls >= most then last = k break end
			::next_id::
		end
		w.j = j
	else
		for k = i, last do
			look(self, world, ids[k], w)
			if most and w.calls >= most then last = k break end
		end
	end
	w.i = last + 1
	if w.i > #ids then finish(self, w) end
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
			for k = w.i, #w.ids do look(self, world, w.ids[k], w) end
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

-- For a search of the world made again and again: the ids to look at, when the list they are from was copied, and true
-- when they are only what the last search found (`keep`: a list of ids) and what came into the world since that search,
-- whose list was copied at `last`; it was the `nth` since one of the whole world (nil: there was none). Else all are to
-- be looked at: at the first search, when it is too long ago, and one time in WHOLE_EVERY (an id given out again between
-- two passes never left the list: nothing says that it is another thing now). A search that does not find again all that
-- was in `keep` asks for the whole world too (last nil). Nil while there is no list copied at `since` or later.
function C:search(world, since, last, nth, keep)
	if self.size and self.size <= M.SMALL then return world:entities(), self.env.now(world) end
	if not (last and self.arrived_from and last >= self.arrived_from) or nth + 1 >= M.WHOLE_EVERY then
		local ids = self:ids(world, since)
		return ids, ids and self.copy.at
	end
	if not (self.list_at and self.list_at >= since) then return nil end
	local had, came = {}, {}
	local ids = table.move(keep, 1, #keep, 1, {})
	for _, id in ipairs(keep) do had[id] = true end
	for id, at in pairs(self.arrived) do
		if at > last - M.LATE_S and not had[id] then came[#came + 1] = id end
	end
	table.sort(came)
	return table.move(came, 1, #came, #ids + 1, ids), self.list_at, true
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
