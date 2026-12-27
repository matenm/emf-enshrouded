-- The beasts out in the world: calling (mana, cooldown, limits), dismissing, resting after a fall (and coming back
-- after it by themselves while back_after_rest is on), and every second: checking each beast is still ours, bringing
-- beasts back when their owner is in the world (after a reload, or a guest who returns), and taking them out of the
-- world while their owner is away or they step aside (aside.lua: while a player builds next to them, while their owner
-- is in the air, or after beastmaster.aside).
-- Posts (1.25): a beast out can be told to Stay or to Guard a spot (P:post) and to Follow again (P:follow). A beast on
-- a post guards an invisible mark at its spot instead of its owner (the game's own guard order, as EMF's move orders
-- give it on their waypoints), has its AI's home there, is not brought back to its owner, and keeps its active slot.
-- Stay: it fights nothing unless something hit it in the last HURT_S, and within LIE_M of its spot it is held still in
-- the game's Sleep state, as an idle scene holds a beast (idle.lua: it lies down when its kind can; seen in game: a
-- beast that only guards its mark wanders about 10 m around it). Guard: it goes at the nearest hostile creature within guard_m of its
-- spot, whatever its owner's mode, and drops a chase that leads farther than twice that from the spot. Attack and the
-- aggressive mode's hunt leave a beast on a post alone. A post ends when the beast is called to Follow, sent home,
-- falls, its owner leaves the world, or its owner is farther than post_far_m from the spot (it goes home then).
-- M.new(env) where env has: setting(key), now(world), tell(world, player, text), beasts() (the roster), save(),
-- slots(world, owner) (how many beasts the owner may have out: their active slots), stabled() (the world has had a
-- stable: only active beasts are called), and optionally on_spawn(world, id, species, health_mul) after a beast was
-- put into the world or its loyalty grew, leave_home(world, beast) before a beast is put into the world (it leaves the
-- Large Stable: home.lua) and at_home(id) (a beast at home in a Large Stable: idle.lua leaves it asleep).
local added = require("added")
local species = require("species")
local words = require("words")
local loyalty = require("loyalty")
local aside_mod = require("aside")
local beside_mod = require("beside")
local talents = require("talents")
local nature = require("nature")
local care = require("care")
local fight_mod = require("fight")
local abilities = require("abilities")
local tactics_mod = require("tactics")
local threat_mod = require("threat")
local idle_mod = require("idle")
local pace_mod = require("pace")
local sidestep_mod = require("sidestep")
local quiet_mod = require("quiet")
local whistle = require("whistle")
local stable_mod = require("stable")
local perf = require("perf")
local deeds = require("deeds")
local limits_mod = require("limits")
local look = require("look")
local health_mod = require("health")
local go_for = require("go_for")

local M = {}
local P = {}
P.__index = P

local PLAYER_ALLY = 11
local AI_IDLE, AI_COMBAT = 2, 6  -- enemy01 states (DynamicEnemy01BehaviorState.state)
local PLAYER_SIDE = { [7] = true, [8] = true, [PLAYER_ALLY] = true }  -- Player, AutomatedPlayer, PlayerAlly
-- The factions aggressive beasts go after: Fogger, Vukah, Scavenger, WildBeast, Skeleton, Cyclops, Drak, Ancients (never
-- wildlife or farm animals: goats and hares, a player's animals)
local HOSTILE = { [2] = true, [3] = true, [4] = true, [6] = true, [10] = true, [13] = true, [14] = true, [15] = true }
local DUCK = 0.5        -- the share of a hit a passive beast does not take
local SENT_S = 20       -- a passive beast that Attack sent at a creature fights it this long
local DEFEND_M = 40      -- m: beasts go for what hits their owner from no farther (as far as Attack reaches)
local RECALL_S = 3      -- a beast that dropped a chase fights nothing this long while it comes back
local HEAL_AFTER_S = 5  -- a beast heals between fights: this long after its last hit to or from it,
local HEAL_SHARE = 0.05 -- this share of its maximum health a second
local GONE_S = 3   -- s a removed beast's creature is remembered: a death event that comes later still makes it rest
local LOST_YOUNG_S = 5  -- a creature the game removes this soon after its spawn counts towards LOST_TRIES
local LOST_TRIES = 3    -- removed this many times in a row that soon: the beast stays home (never an endless respawn)
local KILL_HIT_S = 30   -- a foe a beast hit this long before it dies counts as its kill (a loyalty point)
local STRAY_CHECKS = 3  -- a beast that guards someone else this many checks (seconds) in a row is not ours any more
local REFUSALS = 3      -- a pack beast's call-back refused this many checks in a row: its pack is not in this game
-- A post's mark: the game's TestTransform (a place and nothing else, not saved), the waypoint EMF's move orders have
-- creatures guard. Seen in game (2026-12-23): a beast told to guard a Base_Door_Collision walked back to where it was
-- called, its AI's home; so the post is written as its home too (homeZonePosition), as a finished move order does.
M.POST_MARK = "6d71f70d-602c-4d55-9de2-73e5b84133b5"
local ASSIST_LEFT_S = 8  -- on assist: how long the foe the player left does not call the beasts back
local HURT_S = 10        -- a beast told to Stay or on assist fights back this long after something hit it
local CREDIT_S = 2       -- a foe that lives this long after its owner's killing blow can get another
local STAY_M = 12        -- a beast told to Stay is sent back to its spot from this far
local LIE_M = 4          -- and held still (the game's Sleep state) within this of it
local POST_SLACK_M = 5   -- a beast on Guard is sent back from twice guard_m plus this
local POST_FAR_M = 20    -- and one this much farther still, for 3 s, is put back on its spot
local DRESS_S = 5        -- a beast changes its look (armour on or off) this long after its last hit to or from it
local FRESH_S = 5        -- a called beast without health this long after its spawn is not set up yet
local CATCH_M, CAUGHT_M = 12, 8  -- a beast that follows from farther than the first catches up until within the second,
local CATCH_RUN = 6      -- at a run of at least this many m/s (the game's wolves run 6),
local CATCH_MOST = 2     -- at most this many times the game's own speed
local STROLLS, PATH_NONE = 15, 15  -- the game's states of a creature on a stroll, and of a path walker without a path
local STROLL_S, STROLL_TRIES = 3, 3  -- a stroll is ended once in this many s; so many in a row without a follow: no more
local GUARDS = 20        -- the game's state (DynamicEnemy01BehaviorState) of a creature on its way to what it guards
local CALM_S = 5         -- no beast goes out of the way this soon after a hit to or from it or its owner
local GOING_S = 20       -- a beast sent to a spot has this long to walk there
M.POSTS = { stay = true, guard = true }

function M.new(env)
	local p = setmetatable({ env = env, aside = aside_mod.new({ setting = env.setting, riding = env.riding }), beside = beside_mod.new() }, P)
	p.limits = limits_mod.new({
		setting = env.setting,
		beasts = env.beasts,
		present = function() return p.present end,
		ridden = function(id) return p:ridden(id) end,
		dismiss = function(world, account, b) p:dismiss(world, account, b) end,
		tell = env.tell,
	})
	p.threat = threat_mod.new({
		now = env.now,
		setting = env.setting,
		tell = env.tell,
		ids = function() return p.ids end,
		mode = function(account, beast)
			local mode = env.mode and env.mode(account, beast) or "defending"
			-- beasts on assist draw monsters only while they fight
			return mode == "assist" and not p:any_order(account) and "passive" or mode
		end,
		hostile = function(world, id) return M.hostile(world, id) end,
		boss = function(world, id) return M.boss(world, id) end,
		creatures_by = env.census and function(world, points, range) return env.census:creatures_by(world, points, range) end or nil,
	})
	p.tactics = tactics_mod.new({
		now = env.now,
		setting = env.setting,
		ids = function() return p.ids end,
		owner = function(world, account) return p:owner(world, account) end,
		list = function(account) return env.beasts():list(account) end,
	})
	p.fight = fight_mod.new({
		now = env.now,
		tell = env.tell,
		owner = function(world, account) return p:owner(world, account) end,
		strike = function(world, e, id, target, amount) p:strike(world, e, id, target, amount) end,
		absorb = function(world, id, e, change)
			-- each gets what the one before left of the hit; the armour comes last (it wears by what it takes)
			change = p.tactics:soften(world, id, e, change)
			change = p:duck(world, id, e, change)
			if env.absorb then env.absorb(world, id, e, change) end
		end,
	})
	p.abilities = abilities.new({
		bite = function(world, id, target, e) return p.tactics:bite(world, id, target, e) end,
		longer = function(world, id, e) return p.tactics:longer(world, id, e) end,
		show = env.show,
		now = env.now,
		level = function(b) return loyalty.level(b.points, env.setting("loyalty_pace")) end,
		boss = function(world, id) return M.boss(world, id) end,
		strike = function(world, e, id, target, amount) p:strike(world, e, id, target, amount) end,
		hostile = function(world, id) return M.hostile(world, id) end,
		spared = function(world, id) return p:spared(world, id, env.now(world)) end,
		creatures = env.census and function(world, x, z, range) return env.census:creatures(world, x, z, range) end or nil,
	})
	p.idle = idle_mod.new({
		now = env.now,
		setting = env.setting,
		ids = function() return p.ids end,
		busy = function(world, id)
			local now = env.now(world)
			return p:ridden(id) or now < (p.sent[id] or 0) or now < (p.recall[id] or 0)
		end,
		held = function(account) return p.threat:holds(account) end,
		entities = env.census and function(...)  -- one search of the world at a time
			if env.searching and env.searching() then return nil end
			return env.census:search(...)
		end or nil,
		waits = env.searching,
		building = function(world, account, owner) return aside_mod.building(world, owner) or p.aside:is_aside(account) end,
		called_at = function(id) return p.called[id] end,
		kept = function(id)  -- held asleep by another part: a beast at home, or one told to Stay
			if env.at_home ~= nil and env.at_home(id) or p:ridden(id) then return true end
			local e = p.ids[id]
			local post = e and p.posts[e.beast]
			return post ~= nil and post.sc ~= nil and post.sc.held == true
		end,
		narrow = function(world, id, owner) return p.sidestep:narrow(world, id, owner) end,
	})
	p.quiet = quiet_mod.new({
		now = env.now,
		setting = env.setting,
		account_of = function(world, id) return p.idle:account_of(world, id) end,
	})
	p.sidestep = sidestep_mod.new({
		now = env.now,
		setting = env.setting,
		beside = function() return p.beside end,
		number = function(account, beast) return p:number(account, beast) end,
		busy = function(world, id, e, owner)
			local now, hit = env.now(world), p.idle.hit_at[e.account]
			local _, off = p.aside:movement(owner)
			return off or p.orders[id] ~= nil or p:ridden(id) or env.riding ~= nil and env.riding(owner)
				or now < (p.recall[id] or 0)
				or hit ~= nil and now - hit < CALM_S or p.threat:holds(e.account)
		end,
		posted = function(beast) return p:posted(beast) ~= nil end,
		up = function(world, account, id, beast)
			p.idle:stop(world, account)
			local post = p.posts[beast]
			if post then
				idle_mod.wake(world, id, post.sc)
				post.going = env.now(world) + GOING_S  -- it walks back to its spot after
			end
		end,
		guard = function(world, id, beast, owner)
			local post = p.posts[beast]
			emf.emit("server", "StartGuardingEvent", { guardingEntityId = id, guardedEntityId = post and p:mark(world, post) or owner })
		end,
	})
	p:reset()
	return p
end

-- A new world (or a reload): entity ids from before mean nothing now.
function P:reset()
	self.ids = {}        -- entity id -> {account, beast} for every beast out with a body
	self.last_call = {}  -- account -> time of the last call
	self.bodies = {}     -- fallen beasts' bodies to remove: id -> time, or true (not timed yet)
	self.fallen = {}     -- {account, beast} fallen since the last step (to tell their owner)
	self.last = nil
	self.cleared = false
	self.next_check = 0
	self.pace = pace_mod.new()  -- when each beast out is looked at between the checks
	self.next_look = 0   -- and the players
	self.next_save = 0
	self.far = {}        -- entity id -> when it was first seen beyond leash_m
	self.moved = {}      -- entity id -> when it was last teleported back
	self.credited = {}   -- foe -> until when its killing blow counts as an owner's
	self.strays = {}     -- entity id -> checks in a row it guarded someone else
	self.walked = {}     -- entity id -> true: on another mod's move at the last check
	self.refused = {}    -- beast -> checks in a row the game refused to bring it back
	self.sent = {}       -- entity id -> until when Attack's order holds (a passive beast fights it until then)
	self.orders = {}     -- entity id -> the creature Attack sent it at (written as its pick until the order ends)
	self.assists = {}    -- account -> {target, left, left_until}: what it hit last, and the foe before that (P:assist)
	self.pressed = {}    -- entity id -> when its order may be told to the game again (go_for.lua)
	self.hunts = {}      -- entity id -> true while its order is aggressive mode's hunt (not the player's Attack)
	self.gone = {}       -- entity id -> {account, beast, until_s}: a beast whose creature the game removed lately
	self.stamp = {}      -- entity id -> the SpawnTime first read from our creature (the game gives ids out again)
	self.losses = setmetatable({}, { __mode = "k" })  -- beast -> removals in a row within LOST_YOUNG_S of a spawn
	                     -- (its death event may still come: then it rests)
	self.recall = {}     -- entity id -> until when a beast that dropped a chase fights nothing
	self.base = {}       -- entity id -> {damage, wrote}: its template's damage multiplier, and the one written
	self.fought = {}     -- entity id -> when it last hit or was hit (it heals HEAL_AFTER_S after that)
	self.bosses = {}     -- those of `hits` that are bosses or mini-bosses
	self.hits = {}       -- hostile creature id -> {beast entity id -> when it hit it} (loyalty for the kill)
	self.provoked = {}   -- critter id -> until when it is fair game (it bit a player or a beast)
	self.speeds = {}     -- entity id -> {base, wrote} by Movement entry: the game's values and Swiftness's (talents.lua)
	self.strolls = {}    -- entity id -> {tries, next, roam}: its stroll was ended (P:end_stroll)
	self.catching = {}   -- entity id -> true: it is far behind its owner and catches up (P:catch_up)
	self.present = nil   -- account -> player entity, for the players in the world (as of the last check)
	self.looks = {}      -- entity id -> the template it was spawned from, when that is not its kind's plain one (look.lua)
	self.unlooked = {}   -- entity id -> its refused change of look, when it is tried again (look.lua's M.later)
	look.reset()
	self.called = {}     -- entity id -> when Beastmaster spawned it (idle.lua's clock: its SpawnTime is the game's then)
	self.back = {}       -- beast -> true: it fell and comes back after its rest (its owner hears when it is back)
	self.stepped = {}    -- account -> {at, why}: when and why its beasts stepped aside (logged when they come back)
	self.posts = setmetatable({}, { __mode = "k" })  -- beast -> {kind = "stay" | "guard", x, y, z, mark = entity id}
	self.hurt = {}       -- entity id -> when something last hit it (a beast told to Stay fights back for HURT_S)
	self.whistled = {}   -- account -> when they whistled last (whistle.lua)
	self.heel = {}       -- account -> until when their beasts hunt nothing after a whistle
	self.beside = beside_mod.new()
	self.sidestep:reset()
	self.quiet:reset()
	self.aside:reset()
	self.limits:reset()
	self.fight:reset()
	self.abilities:reset()
	self.tactics:reset()
	self.threat:reset()
	self.idle:reset()
end

local function mmss(s)
	return string.format("%d:%02d", math.floor(s / 60), math.floor(s % 60))
end

local function slots_text(say, n) return say.n(n, "{n} active slot", "{n} active slots") end

-- Why a pack beast cannot come: the game has no such creature (its pack is not installed, or its content was not built
-- at the game's start).
local function no_pack(say, sp)
	return say("{kinds} come with Beastmaster's creature packs (in its download)", { kinds = species.many(sp, say) })
end
local function taken_text(say, b) return say("{name} is at home: it lost its way to you. Call it again.", { name = b.name }) end

-- What Attack may send beasts at: a living creature, never a player, an automated player, an ally (a beast) or a farm
-- animal (a player's), nor one with no side; a wild animal is fine (when the player looks right at it).
local NEVER_FOUGHT = { [0] = true, [7] = true, [8] = true, [11] = true, [12] = true }
function M.fightable(world, id)
	if not world:position(id) or world:get("PlayerState", id) then return false end
	local f = world:get("Faction", id)
	if not f or NEVER_FOUGHT[f.faction] then return false end
	local cur = emf.health(world, id)
	return cur ~= nil and cur > 0
end

-- Small critters (the rats of houses and ruins): the animation graphs they run (template data on the server world; the
-- game's data lists this one for Enemy_Wildbeast_Rat_hook and Enemy_Wildbeast_Rat_Coldheights_Variation_hook).
local CRITTER_GRAPHS = { ["57a2f080-1f1e-4d18-8170-2d80b756fe56"] = true }
local PROVOKED_S = 30  -- s: a critter that bit a player or a beast is fair game this long

-- A small critter (a rat): with the setting spare_critters, beasts leave it alone unless it bites (P:spared).
function M.critter(world, id)
	local ok, g = pcall(world.template, world, "AnimationGraphResourceComponent2", id)
	local graph = ok and g and g.animationGraph and tostring(g.animationGraph):lower()
	return graph ~= nil and CRITTER_GRAPHS[graph] == true
end

-- The game keeps it peaceful toward players and their allies (its PacifiedState): the game's Vukah Language skill
-- pacifies the Vukah and its Elf skill wild beasts near the player until the player attacks them, and a beast that bites
-- one ends that peace for everyone.
function M.pacified(world, id)
	local p = world:get("PacifiedState", id)
	return p ~= nil and p.isPacified == true
end

-- A living hostile creature (HOSTILE), never a player, never one the game keeps pacified.
function M.hostile(world, id)
	local f = world:get("Faction", id)
	if not (f and HOSTILE[f.faction]) or world:get("PlayerState", id) or M.pacified(world, id) then return false end
	local cur = emf.health(world, id)
	return cur ~= nil and cur > 0
end

-- A boss or a mini-boss.
function M.boss(world, id)
	return world:get("Boss", id) ~= nil or world:get("BossHealthBar", id) ~= nil
end

-- Clears what a beast's AI fights (every aggro target and every chosen target), so it turns from a fight: the game
-- picks targets again from what it senses and what hits it, so a passive beast is cleared again and again (P:step).
-- `only` true: only its fights against the player side (players and their allies), as for a beast just tamed (it may
-- still fight a monster that bites it: seen, a wild wolf killed a tamed one kept from fighting back).
-- `only` "pacified": only its fights against creatures the game keeps pacified (its own senses pick them: the game
-- leaves a pacified creature's foes alone only from the pacified side) and those `also(e)` says (critters it spares),
-- never `spare` (the creature an order sent it at).
-- True when there was a fight to clear.
local function calm(world, id, only, spare, also)
	local function clears(e)
		if not only then return true end
		if not e or e == 0 then return false end
		if only == "pacified" then return e ~= spare and (M.pacified(world, e) or (also ~= nil and also(e))) end
		if world:account(e) then return true end
		local f = world:get("Faction", e)
		return f ~= nil and PLAYER_SIDE[f.faction] == true
	end
	local cleared = false
	local a = world:get("DynamicAggro", id)
	local at = a and a.targets
	if at then
		for i = 1, #at do
			local t = at[i]
			if (t.state ~= 0 or t.aggro ~= 0) and clears(t.entityId) then
				t.state = 0
				t.aggro = 0
				cleared = true
			end
		end
	end
	local s = world:get("SelectedTargets", id)
	local st = s and s.targets
	if st then
		for i = 1, #st do
			local t = st[i]
			if t.targetEntityId ~= 0 and clears(t.targetEntityId) then
				t.targetEntityId = 0
				t.targetRootEntityId = 0
				cleared = true
			end
		end
	end
	-- a beast left in the game's Combat state with nothing to fight stands there (seen: a tamed wolf stood 15 m from
	-- its owner); from Idle the game has it guard its owner again (seen: it came at once). The pacified clearing, which
	-- runs again and again, does this only when it took something away.
	if only == "pacified" and not cleared then return false end
	local ai = world:get("DynamicEnemy01BehaviorState", id)
	local fights = st and st[1] and st[1].targetEntityId ~= 0
	if ai and ai.state == AI_COMBAT and not fights then
		ai.state = AI_IDLE
		return true
	end
	return cleared
end

M.calm = calm

-- Still our beast: there, alive, and an ally.
local function ours(world, id)
	if not id or not world:position(id) then return false end
	local cur = emf.health(world, id)
	if not cur or cur <= 0 then return false end
	local f = world:get("Faction", id)
	return f ~= nil and f.faction == PLAYER_ALLY
end

local function level_of(world, id)
	local l = world:get("Level", id)
	return l and l.dataStorage[1] or nil
end

function P:out_count(account)
	local n = 0
	for _, b in ipairs(self.env.beasts():list(account)) do
		if b.out and not species.is_carrier(b.species) then n = n + 1 end  -- a pack beast has a slot of its own
	end
	return n
end

-- The beast's number among its owner's beasts out (1 for the first, in list order): where it stands (beside.lua).
function P:number(account, beast)
	local n = 0
	for _, b in ipairs(self.env.beasts():list(account)) do
		if b == beast then return n + 1 end
		if b.out then n = n + 1 end
	end
	return n + 1
end

-- Puts the beast into the world behind its owner (beside.lua), as their ally at their level. Returns the id, or nil,
-- why and whether the game refused the spawn (rather than the owner having no position yet). `at` ({x, y, z, yaw},
-- optional): there instead.
function P:spawn(world, owner, account, beast, at)
	local sp, say = species.by_id(beast.species), words.of(owner, account)
	if not sp then
		return nil, say("this version of Beastmaster does not know its kind ({kind})", { kind = species.word(beast.species, say) })
	end
	local post = self.posts[beast]
	local x, y, z
	if at then
		x, y, z = at.x, at.y, at.z
		if post then post.sc = {} end
	elseif post then  -- back on its spot (after it stepped aside)
		x, y, z = post.x, post.y, post.z
		post.sc = {}  -- a new creature: nothing holds it yet
	else
		x, y, z = self.beside:spot(world, owner, self:number(account, beast))
	end
	if not x then return nil, say("the world is still loading; try again in a moment") end
	if self.env.leave_home then self.env.leave_home(world, beast) end  -- out of the Large Stable first
	local size = loyalty.spawn_size(sp, beast.points, self.env.setting("loyalty_pace"), nil, beast.alpha)
	local id, body = look.spawn(world, beast, sp, self.env.setting, at ~= nil, x, y + 0.5, z, size, at and { yaw = at.yaw } or nil)
	if not id or id == 0 then
		if sp.pack then return nil, no_pack(say, sp), true end
		return nil, say("no beast can stand here; go a few steps and try again"), true
	end
	local f = world:get("Faction", id)
	if f then f.faction = PLAYER_ALLY end
	local lvl, mine = world:get("Level", id), level_of(world, owner)
	if lvl and mine then lvl.dataStorage[1] = mine end
	local scaling = world:get("DynamicEnemyScaling", id)
	if scaling then scaling.nextUpdateTime = 0 end  -- the game rescales health and damage to the new level
	emf.emit("server", "StartGuardingEvent", { guardingEntityId = id, guardedEntityId = post and self:mark(world, post) or owner })
	self:fresh(id)
	self.looks[id] = body ~= sp.template and body or nil
	self.fought[id] = self.env.now(world)
	self.called[id] = self.env.now(world)
	for gid, g in pairs(self.gone) do
		if g.beast == beast then self.gone[gid] = nil end
	end
	self:strengthen(world, id, beast)
	beast.entity = id
	beast.out = true
	self.limits:place(beast)
	-- until its SpawnTime is known (the next check) the save knows it by this: left.lua
	self.ids[id] = { account = account, beast = beast, born = { species = sp.id, x = x, y = y, z = z,
		guard = post and post.mark or owner, at = self.idle:game_now(world) or 0 } }
	self.env.save()
	if self.env.bag and species.is_carrier(beast.species) then self.env.bag:spawned(world, account, id, owner) end
	return id
end

-- A beast the player just tamed (already an ally in the world).
-- A fresh entity for a beast: whatever was kept for an earlier creature on the same id (the game gives ids out again)
-- goes.
function P:fresh(id)
	self.base[id], self.sent[id], self.recall[id], self.fought[id], self.orders[id] = nil, nil, nil, nil, nil
	self.hunts[id] = nil
	self.hurt[id] = nil
	self.walked[id] = nil
	self.speeds[id], self.called[id], self.catching[id], self.strolls[id] = nil, nil, nil, nil
	self.stamp[id] = nil
	self.looks[id], self.unlooked[id] = nil, nil
	self.fight:forget(id)
end

-- The yaw (degrees; 0 = +z, 90 = +x) creature `id` faces.
local function yaw_of(world, id)
	local t = world:get("CurrentTransform", id)
	local q = t and t.transform and t.transform.orientation
	if not q then return 0 end
	return math.deg(math.atan(2 * (q.x * q.z + q.w * q.y), 1 - 2 * (q.x * q.x + q.y * q.y)))
end

-- A beast out whose armour changed (put on, a better one, or shown no more) gets its other look: spawned anew
-- where it stands, the creature it had taken out. Not in a fight or a trial, not while it is ridden or another mod walks
-- it, and only once it is whole again (it heals between fights): a new creature has full health.
function P:dress(world, owner, account, b, now)
	local id = b.entity
	local sp = species.by_id(b.species)
	local want = sp and sp.armoured and look.template(b, sp, self.env.setting)
	if not want or want == (self.looks[id] or sp.template) or look.waits(self.unlooked[id], want, now) then return end
	if self:ridden(id) or self.walked[id] or self.orders[id] or now - (self.fought[id] or now) < DRESS_S
		or now < (self.recall[id] or 0) or self.env.trial and self.env.trial(account) then return end
	local s = world:get("SelectedTargets", id)
	local target = s and s.targets and s.targets[1].targetEntityId or 0
	if target ~= 0 and M.hostile(world, target) then return end
	local cur, max = emf.health(world, id)
	local x, y, z = world:position(id)
	if not (x and cur and max and cur >= max) then return end
	-- the new one first: when the game refuses it the beast keeps the creature it has
	if not self:spawn(world, owner, account, b, { x = x, y = y, z = z, yaw = yaw_of(world, id) }) then
		self.unlooked[id] = look.later(self.unlooked[id], want, now)
		return
	end
	self.sidestep:stop(id)
	self.ids[id] = nil
	self.idle:forget(id)
	for _, by in pairs(self.hits) do  -- a foe it bit counts for it all the same
		by[b.entity], by[id] = by[id], nil
	end
	health_mod.destroy(world, id)
end

-- What is kept by the entity of a beast out goes with it, however it went (once a second).
local BY_BEAST = { "base", "called", "far", "fought", "hunts", "hurt", "looks", "moved", "orders", "recall", "sent", "stamp", "strays", "unlooked", "walked" }
function P:tidy(now)
	for _, name in ipairs(BY_BEAST) do
		local t = self[name]
		for id in pairs(t) do
			if not self.ids[id] then t[id] = nil end
		end
	end
	for foe, until_s in pairs(self.credited) do
		if now >= until_s then self.credited[foe] = nil end
	end
end

-- Whether the creature on `id` is still the one `kept` is about, by its SpawnTime once it has one: the game gives ids out
-- again, and on a new creature there is nothing of ours.
local function same_creature(world, id, kept)
	local s = world:get("SpawnTime", id)
	local t = s and s.spawnTime or 0
	if t <= 0 then return true end
	kept.born = kept.born or t
	return kept.born == t
end

-- What was added to `id`'s damage (its role, loyalty, talents and quirks) comes off, whatever the game changed since;
-- nothing more is kept for it.
function P:give_back_damage(world, id)
	local base = self.base[id]
	self.base[id] = nil
	if not (base and same_creature(world, id, base)) then return end
	local dm = world:get("DamageMod", id)
	if not (dm and dm.dataStorage) then return end
	added.damage(world, id, base, dm.dataStorage[3])  -- rescaled this moment: nothing of ours is on it
	added.off(base, dm.dataStorage, 3)
end

-- When the game changes a beast's damage multiplier (its rescale to a level, an effect), its role and loyalty go on top
-- of the game's part of it (added.lua).
function P:keep_damage(world, id, beast)
	local base = self.base[id]
	if base then same_creature(world, id, base) end  -- its SpawnTime is noted once it has one
	local dm = base and world:get("DamageMod", id)
	if dm and dm.dataStorage and added.changed(base, dm.dataStorage[3]) then self:strengthen(world, id, beast) end
end

-- Writes beast `id`'s damage multiplier: the game's part of it now, times what `base` holds for the beast (full, now).
local function put_damage(world, id, base, dm)
	local game = added.damage(world, id, base, dm.dataStorage[3])
	added.put(base, dm.dataStorage, 3, game * base.full * base.now, game)
end

-- The speed from which on the game plays the run on `id` and no longer the walk (its ClientLocomotion's runSpeed; it is
-- worked out on the server world alone, for every player) goes down with a slow beast (`factor` below 1), else it would
-- walk at a run's speed; with 1 or more the game's value again. Kept in `kept.run`; the
-- game adds no amounts to it (it is no attribute): a changed value is the game's own, ours not in it. In a
-- game whose ClientLocomotion is another it is left alone, with one line in the log.
function P:set_run(world, id, kept, factor)
	if self.no_run or factor >= 1 and not kept.run then return end
	local ok, why = pcall(function()
		local c = world:get("ClientLocomotion", id)
		if not c then return end
		local cur = c.runSpeed
		local run = kept.run or { base = cur }
		if run.wrote and math.abs(cur - run.wrote) > 1e-4 then run.base = cur end  -- the game wrote it anew
		run.wrote = run.base * math.min(factor, 1)
		if math.abs(cur - run.wrote) > 1e-4 then c.runSpeed = run.wrote end
		kept.run = factor < 1 and run or nil
	end)
	if not ok then
		self.no_run = true
		emf.log("a slow beast may walk at a run's speed: ClientLocomotion's runSpeed can't be set: " .. tostring(why))
	end
end

-- What was added to `id`'s speeds (Swiftness, its nature, catching up) comes off, whatever the game changed since;
-- nothing more is kept for it.
function P:give_back_speed(world, id)
	local kept = self.speeds[id]
	self.speeds[id], self.catching[id] = nil, nil
	if not (kept and same_creature(world, id, kept)) then return end
	self:set_run(world, id, kept, 1)
	local m = world:get("Movement", id)
	if not (m and m.dataStorage) then return end
	for _, i in ipairs(talents.SPEED_ENTRIES) do added.off(kept[i], m.dataStorage, i) end
end

-- The owner of beast `id` (entry `e`) and how far it is from them; nil when they are not here, and for a beast on a post,
-- ridden or under an order.
function P:behind(world, id, e)
	local owner = self.present and self.present[e.account]
	if not owner or self.posts[e.beast] or self.orders[id] or self:ridden(id) then return nil end
	local ox, oy, oz = world:position(owner)
	local x, y, z = world:position(id)
	if ox and x then return owner, math.sqrt((ox - x) ^ 2 + (oy - y) ^ 2 + (oz - z) ^ 2) end
end

-- Whether beast `id`, `d` m from its owner (P:behind), catches up with them (kept in self.catching): it follows them (the
-- game's guard state, and nothing but its owner guarded: so not in a fight, on a stroll, standing, or on another mod's
-- move) from farther than CATCH_M, until it is within CAUGHT_M.
function P:catch_up(world, id, owner, d)
	local on = false
	if owner and d > (self.catching[id] and CAUGHT_M or CATCH_M) then
		local ai = world:get("DynamicEnemy01BehaviorState", id)
		on = ai ~= nil and ai.state == GUARDS and ai.guardEntityId == owner
	end
	self.catching[id] = on or nil
	return on
end

-- The time of beast `id`'s next stroll back as the game had it, unless the game set one since.
local function give_back_stroll(ai, s)
	if ai and ai.nextAllowedRoamingTime == 0 then ai.nextAllowedRoamingTime = s.roam end
	s.roam = nil
end

-- Ends the stroll of beast `id` (the game's Roaming state, its owner the one it guards), `d` m from its owner (P:behind),
-- when that is more than CATCH_M: the game looks whether a creature must follow on a stroll too, but starts the follow
-- only from Idle. Written as the game's own change of state leaves it: Idle, no place to go, no path. The time of its next
-- stroll is long past by then and the game looks at that first, so it is 0 (none) until the follow is seen or STROLL_S is
-- over; the game's next look at the follow is due at once. Once in STROLL_S; after STROLL_TRIES that no follow came of,
-- not again until it follows. Never while it fought lately (CALM_S) or is at home. self.keep_strolls (only for tests)
-- turns it off.
function P:end_stroll(world, id, owner, d, now)
	local s = self.strolls[id]
	local far = owner and d > CATCH_M and not self.keep_strolls
	if not s and not far then return end
	local ai = world:get("DynamicEnemy01BehaviorState", id)
	if not ai then return end
	if s and s.roam and (ai.state ~= AI_IDLE or now >= s.next) then give_back_stroll(ai, s) end
	if ai.guardEntityId ~= owner then return end
	if ai.state == GUARDS then
		self.strolls[id] = nil
	elseif far and ai.state == STROLLS and not (s and (s.tries >= STROLL_TRIES or now < s.next))
		and now - (self.fought[id] or -math.huge) >= CALM_S and not (self.env.at_home and self.env.at_home(id)) then
		self.strolls[id] = { tries = (s and s.tries or 0) + 1, next = now + STROLL_S, roam = ai.nextAllowedRoamingTime }
		ai.nextAllowedRoamingTime = 0
		ai.nextCheckGuardTime = 0
		ai.movementTargetIsValid = false
		ai.state = AI_IDLE
		local walker = world:get("DynamicPathWalker", id)
		if walker then walker.state = PATH_NONE end
	end
end

-- A beast out at its Swiftness, its nature and, while it catches up (catch_up), a run of at least CATCH_RUN: the one
-- place its speed is worked out. The Movement entries talents.SPEED_ENTRIES are the game's part of them times that speed:
-- the game adds to them and takes off again for the ground under the beast (a path +0.5, slow ground -0.5) and for
-- effects, so what is kept is the amount we added (added.lua), looked at ten times a second. A beast without any of them
-- is left as the game made it. Only on the players' ally: an id that is not (no beast of ours now) has our part taken off.
function P:set_speed(world, id, beast)
	local factor = talents.speed(beast) * nature.speed(beast)
	local kept = self.speeds[id]
	local catching = self.catching[id]
	if factor == 1 and not kept and not catching then return end
	local f = world:get("Faction", id)
	if not (f and f.faction == PLAYER_ALLY) then
		self:give_back_speed(world, id)
		return
	end
	local m = world:get("Movement", id)
	if not (m and m.dataStorage) then return end
	if not (kept and same_creature(world, id, kept)) then
		kept = {}
		for _, i in ipairs(talents.SPEED_ENTRIES) do kept[i] = {} end
		same_creature(world, id, kept)
		self.speeds[id] = kept
	end
	local ours_on = false
	for _, i in ipairs(talents.SPEED_ENTRIES) do
		local game = added.game(kept[i], m.dataStorage[i])
		local want = math.max(0, game * factor)  -- stopped by the game: it stands
		local run = m.dataStorage[talents.RUN_ENTRY]
		if catching and want > 0 and run > 0 and run * want < CATCH_RUN then
			want = math.max(want, math.min(CATCH_RUN / run, CATCH_MOST))
		end
		added.put(kept[i], m.dataStorage, i, want, game)
		ours_on = ours_on or added.any(kept[i])
	end
	self:set_run(world, id, kept, factor)  -- its own factor: while it catches up the game shows it running
	if factor == 1 and not catching and not ours_on then self.speeds[id] = nil end
end

-- A tamed beast's health against a wild one of its kind at the same level: its role, loyalty and talents.
-- The settings beast_health and beast_damage (per cent of a beast's role, loyalty and talents): their factors, 1 when
-- a setting is not there.
function M.strength(setting)
	local h, d = setting("beast_health"), setting("beast_damage")
	return (tonumber(h) or 100) / 100, (tonumber(d) or 100) / 100
end

-- A tamed beast's health against the game's base for its level: its role, loyalty and talents, times `health` (the
-- beast_health factor; 1 when nil).
function M.health_mul(beast, pace, health)
	local role_health = species.role(species.by_id(beast.species))
	return role_health * loyalty.factor(loyalty.level(beast.points, pace)) * talents.health(beast) * nature.health(beast) * care.health(beast) * (health or 1)
end

-- A beast out as strong as its role, loyalty and talents: its health through the health watch (on_spawn with the
-- multiplier), its DamageMod multiplier against the game's part of it (added.lua), and its speed. (Its size is
-- given at the spawn.)
function P:strengthen(world, id, beast)
	local sp = species.by_id(beast.species)
	local _, role_damage = species.role(sp)
	local lvl = loyalty.level(beast.points, self.env.setting("loyalty_pace"))
	local f = loyalty.factor(lvl)
	local base = self.base[id]
	if not base then
		base = {}
		self.base[id] = base
	end
	local health, damage = M.strength(self.env.setting)
	if self.env.on_spawn then
		self.env.on_spawn(world, id, sp, M.health_mul(beast, self.env.setting("loyalty_pace"), health))
	end
	local dm = world:get("DamageMod", id)
	if dm and dm.dataStorage then
		base.full = role_damage * f * talents.damage(beast) * care.damage(beast) * damage
		base.now = nature.damage(beast, self:situation(world, id, beast))
		put_damage(world, id, base, dm)
	end
	self:set_speed(world, id, beast)
end

-- What a beast's quirks go by now: {night, animal} (Night-eyed: the game's clock; Hunter: it goes for a wild animal);
-- nil for a beast whose damage depends on neither.
function P:situation(world, id, beast)
	local on = nature.depends(beast)
	if not on then return nil end
	local now = {}
	if on.night then now.night = nature.is_night(emf.time_of_day and emf.time_of_day(world)) end
	if on.animal and self.env.animal then
		local s = world:get("SelectedTargets", id)
		local target = s and s.targets and s.targets[1] and s.targets[1].targetEntityId or 0
		now.animal = target ~= 0 and self.env.animal(world, target)
	end
	return now
end

-- Its damage follows the night and its target (only a beast with a quirk that does; strengthen wrote the rest).
function P:follow_situation(world, id, beast)
	local base = self.base[id]
	if not (base and base.full and nature.depends(beast) and ours(world, id)) then return end
	local now = nature.damage(beast, self:situation(world, id, beast))
	if now == base.now then return end
	local dm = world:get("DamageMod", id)
	if dm and dm.dataStorage then
		base.now = now
		put_damage(world, id, base, dm)
	end
end

-- beast_health or beast_damage changed: every beast out follows at the next step.
function P:strength_changed()
	self.restrength = true
end

-- A beast's talents changed: when it is out, its health, damage and speed follow at once.
function P:retalent(world, beast)
	if beast.entity and self.ids[beast.entity] then self:strengthen(world, beast.entity, beast) end
end

function P:adopt(account, beast, id, world)
	beast.entity = id
	beast.out = true
	self.limits:place(beast)
	self.ids[id] = { account = account, beast = beast }
	self.aside:release(account)  -- it stays, and the beasts that stepped aside by the command come back
	if world then
		self:fresh(id)
		self.fought[id] = self.env.now(world)
		self:stamped(world, beast)
		self:strengthen(world, id, beast)
	end
end

-- The SpawnTime of `beast`'s creature is read, once it has one: saved, so that a reload of the script knows it again.
function P:stamped(world, beast)
	local id = beast.entity
	local st = not self.stamp[id] and world:get("SpawnTime", id)
	if not st or st.spawnTime <= 0 then return end
	self.stamp[id] = st.spawnTime
	beast.body = { id = id, stamp = st.spawnTime }
	if self.ids[id] then self.ids[id].born = nil end
	self.env.save()
end

-- The entity ids of `account`'s beasts in the world (where another player's building counts).
function P:spots(account)
	local out = {}
	for _, b in ipairs(self.env.beasts():list(account)) do
		-- not one that is ridden, or that waits for a friend: it does not step aside with the others
		if b.out and b.entity and not self:ridden(b.entity) and not self:lent(b) then out[#out + 1] = b.entity end
	end
	return out
end

-- What a player hears while building ("build": their own, "near": another player's) or being in the air ("air") keeps
-- the beasts aside.
local function waits(say, why)
	if why == "air" then return say("Your beasts wait while you are in the air: call again once you land.") end
	if why == "near" then return say("Your beasts wait while a player builds near you: call again a few seconds after that.") end
	return say("Your beasts wait while you build: call again a few seconds after you stop building.")
end

-- A beast out that fell and rests: it comes back by itself after its rest.
local function resting(beast)
	return beast.out and beast.rest > 0
end

local function slots_full(say, n, max)
	return say("You have {beasts} out ({slots}): dismiss one first.",
		{ beasts = say.n(n, "1 beast", "{n} beasts"), slots = slots_text(say, max) })
end

-- beastmaster.call: returns the reply text.
function P:call(world, owner, account, beast)
	local s, say, name = self.env.setting, words.of(owner, account), beast.name
	if resting(beast) then
		return say("{name} rests for {time}, then comes back by itself.", { name = name, time = mmss(beast.rest) })
	end
	if beast.out then return say("{name} is out already: Whistle brings it to you.", { name = name }) end
	local busy, busy_why = self.aside:building(world, account, owner, self.env.now(world), self:spots(account))
	if busy then return waits(say, busy_why) end
	local carrier = species.is_carrier(beast.species)
	if carrier then  -- a slot of its own: one pack beast out at a time, whatever the active slots
		for _, b in ipairs(self.env.beasts():list(account)) do
			if b ~= beast and b.out and species.is_carrier(b.species) then return say("{name} is with you already.", { name = b.name }) end
		end
	end
	if not carrier and self.env.stabled() and not beast.active then
		local t = { name = name, what = stable_mod.what_it_is(say) }
		return beast.training and say("{name} is training: make it active at a stable {what}.", t)
			or say("{name} is in the stable: make it active at a stable {what}.", t)
	end
	if beast.rest > 0 then return say("{name} rests for {time}.", { name = name, time = mmss(beast.rest) }) end
	local n, max = self:out_count(account), self.env.slots(world, owner) or 1
	if not carrier and n >= max then
		local back
		for _, b in ipairs(self.env.beasts():list(account)) do
			if resting(b) then back = back or b.name end
		end
		return slots_full(say, n, max) .. (back and " " .. say("({name} rests and comes back by itself.)", { name = back }) or "")
	end
	local full = self.limits:refused(say, account, beast)
	if full then return say("{name} cannot come: {why}.", { name = name, why = full }) end
	local now = self.env.now(world)
	local since = now - (self.last_call[account] or -math.huge)
	if since < s("call_cooldown_s") then
		return say("Calling again needs a moment: wait {n} s.", { n = math.ceil(s("call_cooldown_s") - since) })
	end
	local mana, max_mana = emf.attribute(world, owner, "mana"), emf.attribute(world, owner, "max_mana")
	local cost = max_mana and math.ceil(max_mana * s("call_mana_pct") / 100) or 0
	if cost > 0 and (not mana or mana < cost) then return say("Not enough mana: calling costs {n}.", { n = cost }) end
	local id, why, refused = self:spawn(world, owner, account, beast)
	if not id then
		local sp = species.by_id(beast.species)
		if refused and sp and sp.pack then
			return say("The call failed: {why}. Install Beastmaster's download with Kiln, leave its creature packs switched on "
				.. "and restart the game.", { why = why })
		end
		return say("The call failed: {why}", { why = why })
	end
	if cost > 0 then emf.attribute_add(world, owner, "mana", -cost) end
	self.idle:stop(world, account)  -- the beasts out get up
	self.last_call[account] = now
	self.aside:release(account)  -- the beasts that stepped aside come back too
	self.back[beast] = nil
	self.env.save()
	return say("{name} the {kind} comes.", { name = name, kind = species.word(beast.species, say) })
end

-- The beasts of `account` that Call all brings: at home, well and callable, none in training, no pack beast, as many as there are
-- free slots.
function P:ready(world, owner, account)
	if not account then return {} end
	local free, list = math.min((self.env.slots(world, owner) or 1) - self:out_count(account), self.limits:free(account)), {}
	for _, b in ipairs(self.env.beasts():list(account)) do
		if #list < free and not b.out and b.rest <= 0 and not b.training and not species.is_carrier(b.species) and not self.env.busy(b)
			and (b.active or not self.env.stabled()) then list[#list + 1] = b end
	end
	return list
end

-- beastmaster.call all: one call for all of them, each at its mana; the first that cannot come ends it. Returns the reply.
function P:call_all(world, owner, account)
	local list, said, say = self:ready(world, owner, account), {}, words.of(owner, account)
	if #list == 0 then
		local n, max = self:out_count(account), self.env.slots(world, owner) or 1
		if n >= max then return slots_full(say, n, max) end
		local full = self.limits:refused(say, account)
		if full then return say("None can come: {why}.", { why = full }) end
		return say("You have no beast at home that can come now.")
	end
	for i, b in ipairs(list) do
		if i > 1 then self.last_call[account] = nil end  -- the wait between calls is for the next call
		said[i] = self:call(world, owner, account, b)
		if not b.out then break end
	end
	return table.concat(said, "\n")
end

-- The reply when the command's aside ends: they come at once, or once the building next to them stops.
local function coming_back(self, world, account, owner)
	local busy, why = self.aside:building(world, account, owner, self.env.now(world), self:spots(account))
	local say = words.of(owner, account)
	if not busy then return say("Your beasts come back.") end
	if why == "air" then return say("Your beasts come back once you land.") end
	if why == "near" then return say("Your beasts come back a few seconds after the player near you stops building.") end
	return say("Your beasts come back a few seconds after you stop building.")
end

-- beastmaster.aside: the beasts that are out step aside (leave the world, still out) or come back. Returns the reply.
function P:toggle_aside(world, account, owner)
	if self:out_count(account) == 0 then
		self.aside:release(account)
		return words.of(owner, account)("No beast of yours is out.")
	end
	if self.aside:toggle(account) then
		local say = words.of(owner, account)
		return say("Your beasts step aside. Choose Come back on the wheel, type /beastmaster aside again, or call one, to "
			.. "bring them back.")
	end
	return coming_back(self, world, account, owner)
end

-- The wheel's Come back: the command's aside ends.
function P:come_back(world, account, owner)
	if not self.aside:release(account) then return words.of(owner, account)("Your beasts are not aside.") end
	return coming_back(self, world, account, owner)
end

-- The whistle's: an aside by the command ends; the reply says when they come.
function P:back_from_aside(world, account, owner)
	self.aside:release(account)
	return coming_back(self, world, account, owner)
end

-- Their beasts out come to `owner`'s side (whistle.lua). Returns the reply, or nil (they whistled a moment ago).
function P:whistle(world, owner, account)
	return whistle.blow(self, calm, world, owner, account)
end

-- What the beast line says of `beast` instead of "out": "stay", "guard", "quiet" (its owner sneaks), or nil.
function P:line_state(beast, account)
	return self:posted(beast) or not species.is_carrier(beast.species) and self.quiet:is(account) and "quiet" or nil
end

-- Aside now (by the command, or while building): the HUD and the list say so.
function P:is_aside(account)
	return self.aside:is_aside(account)
end

-- Why `account`'s beasts are aside now ("build", "near", "air", "command"), or nil: the line at the bottom left says it.
function P:aside_why(account)
	if not self.aside:is_aside(account) then return nil end
	return self.aside:why(account) or "command"
end

-- Aside by the command: the wheel offers Come back.
function P:aside_by_command(account)
	return self.aside:by_command(account)
end

-- beastmaster.dismiss: the beast leaves the world and waits at home.
function P:dismiss(world, account, beast)
	local say = words.of(self:owner(world, account), account)
	if not beast.out then return say("{name} is not out.", { name = beast.name }) end
	self:unpost(world, beast)
	self.idle:stop(world, account)  -- every beast of theirs gets up
	if beast.entity and self.env.bag then self.env.bag:gone(world, beast.entity) end  -- a pack beast's bag is kept
	local e = beast.entity and self.ids[beast.entity]
	local f = e and e.alive and world:position(beast.entity) and world:get("Faction", beast.entity)
	if f and f.faction == PLAYER_ALLY and (emf.health(world, beast.entity) or 1) <= 0 then
		self:on_died(beast.entity, world)  -- it is dead already, the game's event still to come: it rests
	end
	if beast.entity and ours(world, beast.entity) then
		health_mod.destroy(world, beast.entity)
		self.speeds[beast.entity], self.base[beast.entity] = nil, nil  -- gone with it; one left alive has them taken off at the next step
	end
	if beast.entity then
		self.ids[beast.entity] = nil
		self.sent[beast.entity], self.recall[beast.entity], self.orders[beast.entity] = nil, nil, nil
		self.hunts[beast.entity] = nil
		self.fought[beast.entity] = nil
	end
	beast.entity = nil
	beast.out = false
	self.back[beast], self.refused[beast] = nil, nil
	if self:out_count(account) == 0 then self.aside:release(account) end  -- none left to step aside
	self.env.save()
	return say("{name} goes home.", { name = beast.name })
end

-- The beasts out fit the owner's active slots: once the world has had a stable only active beasts stay out, and
-- never more than the slots (the first in list order stay; a save from before the slots, or a slot setting raised).
-- While the owner's level cannot be read (slots nil) the number out is left as it is.
function P:fit_slots(world, account, owner)
	local max = self.env.slots(world, owner)
	local stabled = self.env.stabled()
	local out, say = 0, words.of(owner, account)
	for _, b in ipairs(self.env.beasts():list(account)) do
		if b.out and not species.is_carrier(b.species) then  -- a pack beast has a slot of its own
			if (stabled and not b.active) or (max and out >= max) then
				self:dismiss(world, account, b)
				self.env.tell(world, owner, say("{name} goes home: {why}.", { name = b.name,
					why = stabled and not b.active and say("it is in the stable") or slots_text(say, max) }), true)
			else
				out = out + 1
			end
		end
	end
end

-- Release (the Beasts window): the beast leaves the collection for good; a beast that is out leaves the world as when
-- it is sent home.
function P:release(world, account, beast)
	if beast.out then self:dismiss(world, account, beast) end
	self.env.beasts():remove(account, beast)
	self.env.save()
end

-- Attack's order: `target` written as beast `id`'s pick (SelectedTargets slot 0, its root too) with its target switches
-- off, the way the threat program holds a monster on a beast; false when it has no pick to write. The game's
-- AddThreatTargetEvent only raises a player's threat (research enemy_targets_2026-11-12): beasts sent with it went only
-- once their own senses found the creature (seen: "Wolf attacks (2)", then a wait).
local function order(world, id, target)
	local a = world:get("DynamicAggro", id)
	local s = a and world:get("SelectedTargets", id)
	if not (s and s.targets) then return false end
	local t = s.targets[1]
	if t.targetEntityId ~= target then t.targetEntityId = target end
	if t.targetRootEntityId ~= target then t.targetRootEntityId = target end
	if a.allowTargetSwitches then a.allowTargetSwitches = false end
	return true
end

-- Beast `id` goes for what its order says, at once (go_for.lua). Ten times a second while the order runs.
function P:press(world, id, now)
	local target = self.orders[id]
	if not target or self.slow_orders then return end  -- slow_orders: only for tests, as before 1.37.0
	self.pressed[id] = go_for.press(world, id, target, now, self.pressed[id], self.idle:game_now(world))
end

-- Beast `id` gets the order to fight `target`.
function P:send(world, id, target, now)
	self.sent[id] = now + SENT_S
	if self.orders[id] ~= target then self.pressed[id] = nil end
	self.orders[id] = target
	self:press(world, id, now)  -- before the pick is written: a new one is a new count
	order(world, id, target)
end

-- The order over: the game picks for the beast again, and a passive beast is calm again at once (an order that ended
-- early, its target dead or friendly or the chase dropped, does not leave the rest of SENT_S to fight anything).
-- Whether beast entity `id` is ridden (riding.lua): it goes where its rider steers it.
function P:ridden(id) return self.env.ridden ~= nil and self.env.ridden(id) end

function P:end_order(world, id)
	self.sidestep:stop(id)
	self.sent[id] = nil
	self.hunts[id] = nil
	self.pressed[id] = nil
	local target = self.orders[id]
	if not target then return end
	self.orders[id] = nil
	if world:position(id) and not self.slow_orders then go_for.over(world, id, target, not M.fightable(world, target)) end
	local a = world:position(id) and world:get("DynamicAggro", id)
	if a and not a.allowTargetSwitches then a.allowTargetSwitches = true end
end

-- Whether a beast on assist of `account` has an order to fight now (one on Guard has orders of its own: not counted).
function P:any_order(account)
	for id in pairs(self.orders) do
		local e = self.ids[id]
		if e and e.account == account and not (e.beast and self.posts[e.beast])
			and self.env.mode(account, e.beast) == "assist" then return true end
	end
	return false
end

-- Whether a beast of `account` that is out fights in `mode`.
function P:any_in(account, mode)
	if not self.env.mode then return false end
	for _, b in ipairs(self.env.beasts():list(account)) do
		if b.out and self.env.mode(account, b) == mode then return true end
	end
	return false
end

-- Assist: what the player hits, their beasts on assist go for (an animal too). Not a foe the mod's own killing blow in their name
-- just struck (P:credit).
function P:assist(world, source, target)
	if not source or source == 0 or source == target or self.ids[target] or self:was_credited(world, target) then return end
	local account = world:get("PlayerState", source) and world:account(source)
	if not (account and self:any_in(account, "assist") and M.fightable(world, target)) then return end
	if self.env.now(world) < (self.heel[account] or 0) then return end  -- whistled back a moment ago
	-- a foe the player left for another a moment ago does not call them back while that one stands (a bleed or a burn on
	-- it goes on hitting in the player's name)
	local now, a = self.env.now(world), self.assists[account]
	if a and a.target ~= target then
		if a.left == target and now < a.left_until and M.fightable(world, a.target) then return end
		a = { target = target, left = a.target, left_until = now + ASSIST_LEFT_S }
	end
	self.assists[account] = a or { target = target }
	self:attack(world, account, target, false, "assist")
end

-- What hits a player (a blocked hit too), their beasts on defending and aggressive go for at once; one in a fight already stays with it.
function P:defend(world, source, target)
	if not source or source == 0 or source == target or not world:get("PlayerState", target) then return end
	local account, now = world:account(target), self.env.now(world)
	if not account or self.quiet:is(account) or now < (self.heel[account] or 0) or M.pacified(world, source)
		or self:spared(world, source, now) or not M.fightable(world, source) then return end
	local x, y, z = world:position(source)
	local px, py, pz = world:position(target)
	if not (x and px) or (x - px) ^ 2 + (y - py) ^ 2 + (z - pz) ^ 2 > DEFEND_M ^ 2 then return end
	for _, mode in ipairs({ "defending", "aggressive" }) do
		if self:any_in(account, mode) then self:attack(world, account, source, "defend", mode) end
	end
end

-- beastmaster.attack: every beast of `account` that is out goes for `target` at once, for SENT_S or until it dies.
-- `hunting` (aggressive mode): a beast with an order keeps it (the player's Attack, or the foe it hunts already).
-- `hunting` "trial" (trials.lua): the same, and the order holds as the player's own does (whatever the mode, on a creature
-- the game keeps pacified too).
-- `hunting` "defend" (P:defend): the same, and one that is in a fight stays with it.
-- `mode`: only the beasts that fight in it.
function P:attack(world, account, target, hunting, mode)
	local n = 0
	local now = self.env.now(world)
	local heeled = now < (self.heel[account] or 0)
	if not hunting and not mode then  -- the player's Attack: it ends a whistle, and quiet
		self.heel[account] = nil
		self.quiet:wake(world, account)
	end
	for _, b in ipairs(self.env.beasts():list(account)) do
		if b.out and b.entity and ours(world, b.entity) and not species.is_carrier(b.species)  -- a pack beast never fights
			and not self.posts[b]  -- one told to Stay or Guard keeps its spot
			and not self:ridden(b.entity)
			and not (mode and self.env.mode(account, b) ~= mode)
			and not (hunting and self.orders[b.entity])
			and not (hunting == "defend" and go_for.fighting(world, b.entity)) then
			if n == 0 then self.idle:stop(world, account) end  -- every beast of theirs gets up
			self.sidestep:stop(b.entity)
			if heeled then self.recall[b.entity] = nil end
			self.hunts[b.entity] = (hunting == true or hunting == "defend") or nil
			self:send(world, b.entity, target, now)
			n = n + 1
		end
	end
	return n
end

-- Each check: an order holds while its time runs and its target may be fought (alive, and not turned friendly: a
-- creature being tamed becomes an ally at once); a hunt also ends when the game pacifies its quarry or its quarry is a
-- critter the beasts spare again (the player's own Attack on either holds).
function P:keep_order(world, id, now)
	local target = self.orders[id]
	if not target then return end
	if now >= (self.sent[id] or 0) or not M.fightable(world, target)
		or (self.hunts[id] and (M.pacified(world, target) or self:spared(world, target, now))) then
		self:end_order(world, id)
	else
		order(world, id, target)
	end
end

-- The nearest living hostile creature (HOSTILE) within `range` metres of the point (ox, oy, oz), never a boss, a player or one
-- `skip(id)` says (a spared critter); nil when there is none. `ids`: the creatures to look at (the census's).
local function nearest_foe(world, ox, oy, oz, range, skip, ids)
	if not ox then return nil end
	local best, best_d
	for _, id in ipairs(ids or world:entities()) do
		-- (where it is comes first: most are too far)
		local x, y, z = world:position(id)
		local d = x and math.sqrt((x - ox) ^ 2 + (y - oy) ^ 2 + (z - oz) ^ 2)
		if d and d <= range and (not best_d or d < best_d) then
			local f = world:get("Faction", id)
			if f and HOSTILE[f.faction] and not world:get("PlayerState", id) and not M.pacified(world, id)
				and not world:get("Boss", id) and not world:get("BossHealthBar", id) and not (skip and skip(id)) then
				local cur = emf.health(world, id)
				if cur and cur > 0 then best, best_d = id, d end
			end
		end
	end
	return best
end

M.nearest_foe = nearest_foe

-- Aggressive beasts: every one of `account`'s that is out goes at the nearest hostile creature near its owner.
function P:hunt(world, account, owner)
	local now = self.env.now(world)
	local ox, oy, oz = world:position(owner)
	local range = self.env.setting("aggro_m")
	local foe = nearest_foe(world, ox, oy, oz, range, function(id) return self:spared(world, id, now) end,
		ox and self.env.census and self.env.census:creatures(world, ox, oz, range))
	if foe then self:attack(world, account, foe, true, "aggressive") end
end

-- A hit took `change` from beast entity `id` (entry `e`): a passive one does not fight back, so it ducks away and part of
-- the hit comes back (not when Attack sent it, on Guard, or from a killing blow). Returns what is left of the hit.
function P:duck(world, id, e, change)
	local post = self.posts[e.beast]
	if change >= 0 or not self.env.mode or self.env.mode(e.account, e.beast) ~= "passive" or self.env.now(world) < (self.sent[id] or 0)
		or post and post.kind == "guard" then
		return change
	end
	local cur, max = emf.health(world, id)
	if not cur or not max or cur <= 1 then return change end  -- dead, or held up by Second Wind
	local back = math.min(math.floor(-change * DUCK), max - cur)
	if back < 1 then return change end
	emf.attribute_add(world, id, "health", back)
	return change + back
end

-- Every order of `account`'s beasts ends (their mode changed: passive ones stop at once).
function P:end_orders(world, account)
	for _, b in ipairs(self.env.beasts():list(account)) do
		if b.entity and self.orders[b.entity] then self:end_order(world, b.entity) end
	end
end

-- XP credit: when our beast's hit leaves a foe at or under 25 % health, its owner lands the killing blow (a real game
-- hit: kill credit, XP and loot go to the owner). Once per foe; never on players or allies.
function P:credit(world, source, target)
	if not self.env.setting("xp_credit") then return end
	local e = self.ids[source]
	if not e or self:was_credited(world, target) then return end
	if world:get("PlayerState", target) then return end
	-- never a boss or a mini-boss (the killing blow would skip the last quarter of the fight)
	if world:get("Boss", target) or world:get("BossHealthBar", target) then return end
	local f = world:get("Faction", target)
	if not f or PLAYER_SIDE[f.faction] then return end
	local cur, max = emf.health(world, target)
	if not cur or not max or max <= 0 or cur <= 0 or cur * 100 > max * 25 then return end
	local owner = self:owner(world, e.account)
	if not owner then return end
	self.credited[target] = self.env.now(world) + CREDIT_S
	emf.damage(world, owner, target, cur)
end

-- Whether foe `target` just got the killing blow in its owner's name. One it survived counts for CREDIT_S only.
function P:was_credited(world, target)
	local t = self.credited[target]
	return t ~= nil and self.env.now(world) < t
end

-- Every hit to or from our beast is noted (it heals HEAL_AFTER_S after the last one), may hand a foe's killing blow to
-- its owner (P:credit), and counts for its talents in fights (fight.lua). `change`: the hit's health change.
function P:on_hit(world, source, target, change)
	self.threat:on_hit(world, source, target)
	self.idle:on_hit(world, source, target)
	local now = self.env.now(world)
	-- a critter that bites a player or one of the beasts is fair game for PROVOKED_S
	if source and source ~= 0 and (self.ids[target] or world:get("PlayerState", target)) and M.critter(world, source) then
		self.provoked[source] = now + PROVOKED_S
	end
	if not self:was_credited(world, target) then self.quiet:on_hit(world, source, target) end
	self:assist(world, source, target)
	if (change or 0) <= 0 then self:defend(world, source, target) end
	if not (self.ids[source] or self.ids[target]) then return end
	if self.ids[source] then self.fought[source] = now end
	if self.ids[target] then
		self.fought[target] = now
		self.hurt[target] = now
		if (change or 0) < 0 then self.tactics:was_hit(world, self.ids[target].beast) end
		self.sidestep:stop(target)
		local post = self.posts[self.ids[target].beast]
		if post and post.sc then idle_mod.wake(world, target, post.sc) end  -- one told to Stay gets up at once
	end
	local f = self.ids[source] and world:get("Faction", target)
	local apart = self.env.apart ~= nil and self.env.apart(target)  -- a trial's foe: no kill to anyone's name (trials.lua)
	if f and HOSTILE[f.faction] and not apart and not world:get("PlayerState", target) then
		local by = self.hits[target] or {}
		self.hits[target] = by
		-- a boss: asked while it is there, once a second at most (one may get its bar in the fight)
		if not self.bosses[target] and now - (by[source] or -math.huge) >= 1 then self.bosses[target] = M.boss(world, target) or nil end
		by[source] = now
	end
	if not apart then self:credit(world, source, target) end
	self.fight:on_hit(world, source, target, change or 0, self.ids[source], self.ids[target], self:was_credited(world, target))
	if self.ids[source] then self.abilities:on_hit(world, source, target, change or 0, self.ids[source], self:was_credited(world, target)) end
end

-- Ambush's bonus (fight.lua): a real hit from the beast on the next step; one that kills is its owner's while xp_credit
-- is on (the XP and loot, as the XP credit gives them).
function P:strike(world, e, id, target, amount)
	local cur = emf.health(world, target)
	local owner = self.env.setting("xp_credit") and cur and amount >= cur
		and not (self.env.apart and self.env.apart(target))  -- a trial's foe is held above death: nobody's kill
		and self:owner(world, e.account)
	if owner then
		self.credited[target] = self.env.now(world) + CREDIT_S
		emf.damage(world, owner, target, amount)
	else
		emf.damage(world, id, target, amount)
	end
end

-- What the beasts leave alone by themselves now: a critter (the setting spare_critters, and it did not bite a player or a
-- beast lately), and an animal somebody feeds or tames.
function P:spared(world, id, now)
	if self.env.taming and self.env.taming(id) then return true end
	if self.env.setting("spare_critters") == false then return false end
	if now < (self.provoked[id] or 0) then return false end
	return M.critter(world, id)
end

-- `e`'s beast helped to beat a foe (`boss`: a boss or a mini-boss): for its deeds (deeds.lua). `owner`: their entity as of the
-- last check, or nil.
function P:beat(world, entity, e, owner, boss)
	local low = false
	local cur, max = nil, nil
	if owner then cur, max = emf.health(world, owner) end
	if cur and max and cur > 0 and cur < max * deeds.LOW then
		local x, y, z = world:position(owner)
		local bx, by, bz = world:position(entity)
		low = x ~= nil and bx ~= nil and (x - bx) ^ 2 + (y - by) ^ 2 + (z - bz) ^ 2 <= deeds.NEAR_M ^ 2
	end
	self.env.deed(world, e.account, e.beast, { foes = 1, boss = boss and 1 or nil, saved = low and 1 or nil })
end

-- A loyalty point for the beast of entity `e`: a new loyalty is told to its owner and makes it stronger at once.
function P:gain(world, e)
	local b = e.beast
	local pace = self.env.setting("loyalty_pace")
	local before = loyalty.level(b.points, pace)
	b.points = (b.points or 0) + 1
	if nature.extra_point(b, b.points) then b.points = b.points + 1 end
	local after = loyalty.level(b.points, pace)
	self.env.save()
	if after > before then
		local owner = self:owner(world, e.account)
		if owner then
			-- its first point, in a world that never had a stable: what to build
			local say = words.of(owner, e.account)
			local build = after == 2 and not self.env.stabled()
				and " " .. say("Build {what} in your base for one.", { what = stable_mod.what_to_build(say) }) or ""
			local highest = after == loyalty.MAX and " " .. say("That is the highest. Its card shows the titles it can earn.") or ""
			self.env.tell(world, owner, say("{name} reached loyalty {n}: a talent point to spend at a stable.",
				{ name = b.name, n = after }) .. build .. highest)
		end
		if b.entity then
			self:strengthen(world, b.entity, b)
			if self.env.show then self.env.show(world, "joy", b.entity) end
		end
	end
end

local function fell_text(say, b, back)
	local t = { name = b.name, time = mmss(b.rest) }
	return back and say("{name} fell; it comes back in {time}.", t) or say("{name} fell; it rests for {time}. Call it again then.", t)
end

function P:on_died(id, world)
	local hitters, boss = self.hits[id], self.bosses[id]
	self.hits[id], self.bosses[id] = nil, nil
	self.provoked[id] = nil  -- the game gives the id out again: a new creature on it has bitten nobody
	if hitters and world then
		local now = self.env.now(world)
		for entity, at in pairs(hitters) do
			local e = self.ids[entity]
			if e and now - at <= KILL_HIT_S then
				self:beat(world, entity, e, (self.present or {})[e.account], boss)
				self:gain(world, e)  -- saves
			end
		end
	end
	self.credited[id] = nil
	if world then
		for beast, target in pairs(self.orders) do
			if target == id then self:end_order(world, beast) end  -- the game gives the id out again
		end
	end
	self.threat:forget(id)
	self.tactics:forget(id)
	self.idle:forget(id)
	self.sent[id], self.recall[id], self.base[id], self.fought[id], self.orders[id] = nil, nil, nil, nil, nil
	self.hunts[id] = nil
	self.hurt[id] = nil
	local e = self.ids[id]
	local g = self.gone[id]
	self.gone[id] = nil
	local body = true
	if not e and g and not g.beast.entity and g.beast.out and world and not world:position(id) then
		-- its creature was gone before the event came: it fell all the same, and there is no body of ours (a creature on
		-- the id now is another one: the game gives ids out again)
		e = { account = g.account, beast = g.beast }
		body = false
	end
	if not e then return end
	self.ids[id] = nil
	self.stamp[id] = nil
	if world then self:unpost(world, e.beast) else self.posts[e.beast] = nil end  -- it comes back beside its owner
	e.beast.entity = nil
	-- with back_after_rest it stays out (and holds its slot) without a body, and comes back after its rest
	e.beast.out = self.env.setting("back_after_rest") == true
	e.beast.rest = math.floor(self.env.setting("rest_s") * nature.rest(e.beast) + 0.5)
	e.beast.eased = nil  -- the treats that shorten this rest (care.lua)
	self.back[e.beast] = e.beast.out or nil
	if body then self.bodies[id] = true end
	self.fallen[#self.fallen + 1] = e
	-- told at the next check; kept with the world until then, for a reload before it (welcome.lua tells it)
	local falls, owner = self.env.beasts().falls, self.present and self.present[e.account]
	falls[#falls + 1] = { account = e.account, text = fell_text(words.of(owner, e.account), e.beast, e.beast.out) }
	self.env.deed(world, e.account, e.beast, { falls = 1 })
	self.env.save()
	return e.beast
end

-- The mark of a post: the entity the beast guards at its spot, spawned when it is not there (the game does not save
-- it, and gives ids out again: one that is not on the spot is not ours). nil when the game refused it.
function P:mark(world, post)
	if post.mark then
		local x, y, z = world:position(post.mark)
		if x and math.abs(x - post.x) < 0.5 and math.abs(y - post.y) < 0.5 and math.abs(z - post.z) < 0.5 then
			return post.mark
		end
		post.mark = nil
	end
	local id = emf.spawn(world, M.POST_MARK, post.x, post.y, post.z)
	if not id or id == 0 then return nil end
	post.mark = id
	if self.posts[post.beast] == post then self.env.save() end  -- a new mark (left.lua)
	return id
end

-- The beast's post ends: its mark leaves the world (only while it is still on the spot).
function P:unpost(world, beast)
	local post = self.posts[beast]
	if not post then return false end
	self.posts[beast] = nil
	if beast.entity and post.sc then idle_mod.wake(world, beast.entity, post.sc) end  -- one held still gets up
	if post.mark then
		local x, y, z = world:position(post.mark)
		if x and math.abs(x - post.x) < 0.5 and math.abs(y - post.y) < 0.5 and math.abs(z - post.z) < 0.5 then
			emf.destroy(world, post.mark)
		end
	end
	return true
end

-- The beast's AI lives at its post: where the game walks it back to when it has nothing else to do.
local function home_at(world, id, post)
	local ai = world:get("DynamicEnemy01BehaviorState", id)
	local h = ai and ai.homeZonePosition
	if h and (h.x ~= post.x or h.y ~= post.y or h.z ~= post.z) then
		h.x, h.y, h.z = post.x, post.y, post.z
	end
end

-- "stay" or "guard" while the beast is on a post, else nil.
function P:posted(beast)
	local post = self.posts[beast]
	return post and post.kind or nil
end

-- Whether a friend told the beast to stay (sharing.lua): the friend's account, or nil.
function P:lent(beast)
	local post = self.posts[beast]
	return post and post.lent or nil
end

-- Whether a beast on `post` stays there while its owner's others step aside for `why`.
local function holds_post(post, why) return post ~= nil and (why == "air" or post.lent ~= nil) end

-- How far (m) a beast on a post is from its spot now, or nil (on none, or it has no creature now).
function P:off_post(world, beast)
	local post = self.posts[beast]
	local x, y, z = nil, nil, nil
	if post and beast.entity then x, y, z = world:position(beast.entity) end
	if not x then return nil end
	return math.sqrt((post.x - x) ^ 2 + (post.y - y) ^ 2 + (post.z - z) ^ 2)
end

-- Stay or Guard here (`kind`): the beast keeps the spot it stands on. Returns true and the kind it got (a pack beast
-- told to guard stays: it never fights), or false and why.
-- `spot` ({x, y, z}, optional): it walks there and keeps that spot instead. `lent` (optional): the account of the friend
-- it waits for (sharing.lua).
function P:post(world, account, beast, kind, spot, lent)
	local say = words.of(self:owner(world, account), account)
	if not M.POSTS[kind] then return false, say("an order is stay, guard or follow") end
	local id = beast.out and beast.entity
	if not id or not ours(world, id) then return false, say("{name} is not out", { name = beast.name }) end
	if kind == "guard" and species.is_carrier(beast.species) then kind = "stay" end
	local x, y, z = world:position(id)
	self:unpost(world, beast)
	local post = { beast = beast, kind = kind, x = x, y = y, z = z, sc = {}, lent = lent }  -- sc: what holds it still (idle.lua's scene record)
	if spot then
		post.x, post.y, post.z, post.going = spot.x, spot.y, spot.z, self.env.now(world) + GOING_S
	end
	local mark = self:mark(world, post)
	if not mark then return false, say("no beast can stand there; try a few steps from it") end
	self.posts[beast] = post
	self.env.save()  -- its mark: left.lua
	self.idle:stop(world, account)
	self:end_order(world, id)
	calm(world, id)
	self.far[id] = nil
	home_at(world, id, post)
	emf.emit("server", "StartGuardingEvent", { guardingEntityId = id, guardedEntityId = mark })
	return true, kind
end

-- Follow: the beast leaves its post and comes to its owner again. false when it was on none.
function P:follow(world, owner, beast)
	if not self:unpost(world, beast) then return false end
	local id = beast.entity
	if id and ours(world, id) then
		self:end_order(world, id)
		calm(world, id)
		emf.emit("server", "StartGuardingEvent", { guardingEntityId = id, guardedEntityId = owner })
	end
	return true
end

-- Each check for a beast on a post: one on Guard goes at the nearest hostile creature within guard_m of its spot and
-- drops a chase that leads farther than twice that from it; one that is too far from its spot goes back, and one much
-- farther for 3 s is put back on it.
function P:hold(world, b, post, mark, now)
	local id = b.entity
	local bx, by, bz = world:position(id)
	if not bx then return end
	home_at(world, id, post)
	local d = math.sqrt((post.x - bx) ^ 2 + (post.y - by) ^ 2 + (post.z - bz) ^ 2)
	local guard_m = self.env.setting("guard_m") or 15
	local limit = post.kind == "guard" and guard_m * 2 + POST_SLACK_M or STAY_M
	if post.going then  -- on its way there: not put there by a teleport
		if d <= LIE_M or now >= post.going then post.going = nil else limit = LIE_M end
	end
	if post.kind == "stay" then
		local hurt = now - (self.hurt[id] or -math.huge) <= HURT_S
		if hurt or d > LIE_M or not species.stays(species.by_id(b.species)) then
			idle_mod.wake(world, id, post.sc)
		elseif post.sc.held then
			self.idle:renew(world, id, post.sc, now)
		else
			self.idle:lie(world, id, post.sc, now)  -- false while the game's time is not known yet: tried again
		end
	end
	local function back()
		self.recall[id] = now + RECALL_S
		self:end_order(world, id)
		calm(world, id)
		emf.emit("server", "StartGuardingEvent", { guardingEntityId = id, guardedEntityId = mark })
	end
	local target = self.orders[id]
	if target then
		local tx, ty, tz = world:position(target)
		if not tx or math.sqrt((post.x - tx) ^ 2 + (post.y - ty) ^ 2 + (post.z - tz) ^ 2) > guard_m * 2 then back() end
	elseif post.kind == "guard" and not species.is_carrier(b.species) and now >= (self.recall[id] or 0) then
		local foe = nearest_foe(world, post.x, post.y, post.z, guard_m, function(e) return self:spared(world, e, now) end,
			self.env.census and self.env.census:creatures(world, post.x, post.z, guard_m))
		if foe then
			self.hunts[id] = true
			self:send(world, id, foe, now)
		end
	end
	if d > limit and now >= (self.recall[id] or 0) then back() end
	if post.going or d <= limit + POST_FAR_M then
		self.far[id] = nil
		return
	end
	self.far[id] = self.far[id] or now
	if now - self.far[id] < 3 or now - (self.moved[id] or -math.huge) < 3 then return end
	self.moved[id] = now
	self.far[id] = nil
	if emf.teleport(world, id, post.x, post.y + 0.5, post.z, { ground = true }) then back() end
end

-- Brings a beast that strayed back behind its owner (beside.lua): beyond leash_m for 3 s, or beyond leash_far_m at
-- once. Through the game's own teleport (ground search); when that is refused, the beast is called again.
function P:leash(world, owner, b, now, account)
	local ox, oy, oz = world:position(owner)
	local bx, by, bz = world:position(b.entity)
	if not ox or not bx then return end
	local d = math.sqrt((ox - bx) ^ 2 + (oy - by) ^ 2 + (oz - bz) ^ 2)
	local s = self.env.setting
	-- beyond chase_m it drops its chase and runs back: it fights nothing for RECALL_S and guards its owner again
	if d > s("chase_m") and d <= s("leash_m") and now >= (self.recall[b.entity] or 0) then
		self.recall[b.entity] = now + RECALL_S
		self:end_order(world, b.entity)  -- an Attack order ends there too
		calm(world, b.entity)
		emf.emit("server", "StartGuardingEvent", { guardingEntityId = b.entity, guardedEntityId = owner })
	end
	if d <= s("leash_m") then
		self.far[b.entity] = nil
		return
	end
	self.far[b.entity] = self.far[b.entity] or now
	if d <= s("leash_far_m") and now - self.far[b.entity] < 3 then return end
	if now - (self.moved[b.entity] or -math.huge) < 3 then return end  -- a teleport takes a moment: no repeats
	self.moved[b.entity] = now
	self.far[b.entity] = nil
	local tx, ty, tz = self.beside:spot(world, owner, self:number(account, b))
	if emf.teleport(world, b.entity, tx, ty + 0.5, tz, { ground = true }) then
		-- it drops its chase and guards its owner again (seen: a wolf brought back from a far hare chase stood
		-- still); the recall window keeps it calm while it lands
		self.recall[b.entity] = now + RECALL_S
		self:end_order(world, b.entity)
		calm(world, b.entity)
		emf.emit("server", "StartGuardingEvent", { guardingEntityId = b.entity, guardedEntityId = owner })
	else
		health_mod.destroy(world, b.entity)
		self.ids[b.entity] = nil
		b.entity = nil
		self:spawn(world, owner, account, b)
	end
end

-- Another creature is on beast entity `id` now: its SpawnTime is not the one first read from ours.
function P:stranger(world, id)
	local t = self.stamp[id]
	if not t then return false end
	local s = world:get("SpawnTime", id)
	local now_t = s and s.spawnTime or 0
	return now_t > 0 and now_t ~= t
end

-- A beast out takes no fall damage while the setting fall_damage is off (a player's report: beasts died jumping after
-- their owner off a cliff). While the game counts a fall (DynamicFallDamage.wasFalling) its start height follows the
-- beast down each step, so the fall the game measures when it lands is one step's. Never up: a jump keeps its start.
-- (A component of another size, after a game update, is no error that pauses the mod: falls then hurt as the game's.)
local function soften_fall(world, id)
	local ok, f = pcall(function() return world:get("DynamicFallDamage", id) end)
	if not (ok and f and f.wasFalling) then return end
	local _, y = world:position(id)
	if y and y < f.fallStartAltitude then f.fallStartAltitude = y end
end

-- Why `account`'s beasts stepped aside, for the log.
local function aside_text(self, account, owner, why)
	if why == "build" then return "they build" end
	if why == "near" then
		local p, d = self.aside:near_by(account)
		return string.format("player %s builds near (%.0f m)", tostring(p), d or 0)
	end
	if why == "air" then
		return string.format("they are in the air (movement state %s)", tostring((self.aside:movement(owner))))
	end
	if why == "command" then return "the aside command" end
	return tostring(why)
end

-- account text -> player entity, for every player in the world (the census's when there is one: census.lua)
local function players(world, census)
	if census then return census:players(world) end
	local out = {}
	for _, id in ipairs(world:entities()) do
		if world:get("PlayerState", id) then
			local account = world:account(id)
			if account then out[account] = id end
		end
	end
	return out
end

-- The entity of the player with `account` in the world, or nil.
function P:owner(world, account)
	if self.env.census then return self.env.census:player(world, account) end
	return players(world)[account]
end

-- The creatures the beasts had when the save was written: a reload of the script (its files changed, or it paused on an
-- error) leaves them in the world, and the beasts come back on new ones. One is taken out only while its id still names
-- the creature with the saved SpawnTime, on the players' side. Once after a load.
function P:clear_left(world)
	if self.cleared then return end
	self.cleared = true
	local gone = {}
	local beasts = self.env.beasts()
	for _, account in ipairs(beasts:accounts()) do
		for _, b in ipairs(beasts:list(account)) do
			local left = b.left
			b.left = nil
			local s = left and not self.ids[left.id] and ours(world, left.id) and world:get("SpawnTime", left.id)
			if s and s.spawnTime == left.stamp then
				health_mod.destroy(world, left.id)
				gone[left.id] = true
			end
		end
	end
	self:let_go(world, gone)
end

-- A monster held on one of `gone` (entity id -> true; threat.lua) before a reload picks for itself again.
function P:let_go(world, gone)
	if next(gone) == nil then return end
	for _, id in ipairs(world:entities()) do
		local a = world:get("DynamicAggro", id)
		local t = a and not a.allowTargetSwitches and world:get("SelectedTargets", id)
		if t and t.targets and gone[t.targets[1].targetEntityId] then a.allowTargetSwitches = true end
	end
end

function P:step(world)
	self:clear_left(world)
	local now = self.env.now(world)
	local dt = self.last and math.max(0, now - self.last) or 0
	self.last = now
	local beasts = self.env.beasts()
	local any_rest = false
	local comes_back = self.env.setting("back_after_rest") == true
	for _, account in ipairs(beasts:accounts()) do
		for _, b in ipairs(beasts:list(account)) do
			if b.rest > 0 then
				if b.out and not b.entity and not comes_back then  -- the setting went off: it stays home
					b.out = false
					self.back[b] = nil
					self.env.save()
					local owner = self.present and self.present[account]
					if owner then self.env.tell(world, owner, words.of(owner, account)("{name} stays home after its rest: call it again then.", { name = b.name })) end
				elseif b.out and not b.entity then
					self.back[b] = true  -- it comes back after its rest (also a save's beast after a reload)
				end
				b.rest = math.max(0, b.rest - dt)
				any_rest = true
				if b.rest == 0 then self.env.save() end
			end
		end
	end
	if any_rest and now >= self.next_save then
		self.next_save = now + 10
		self.env.save()  -- the rest left survives a reload
	end
	if self.restrength then
		self.restrength = nil
		for id, e in pairs(self.ids) do
			if ours(world, id) then self:strengthen(world, id, e.beast) end
		end
	end
	for id, g in pairs(self.gone) do
		if now >= g.until_s then self.gone[id] = nil end
	end
	for id, due in pairs(self.bodies) do
		if due == true then
			self.bodies[id] = now + 1
		elseif now >= due then
			self.bodies[id] = nil
			local cur = emf.health(world, id)
			-- no loot from our own beasts; only while it is still a body (the game may have given the id away)
			if world:position(id) and (not cur or cur <= 0) then health_mod.destroy(world, id) end
		end
	end
	-- ten times a second each, every step while there is something to clear (pace.lua): passive beasts (unless Attack sent
	-- them), beasts on assist nothing was hit for (one bitten defends itself) and beasts coming back from a chase fight
	-- nothing; the others nothing the game keeps pacified, but for the creature an order sent them at
	local spared = function(e) return self:spared(world, e, now) end
	local turn = now >= self.next_look or self.next_look - now > pace_mod.EVERY_S
	if turn then
		self.next_look = now + pace_mod.EVERY_S
		perf.run("pack: quiet", self.quiet.step, self.quiet, world, self.present or {})
	end
	local falls_hurt = self.env.setting("fall_damage") == true
	for id, e in pairs(self.ids) do
		if not falls_hurt then soften_fall(world, id) end
		if not self.pace:due(id, now) then goto next_beast end
		local post = e.beast ~= nil and self.posts[e.beast] or nil
		-- one on Guard fights whatever its owner's mode; one told to Stay only what hit it lately
		local mode = self.env.mode and self.env.mode(e.account, e.beast)
		local quiet = self.quiet:is(e.account)  -- its owner sneaks
		if quiet and self.hunts[id] and not post then self:end_order(world, id) end
		local passive = (mode == "passive" or (quiet or mode == "assist") and now - (self.hurt[id] or -math.huge) > HURT_S)
			and now >= (self.sent[id] or 0) and not (post and post.kind == "guard")
		local stays = post ~= nil and post.kind == "stay" and now - (self.hurt[id] or -math.huge) > HURT_S
		local carrier = e.beast ~= nil and species.is_carrier(e.beast.species)  -- a pack beast never fights: always calm
		local off = passive or stays or carrier or self:ridden(id) or now < (self.recall[id] or 0)
		local target = self.orders[id]  -- on our side now (being tamed), or dead: not until the next check
		if target and world:position(target) and not M.fightable(world, target) then self:end_order(world, id) end
		if off then
			if calm(world, id) then self.pace:busy(id, now) end
		elseif calm(world, id, "pacified", self.orders[id], spared) then
			self.pace:busy(id, now)
		end
		if not off then self:press(world, id, now) end
		local owner, d = self:behind(world, id, e)
		self:end_stroll(world, id, owner, d, now)
		if self:catch_up(world, id, owner, d) or self.speeds[id] then self:set_speed(world, id, e.beast) end
		::next_beast::
	end
	-- ids that left (sent home, fallen, aside, not ours): the game's speeds, damage and minimum health back
	for id in pairs(self.base) do
		if not self.ids[id] then self:give_back_damage(world, id) end
	end
	for id in pairs(self.speeds) do
		if not self.ids[id] then self:give_back_speed(world, id) end
	end
	for id, s in pairs(self.strolls) do
		if not self.ids[id] then
			if s.roam then give_back_stroll(world:get("DynamicEnemy01BehaviorState", id), s) end
			self.strolls[id] = nil
		end
	end
	perf.run("pack: fight", self.fight.step, self.fight, world, self.ids)
	perf.run("pack: abilities", self.abilities.step, self.abilities, world, self.ids)
	perf.run("pack: tactics", self.tactics.step, self.tactics, world)
	perf.run("pack: threat", self.threat.step, self.threat, world)
	perf.run("pack: idle", self.idle.step, self.idle, world, self.present or {})
	if turn then
		if perf.run("pack: aside watch", self.aside.watch, self.aside, world, now) then self.next_check = now end  -- someone started building: step aside now
		for _, pl in ipairs(self.aside:present()) do  -- the ground they walk over: where their beasts come to them
			local x, y, z = world:position(pl)
			local _, off = self.aside:movement(pl)
			self.beside:note(pl, x, y, z, not off)
		end
		perf.run("pack: out of the way", self.sidestep.step, self.sidestep, world, self.present or {}, self.ids)
	end
	if now < self.next_check then return end
	self.next_check = now + 1
	-- hits on foes that did not die within KILL_HIT_S count for nothing any more
	for target, hitters in pairs(self.hits) do
		for entity, at in pairs(hitters) do
			if now - at > KILL_HIT_S then hitters[entity] = nil end
		end
		if next(hitters) == nil then self.hits[target], self.bosses[target] = nil, nil end
	end
	for id, until_s in pairs(self.provoked) do
		if now >= until_s then self.provoked[id] = nil end
	end
	self:tidy(now)
	self.pace:keep(self.ids)
	local present = perf.run("pack: players", players, world, self.env.census)
	self.present = present
	perf.run("pack: threat scan", self.threat.scan, self.threat, world, present)
	self.aside:set_players(present)
	local here = {}
	for _, pl in pairs(present) do here[pl] = true end
	self.beside:keep(here)
	for _, e in ipairs(self.fallen) do
		local owner = present[e.account]
		if owner then
			self.env.tell(world, owner, fell_text(words.of(owner, e.account), e.beast, self.back[e.beast]))
		end
	end
	self.fallen = {}
	if #beasts.falls > 0 then
		beasts.falls = {}
		self.env.save()
	end
	for _, account in ipairs(beasts:accounts()) do
		if present[account] then self:fit_slots(world, account, present[account]) end
	end
	self.limits:step(world, present)
	for _, account in ipairs(beasts:accounts()) do
		local owner = present[account]
		local say = words.of(owner, account)
		if self:out_count(account) == 0 then self.aside:release(account) end  -- none left to step aside
		local away, why = false, nil
		if owner then away, why = self.aside:check(world, account, owner, now, self:spots(account)) end
		local stepped = false
		for _, b in ipairs(beasts:list(account)) do
			local post = self.posts[b]
			if post and not owner then
				self:unpost(world, b)  -- its owner left the world: it comes back beside them
				post = nil
			elseif post and b.out then
				local ox, oy, oz = world:position(owner)
				local far_m = self.env.setting("post_far_m") or 100
				if post.lent then  -- it waits for a friend, wherever its owner is
					local friend = present[post.lent]
					if friend then ox, oy, oz = world:position(friend) end
					if not friend or ox and math.sqrt((ox - post.x) ^ 2 + (oy - post.y) ^ 2 + (oz - post.z) ^ 2) > far_m then
						self:follow(world, owner, b)
						self.env.tell(world, owner, say("{name} comes back to you.", { name = b.name }))
						post = nil
					end
				elseif ox and math.sqrt((ox - post.x) ^ 2 + (oy - post.y) ^ 2 + (oz - post.z) ^ 2) > far_m then
					self:dismiss(world, account, b)
					self.env.tell(world, owner, say("{name} goes home: you left it more than {n} m behind.", { name = b.name, n = far_m }), true)
					post = nil
				end
			end
			local stranger = b.out and b.entity and self:stranger(world, b.entity)
			local cur = not stranger and b.out and b.entity and world:position(b.entity) and emf.health(world, b.entity)
			local f = cur and cur <= 0 and self.ids[b.entity] and world:get("Faction", b.entity)
			if cur and cur > 0 and self.ids[b.entity] then self.ids[b.entity].alive = true end
			-- a creature just spawned has no health for a moment: it did not fall
			local fresh = f and f.faction == PLAYER_ALLY and not self.ids[b.entity].alive
				and now - (self.called[b.entity] or -math.huge) < FRESH_S
			local fell = not fresh and f and f.faction == PLAYER_ALLY
			if fell then
				-- dead, the game's EntityDiedEvent not here yet (it comes a step or two after; seen live): it fell. Its
				-- owner hears it at the next check, before it can come back
				self:on_died(b.entity, world)
			elseif fresh then  -- luacheck: ignore (looked at again in a second)
			elseif b.out and b.entity then
				if stranger or not ours(world, b.entity) then
					-- gone, or the id names another entity now: never touched again. One whose creature the game removed (left
					-- far behind and unloaded: a long glide, a fast travel, another mod's move; or a death that took the body at
					-- once, its death event still to come) stays out and comes back beside its owner; one whose id names
					-- another creature now went home
					local lost = stranger or not world:position(b.entity)
					local taken = not lost  -- there, and not on the players' side any more
					if lost and post then
						-- on a post, and the game took its creature out of the world (its owner too far for the game to keep
						-- it): it goes home rather than being put back where the game will not keep it
						self:unpost(world, b)
						post = nil
						lost = false
						if owner then self.env.tell(world, owner, say("{name} goes home: it could not stay at its spot. Call it again.", { name = b.name })) end
					end
					if lost and not stranger then
						self.gone[b.entity] = { account = account, beast = b, until_s = now + GONE_S }
					end
					-- removed again and again right after its spawn: it stays home (never an endless respawn)
					local young = lost and now - (self.called[b.entity] or -math.huge) < LOST_YOUNG_S
					self.losses[b] = young and (self.losses[b] or 0) + 1 or nil
					if (self.losses[b] or 0) >= LOST_TRIES then
						self.losses[b] = nil
						lost = false
						if owner then
							self.env.tell(world, owner, say("{name} stays home: it cannot stay with you here. Call it again "
								.. "somewhere else.", { name = b.name }))
						end
					end
					self.walked[b.entity] = nil
					self.ids[b.entity] = nil
					self.stamp[b.entity] = nil
					b.entity = nil
					if not lost then
						if taken and owner then self.env.tell(world, owner, taken_text(say, b)) end
						self:unpost(world, b)
						b.out = false
						self.env.save()
					end
				elseif not owner or (away and not holds_post(post, why) and not self:ridden(b.entity)) then  -- one on a post waits there while they fly
					if self.env.bag then self.env.bag:gone(world, b.entity) end  -- a pack beast's bag is kept
					health_mod.destroy(world, b.entity)  -- the owner left, or it steps aside: back when that ends (still out)
					self.ids[b.entity] = nil
					b.entity = nil
					stepped = stepped or away
				else
					self:stamped(world, b)
					local ai = world:get("DynamicEnemy01BehaviorState", b.entity)
					local guard = ai and ai.guardEntityId or 0
					-- another mod walks it somewhere (EMF move orders, Lua 1.33): it guards the move's waypoint meanwhile; it is
					-- not taken for another creature, not leashed and not sent back (EMF gives it back to its owner after)
					local ridden = self:ridden(b.entity)
					local moving = ridden or emf.enemy_moving ~= nil and emf.enemy_moving(world, b.entity) ~= nil
					local want = owner  -- what it guards: its owner, or its post's mark
					if post then
						want = self:mark(world, post)
						if not want then
							self:unpost(world, b)
							post, want = nil, owner
							self.env.tell(world, owner, say("{name} follows you again: it cannot stay at that spot.", { name = b.name }))
						end
					end
					if moving then guard = want end
					self.walked[b.entity] = moving or nil
					if guard ~= 0 and guard ~= want and guard ~= owner then
						-- it guards someone else: after STRAY_CHECKS in a row, the id names another entity now
						self.strays[b.entity] = (self.strays[b.entity] or 0) + 1
					else
						self.strays[b.entity] = nil
					end
					if (self.strays[b.entity] or 0) >= STRAY_CHECKS then
						self.strays[b.entity] = nil
						self.ids[b.entity] = nil  -- never touched again
						b.entity = nil
						self:unpost(world, b)
						b.out = false
						self.env.save()
						self.env.tell(world, owner, taken_text(say, b))
					else
						if not moving and post then
							self:hold(world, b, post, want, now)
						elseif not moving then
							self:leash(world, owner, b, now, account)
						end
						if b.entity then self:keep_order(world, b.entity, now) end
						if b.entity then self:follow_situation(world, b.entity, b) end
						-- its level follows its owner's (a level up while it is out); the leash may have let it go
						local lvl, mine = b.entity and world:get("Level", b.entity), level_of(world, owner)
						if lvl and mine and lvl.dataStorage[1] ~= mine then
							lvl.dataStorage[1] = mine
							local scaling = world:get("DynamicEnemyScaling", b.entity)
							if scaling then scaling.nextUpdateTime = 0 end
						end
						if b.entity then
							self:keep_damage(world, b.entity, b)
							-- between fights it heals
							local cur, max = emf.health(world, b.entity)
							if cur and max and cur > 0 and cur < max and now - (self.fought[b.entity] or now) >= HEAL_AFTER_S then
								emf.attribute_add(world, b.entity, "health", math.min(math.ceil(max * HEAL_SHARE), max - cur))
							end
						end
						if b.entity and guard ~= want then
							emf.emit("server", "StartGuardingEvent", { guardingEntityId = b.entity, guardedEntityId = want })
						end
						if b.entity then self:dress(world, owner, account, b, now) end
					end
				end
			elseif b.out and owner and b.rest == 0 and not (away and not holds_post(post, why)) then
				-- after a reload, its owner came back, it stepped aside, or it rested after a fall
				local id, why, refused = self:spawn(world, owner, account, b)
				local sp = species.by_id(b.species)
				if id then
					self.refused[b] = nil
					if self.back[b] then
						self.back[b] = nil
						self.env.tell(world, owner, say("{name} is back.", { name = b.name }))
					end
				elseif not sp or (sp.pack and refused) then
					-- refused REFUSALS checks in a row: this game has no such beast (its pack is not installed), so it
					-- waits at home instead of being tried every second; an unknown species at once
					self.refused[b] = (self.refused[b] or 0) + 1
					if not sp or self.refused[b] >= REFUSALS then
						self.refused[b] = nil
						b.out = false
						self.back[b] = nil
						self.env.save()
						self.env.tell(world, owner, say("{name} stays home: {why}.", { name = b.name, why = why }))
					end
				elseif refused then  -- a beast of the game's own: tried again every second, said once
					self.refused[b] = (self.refused[b] or 0) + 1
					if self.refused[b] == REFUSALS then
						self.env.tell(world, owner, say("{name} cannot come to you here. It keeps trying while you walk on.", { name = b.name }))
					end
				end
			end
		end
		if owner and not away and not self.quiet:is(account) and now >= (self.heel[account] or 0) and self:any_in(account, "aggressive") and #self:spots(account) > 0 then
			self:hunt(world, account, owner)
		end
		-- the server's log says each time why they went and how long they stayed away
		if stepped and not self.stepped[account] then
			self.stepped[account] = { at = now, why = why }
			emf.log(string.format("beasts of player %s step aside: %s", tostring(owner), aside_text(self, account, owner, why)))
		elseif owner and not away and self.stepped[account] then
			local s = self.stepped[account]
			self.stepped[account] = nil
			emf.log(string.format("beasts of player %s come back after %.0f s aside (%s)", tostring(owner), now - s.at,
				tostring(s.why)))
		end
		if stepped and why == "build" and self.aside:first(account, why) then
			self.env.tell(world, owner, say("Your beasts step aside while you build, so they are not in the way. "
				.. "They come back a few seconds after you stop."))
		elseif stepped and why == "near" and self.aside:first(account, why) then
			self.env.tell(world, owner, say("Your beasts step aside while a player builds near them. "
				.. "They come back a few seconds after that."))
		elseif stepped and why == "air" and self.aside:first(account, why) then
			self.env.tell(world, owner, say("Your beasts step aside while you are in the air. "
				.. "They come back beside you once you land."))
		end
	end
end

return M
