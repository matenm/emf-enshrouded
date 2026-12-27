-- Taming: by defeat (a beast at or under tame_health_pct, a tame_channel_s channel while you stay within
-- tame_range_m) or by bait (feed_count baits within feed_window_s, one taken from you each time).
-- M.new(env) where env has: setting(key), now(world), tell(world, player, text), on_tamed(world, player, id, species),
-- and optionally creatures(world, x, z, range) (census.lua's: the creatures a target is looked for among; without it every entity),
-- window(world, player) (how many times as long their feeding window is), let_go(world, id) (first_tame.lua's hold ends) and
-- held(id) (first_tame.lua holds it: it cannot fall anyway).
-- tamings() are the animals held now, for a reload of the script (left.lua); kept() is called when they change.
-- One channel per player: a new tame or feed ends the one before (its calmed beast turns wild again).
-- The beast is held for the channel (a beaten beast that flees can run out of range though calmed): its Movement
-- multiplier at 0, given back when the channel ends any way, and a teleport back to where it was held when it still
-- gets more than HOLD_M away from there (a player who walks away does not drag it along: the channel breaks).
local aim = require("aim")
local added = require("added")
local species = require("species")
local food_word = require("care").food_word  -- a bait as players know it
local words = require("words")

local M = {}
local T = {}
T.__index = T

local PLAYER_ALLY = 11
local HOLD_M = 5        -- a beast being tamed this far from where it was held is put back there
local HOLD_EVERY_S = 1  -- at most one such teleport a second
-- A beast just tamed cannot fall for this long: a swing it began as a wild beast can land on itself once it is an ally
-- (seen in game: a tamed minotaur's three-punch combo killed it just after the channel, 2 of 3 tames)
local GUARD_S = 5
-- Nor can one for its whole channel, nor one just fed for this long: a bite it had begun goes on and can land on itself
-- (seen in game: a boar under a quarter of its health died of its own bite as its taming began, 2 of 4)
local FED_GUARD_S = 2

function M.new(env)
	return setmetatable({ env = env, channels = {}, dead = {}, guarded = {} }, T)
end

-- A new world (or a reload): channels on entity ids from before mean nothing now (and are never touched again).
function T:reset()
	self.channels = {}
	self.dead = {}
	self.guarded = {}
end

local function alive(world, id)
	local cur = emf.health(world, id)
	return cur ~= nil and cur > 0
end

-- Asked first for a creature's species (main.lua: replace.lua's animals): a species entry, false (one of its animals
-- that is no beast), or nil (not one it knows).
M.known = nil

-- The species of a living, wild (not Faction 11) creature that is not a player, or nil: M.known's answer, else by the
-- animation graph its template runs, its faction and its scale (species.lua).
function M.species_of(world, id)
	if world:get("PlayerState", id) then return nil end
	local f = world:get("Faction", id)
	if not f or f.faction == PLAYER_ALLY then return nil end
	if not alive(world, id) then return nil end
	if M.known then
		local k = M.known(world, id)
		if k ~= nil then return k or nil end
	end
	local g = world:template("AnimationGraphResourceComponent2", id)
	if not g then return nil end
	local sc = world:get("ScaleComponent", id)
	return species.of(g.animationGraph, f.faction, sc and sc.uniformScale or nil, sc ~= nil)
end

-- The item a beast is fed: its setting (bait_<id>), or for a beast from species_extra.lua, its entry's bait; nil when
-- it takes none.
local function bait_of(self, sp)
	return self.env.setting("bait_" .. sp.id) or sp.bait or (sp.bait_like and self.env.setting("bait_" .. sp.bait_like))
end

-- The item species `sp` is fed, or nil (the inspect card).
function T:bait(sp)
	return bait_of(self, sp)
end

-- How many baits tame a beast of `sp`: a legend takes twice as many.
function T:feeds(sp)
	return self.env.setting("feed_count") * (sp.legend and 2 or 1)
end

-- The kinds a player can tame, for a message: "wolf, boar, ..., or snake" (the game's and the packs' own, not the rare
-- ones or the wilds pack's, which are told apart only when met).
local function kinds_text(say)
	local names = {}
	for _, sp in ipairs(species.list) do
		if not sp.rare_of and not sp.wilds and not sp.carrier then names[#names + 1] = species.word(sp, say) end
	end
	if #names < 2 then return names[1] or "" end
	return say("{names} or {last}", { names = table.concat(names, ", ", 1, #names - 1), last = names[#names] })
end

-- The tameable beast the player looks at; with none under the crosshair, the nearest one within range (in a fight
-- the beast is often at the player's side, under or beside the camera). `weak_first`: a beast beaten down to the
-- taming threshold goes before a nearer healthy one; a small critter (species `small`: the rat, which is everywhere)
-- goes after any other kind.
function T:target(world, player, weak_first)
	local range = self.env.setting("tame_range_m")
	local x, _, z = world:position(player)
	local ids = self.env.creatures and self.env.creatures(world, x, z, x and range)
	local id = aim.pick(world, player, range, function(e) return M.species_of(world, e) ~= nil end, nil, ids)
	if id then return id end
	local px, py, pz = world:position(player)
	if not px then return nil end
	local pct = self.env.setting("tame_health_pct")
	local best, best_d, best_weak, best_small
	for _, e in ipairs(ids or world:entities()) do
		if e ~= player then
			local x, y, z = world:position(e)
			if x then
				local d = math.sqrt((x - px) ^ 2 + (y - py) ^ 2 + (z - pz) ^ 2)
				local sp = d <= range and M.species_of(world, e)
				if sp then
					local weak = false
					if weak_first then
						local cur, max = emf.health(world, e)
						weak = max ~= nil and max > 0 and cur * 100 <= max * pct
					end
					local small = sp.small == true
					local better
					if not best then better = true
					elseif weak ~= best_weak then better = weak
					elseif small ~= best_small then better = not small
					else better = d < best_d end
					if better then
						best, best_d, best_weak, best_small = e, d, weak, small
					end
				end
			end
		end
	end
	return best
end

local function distance(world, a, b)
	local ax, ay, az = world:position(a)
	local bx, by, bz = world:position(b)
	if not ax or not bx then return math.huge end
	return math.sqrt((ax - bx) ^ 2 + (ay - by) ^ 2 + (az - bz) ^ 2)
end

-- Movement's multiplier (storage [2]) of the channel's beast at 0; what that took off it is in ch.held (added.lua), so a
-- slow or a path that begins or ends meanwhile is as the game has it afterwards.
local function still(self, world, ch)
	local m = world:get("Movement", ch.id)
	if not (m and m.dataStorage) then return end
	ch.held = ch.held or {}
	added.put(ch.held, m.dataStorage, 2, 0, added.game(ch.held, m.dataStorage[2]))
	if not ch.kept or math.abs(ch.kept - ch.held.added) > 1e-3 then
		ch.kept = ch.held.added
		if self.env.kept then self.env.kept() end
	end
end

-- The animals held now, and those just tamed whose health is still guarded: {id, faction (its own, while it is on the
-- players' side), amount (added to its movement), stamp (its SpawnTime), floor and old (the minimum health we wrote and
-- the game's, while it is guarded)}.
function T:tamings()
	local out = {}
	for _, ch in pairs(self.channels) do
		if ch.held and ch.stamp then
			local g = self.guarded[ch.id] or {}
			out[#out + 1] = { id = ch.id, faction = ch.wild_faction, amount = ch.held.added or 0, stamp = ch.stamp,
				floor = g.floor, old = g.old }
		end
	end
	for id, g in pairs(self.guarded) do
		if g.stamp and not self:has(id) then
			out[#out + 1] = { id = id, amount = 0, stamp = g.stamp, floor = g.floor, old = g.old }
		end
	end
	return out
end

local function stamp_of(world, id)
	local s = world:get("SpawnTime", id)
	return s and s.spawnTime > 0 and s.spawnTime or nil
end

-- The beast's health cannot go under `floor` for `secs` from now: the game's Health storage [2], its minimum. `fed`: it
-- may go on fighting players.
local function protect(self, world, id, floor, secs, fed)
	local h = world:get("Health", id)
	if not (floor and h and h.dataStorage) then return end
	local g = self.guarded[id]
	floor = math.floor(floor)
	self.guarded[id] = { floor = floor, old = g and g.old or h.dataStorage[2], until_s = self.env.now(world) + secs,
		stamp = stamp_of(world, id), fed = fed }
	h.dataStorage[2] = floor
end

-- The game's own minimum health back (only while ours is still there).
local function unguard(self, world, id)
	local g = self.guarded[id]
	self.guarded[id] = nil
	local h = g and world:position(id) and world:get("Health", id)
	if h and h.dataStorage and h.dataStorage[2] == g.floor then h.dataStorage[2] = g.old end
end

-- Holds the channel's beast still, its place in ch.spot.
local function hold(self, world, ch)
	local x, y, z = world:position(ch.id)
	if x then ch.spot = { x, y, z } end
	ch.stamp = stamp_of(world, ch.id)
	still(self, world, ch)
end

-- Gives the beast its movement back (once; only while it is still there).
local function release(self, world, ch)
	if ch.held == nil then return end
	local m = world:position(ch.id) and world:get("Movement", ch.id)
	if m and m.dataStorage then added.off(ch.held, m.dataStorage, 2) end
	ch.held = nil
	if self.env.kept then self.env.kept() end
end

-- The player whose channel has the beast `id`, if any (one channel per beast: a second one would fight the first's
-- hold and could leave the beast held for good).
local function holder(self, id)
	for p, ch in pairs(self.channels) do
		if ch.id == id then return p end
	end
	return nil
end

-- Whether a taming channel has the beast `id`.
function T:has(id) return holder(self, id) ~= nil end

function T:succeed(world, player, ch)
	self.channels[player] = nil
	release(self, world, ch)
	if self.env.let_go then self.env.let_go(world, ch.id) end  -- before its minimum health is guarded below
	local f = world:get("Faction", ch.id)
	if not f then return end
	f.faction = PLAYER_ALLY
	-- it stops fighting: the game keeps an aggro entry when its owner turns friendly (seen: a tamed wolf went on
	-- biting the player), so its aggro and chosen targets are cleared, and kept clear while it is guarded below
	if self.env.calm then self.env.calm(world, ch.id) end
	-- debuffs on it end (seen: the player's bleed went on and killed the tamed wolf once its guard was over)
	if emf.buffs and emf.remove_buff then
		for _, b in ipairs(emf.buffs(world, ch.id) or {}) do
			if b.slot == "debuff" and not b.cleansed then emf.remove_buff(world, ch.id, b.type) end
		end
	end
	emf.emit("server", "StartGuardingEvent", { guardingEntityId = ch.id, guardedEntityId = player })
	local cur, max = emf.health(world, ch.id)
	if cur and max and cur < max / 2 then emf.attribute_add(world, ch.id, "health", math.floor(max / 2 - cur)) end
	if cur and max then protect(self, world, ch.id, math.max(cur, math.floor(max / 2)), GUARD_S) end
	self.env.on_tamed(world, player, ch.id, ch.sp)
end

-- Keeps each guarded beast's minimum health (the game may write it back) until its time is up, then gives the old
-- minimum back.
local function guard(self, world, now)
	for id, g in pairs(self.guarded) do
		local h = world:position(id) and world:get("Health", id)
		if not h or not h.dataStorage then
			self.guarded[id] = nil
		elseif now >= g.until_s then
			h.dataStorage[2] = g.old
			self.guarded[id] = nil
		else
			if h.dataStorage[2] ~= g.floor then h.dataStorage[2] = g.floor end
			if self.env.calm and not g.fed then self.env.calm(world, id, true) end  -- no fight against its new side while guarded
		end
	end
end

-- Ends the player's channel, if any: a calmed beast (or its body) turns wild again.
function T:drop(world, player)
	local ch = self.channels[player]
	self.channels[player] = nil
	if ch then
		unguard(self, world, ch.id)
		release(self, world, ch)
	end
	if ch and ch.wild_faction and world:position(ch.id) then
		local f = world:get("Faction", ch.id)
		if f then f.faction = ch.wild_faction end
	end
end

function T:stop(world, player, text)
	self:drop(world, player)
	self.env.tell(world, player, text)
end

-- beastmaster.tame: start the channel on the beast in front of the player. Returns the reply text.
function T:tame(world, player)
	local id, say = self:target(world, player, true), words.of(player, world:account(player))
	if not id then
		return say("There is no beast to tame near you ({kinds}, within {n} m).",
			{ kinds = kinds_text(say), n = self.env.setting("tame_range_m") })
	end
	local sp = M.species_of(world, id)
	local other = holder(self, id)
	if other and other ~= player then return say("Someone else is taming {beast}.", { beast = species.the(sp, say) }) end
	if sp.legend then
		return say("{beast} is a legend: only food wins it over. Choose Feed with {item} in your bag ({n} times).",
			{ beast = species.name(sp, say), item = food_word(bait_of(self, sp), say), n = self:feeds(sp) })
	end
	local cur, max = emf.health(world, id)
	local pct = self.env.setting("tame_health_pct")
	if not max or max <= 0 or cur * 100 > max * pct then
		local bait = bait_of(self, sp)
		local t = { beast = species.The(sp, say), n = pct, item = bait and food_word(bait, say) }
		if not bait then return say("{beast} is too strong: beat it below {n} % health.", t) end
		return say("{beast} is too strong: beat it below {n} % health, or feed it: choose Feed with {item} in your bag.", t)
	end
	local secs = self.env.setting("tame_channel_s")
	local ch = { id = id, sp = sp, mode = "defeat", ends = self.env.now(world) + secs }
	-- the beast calms down for the channel: an ally that comes to the player, so it stops fleeing and the player's
	-- beasts leave it alone (seen in game: a called bear killed the wolf being tamed); it turns wild again on a break
	self:drop(world, player)  -- one channel at a time
	local f = world:get("Faction", id)
	if f then
		ch.wild_faction = f.faction
		f.faction = PLAYER_ALLY
		if self.env.calm then self.env.calm(world, id) end  -- it stops biting the player for the channel
		emf.emit("server", "StartGuardingEvent", { guardingEntityId = id, guardedEntityId = player })
	end
	self.channels[player] = ch
	if not (self.env.held and self.env.held(id)) then protect(self, world, id, cur, secs + GUARD_S) end
	hold(self, world, ch)
	return say("Taming {beast}... stay within {m} m for {n} s.",
		{ beast = species.the(sp, say), m = self.env.setting("tame_range_m"), n = secs })
end

-- beastmaster.feed: one bait into the beast in front of the player. Returns the reply text.
function T:feed(world, player)
	local id, say = self:target(world, player, false), words.of(player, world:account(player))
	if not id then return say("There is no beast to feed near you: look at one and go closer.") end
	local sp = M.species_of(world, id)
	local other = holder(self, id)
	if other and other ~= player then return say("Someone else is taming {beast}.", { beast = species.the(sp, say) }) end
	local bait = bait_of(self, sp)
	if not bait then
		return say("{beast} takes no bait: beat it below {n} % health to tame it.",
			{ beast = species.The(sp, say), n = self.env.setting("tame_health_pct") })
	end
	local now = self.env.now(world)
	local ch = self.channels[player]
	local fresh = not ch or ch.mode ~= "bait" or ch.id ~= id
	if fresh then
		self:drop(world, player)  -- one channel at a time
		ch = { id = id, sp = sp, mode = "bait", feeds = 0, first = now }
		self.channels[player] = ch
		if not (self.env.held and self.env.held(id)) then protect(self, world, id, emf.health(world, id), FED_GUARD_S, true) end
		hold(self, world, ch)
	end
	local need = self:feeds(sp)
	-- emf.take raises an error for an item name the game does not know (a typo in the setting, a game update): that
	-- must not stop the mod
	local called, ok = pcall(emf.take, world, player, bait, 1, function(w, taken)
		if self.channels[player] ~= ch then return end  -- broken off meanwhile
		if (taken or 0) < 1 then
			self:stop(w, player, say("You have no {item} to feed {beast}.", { item = food_word(bait, say), beast = species.the(sp, say) }))
			return
		end
		ch.feeds = ch.feeds + 1
		if ch.feeds >= need then
			self:succeed(w, player, ch)
		else
			self.env.tell(w, player, say("{beast} eats ({n}/{m}).", { beast = species.The(sp, say), n = ch.feeds, m = need }))
		end
	end)
	if not called then
		if fresh then self:drop(world, player) end  -- lets the beast go (its hold) too
		if self.env.setting("bait_" .. sp.id) == nil and not sp.bait_like then
			return say("The game has no item named {item}: check its bait in species_extra.lua.", { item = tostring(bait) })
		end
		return say("The game has no item named {item}: check the setting {setting}.",
			{ item = tostring(bait), setting = "bait_" .. (sp.bait_like or sp.id) })
	end
	if not ok then return say("Feeding did not work just now: try again.") end
	return say("You offer {beast} some {item}.", { beast = species.the(sp, say), item = food_word(bait, say) })
end

function T:on_died(id)
	self.dead[id] = true
end

-- Every server step: channels end, break, or time out. Out of range counts after FAR_GRACE_S in a row: a calmed beast
-- that was fleeing needs a moment to turn and come to the player (seen in game: 9 m a second after the order).
local FAR_GRACE_S = 2
function T:step(world)
	local now = self.env.now(world)
	guard(self, world, now)
	for player, ch in pairs(self.channels) do
		local bx, by, bz = world:position(ch.id)
		if bx and ch.held then still(self, world, ch) end
		local spot = ch.spot
		if spot and bx and math.sqrt((bx - spot[1]) ^ 2 + (by - spot[2]) ^ 2 + (bz - spot[3]) ^ 2) > HOLD_M
			and emf.teleport and alive(world, ch.id) and not self.dead[ch.id]
			and now - (ch.moved or -math.huge) >= HOLD_EVERY_S then
			ch.moved = now  -- also when the game refuses: no retry every step
			emf.teleport(world, ch.id, spot[1], spot[2] + 0.5, spot[3], { ground = true })
		end
		local far = distance(world, player, ch.id) > self.env.setting("tame_range_m")
		if far then ch.far_since = ch.far_since or now else ch.far_since = nil end
		if self.dead[ch.id] or not alive(world, ch.id) then
			local say = words.of(player, world:account(player))
			self:stop(world, player, say("{beast} died: taming stopped.", { beast = species.The(ch.sp, say) }))
		elseif far and now - ch.far_since >= FAR_GRACE_S then
			local say = words.of(player, world:account(player))
			self:stop(world, player, say("You went too far from {beast}: taming stopped.", { beast = species.the(ch.sp, say) }))
		elseif far then
			-- waits: it may still come back
		elseif ch.mode == "defeat" and now >= ch.ends then
			self:succeed(world, player, ch)
		elseif ch.mode == "bait" and now - ch.first > self.env.setting("feed_window_s") * (ch.sp.legend and 2 or 1)
			* (self.env.window and self.env.window(world, player) or 1) then
			local say = words.of(player, world:account(player))
			self:stop(world, player, say("{beast} lost interest: feed it faster.", { beast = species.The(ch.sp, say) }))
		end
	end
	self.dead = {}
end

return M
