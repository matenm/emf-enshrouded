-- What a kind of beast does to a foe by itself: a bite sets it off, then it rests REST_S. From loyalty FROM_LOYALTY on;
-- no talent point, no button. All the numbers are in the lists below.
--   Hamstring and Pin are the game's own debuffs (`type`, tried on 2026-12-24: half the speed; no walking at all). The
--     game's bleeds and poisons are not used: their damage grows with who gave them and cannot be kept in bounds.
--   Rend and Venom deal `share` of the bite's damage over `secs`, one hit a second, from the beast.
--   Sunder: for `secs` every hit of a beast on that foe deals `more` on top (the game's own "takes more damage" does
--     nothing to a beast's hits).
-- A foe is a creature that is not a player and not on the players' side. Pack beasts have none.
-- A.new(env) where env has: now(world), level(beast) (its loyalty), boss(world, id), strike(world, e, id, target, amount)
-- (a hit from beast entity `id` of entry `e`, as fight.lua's).
local species = require("species")

local M = {}
local A = {}
A.__index = A

M.FROM_LOYALTY = 2
M.REST_S = 15
M.LIST = {
	hamstring = { name = "Hamstring", secs = 6, type = 3354069196, text = "the enemy is slowed, %d s" },
	pin = { name = "Pin", secs = 2.5, type = 2202972840, no_boss = true, text = "no walking, %.1f s; no bosses" },
	rend = { name = "Rend", secs = 5, share = 0.6, text = "the enemy bleeds, %d s" },
	venom = { name = "Venom", secs = 6, share = 0.6, text = "the enemy is poisoned, %d s" },
	sunder = { name = "Sunder", secs = 5, more = 0.2, text = "+20 %% damage from beasts, %d s" },
}
-- By the animation graph a kind runs, so the wilds pack's kinds and a modder's own have theirs too (species.lua; an entry
-- may name its own: ability = "rend"). A tank on the sabretooth's graph is a bear.
local BY_GRAPH = {
	["3180813f-a50d-47fc-be92-29a2383bd47d"] = "hamstring",  -- wolf, hound, fox, hyena, jackal
	["aed0ecec-8a98-4fd3-a450-ab4c508b0ad4"] = "pin",        -- boar, aurochs
	["9c1b120e-4901-495c-9cc0-5de134fbe140"] = "rend",       -- sabretooth and the other cats
	["57a2f080-1f1e-4d18-8170-2d80b756fe56"] = "venom",      -- rat
}
local BY_ID = { snake = "venom" }  -- and its rare kinds
local OWN_S = 1  -- s: a hit dealt here comes back as an event within this

M.on = true  -- the setting `abilities` (main.lua)
function M.follow(setting) M.on = setting("abilities") ~= false end

-- The ability of a kind (a species id), or nil.
function M.of(id)
	local sp = species.by_id(id)
	if not sp or species.is_carrier(id) then return nil end
	local key = sp.ability or BY_ID[sp.rare_of or sp.id] or (sp.graph and BY_GRAPH[sp.graph])
	if key == "rend" and not sp.ability and sp.tank then key = "sunder" end
	return M.LIST[key]
end

-- "Hamstring (the enemy is slowed, 6 s)" for its card, before that "Hamstring, from loyalty 2", or nil.
function M.text(b, level)
	local a = M.on and M.of(b.species)
	if not a then return nil end
	if level < M.FROM_LOYALTY then return a.name .. ", from loyalty " .. M.FROM_LOYALTY end  -- the card's line holds 40 letters
	return string.format("%s (%s)", a.name, a.text:format(a.secs))
end

function M.new(env)
	local a = setmetatable({ env = env }, A)
	a:reset()
	return a
end

-- A new world (or a reload): entity ids from before mean nothing now.
function A:reset()
	self.rest = setmetatable({}, { __mode = "k" })  -- beast -> when its ability works again (a call does not change it)
	self.wounds = {}    -- beast entity id -> {target, left (hits), amount, next}: its Rend or Venom at work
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

-- A hit of beast entity `source` (entry `e`) on `target`. `credited`: its owner has the killing blow already.
function A:on_hit(world, source, target, change, e, credited)
	if not M.on or change >= 0 or source == target then return end
	if self:is_own(source, target, change) or credited or not foe(world, target) then return end
	local now = self.env.now(world)
	if now < (self.sundered[target] or 0) then
		local more = math.floor(-change * M.LIST.sunder.more + 0.5)
		if more > 0 then self:deal(world, e, source, target, more) end
	end
	local a = M.of(e.beast.species)
	if not a or now < (self.rest[e.beast] or 0) or self.env.level(e.beast) < M.FROM_LOYALTY then return end
	if a.no_boss and self.env.boss(world, target) then return end
	if a.type then
		if not emf.apply_buff(world, target, a.type, { seconds = a.secs, source = source }) then return end
	elseif a.share then
		self.wounds[source] = { target = target, left = a.secs, next = now + 1,
			amount = math.max(1, math.floor(-change * a.share / a.secs + 0.5)) }
	else
		self.sundered[target] = now + a.secs
	end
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
	for id, w in pairs(self.wounds) do
		if not M.on or not ids[id] or not foe(world, w.target) then
			self.wounds[id] = nil
		elseif now >= w.next then
			w.next, w.left = w.next + 1, w.left - 1
			if w.left <= 0 then self.wounds[id] = nil end
			self:deal(world, ids[id], id, w.target, w.amount)
		end
	end
end

return M
