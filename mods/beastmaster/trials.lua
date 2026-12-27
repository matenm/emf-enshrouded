-- Trials: a fight for a player's beasts at a Training Grounds (the beasts pack's). M.LEVELS, each open once the one before
-- is won. A trial is a few waves of wild animals (KINDS, by the player's level, at that level); how many come follows how
-- many beasts began it. It is won when every wave is beaten; it is lost when the beasts that began it have all fallen or
-- went home, the player falls, leaves the world or stays FAR_M from the Training Grounds, the time is up, the Training
-- Grounds is taken down, the player ends it or the setting trials goes off. One at a time at a Training Grounds and for a
-- player; who had the last one there lets another player who is there with beasts out go first, for TURN_S. Friends may
-- help; only the beasts that began it earn something.
--   The foes come at spots SPAWN_M round the Training Grounds, where the game's ray from the sky ends within FLAT_M of its
--   height (no roof, no cliff) and not in water, those farthest from a flame altar first; with fewer than LEAST_SPOTS there is
--   no trial. Of these a wave takes the ones nearest to the beasts, NEAR_M or more from each. One farther than RING_M is put back, one nobody fought for STUCK_S is put beside the platform.
--   One that is gone though nobody hit it (the game took it away) is put back, once.
--   A foe never dies: its minimum health is held at FLOOR, and at that it is beaten and taken out of the world. So there is no
--   body, no loot and no kill for anyone. It cannot be tamed (main.lua: tame_mod.known), and pack.lua gives neither a loyalty
--   point nor its owner's killing blow for it (env.apart).
--   The reward: loyalty points (trial_points times the level's share) for each beast that began the trial, hit a foe and still
--   stands, once in REST_H game hours; the player's best time; a milestone for all of them won (milestones.lua).
--   The game does not save the foes. A reload of the script leaves them in the world: each is kept with the world, and the
--   next start takes it out while its id still names it (its SpawnTime, its size: MARK, its place).
--   Each day has a trial of its own besides (trial_day.lua): t.rule. Its reward is one of the same kind, a little bigger; it has
--   no best time.
-- Kept with the world: "tr <account> <best s|-> <best s|-> <best s|->", "tb <account> <game hours> <beast>" (it had its
-- reward), "tf <entity> <SpawnTime|0> <size> <x> <z>" (a foe in the world).
-- M.new(env) where env has: setting(key), now(world), tell(world, player, text), save(), log(text), beasts() (the roster),
-- present() (account -> player entity), grounds() (training.lua's known.lua), posted(beast) (its post: {kind = "stay" or
-- "guard"}, or nil), ids() (the beasts out: entity id -> {account, beast}), send(world, account, target) (their beasts without
-- an order go for it), gain(world, account, beast) (a loyalty point), level(world, player), altars() ({x, z} each),
-- deed(world, account, beast, what) (deeds.lua's), spawned(world, id, health multiplier), show(world, what, id) (effects.lua's: a beaten foe goes with one).
local species = require("species")
local words = require("words")
local mark = words.mark
local loyalty = require("loyalty")
local clock_mod = require("game_clock")
local day_mod = require("trial_day")
local health_mod = require("health")

local M = {}
local T = {}
T.__index = T

-- waves: foes for each beast that began it; alone: foes when one beast did (a wolf falls to two at once), alone_health: times
-- their health then. share: times trial_points.
M.LEVELS = {
	{ name = mark("Novice"), waves = { 1, 1.5 }, alone = { 1, 1 }, alone_health = 0.75, limit_s = 180, share = 1 },
	{ name = mark("Veteran"), waves = { 1, 1.5, 1.5 }, limit_s = 240, share = 2 },
	{ name = mark("Champion"), waves = { 1, 1.5, 0.5 }, limit_s = 300, share = 3, leader = true },
}
M.KINDS = { { "wolf", 1 }, { "boar", 1 }, { "sabretooth", 10 }, { "snake", 20 }, { "aurochs", 20 } }  -- from this level
M.LEADERS = { "aurochs", "boar" }  -- the first the game has: LEADER_SIZE and LEADER_HEALTH times its kind's
local LEADER_SIZE, LEADER_HEALTH = 1.25, 1.7
M.MOST = 8           -- foes in a wave, besides a leader
M.START_M = 20       -- m: the player this near the Training Grounds
M.WITH_M = 40        -- m: and the beasts out this near it
M.REST_H = 24        -- game hours between two rewards of a beast
local SPAWN_M, SPOTS, LEAST_SPOTS, FLAT_M = 14, 12, 2, 3
local ASK_S = 15     -- s the game has to tell the ground
local FIRST_S, PAUSE_S = 5, 10  -- s before the first wave, and between two
local RING_M, FAR_M, FAR_S = 25, 40, 8
local STUCK_S, BESIDE_M = 25, 4.5
local NEAR_M = 8  -- a foe comes this far from a beast or farther
-- A foe is sent at a beast for ORDER_S: ORDER_AFTER_S after it came (the game forgets an earlier order), every CALM_S until
-- its first hit, and when nobody fought it for AGAIN_S.
local ORDER_S, ORDER_AFTER_S, CALM_S, AGAIN_S = 15, 2, 3, 10
local MOVE_AFTER_S = 2  -- the game does not teleport a creature in its first moments
local FRESH_S = 5    -- s the game has to set a foe up
local FLOOR = 1      -- health
local MARK = 1.013   -- a foe's size against its kind's: no creature of the game or of our packs has it
local SAVE_S = 300   -- s: the hours to the next reward are saved this often
local TURN_S = 30    -- s after a trial for another player who waits at that Training Grounds
local PLAYER_ALLY = 11

function M.new(env)
	local t = setmetatable({ env = env, clock = clock_mod.new(), day = day_mod.new() }, T)
	t:reset()
	return t
end

-- A new world (or a reload): entity ids from before mean nothing now, but for the lines of `load`.
function T:reset()
	self.running = {}  -- Training Grounds' key -> the trial there
	self.last = {}     -- Training Grounds' key -> the last trial there: {account, at (when it ended)}
	self.foes = {}     -- entity id -> its foe: {trial, kind, leader, tough, size, x, z (its spot), y, at, stamp, seen, hit_at, order,
	                   -- again (it was put back)}
	self.best = {}     -- account -> level -> seconds
	self.had = {}      -- beast (its roster entry) -> game hours until it may have a reward again
	self.left = {}     -- the save's foes: {id, stamp, size, x, z}
	self.off = {}      -- kind -> true: the game has no such creature
	self.next_t = 0
	self.save_at = nil
	self.clock:reset()
	self.day:reset()
end

function T:load(text)
	self:reset()
	local roster = self.env.beasts()
	for line in (text or ""):gmatch("[^\r\n]+") do
		self.day:load(line)
		local account, times = line:match("^tr (%S+) (.+)$")
		if account then
			local best, i = {}, 0
			for word in times:gmatch("%S+") do
				i = i + 1
				best[i] = M.LEVELS[i] and tonumber(word) or nil
			end
			self.best[account] = best
		end
		local b_account, hours, name = line:match("^tb (%S+) ([%d.]+) (.+)$")
		hours = tonumber(hours)
		for _, b in ipairs(hours and hours > 0 and roster:list(b_account) or {}) do
			if b.name == name then self.had[b] = math.min(hours, M.REST_H) end
		end
		local id, stamp, size, x, z = line:match("^tf (%d+) (%d+) (%S+) (%S+) (%S+)$")
		id, stamp, size, x, z = math.tointeger(id), math.tointeger(stamp), tonumber(size), tonumber(x), tonumber(z)
		if id and stamp and size and x and z then
			self.left[#self.left + 1] = { id = id, stamp = stamp, size = size, x = x, z = z }
		end
	end
end

function T:serialize()
	local lines = { self.day:serialize() }
	for account, best in pairs(self.best) do
		local times = {}
		for i = 1, #M.LEVELS do times[i] = best[i] and string.format("%d", best[i]) or "-" end
		lines[#lines + 1] = "tr " .. account .. " " .. table.concat(times, " ")
	end
	if next(self.had) then
		local roster = self.env.beasts()
		for _, account in ipairs(roster:accounts()) do
			for _, b in ipairs(roster:list(account)) do
				if self.had[b] then lines[#lines + 1] = string.format("tb %s %.2f %s", account, self.had[b], b.name) end
			end
		end
	end
	local function foe(id, f)
		lines[#lines + 1] = string.format("tf %d %d %.4f %.1f %.1f", id, f.stamp or 0, f.size, f.x, f.z)
	end
	for id, f in pairs(self.foes) do foe(id, f) end
	for _, f in ipairs(self.left) do foe(f.id, f) end
	table.sort(lines)
	return table.concat(lines, "\n")
end

-- Whether creature `id` is a trial's foe.
function T:has(id) return self.foes[id] ~= nil end

-- The Training Grounds `list` ({x, y, z} each) without those with a trial: the beasts in training there are inside then.
function T:quiet(list)
	if not next(self.running) then return list end
	local out = {}
	for _, g in ipairs(list) do
		if not self.running[self.env.grounds():key_of(g)] then out[#out + 1] = g end
	end
	return out
end

-- ---- words ----

local function clock(s) return string.format("%d:%02d", math.floor(s / 60), math.floor(s % 60)) end
local function minutes(say, s) return say("{n} min", { n = math.floor(s / 60) }) end

local function names(say, list)
	local out = {}
	for i, b in ipairs(list) do out[i] = b.name end
	return say.list(out) or ""
end

-- How many trials `account` won (milestones.lua).
function T:won(account)
	local n = 0
	for i = 1, #M.LEVELS do n = n + (self.best[account] and self.best[account][i] and 1 or 0) end
	return n
end

local function open(self, account, i)
	return i == 1 or self.best[account] ~= nil and self.best[account][i - 1] ~= nil
end

-- The highest trial `account` won, or nil: the strength of their trial of the day.
local function highest(self, account)
	for i = #M.LEVELS, 1, -1 do
		if self.best[account] and self.best[account][i] then return i end
	end
end

-- Their trial under way, or nil.
function T:of(account)
	for _, t in pairs(self.running) do
		if t.account == account then return t end
	end
end

local function trial_name(say, t)
	return t.rule and say("Today's trial, {trial}", { trial = say.known(t.rule.name) })
		or say("{trial} trial", { trial = say.known(t.level.name) })
end

-- /beastmaster trial alone.
function T:text(say, account)
	local lines = { say("Trials, at a Training Grounds with your beasts out (/beastmaster trial <1-{n}> or day, stop ends one):", { n = #M.LEVELS }) }
	local function first(i) return say("Win {trial} first.", { trial = say.known(M.LEVELS[i].name) }) end
	for i, l in ipairs(M.LEVELS) do
		local best = self.best[account] and self.best[account][i]
		lines[#lines + 1] = say("{i}. {trial}: {n} waves, {time}.", { i = i, trial = say.known(l.name), n = #l.waves,
			time = minutes(say, l.limit_s) }) .. " " .. (best and say("Won, your best time is {time}.", { time = clock(best) })
			or open(self, account, i) and say("Open.") or first(i - 1))
	end
	local rule, top = self.day:rule(), highest(self, account)
	lines[#lines + 1] = say("day. Today: {trial}: {rule}.", { trial = say.known(rule.name), rule = say.known(rule.text) }) .. " "
		.. (top and say("At your {trial} strength, a third more points.", { trial = say.known(M.LEVELS[top].name) }) or first(1))
	local had = {}
	for _, b in ipairs(self.env.beasts():list(account)) do
		if self.had[b] then had[#had + 1] = say("{name} in {n} h", { name = b.name, n = math.ceil(self.had[b]) }) end
	end
	if #had > 0 then lines[#lines + 1] = say("A trial's reward again (game hours): {beasts}.", { beasts = table.concat(had, ", ") }) end
	return table.concat(lines, "\n")
end

-- ---- starting ----

local function dist(x, z, u, w) return math.sqrt((x - u) ^ 2 + (z - w) ^ 2) end

-- The key of the Training Grounds `player` stands at, or nil.
local function here(self, world, player)
	local x, y, z = world:position(player or 0)
	if not x then return nil end
	return (self.env.grounds():nearest(x, y, z, M.START_M, function() return true end))
end

-- The beasts of `account` out near Training Grounds `g` that can go at the animals, and how many more keep a spot (Stay
-- or Guard).
local function fighters(self, world, account, g)
	local out, posted, far = {}, 0, 0
	for id, e in pairs(self.env.ids()) do
		local x, _, z = world:position(id)
		if e.account == account and e.beast and e.beast.rest == 0 and not species.is_carrier(e.beast.species)
			and x then
			if dist(x, z, g.x, g.z) > M.WITH_M then far = far + 1
			elseif self.env.posted(e.beast) then posted = posted + 1
			else out[#out + 1] = e.beast end
		end
	end
	return out, posted, far
end

-- For the wheel at a Training Grounds: "end" in a trial, else the levels {i, name} open to them; nil: nothing to choose.
function T:choices(world, player, account)
	if not account or self.env.setting("trials") == false then return nil end
	if self:of(account) then return "end" end
	local key = here(self, world, player)
	if not key or self.running[key] then return nil end
	local list, posted = fighters(self, world, account, self.env.grounds():at(key))
	if #list + posted == 0 then return nil end
	local out, say = {}, words.of(player, account)
	for i, l in ipairs(M.LEVELS) do
		if open(self, account, i) then out[#out + 1] = { i = i, name = say.known(l.name) } end
	end
	if highest(self, account) then out[#out + 1] = { i = "day", name = say("{trial} (today)", { trial = say.known(self.day:rule().name) }) } end
	return out
end

-- The level `word` names (its number, or its name's first letters), or nil.
local function level_named(word)
	word = tostring(word or ""):lower()
	local n = math.tointeger(tonumber(word))
	if n then return M.LEVELS[n] and n end
	for i, l in ipairs(M.LEVELS) do
		if #word > 2 and l.name:lower():sub(1, #word) == word then return i end
	end
end

local function altar_near(self, x, z)
	local best = math.huge
	for _, a in ipairs(self.env.altars() or {}) do best = math.min(best, dist(a.x, a.z, x, z)) end
	return best
end

-- Every spot of trial `t` is answered (or ASK_S is over): the first wave, or no trial.
local function spots_known(self, world, t, now)
	local say = words.of(t.player, t.account)
	if #t.spots < LEAST_SPOTS then
		self:finish(world, t, false, say("No trial here: the animals need open, level ground round the Training Grounds. No roof, water " ..
			"or steep slope."))
		return
	end
	table.sort(t.spots, function(a, b) return a.altar > b.altar end)
	for i = #t.spots, math.max(LEAST_SPOTS, math.ceil(#t.spots / 2)) + 1, -1 do t.spots[i] = nil end
	t.wave_at = now + FIRST_S
	self.env.tell(world, t.player, say("{trial}: {n} waves in {time}. The first comes in {s} s.", { trial = trial_name(say, t),
		n = #t.level.waves, time = minutes(say, t.level.limit_s), s = FIRST_S })
		.. (t.rule and t.rule.hands_off and "" or " " .. say("You may help your beasts.")))
end

-- Whether somebody else than `account` waits at Training Grounds `g`: there, with a beast that can go at the animals.
local function others_wait(self, world, account, g)
	for other, player in pairs(self.env.present() or {}) do
		local x, y, z = world:position(player)
		if other ~= account and x and math.sqrt((x - g.x) ^ 2 + (y - g.y) ^ 2 + (z - g.z) ^ 2) <= M.START_M
			and not self:of(other) and #(fighters(self, world, other, g)) > 0 then
			return true
		end
	end
	return false
end

-- Begins trial `word` for `player`. What it says.
function T:start(world, player, account, word)
	local say = words.of(player, account)
	if self.env.setting("trials") == false then return say("Trials are off on this world.") end
	local today = tostring(word):lower()
	local rule = (today == "day" or today == "today") and self.day:rule() or nil
	local i = rule and (highest(self, account) or 2) or level_named(word)
	if not i then return say("Trials are 1 to {n} and day: /beastmaster trial shows them.", { n = #M.LEVELS }) end
	if self:of(account) then return say("Your trial is under way (/beastmaster trial stop ends it).") end
	if not open(self, account, i) then return say("Win the {trial} trial first.", { trial = say.known(M.LEVELS[i - 1].name) }) end
	local key = here(self, world, player)
	if not key then return say("Trials are at a Training Grounds: go within {n} m of one.", { n = M.START_M }) end
	if self.running[key] then return say("Another player's trial is under way at this Training Grounds.") end
	if self.env.level(world, player) <= 0 then return say("Your level is not known yet: try again in a moment.") end
	local g = self.env.grounds():at(key)
	local list, posted, far = fighters(self, world, account, g)
	if #list == 0 and posted > 0 then return say("Your beasts here are told to stay: tell them to follow you first.") end
	if #list == 0 and far > 0 then return say("Your beasts are not here yet: wait until they are at the Training Grounds.") end
	if #list == 0 then return say("Call your beasts first: a trial is for the ones that are out beside you.") end
	local last = self.last[key]
	local wait = last and last.account == account and last.at + TURN_S - self.env.now(world) or 0
	if wait > 0 and others_wait(self, world, account, g) then
		return say("Another player waits here with their beasts: it is their turn for {n} s.", { n = math.ceil(wait) })
	end
	if rule and rule.alone and #list > 1 then
		return say("Today one beast fights alone: send the others home or tell them to stay.")
	end
	if not emf.ground_at then return say("Trials need a newer mod loader.") end
	local t = { key = key, g = { x = g.x, y = g.y, z = g.z }, account = account, player = player, i = i, level = M.LEVELS[i],
		rule = rule,
		list = list, hit = {}, down = {}, spots = {}, wave = 0, asked = 0, ask_until = self.env.now(world) + ASK_S }
	self.running[key] = t
	local turn = math.random() * 2 * math.pi
	for n = 1, SPOTS do
		local a = turn + n * 2 * math.pi / SPOTS
		local x, z = g.x + SPAWN_M * math.sin(a), g.z + SPAWN_M * math.cos(a)
		local asked = emf.ground_at(world, x, z, function(_, ok, _, y, _, _, _, fog, water)
			if not t.asked then return end  -- too late
			t.asked = t.asked - 1
			if ok and y and math.abs(y - g.y) <= FLAT_M and not water and fog ~= "deadly" then
				t.spots[#t.spots + 1] = { x = x, y = y, z = z, altar = altar_near(self, x, z) }
			end
		end)
		if asked then t.asked = t.asked + 1 end
	end
	return rule and say("Today's trial for {names}: a look at the ground, then it begins.", { names = names(say, list) })
		or say("{trial} trial for {names}: a look at the ground, then it begins.", { trial = say.known(t.level.name), names = names(say, list) })
end

-- The player ends their trial. What it says.
function T:stop(world, account)
	local t = self:of(account)
	local say = words.of((self.env.present() or {})[account], account)
	if not t then return say("No trial of yours is under way.") end
	self:finish(world, t, false)
	return say("You ended the trial.")
end

-- ---- the foes ----

-- Whether creature `id` is still the foe `f` put there (the game gives ids out again); nil: not set up yet.
local function still(world, id, f, now)
	local x, _, z = world:position(id)
	local sc = world:get("ScaleComponent", id)
	if not x or not sc then
		if f.at and now - f.at < FRESH_S and not f.seen then return nil end
		return false
	end
	if math.abs(sc.uniformScale - f.size) > 0.002 then return false end
	local faction = world:get("Faction", id)
	if faction and faction.faction == PLAYER_ALLY then return false end
	local s = world:get("SpawnTime", id)
	local stamp = s and s.spawnTime or 0
	return (f.stamp or 0) == 0 or stamp == 0 or stamp == f.stamp
end

local function remove(self, world, id, f, now)
	self.foes[id] = nil
	if f.order and emf.enemy_order_cancel then emf.enemy_order_cancel(f.order) end
	if still(world, id, f, now) ~= false then health_mod.destroy(world, id) end
end

-- One foe of kind `ids` (the first the game has) on `spot`: its species and its entity; nil: the game refused them all.
-- `tough`: its health, against a wild one of its kind.
local function spawn(self, world, t, ids, spot, now, tough, leader)
	local rule = not leader and t.rule or {}
	for _, id in ipairs(ids) do
		local sp = species.by_id(id)
		local size = sp and (sp.scale or 1) * MARK * (leader and LEADER_SIZE or rule.size or 1)
		local new = sp and not self.off[id] and emf.spawn(world, sp.template, spot.x, spot.y + 0.5, spot.z,
			{ ScaleComponent = { uniformScale = size } }, { yaw = math.deg(math.atan(t.g.x - spot.x, t.g.z - spot.z)) })
		if new and new ~= 0 then
			local lvl = world:get("Level", new)
			if lvl then lvl.dataStorage[1] = self.env.level(world, t.player) end
			local scaling = world:get("DynamicEnemyScaling", new)
			if scaling then scaling.nextUpdateTime = 0 end  -- the game rescales health and damage to the new level
			self.env.spawned(world, new, tough)
			self.foes[new] = { trial = t, kind = id, leader = leader, tough = tough, size = size,
				x = spot.x, y = spot.y, z = spot.z,
				at = now, hit_at = now }
			return sp, new
		elseif sp then
			self.off[id] = true
			self.env.log("trials: the game refused a " .. species.word(sp) .. "; other animals come until the next world load")
		end
	end
end

-- The kinds that come for a player of `level` (`only`: these), in a random order; the wolf last again, which every game has.
local function kinds(level, only)
	local out = { table.unpack(only or {}) }
	for _, k in ipairs(only and {} or M.KINDS) do
		if level >= k[2] then table.insert(out, math.random(#out + 1), k[1]) end
	end
	out[#out + 1] = "wolf"
	return out
end

-- The places for the next wave of trial `t`: the nearest to its beasts first, those under NEAR_M from one last.
local function places(world, t)
	local far, out = {}, {}
	for i, s in ipairs(t.spots) do
		out[i], far[s] = s, 1e9
		for _, b in ipairs(t.list) do
			local x, _, z = world:position(not t.down[b] and b.entity or 0)
			if x then far[s] = math.min(far[s], dist(x, z, s.x, s.z)) end
		end
		if far[s] < NEAR_M then far[s] = 1e6 - far[s] end
	end
	table.sort(out, function(a, b) return far[a] < far[b] end)
	return out
end

-- The next wave of trial `t`.
local function wave(self, world, t, now)
	t.wave, t.wave_at = t.wave + 1, nil
	t.began = t.began or now
	local l, rule, say = t.level, t.rule or {}, words.of(t.player, t.account)
	local waves = #t.list == 1 and l.alone or l.waves
	local function so_many(part) return math.min(M.MOST, math.max(1, math.ceil(#t.list * waves[t.wave] * part - 0.01))) end
	local n = rule.alone and 1 or so_many(rule.part or 1)
	local tough = day_mod.tough(rule, t.wave, t.i, n < so_many(1)) * (#t.list == 1 and not t.rule and l.alone_health or 1)
	local ids, sp = kinds(self.env.level(world, t.player), rule.kinds), nil
	local spots = places(world, t)
	for i = 1, n do sp = spawn(self, world, t, ids, spots[(i - 1) % #spots + 1], now, tough) or sp end
	local leader = l.leader and not rule.alone and t.wave == #l.waves
		and spawn(self, world, t, M.LEADERS, spots[n % #spots + 1], now, LEADER_HEALTH, true)
	if not sp then
		self:finish(world, t, false, say("The trial ends: no animals can come here. Try another Training Grounds."))
		return
	end
	self.env.save()
	local function huge(x) return say("a huge {kind}", { kind = species.word(x, say) }) end
	local kinds_of = { n = n, kinds = species.many(sp, say) }
	local foes = n == 1 and (rule.size and huge(sp) or species.a(sp, say))
		or rule.size and say("{n} huge {kinds}", kinds_of) or say("{n} {kinds}", kinds_of)
	self.env.tell(world, t.player, say("Wave {n} of {m}: {foes}. {time} left.", { n = t.wave, m = #l.waves,
		foes = leader and say("{a} and {b}", { a = foes, b = huge(leader) }) or foes, time = clock(l.limit_s - (now - t.began)) }))
end

-- The standing beasts' entities of trial `t`.
local function standing(t)
	local out = {}
	for _, b in ipairs(t.list) do
		if not t.down[b] and b.entity then out[#out + 1] = b.entity end
	end
	return out
end

local function nearest(world, x, z, ids)
	local best, best_d
	for _, id in ipairs(ids) do
		local u, _, w = world:position(id)
		local d = u and dist(x, z, u, w)
		if d and (not best_d or d < best_d) then best, best_d = id, d end
	end
	return best
end

-- Every step: a foe's minimum health. Whether it is beaten or gone, and whether it is gone.
local function beaten(world, id, f, now)
	local ours = still(world, id, f, now)
	if ours == nil then return false end
	if not ours or f.dead then return true, true end
	local cur = emf.health(world, id)
	if cur and cur > FLOOR then
		f.seen = true
		local h = world:get("Health", id)
		if h and h.dataStorage and h.dataStorage[2] ~= FLOOR then h.dataStorage[2] = FLOOR end
		return false
	end
	return f.seen or now - f.at >= FRESH_S, not cur
end

-- Once a second: a foe is kept in the ring, full of health until its first hit, and goes at the beasts.
local function tend(self, world, t, id, f, now)
	if not f.stamp then
		local s = world:get("SpawnTime", id)
		if s and s.spawnTime > 0 then
			f.stamp = s.spawnTime
			self.env.save()
		end
	end
	local x, _, z = world:position(id)
	if not x or not f.seen then return end
	if not f.fought then
		local cur, max = emf.health(world, id)
		if cur and max and cur < max then emf.attribute_add(world, id, "health", max - cur) end
	end
	local idle = now - math.max(f.hit_at, f.moved_at or 0)
	if now - f.at >= MOVE_AFTER_S and emf.teleport then
		if dist(x, z, t.g.x, t.g.z) > RING_M then
			f.moved_at = now
			emf.teleport(world, id, f.x, f.y + 0.5, f.z, { ground = true })
		elseif idle >= STUCK_S then
			local k = BESIDE_M / math.max(BESIDE_M, dist(f.x, f.z, t.g.x, t.g.z))
			f.moved_at = now
			emf.teleport(world, id, t.g.x + (f.x - t.g.x) * k, t.g.y + 0.5, t.g.z + (f.z - t.g.z) * k, { ground = true })
		end
	end
	if emf.enemy_order and now - f.at >= ORDER_AFTER_S and (not f.ordered_at
		or now - (f.fought and math.max(f.hit_at, f.ordered_at) or f.ordered_at) >= (f.fought and AGAIN_S or CALM_S)) then
		local target = nearest(world, x, z, standing(t)) or t.player
		f.order = emf.enemy_order(world, id, target, { seconds = ORDER_S })
		f.ordered_at = f.order and now or nil
	end
end

-- A HitEvent: the beasts that bite, and the end of a foe's order once it fights.
function T:on_hit(world, source, target)
	local f = self.foes[target] or self.foes[source]
	if not f then return end
	f.hit_at = self.env.now(world)
	f.fought = f.fought or self.foes[target] ~= nil
	local e = self.foes[target] and self.env.ids()[source]
	local t = f.trial
	local own = e and e.account == t.account and e.beast
	if own then t.hit[own] = true end
	if t.rule and not t.spoiled and self.foes[target] then
		local post = own and self.env.posted(own)
		local say = words.of(t.player, t.account)
		local why = day_mod.spoils(say, t.rule, source == t.player, own and own ~= t.list[1] and not (post and post.kind == "stay") and own)
		if why then
			t.spoiled = true
			self.env.tell(world, t.player, say("{why}: no extra from this trial.", { why = why }))
		end
	end
	if f.order and emf.enemy_order_cancel then emf.enemy_order_cancel(f.order) end
	f.order = nil
end

-- `fell`: the beast that died, if it was one. It is out of its trial, also when it needs no rest and comes back at once.
function T:on_died(id, fell)
	if self.foes[id] then self.foes[id].dead = true end
	for _, t in pairs(fell and self.running or {}) do t.down[fell] = true end
end

-- ---- the end ----

-- The reward of a won trial. What to say of it.
local function reward(say, self, world, t)
	local points = math.floor((tonumber(self.env.setting("trial_points")) or 3) * t.level.share)
	if t.rule and not t.spoiled then points = points + day_mod.extra(points) end
	local pace = self.env.setting("loyalty_pace")
	local earned, waits = {}, {}
	for _, b in ipairs(points > 0 and t.list or {}) do
		if t.hit[b] and not t.down[b] and loyalty.level(b.points, pace) < loyalty.MAX then
			if self.had[b] then waits[#waits + 1] = b else earned[#earned + 1] = b end
		end
	end
	local said = ""
	if #earned > 0 then
		local many = { names = names(say, earned) }
		said = " " .. (#earned > 1 and say.n(points, "{names}: {n} loyalty point each.", "{names}: {n} loyalty points each.", many)
			or say.n(points, "{names}: {n} loyalty point.", "{names}: {n} loyalty points.", many))
	end
	if #waits > 0 then said = said .. " " .. say("{names} had a reward today.", { names = names(say, waits) }) end
	return said, function()
		for _, b in ipairs(earned) do
			self.had[b] = M.REST_H
			for _ = 1, points do self.env.gain(world, t.account, b) end
		end
	end
end

-- A won trial for what its beasts did (deeds.lua): each that bit and still stands.
local function deed(self, world, t)
	for _, b in ipairs(t.list) do
		if t.hit[b] and not t.down[b] then
			self.env.deed(world, t.account, b, { trials = 1, champion = t.level.leader and not t.rule and 1 or nil })
		end
	end
end

-- Trial `t` is over: its foes leave the world. `text` (optional): what its player hears when it was not won.
function T:finish(world, t, won, text)
	local now = self.env.now(world)
	self.running[t.key] = nil
	self.last[t.key] = { account = t.account, at = now }
	for id, f in pairs(self.foes) do
		if f.trial == t then remove(self, world, id, f, now) end
	end
	if won then deed(self, world, t) end
	self.env.save()
	local player = (self.env.present() or {})[t.account]
	if not won then
		if text and player then self.env.tell(world, player, text) end
		return
	end
	local took = math.max(1, math.floor(now - t.began + 0.5))
	local say = words.of(player, t.account)
	if t.rule then
		local said, pay = reward(say, self, world, t)
		if player then self.env.tell(world, player, say("{trial}, won in {time}.", { trial = trial_name(say, t), time = clock(took) }) .. said) end
		return pay()
	end
	local best = self.best[t.account] or {}
	self.best[t.account] = best
	local first, better = best[t.i] == nil, best[t.i] ~= nil and took < best[t.i]
	if first or better then best[t.i] = took end
	local said, pay = reward(say, self, world, t)
	local up = first and M.LEVELS[t.i + 1]
	if player then
		local v = { trial = say.known(t.level.name), time = clock(took), best = clock(best[t.i]) }
		self.env.tell(world, player, (better and say("{trial} trial won in {time}, your best time.", v)
			or first and say("{trial} trial won in {time}.", v) or say("{trial} trial won in {time} (your best: {best}).", v)) .. said
			.. (up and " " .. say("The {trial} trial is open now.", { trial = say.known(up.name) }) or ""))
	end
	pay()
end

-- Why trial `t` is lost now, or nil.
local function lost(self, world, t, now)
	local say = words.of(t.player, t.account)
	if self.env.setting("trials") == false then return say("The trial ends: trials were turned off.") end
	if not self.env.grounds():at(t.key) then return say("The trial ends: its Training Grounds is gone.") end
	local x, _, z = world:position(t.player)
	local cur = emf.health(world, t.player)
	if cur and cur <= 0 then return say("Trial lost: you fell.") end
	local up = 0
	for _, b in ipairs(t.list) do
		if b.rest > 0 or not b.out then t.down[b] = true end
		up = up + (t.down[b] and 0 or 1)
	end
	if up == 0 then return say("Trial lost: none of its beasts is left. They are not harmed for good.") end
	if t.began and now - t.began >= t.level.limit_s then return say("Trial lost: the time is up.") end
	if x and dist(x, z, t.g.x, t.g.z) <= FAR_M then
		t.far_at = nil
	elseif not t.far_at then
		t.far_at = now
		self.env.tell(world, t.player, say("Go back to the Training Grounds: the trial ends in {n} s.", { n = FAR_S }))
	elseif now - t.far_at >= FAR_S then
		return say("Trial lost: you left it.")
	end
end

local function step_trial(self, world, t, now)
	local player = (self.env.present() or {})[t.account]
	if not player then return self:finish(world, t, false) end
	t.player = player
	local why = lost(self, world, t, now)
	if why then return self:finish(world, t, false, why) end
	if t.asked and (t.asked <= 0 or now >= t.ask_until) then
		t.asked = nil
		return spots_known(self, world, t, now)
	end
	if t.wave_at then
		if now >= t.wave_at then wave(self, world, t, now) end
		return
	end
	if t.wave == 0 then return end
	local ids = {}
	for id, f in pairs(self.foes) do
		if f.trial == t then
			ids[#ids + 1] = id
			tend(self, world, t, id, f, now)
		end
	end
	if #ids > 0 then
		local up = standing(t)
		local x, _, z = world:position(up[1] or t.player)
		local foe = x and nearest(world, x, z, ids)
		if foe then self.env.send(world, t.account, foe) end
	elseif t.wave >= #t.level.waves then
		self:finish(world, t, true)
	else
		local pause = t.rule and t.rule.pause or PAUSE_S
		t.wave_at = now + pause
		self.env.tell(world, t.player, words.of(t.player, t.account)("Wave {n} is beaten. The next comes in {s} s.",
			{ n = t.wave, s = pause }))
	end
end

-- The game hours until a beast may have a reward again.
local function count_hours(self, world, now)
	if not next(self.had) then
		self.clock:reset()
		self.save_at = nil
		return
	end
	local hours = self.clock:hours(world)
	for b, h in pairs(self.had) do
		self.had[b] = h > hours and h - hours or nil
	end
	self.save_at = self.save_at or now + SAVE_S
	if now >= self.save_at or not next(self.had) then
		self.save_at = nil
		self.env.save()
	end
end

-- Every step of the server world.
function T:step(world, now)
	if #self.left > 0 then
		for _, f in ipairs(self.left) do
			local x, _, z = world:position(f.id)
			if x and dist(x, z, f.x, f.z) <= 2 * FAR_M and still(world, f.id, f, now) then health_mod.destroy(world, f.id) end
		end
		self.left = {}
		self.env.save()
	end
	local again = {}
	for id, f in pairs(self.foes) do
		local done, gone = beaten(world, id, f, now)
		if done then
			if not gone then self.env.show(world, "beaten", id) end
			remove(self, world, id, f, now)
			if gone and not f.fought and not f.again then again[#again + 1] = f end
		end
	end
	for _, f in ipairs(again) do
		if self.running[f.trial.key] == f.trial then
			local _, new = spawn(self, world, f.trial, { f.kind }, f, now, f.tough, f.leader)
			if new then self.foes[new].again = true end
			self.env.save()
		end
	end
	if now < self.next_t then return end
	self.next_t = now + 1
	for _, t in pairs(self.running) do step_trial(self, world, t, now) end
	count_hours(self, world, now)
	if self.day:step(world) then self.env.save() end
end

return M
