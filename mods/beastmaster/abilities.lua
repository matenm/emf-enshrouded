-- What a kind of beast does to a foe by itself: a bite sets it off, then it rests REST_S. From loyalty FROM_LOYALTY on;
-- no talent point, no button. All the numbers are in the lists below.
--   Hamstring and Pin are the game's own debuffs (`type`, tried on 2026-12-24: half the speed; no walking at all). The
--     game's bleeds and poisons are not used: their damage grows with who gave them and cannot be kept in bounds.
--   Rend and Venom deal `share` of the bite's damage over `secs`, one hit a second, from the beast.
--   Sunder: for `secs` every hit of a beast on that foe deals `more` on top (the game's own "takes more damage" does
--     nothing to a beast's hits).
--   A breath is what some coats have in place of their animal's ability: it reaches the bitten foe and up to NEAR_MAX
--     more within NEAR_M of it, who share its damage, and is seen as `fx`, an effect of the content packs (without the
--     pack it only is not seen) that goes away by itself.
-- A foe is a creature that is not a player and not on the players' side. Pack beasts have none.
-- A.new(env) where env has: now(world), level(beast) (its loyalty), boss(world, id), strike(world, e, id, target, amount)
-- (a hit from beast entity `id` of entry `e`, as fight.lua's), and for the breaths hostile(world, id) and optionally
-- show(world, what, id) (effects.lua's: each hit of a wound is seen, its `tick`) and
-- creatures(world, x, z, range) (census.lua's; without it a breath reaches the bitten foe only), bite(world, id, target, e)
-- (the share a bite deals more by pack tactics, tactics.lua; it is dealt here with Sunder's) and longer(world, id, e) (s:
-- its poison lasts longer).
local species = require("species")

local mark = require("words").mark

local M = {}
local A = {}
A.__index = A

M.FROM_LOYALTY = 2
M.REST_S = 15
M.LIST = {
	hamstring = { name = mark("Hamstring"), secs = 6, type = 3354069196, text = mark("the enemy is slowed, {n} s") },
	pin = { name = mark("Pin"), secs = 2.5, type = 2202972840, no_boss = true, text = mark("no walking, {n} s; no bosses") },
	rend = { name = mark("Rend"), secs = 5, share = 0.6, tick = "bleed", text = mark("the enemy bleeds, {n} s") },
	venom = { name = mark("Venom"), secs = 6, share = 0.6, tick = "poison", text = mark("the enemy is poisoned, {n} s") },
	sunder = { name = mark("Sunder"), secs = 5, more = 0.2, text = mark("+20 % damage from beasts, {n} s") },
	frost = { name = mark("Frost Breath"), secs = 4, type = 3354069196, text = mark("enemies slowed, {n} s"),
		fx = "7c1f4b52-93de-4c0a-8f36-2b5a90d1e701" },
	fire = { name = mark("Fire Breath"), secs = 5, share = 0.6, text = mark("enemies burn, {n} s"),
		fx = "7c1f4b52-93de-4c0a-8f36-2b5a90d1e702" },
	poison = { name = mark("Poison Breath"), secs = 6, share = 0.6, tick = "poison", text = mark("enemies poisoned, {n} s"),
		fx = "7c1f4b52-93de-4c0a-8f36-2b5a90d1e703" },
}
M.NEAR_M = 4
M.NEAR_MAX = 2
-- By the animation graph a kind runs, so the wilds pack's kinds and a modder's own have theirs too (species.lua; an entry
-- may name its own: ability = "rend"). A tank on the sabretooth's graph is a bear.
local BY_GRAPH = {
	["3180813f-a50d-47fc-be92-29a2383bd47d"] = "hamstring",  -- wolf, hound, fox, hyena, jackal
	["aed0ecec-8a98-4fd3-a450-ab4c508b0ad4"] = "pin",        -- boar, aurochs
	["9c1b120e-4901-495c-9cc0-5de134fbe140"] = "rend",       -- sabretooth and the other cats
	["57a2f080-1f1e-4d18-8170-2d80b756fe56"] = "venom",      -- rat
}
local BY_ID = { snake = "venom" }  -- and its rare kinds
-- The coats with a breath: which, and where the mouth is (metres ahead of the feet and over them).
local BREATH = {
	frost_wolf = { "frost", 1.0, 0.9 }, snow_bear = { "frost", 1.5, 0.95 }, snow_leopard = { "frost", 1.0, 0.8 },
	snow_lynx = { "frost", 0.8, 0.6 },
	crimson_snake = { "fire", 0.9, 0.2 }, cinnamon_bear = { "fire", 1.5, 0.95 }, copper_jackal = { "fire", 0.7, 0.6 },
	stormcrest = { "frost", 1.1, 1.0 }, mossback = { "poison", 1.75, 1.1 }, sunmane = { "fire", 1.3, 1.0 },
	thornveil = { "poison", 1.15, 0.9 },
	golden_snake = { "poison", 0.9, 0.2 }, albino_snake = { "poison", 0.9, 0.2 },
}
local OWN_S = 1  -- s: a hit dealt here comes back as an event within this

M.on = true  -- the setting `abilities` (main.lua)
function M.follow(setting) M.on = setting("abilities") ~= false end

-- A kind's breath: the list above, or its entry's own or that of the beast it is `like` (species_extra.lua).
local function breath(sp)
	return sp and (BREATH[sp.id] or sp.breath or sp.ability_like and breath(species.by_id(sp.ability_like)))
end

local function key_of(sp)
	if sp.ability then return sp.ability end
	local like = sp.ability_like and not sp.breath and species.by_id(sp.ability_like)
	local key
	if like then
		key = key_of(like)
		if like.tank or like.ability then return key end
	else
		key = breath(sp) and breath(sp)[1] or BY_ID[sp.rare_of or sp.id] or (sp.graph and BY_GRAPH[sp.graph])
	end
	return key == "rend" and sp.tank and "sunder" or key
end

-- The ability of a kind (a species id), or nil.
function M.of(id)
	local sp = species.by_id(id)
	if not sp or species.is_carrier(id) then return nil end
	return M.LIST[key_of(sp)]
end

-- "Hamstring (the enemy is slowed, 6 s)" for its card, before that "Hamstring, from loyalty 2", or nil.
function M.text(say, b, level)
	local a = M.on and M.of(b.species)
	if not a then return nil end
	if level < M.FROM_LOYALTY then return say("{ability}, from loyalty {n}", { ability = say.known(a.name), n = M.FROM_LOYALTY }) end  -- the card's line holds 40 letters
	return string.format("%s (%s)", say.known(a.name), say.known(a.text, { n = a.secs }))
end

function M.new(env)
	local a = setmetatable({ env = env }, A)
	a:reset()
	return a
end

-- A new world (or a reload): entity ids from before mean nothing now.
function A:reset()
	self.rest = setmetatable({}, { __mode = "k" })  -- beast -> when its ability works again (a call does not change it)
	self.wounds = {}    -- {source (a beast's entity id), target, left (hits), amount, next}: damage over time at work
	self.sundered = {}  -- foe -> until when
	self.own = {}       -- hits dealt here whose event is still to come: {source, target, amount, until_s}
end

local PLAYER_SIDE = { [7] = true, [8] = true, [11] = true }  -- Player, AutomatedPlayer, PlayerAlly
local function foe(world, id)
	if world:get("PlayerState", id) then return false end
	local f = world:get("Faction", id)
	if not f or PLAYER_SIDE[f.faction] then return false end
	return (emf.health(world, id) or 0) > 0
end

function A:deal(world, e, source, target, amount)
	self.own[#self.own + 1] = { source = source, target = target, amount = amount, until_s = self.env.now(world) + OWN_S }
	self.env.strike(world, e, source, target, amount)
end

-- Whether this hit was dealt here (it sets nothing off).
function A:is_own(source, target, change)
	for i, o in ipairs(self.own) do
		if o.source == source and o.target == target and o.amount == -change then
			table.remove(self.own, i)
			return true
		end
	end
	return false
end

-- Whom a breath reaches: the bitten foe first, then the nearest others by it.
function A:reached(world, target)
	local ids, near = { target }, {}
	local x, y, z = world:position(target)
	if not x or not self.env.creatures then return ids end
	for _, id in ipairs(self.env.creatures(world, x, z, M.NEAR_M)) do
		local ox, oy, oz = world:position(id)
		if ox and id ~= target then
			local d = math.sqrt((ox - x) ^ 2 + (oy - y) ^ 2 + (oz - z) ^ 2)
			if d <= M.NEAR_M and self.env.hostile(world, id) and foe(world, id) and not self.env.spared(world, id) then near[#near + 1] = { id = id, d = d } end
		end
	end
	table.sort(near, function(a, b) return a.d < b.d or a.d == b.d and a.id < b.id end)
	for i = 1, math.min(#near, M.NEAR_MAX) do ids[#ids + 1] = near[i].id end
	return ids
end

-- The breath's effect at the beast's mouth, toward the bitten foe.
function A:show(world, source, target, sp_id, fx)
	local x, y, z = world:position(source)
	local tx, _, tz = world:position(target)
	if not x or not tx then return end
	local dx, dz = tx - x, tz - z
	local far = math.sqrt(dx * dx + dz * dz)
	if far < 0.05 then dx, dz, far = 0, 1, 1 end
	local from = breath(species.by_id(sp_id))
	local ahead, up = from and from[2] or 0.8, from and from[3] or 0.7
	emf.spawn(world, fx, x + dx / far * ahead, y + up, z + dz / far * ahead, nil, { yaw = math.deg(math.atan(dx, dz)) })
end

-- A hit of beast entity `source` (entry `e`) on `target`. `credited`: its owner has the killing blow already.
function A:on_hit(world, source, target, change, e, credited)
	if change >= 0 or source == target then return end
	if self:is_own(source, target, change) or credited or not foe(world, target) then return end
	local now = self.env.now(world)
	local up = self.env.bite and self.env.bite(world, source, target, e) or 0
	if M.on and now < (self.sundered[target] or 0) then up = up + M.LIST.sunder.more end
	local more = math.floor(-change * up + 0.5)
	if more > 0 then self:deal(world, e, source, target, more) end
	if not M.on then return end
	local a = M.of(e.beast.species)
	if not a or now < (self.rest[e.beast] or 0) or self.env.level(e.beast) < M.FROM_LOYALTY then return end
	if a.no_boss and self.env.boss(world, target) then return end
	local ids = a.fx and self:reached(world, target) or { target }
	if a.type then
		if not emf.apply_buff(world, target, a.type, { seconds = a.secs, source = source }) then return end
		for i = 2, #ids do emf.apply_buff(world, ids[i], a.type, { seconds = a.secs, source = source }) end
	elseif a.share then
		local longer = a.tick == "poison" and self.env.longer and self.env.longer(world, source, e) or 0
		for _, id in ipairs(ids) do
			self.wounds[#self.wounds + 1] = { source = source, target = id, left = a.secs + longer, next = now + 1, tick = a.tick,
				amount = math.max(1, math.floor(-change * a.share / a.secs / #ids + 0.5)) }
		end
	else
		self.sundered[target] = now + a.secs
	end
	if a.fx then self:show(world, source, target, e.beast.species, a.fx) end
	self.rest[e.beast] = now + M.REST_S
end

-- Every server step: `ids` are the beasts out (entity id -> {account, beast}).
function A:step(world, ids)
	local now = self.env.now(world)
	for i = #self.own, 1, -1 do
		if now >= self.own[i].until_s then table.remove(self.own, i) end
	end
	for id, until_s in pairs(self.sundered) do
		if now >= until_s then self.sundered[id] = nil end
	end
	for i = #self.wounds, 1, -1 do
		local w = self.wounds[i]
		if not M.on or not ids[w.source] or not foe(world, w.target) then
			table.remove(self.wounds, i)
		elseif now >= w.next then
			w.next, w.left = w.next + 1, w.left - 1
			if w.left <= 0 then table.remove(self.wounds, i) end
			self:deal(world, ids[w.source], w.source, w.target, w.amount)
			if w.tick and self.env.show then self.env.show(world, w.tick, w.target) end
		end
	end
end

return M
