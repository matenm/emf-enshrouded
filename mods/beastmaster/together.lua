-- Together (1.35.0): small scenes among the beasts at home (home.lua), with the setting home_scenes:
--   Coming home: a player who was away from their beasts' homes (farther than FAR_M from each) for AWAY_S or longer comes
--     within GATHER_M of beasts of theirs: up to GATHER of them come, face them and rest there for GATHER_S.
--   A greeting: a player, whoever's beasts they are, comes within GREET_M of beasts at home, having been APART_M or more
--     from all of them: by day the nearest one that is up comes and faces them for GREET_S; once in GREET_EVERY_S each.
--   A parent stays near its young one: while one is shown at a Breeding Den within VISIT_M of the parent's home, the
--     parent lies down before that Den, strolls about there, and lies down again.
--   Side by side: a beast with a place of its own (live.lua) goes to rest beside one of its family that rests at its own
--     place within BY_M. In a Large Stable home.lua gives two of one family spots side by side; there they rest facing
--     the same way and get up together (neighbour).
-- A beast in a scene has a trip (entry.trip): it walks there (EMF's move orders; without them only the scenes that need
-- no walk happen), and home again after. A scene that brought it to a player ends when they walk on (MOVED_M), and at
-- once in a narrow way that player came through (env.narrow: a door). A hit at its home, a pet, a call end it too.
--   A creature walks to about PAST_M short of its point, so the point of a walk to a spot lies that much behind it.
-- M.new(env, home) where home is home.lua's object and env has: setting(key), present() (account -> player entity),
-- now(world), narrow(world, id, player) (true, false, or nil: not known yet), young() (beast -> entry of the young ones
-- and pairs shown at a Den), den(key) (that Den, or nil), show(world, what, id).
local home_mod = require("home")
local idle_mod = require("idle")
local breeding = require("breeding")
local species = require("species")

local M = {}
local T = {}
T.__index = T

M.FAR_M, M.AWAY_S = 70, 300
M.GATHER_M, M.GATHER, M.GATHER_S = 15, 4, 15
M.GREET_M, M.APART_M, M.GREET_S, M.GREET_EVERY_S = 6, 12, 6, 180
M.VISIT_M, M.BY_M = 25, 4
local COMING_S = 120     -- s: who came home is greeted so within this, or not any more
local PAST_M = 3
local NEAR_M = 3.5       -- so near a player it need not walk
local MEET_M = 6         -- arrived farther than this from the player (they went on): it walks once more
local MOVED_M = 1.5
local HIGH_M = 3         -- a player this much higher or lower is on another floor
local BESIDE_M = 1.4     -- two that lie side by side
local BEFORE_DEN_M = 3   -- a parent lies this far before a Den's middle, out of its open side
local SPOT_M = 2.5       -- a walk to a spot that ends farther from it than this did not get there
local AGAIN_S = 300      -- s before a spot it did not get to is tried again
local REST_S, STROLL_S, FIRST_S = { 40, 90 }, { 15, 30 }, { 5, 12 }
local LIE_S = 15         -- one that lies down beside another lies at least this long
local ACROSS = { 0, 1.6, -1.6, 3.2 }  -- m: the points of those that gather, side by side

function M.new(env, home)
	local t = setmetatable({ env = env, home = home }, T)
	t:reset()
	return t
end

function T:reset()
	self.players = {}  -- account -> {left (since when away), coming (came home at), met, greeted (at)}
end

local function flat(ax, az, bx, bz) return math.sqrt((ax - bx) ^ 2 + (az - bz) ^ 2) end
local function yaw_to(x, z, tx, tz) return math.deg(math.atan(tx - x, tz - z)) end
local function kin(a, b) return breeding.family(a.species) == breeding.family(b.species) end

function T:on() return self.env.setting("home_scenes") ~= false end

-- ---- trips ----

-- Entry `e` walks to (x, y, z) on `trip` (`past`: to that very spot); false when it cannot.
function T:walk(world, e, now, trip, x, y, z, past)
	local ex, _, ez = world:position(e.id)
	if not (ex and emf.enemy_move) then return false end
	local dx, dz = x - ex, z - ez
	local d = math.sqrt(dx * dx + dz * dz)
	if past and d > 0.1 then x, z = x + dx / d * PAST_M, z + dz / d * PAST_M end
	local leg = { limit = now + 5 + d }
	self.home:wake(world, e)
	leg.move = emf.enemy_move(world, e.id, { x, y, z }, { allies = true, peaceful = "all", seconds = 5 + d, stuck = 3 },
		function(_, _, status) leg.ended = status end)
	if not leg.move then return false end
	trip.leg, trip.state = leg, "walk"
	e.trip, e.faced = trip, true
	return true
end

local function halt(trip)
	local leg = trip.leg
	if leg and leg.move and not leg.ended and emf.enemy_move_cancel then emf.enemy_move_cancel(leg.move) end
end

-- The trip of entry `e` ends where it is (called, a hit, another place).
function T:stop(e)
	local t = e.trip
	e.trip = nil
	if t then halt(t) end
end

-- Entry `e` walks to its spot of home `h`; `rest`: it lies down there, else it strolls. false when it cannot walk.
function T:go_home(world, e, h, now, rest)
	self:stop(e)
	local x, y, z = self.home:spot(h, e)
	return self:walk(world, e, now, { kind = "back", rest = rest }, x, y, z, true)
end

-- Entry `e`'s scene is over: home it goes.
function T:over(world, e, h, now, rest)
	local x, _, z = world:position(e.id)
	self:stop(e)
	self.home:wake(world, e)
	e.scene, e.until_s = "stroll", rest and now or now + home_mod.between(FIRST_S)
	if x and flat(x, z, h.x, h.z) > SPOT_M and self:go_home(world, e, h, now, rest) then return end
	self.home:guard_place(world, e, h)
end

-- It rests here, turned to `yaw` (put at x, y, z when given), until `until_s`.
function T:lie(world, e, now, until_s, yaw, x, y, z)
	self.home:turn(world, e, yaw, x, y, z)
	e.yaw, e.sc.turned = yaw, true
	self.home:hold(world, e, now)
	e.trip.state, e.trip.until_s = "there", until_s
end

local arrived, there = {}, {}

function arrived.back(self, world, e, h, now, t)
	local x, _, z = world:position(e.id)
	self:stop(e)
	e.scene, e.until_s = "stroll", t.rest and now or now + home_mod.between(FIRST_S)
	if x and self.home:on_floor(h, x, z) then self.home:guard_place(world, e, h) else self.home:put_back(world, e, h, now) end
end

-- With player t.player: `gather` or `greet`.
local function to_player(self, world, e, h, now, t)
	local px, py, pz = world:position(t.player)
	local x, y, z = world:position(e.id)
	local d = px and x and math.abs(y - py) <= HIGH_M and flat(x, z, px, pz) or math.huge
	if d > MEET_M then
		if not t.again and d <= 2 * M.GATHER_M then
			t.again = true
			if self:walk(world, e, now, t, px, py, pz) then return end
		end
		return self:over(world, e, h, now)
	end
	local narrow = self.env.narrow(world, e.id, t.player)
	if narrow == nil then return end  -- asked again a second later
	if narrow then return self:over(world, e, h, now) end
	t.px, t.pz = px, pz
	if t.kind == "gather" then
		self:lie(world, e, now, now + M.GATHER_S, yaw_to(x, z, px, pz))
	else
		self.home:turn(world, e, yaw_to(x, z, px, pz))
		t.state, t.until_s = "there", now + M.GREET_S
		self.env.show(world, "joy", e.id)
	end
end
arrived.gather, arrived.greet = to_player, to_player

local function with_player(self, world, e, h, now, t)
	local px, _, pz = world:position(t.player)
	if now >= t.until_s or not px or flat(px, pz, t.px, t.pz) >= MOVED_M then self:over(world, e, h, now) end
end
there.gather, there.greet = with_player, with_player

-- How far entry `e` is from its trip's spot; one too far did not get there.
local function short_of(self, world, e, h, now, t)
	local x, _, z = world:position(e.id)
	local d = x and flat(x, z, t.x, t.z) or math.huge
	if d <= SPOT_M then return d end
	e.no_trip = now + AGAIN_S
	self:over(world, e, h, now, true)
end

-- Beside t.mate, one of its family that rests.
local function rests(self, m) return self.home.ids[m.id] == m and m.sc.held and not m.trip end
function arrived.beside(self, world, e, h, now, t)
	local d = short_of(self, world, e, h, now, t)
	if not d then return end
	if not rests(self, t.mate) then return self:over(world, e, h, now, true) end
	local far = d > 0.5
	self:lie(world, e, now, math.max(t.mate.until_s, now + LIE_S), t.mate.yaw or 0, far and t.x or nil, t.y, t.z)
end
function there.beside(self, world, e, h, now, t)
	if self.home.night and rests(self, t.mate) then return end
	if now >= t.until_s or not rests(self, t.mate) then self:over(world, e, h, now) end
end

-- By its young one's Den.
function arrived.visit(self, world, e, h, now, t)
	if not short_of(self, world, e, h, now, t) then return end
	local x, _, z = world:position(e.id)
	self:lie(world, e, now, now + home_mod.between(REST_S), yaw_to(x, z, t.den.x, t.den.z))
end
function there.visit(self, world, e, h, now, t)
	if self.env.young()[t.child.beast] ~= t.child then return self:over(world, e, h, now) end
	if t.about then
		if now >= t.until_s or self.home.night then
			t.about = nil
			if not self:walk(world, e, now, t, t.x, t.y, t.z, true) then self:over(world, e, h, now, true) end
		end
	elseif now >= t.until_s and not self.home.night then
		self.home:wake(world, e)
		self.home:guard_place(world, e, t.den)
		t.about, t.until_s = true, now + home_mod.between(STROLL_S)
	end
end

-- Entry `e`'s trip, every second; false when it is on none (home.lua's own scenes go on).
function T:upkeep(world, e, h, now)
	local t = e.trip
	if not t then return false end
	if t.state == "walk" then
		if not t.leg.ended and now < t.leg.limit then return true end
		if t.leg.ended == "cancelled" then  -- another mod's move, or an order
			e.trip = nil
			e.scene, e.until_s = "stroll", now + home_mod.between(FIRST_S)
			return false
		end
		local how = t.leg.ended or "timeout"
		halt(t)
		t.leg = { ended = how }
		arrived[t.kind](self, world, e, h, now, t)
	else
		local ai = e.sc.held and world:get("DynamicEnemy01BehaviorState", e.id)
		if ai and ai.state ~= idle_mod.SLEEP then  -- the game's AI woke it
			self:over(world, e, h, now)
		else
			there[t.kind](self, world, e, h, now, t)
		end
	end
	return true
end

-- `player` pets entry `e` on its trip: it stays with them for `s` seconds.
function T:petted(world, e, player, now, s)
	local px, _, pz = world:position(player)
	if not px then return self:stop(e) end
	halt(e.trip)
	e.trip = { kind = "gather", state = "there", player = player, px = px, pz = pz, until_s = now + s }
end

-- ---- what begins them ----

-- Entry `e`'s stroll is over: a trip to its young one's Den, or beside one of its family, begins (true).
function T:rest(world, e, h, now)
	if not self:on() or now < (e.no_trip or 0) then return false end
	local b = e.beast
	for cb, child in pairs(self.env.young()) do
		local den = cb.young and child.account == e.account and self.env.den(child.key)
		if den and flat(den.x, den.z, h.x, h.z) <= M.VISIT_M and math.abs(den.y - h.y) <= HIGH_M then
			for i, p in ipairs(cb.family_tree or {}) do
				if p.name == b.name and p.species == b.species then
					local out = BEFORE_DEN_M + child.spot % 2 * BESIDE_M
					local x, y, z = home_mod.at(den, i == 1 and -BESIDE_M / 2 or BESIDE_M / 2, out)
					local trip = { kind = "visit", child = child, den = den, x = x, y = y, z = z }
					return self:walk(world, e, now, trip, x, y, z, true)
				end
			end
		end
	end
	return h.own ~= nil and self:beside(world, e, h, now)
end

-- Beside one of its family that rests at its own place near home `h`, on the side nearer to it that is free.
function T:beside(world, e, h, now)
	local ex, _, ez = world:position(e.id)
	for _, m in pairs(self.home.at) do
		local mx, my, mz
		if m ~= e and m.key.own and kin(m.beast, e.beast) and rests(self, m) and flat(m.key.x, m.key.z, h.x, h.z) <= M.BY_M + BESIDE_M then
			mx, my, mz = world:position(m.id)
		end
		if ex and mx and math.abs(my - h.y) <= HIGH_M then
			local a = math.rad(m.yaw or 0)
			local best, bx, bz
			for _, s in ipairs({ BESIDE_M, -BESIDE_M }) do
				local x, z = mx + math.cos(a) * s, mz - math.sin(a) * s
				local free = flat(x, z, h.x, h.z) <= M.BY_M
				for _, o in pairs(self.home.at) do
					local ox, _, oz = nil, nil, nil
					if o ~= e and o ~= m then ox, _, oz = world:position(o.id) end
					if ox and flat(x, z, ox, oz) < 1 then free = false end
				end
				local d = flat(x, z, ex, ez)
				if free and (not best or d < best) then best, bx, bz = d, x, z end
			end
			if best then return self:walk(world, e, now, { kind = "beside", mate = m, x = bx, y = my, z = bz }, bx, my, bz, true) end
		end
	end
	return false
end

-- The one of its family on the spot beside entry `e`'s in a Large Stable, or nil.
function T:neighbour(e)
	if not self:on() or e.key.own then return nil end
	for _, m in pairs(self.home.at) do
		if m.key == e.key and math.abs(m.spot - e.spot) == 1 and kin(m.beast, e.beast) then return m end
	end
end

-- Whether entry `e` is free for a scene with a player.
local function free(self, world, e, now)
	return not (e.trip or e.foe or e.ordered or self.home.alarm[e.key]) and e.spawned + 1 < now
		and not (emf.enemy_moving and emf.enemy_moving(world, e.id))
end

-- Entry `e` comes to `player` at (x, y, z), `across` metres beside where they stand.
function T:come(world, e, now, kind, player, x, y, z, across)
	local ex, _, ez = world:position(e.id)
	local d = flat(ex, ez, x, z)
	local trip = { kind = kind, player = player }
	if d <= NEAR_M then
		self.home:wake(world, e)
		trip.state, trip.leg = "walk", { ended = "arrived" }
		e.trip, e.faced = trip, true
		return true
	end
	return self:walk(world, e, now, trip, x + (z - ez) / d * across, y, z - (x - ex) / d * across)
end

function T:player(world, now, account, player, p, seen, homes)
	local x, y, z = world:position(player)
	if not x then return end
	local near = false
	for _, h in ipairs(homes) do
		-- (another player's beast at its own place is no home of theirs)
		if (not h.own or h.account == account) and flat(h.x, h.z, x, z) <= M.FAR_M then near = true break end
	end
	if not near then
		p.left, p.met = p.left or now, nil
		return
	end
	if p.left then
		p.coming = now - p.left >= M.AWAY_S and now or nil
		p.left = nil
	end
	if p.coming and now - p.coming > COMING_S then p.coming = nil end
	local mine, close, best, best_d = {}, false, nil, nil
	for _, s in ipairs(seen) do
		local d = flat(s.x, s.z, x, z)
		if d <= M.GATHER_M and math.abs(s.y - y) <= HIGH_M then
			close = close or d <= M.APART_M
			if p.coming and s.e.account == account and free(self, world, s.e, now) then mine[#mine + 1] = { e = s.e, d = d } end
			if d <= M.GREET_M and (not best_d or d < best_d) then
				best_d = d
				if not s.e.sc.held and free(self, world, s.e, now) then best = s.e end
			end
		end
	end
	if #mine > 0 then
		table.sort(mine, function(a, b) return a.d < b.d or a.d == b.d and a.e.id < b.e.id end)
		for i = 1, math.min(M.GATHER, #mine) do self:come(world, mine[i].e, now, "gather", player, x, y, z, ACROSS[i]) end
		p.coming, p.met, p.greeted = nil, true, now
	elseif best_d and not p.met then
		p.met = true
		if best and not self.home.night and now - (p.greeted or -math.huge) >= M.GREET_EVERY_S
			and self:come(world, best, now, "greet", player, x, y, z, 0) then
			p.greeted = now
		end
	elseif not close then
		p.met = nil
	end
end

-- Once a second, before the beasts' upkeep: `homes` the homes there are.
function T:step(world, now, homes)
	local present = self.env.present() or {}
	for account in pairs(self.players) do
		if not present[account] then self.players[account] = nil end
	end
	if not self:on() then
		self.players = {}
		return
	end
	local seen = {}
	for id, e in pairs(self.home.ids) do
		local x, y, z = world:position(id)
		if x then seen[#seen + 1] = { e = e, x = x, y = y, z = z } end
	end
	for account, player in pairs(present) do
		self.players[account] = self.players[account] or {}
		if #homes > 0 then self:player(world, now, account, player, self.players[account], seen, homes) end
	end
end

local WORDS = { gather = "with you", greet = "greeting somebody", beside = "lying beside another", visit = "with its young one",
	back = "on its way back" }

-- What entry `e` is doing, when it is on a trip (/beastmaster home).
function T.words(e)
	local t = e.trip
	return t and (t.state == "walk" and t.kind ~= "back" and "on its way" or WORDS[t.kind])
end

return M
