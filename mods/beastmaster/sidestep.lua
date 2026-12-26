-- Out of the way (1.34.0): a beast that stands close in front of its owner while they want to move goes behind them.
-- "In front": within BLOCK_M of the owner, within about 45 degrees of where they want to go (the movement stick or keys,
-- PlayerInput's movementStick, turned by the camera; without either, the way they moved last). It counts once that
-- lasted WAIT_S and the beast did not get ahead STAND_M by itself (one that runs before its owner is not in the way).
-- A beast on Stay or Guard goes only when its owner really pushes: PUSH_S of wanting to move while they get nowhere;
-- it guards its post's mark all along, so the game walks it back after.
-- It walks (a move order, emf.enemy_move) to ground its owner came over (beside.lua), PAST_M farther than where it
-- shall stand: a walking creature stops about that far short of its point. When it still stands in the way CHECK_S
-- later, or this core has no move orders, it is put behind them with the game's teleport.
-- Never in a fight, for a ridden beast, or more than once in EVERY_S.
-- S:narrow tells idle.lua where a beast should not lie down: on ground its owner walked over lately (beside.lua's
-- trail) where the game's path grid has no way 2 m wide along that trail (a door, a corridor). Without paths
-- (emf.path_find) nothing is known of walls, and no place counts as narrow.
-- M.new(env) where env has: now(world), setting(key), beside() (beside.lua's object), number(account, beast), busy(world,
-- id, e, owner) (a fight, an order, a rider, the owner in the air), posted(beast), up(world, account, id, beast) (lets a
-- beast held asleep up), guard(world, id, beast, owner) (it guards its owner, or its post, again).
local aim = require("aim")

local M = {}
local S = {}
S.__index = S

local BLOCK_M, HIGH_M = 1.5, 1.5  -- in the way this close to its owner, and at most this much higher or lower
local IN_FRONT = 0.7              -- cosine: about 45 degrees to either side of where they want to go
local STICK = 0.3                 -- the stick pushed this far (of 1): they want to move
local WAIT_S = 0.4
local PUSH_S, NOWHERE_M = 0.8, 0.3  -- for one on a post: this long, its owner moving less than this
local STAND_M = 0.5
local EVERY_S = 5
local CHECK_S = 1.5
local PAST_M = 3
local MOVE_S = 4                  -- a walk out of the way lasts at most this long (under EVERY_S)
local TRAIL_M = 1.5               -- a beast this close to its owner's trail lies on their way
local ROOM_M = 1                  -- free ground all round for a way to be wide: 2 m across (the most the grid knows)
local KNOWN_S = 60                -- s: whether a place is narrow is asked again after this (somebody built)
local ANSWER_S = 2                -- s: an answer that did not come by then: not narrow

function M.new(env)
	local s = setmetatable({ env = env }, S)
	s:reset()
	return s
end

function S:reset()
	self.waits = {}   -- beast entity -> {at, px, pz, bx, bz}: since when it is in the way, and where both were
	self.went = {}    -- beast entity -> {at, check, move}: when it went aside last, when that is looked at, its move's id
	self.walked = {}  -- player entity -> {x, z, at, dx, dz}: where they were, and the way they moved last
	self.places = {}  -- "x y z" of a trail point -> {at, narrow (nil: asked)}
end

-- Whether beasts go out of the way (the setting).
function S:on() return self.env.setting("out_of_way") ~= false end

-- Where player `p` wants to go: a unit x, z; nil when they stand still.
function S:wanted(world, p, now)
	local x, _, z = world:position(p)
	if not x then return nil end
	local input, ray = world:get("PlayerInput", p), aim.ray(world, p)
	local s = input and input.fromClient.movementStick
	local h = ray and math.sqrt(ray.dx * ray.dx + ray.dz * ray.dz) or 0
	if s and h > 1e-6 then
		local len = math.sqrt(s.x * s.x + s.y * s.y)
		if len >= STICK then
			local fx, fz = ray.dx / h, ray.dz / h  -- forward; right of it is (fz, -fx)
			return { x = (fx * s.y + fz * s.x) / len, z = (fz * s.y - fx * s.x) / len }
		end
	end
	local w = self.walked[p]
	if not w or now < w.at then
		self.walked[p] = { x = x, z = z, at = now }
		return nil
	end
	if now - w.at >= 0.2 then
		local dx, dz = x - w.x, z - w.z
		local d = math.sqrt(dx * dx + dz * dz)
		w.x, w.z, w.at = x, z, now
		w.dx, w.dz = d >= 0.2 and dx / d or nil, d >= 0.2 and dz / d or nil
	end
	return w.dx and { x = w.dx, z = w.dz } or nil
end

-- Beast `id` stops walking out of the way (an order, a hit).
function S:stop(id)
	local m = self.went[id]
	if not (m and m.move) then return end
	local move = m.move
	m.move, m.check = nil, nil
	if emf.enemy_move_cancel then emf.enemy_move_cancel(move) end
end

-- Puts beast `id` behind its owner with the game's teleport.
function S:put(world, id, e, owner, dir)
	local x, y, z = self.env.beside():spot(world, owner, self.env.number(e.account, e.beast), dir)
	if x and emf.teleport and emf.teleport(world, id, x, y + 0.5, z, { ground = true }) then
		self.env.guard(world, id, e.beast, owner)
	end
end

-- Beast `id` (entry `e`), its owner wanting to go along `dir` (nil: they stand).
function S:look(world, id, e, owner, dir, now)
	local ox, oy, oz = world:position(owner)
	local x, y, z = world:position(id)
	local in_way = false
	if dir and ox and x and math.abs(y - oy) <= HIGH_M then
		local dx, dz = x - ox, z - oz
		local d = math.sqrt(dx * dx + dz * dz)
		in_way = d <= BLOCK_M and dx * dir.x + dz * dir.z >= IN_FRONT * d
	end
	local m = self.went[id]
	if m and m.check and now >= m.check then
		if in_way and not self.env.busy(world, id, e, owner) then
			self:stop(id)
			self:put(world, id, e, owner, dir)
		end
		m.check, m.move = nil, nil
	end
	if not in_way or (m and now >= m.at and now - m.at < EVERY_S) or self.env.busy(world, id, e, owner)
		or (emf.enemy_moving and emf.enemy_moving(world, id)) then  -- (another mod walks it)
		self.waits[id] = nil
		return
	end
	local w = self.waits[id]
	if not w or now < w.at then
		self.waits[id] = { at = now, px = ox, pz = oz, bx = x, bz = z }
		return
	end
	local posted = self.env.posted(e.beast)
	if now - w.at < (posted and PUSH_S or WAIT_S) then return end
	self.waits[id] = nil
	if (x - w.bx) * dir.x + (z - w.bz) * dir.z >= STAND_M then return end
	if posted and math.sqrt((ox - w.px) ^ 2 + (oz - w.pz) ^ 2) >= NOWHERE_M then return end
	self.env.up(world, e.account, id, e.beast)
	m = { at = now, check = now + CHECK_S }
	self.went[id] = m
	local tx, ty, tz = self.env.beside():spot(world, owner, self.env.number(e.account, e.beast), dir, PAST_M)
	m.move = tx and emf.enemy_move and emf.enemy_move(world, id, { tx, ty, tz },
		{ allies = true, peaceful = "all", seconds = MOVE_S, stuck = 2 }) or nil
	if not m.move then
		m.check = nil
		self:put(world, id, e, owner, dir)
	end
end

-- Every server step: `owners` account -> player entity, `ids` the beasts out (entity id -> {account, beast}).
function S:step(world, owners, ids)
	for _, t in ipairs({ self.waits, self.went }) do
		for id in pairs(t) do
			if not ids[id] then t[id] = nil end
		end
	end
	if not self:on() then
		self.waits = {}
		return
	end
	local now, dirs = self.env.now(world), {}
	for id, e in pairs(ids) do
		local owner = owners[e.account]
		if owner then
			if dirs[owner] == nil then dirs[owner] = self:wanted(world, owner, now) or false end
			self:look(world, id, e, owner, dirs[owner] or nil, now)
		end
	end
	for p in pairs(self.walked) do
		if dirs[p] == nil then self.walked[p] = nil end
	end
end

-- Whether beast `id` stands in a narrow place its owner came through: true, false, or nil while the game looks.
function S:narrow(world, id, owner)
	local x, y, z = world:position(id)
	if not (self:on() and x and emf.path_find) then return false end
	local t = self.env.beside().trails[owner] or {}
	local at, best
	for i, q in ipairs(t) do
		local d = math.sqrt((q[1] - x) ^ 2 + (q[3] - z) ^ 2)
		if d <= TRAIL_M and math.abs(q[2] - y) <= HIGH_M and (not best or d < best) then at, best = i, d end
	end
	if not at then return false end
	local a, b = t[math.max(1, at - 2)], t[math.min(#t, at + 2)]
	local long = math.sqrt((a[1] - b[1]) ^ 2 + (a[2] - b[2]) ^ 2 + (a[3] - b[3]) ^ 2)
	if long < 1.5 or long > 10 then return false end  -- hardly walked, or a jump (fast travel)
	local now, key = self.env.now(world), string.format("%.0f %.0f %.0f", t[at][1], t[at][2], t[at][3])
	local place = self.places[key]
	if place and now >= place.at and now - place.at < KNOWN_S then
		if place.narrow == nil and now - place.at > ANSWER_S then place.narrow = false end
		return place.narrow
	end
	for k, p in pairs(self.places) do
		if now < p.at or now - p.at >= KNOWN_S then self.places[k] = nil end
	end
	place = { at = now }
	self.places[key] = place
	local asked = emf.path_find(world, a, b, { width = ROOM_M, nodes = 300 }, function(_, r)
		local none = r.status == "no_path" or r.status == "no_start" or r.status == "no_target"
		place.narrow = none or r.status == "found" and (not r.reaches or r.length > long * 1.5 + 2)  -- only a way round
	end)
	if not asked then place.narrow = false end
	return place.narrow
end

return M
