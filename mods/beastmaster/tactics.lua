-- Pack tactics: what beasts of one player do for each other when they are out together, within NEAR_M of their owner.
-- They work by themselves; the setting `tactics` turns them off. All the numbers are in the lists below.
--   Two or more of one kin (wolves with foxes, boars with aurochs ...) have that kin's tactic. A third one adds nothing to
--   the numbers, and a rare or bred coat counts as its animal does.
--   HOLD is for a mixed team: a tank and another beast on one foe.
--   What a bite deals more (`up`) is at most MOST in all; it comes in the one extra hit abilities.lua deals (with Sunder's).
--   Side by side gives back a part of a hit, before the beast's armour does (care.lua), and not while Guard holds.
-- Nothing here is kept with the world, and nothing makes a beast weaker.
-- T.new(env) where env has: now(world), setting(key), ids() (the beasts out: entity id -> {account, beast}),
-- owner(world, account) (the owner's entity or nil), list(account) (all their beasts, out or not).
local species = require("species")
local abilities = require("abilities")
local cut = require("text").cut
local mark = require("words").mark

local M = {}
local T = {}
T.__index = T

M.NEAR_M = 30
M.MOST = 0.15
M.LIST = {
	{ id = "canine", name = mark("Pack hunt"), up = 0.10, secs = 5,
		who = mark("Wolves, hounds, foxes, hyenas and jackals, out together near you: {effect}"),
		two = mark("{tactic} (two wolves, hounds, foxes, hyenas or jackals): {effect}."),
		text = mark("an enemy that one of them bites takes {n} % more from the others for {s} s") },
	{ id = "hoof", name = mark("Side by side"), less = 0.10, near_m = 8,
		who = mark("Boars and aurochs, out together near you: {effect}"),
		two = mark("{tactic} (two boars or aurochs): {effect}."),
		text = mark("each takes {n} % less damage while another is within {m} m of it") },
	{ id = "cat", name = mark("Pounce"), up = 0.15, secs = 6,
		who = mark("Sabretooths, panthers, lynxes and lions, out together near you: {effect}"),
		two = mark("{tactic} (two sabretooths, panthers, lynxes or lions): {effect}."),
		text = mark("an enemy that goes for another of your beasts takes {n} % more from a cat for {s} s from its first bite") },
	{ id = "bear", name = mark("Shared rage"), up = 0.10, secs = 5,
		who = mark("Bears, out together near you: {effect}"),
		two = mark("{tactic} (two bears): {effect}."),
		text = mark("when one is hit, the others hit {n} % harder for {s} s") },
	{ id = "snake", name = mark("Slow poison"), longer = 2,
		who = mark("Snakes and rats, out together near you: {effect}"),
		two = mark("{tactic} (two snakes or rats): {effect}."),
		text = mark("their poison lasts {s} s longer") },
}
M.HOLD = { id = "hold", name = mark("Hold and bite"), up = 0.05, secs = 5,
	who = mark("A boar, aurochs or bear, and any other fighter, out together near you: {effect}"),
	text = mark("an enemy your boar, aurochs or bear bites takes {n} % more from your beasts that are none of these for {s} s") }
local AGAIN_S = 10  -- s: a cat that did not bite the foe this long pounces on it anew
local LINE = 40     -- letters: a line of the card holds about this many

local by_id = {}
for _, t in ipairs(M.LIST) do by_id[t.id] = t end

-- By the animation graph a kind runs, as abilities.lua has it.
local BY_GRAPH = {
	["3180813f-a50d-47fc-be92-29a2383bd47d"] = "canine",
	["aed0ecec-8a98-4fd3-a450-ab4c508b0ad4"] = "hoof",
	["9c1b120e-4901-495c-9cc0-5de134fbe140"] = "cat",  -- a tank on it is a bear
	["57a2f080-1f1e-4d18-8170-2d80b756fe56"] = "snake",
}

local function kin(sp)
	local like = sp.ability_like and species.by_id(sp.ability_like)  -- a modder's beast is of the kin of the one it is like
	local key
	if like then
		key = kin(like)
	else
		key = (sp.rare_of or sp.id) == "snake" and "snake" or sp.graph and BY_GRAPH[sp.graph]
	end
	return key == "cat" and sp.tank and "bear" or key
end

-- The tactic of a kind's kin (a species id), or nil.
function M.of(id)
	local sp = species.by_id(id)
	if not sp or sp.carrier then return nil end
	return by_id[kin(sp)]
end

local function tank(beast)
	local sp = species.by_id(beast.species)
	return sp ~= nil and sp.tank == true
end

-- What a tactic does, with its numbers. `say`, here and below: words.lua's, of the player who reads it.
function M.effect(say, t)
	return say.known(t.text, { n = math.floor((t.up or t.less or 0) * 100 + 0.5), s = t.longer or t.secs, m = t.near_m })
end

-- "Wolves, hounds, ... : a foe that one of them bites ..."
function M.tip(say, t)
	return say.known(t.who, { effect = M.effect(say, t) })
end

function M.new(env)
	local t = setmetatable({ env = env }, T)
	t:reset()
	return t
end

function T:reset()
	self.bites = {}    -- foe -> {beast -> when it bit it last}
	self.pounces = {}  -- foe -> {beast -> {until_s, last}}: a cat's first bite on a foe held by another beast
	self.hurt = setmetatable({}, { __mode = "k" })  -- beast -> when it was hit last
	self.next = 0
end

function T:on() return self.env.setting("tactics") ~= false end

local function dist(world, a, b)
	local ax, ay, az = world:position(a)
	local bx, by, bz = world:position(b)
	if not ax or not bx then return math.huge end
	return math.sqrt((ax - bx) ^ 2 + (ay - by) ^ 2 + (az - bz) ^ 2)
end

-- The other beasts of `account` out near their owner with beast entity `id` (list of {id, beast}); none when `id` is not
-- near them itself.
function T:company(world, account, id)
	local out = {}
	local owner = self.env.owner(world, account)
	if not owner or dist(world, owner, id) > M.NEAR_M then return out end
	for other, e in pairs(self.env.ids()) do
		if e.account == account and other ~= id and not species.is_carrier(e.beast.species) and dist(world, owner, other) <= M.NEAR_M then
			out[#out + 1] = { id = other, beast = e.beast }
		end
	end
	return out
end

local function of_kin(company, t)
	local out = {}
	for _, c in ipairs(company) do
		if M.of(c.beast.species) == t then out[#out + 1] = c end
	end
	return out
end

-- The creature a foe goes for now.
local function target_of(world, foe)
	local s = world:get("SelectedTargets", foe)
	return s and s.targets and s.targets[1].targetEntityId or nil
end

-- A bite of beast entity `id` (entry `e`) on foe `foe`: the share it deals more (0..MOST). The bite is noted for the others.
function T:bite(world, id, foe, e)
	if not self:on() then return 0 end
	local now, beast = self.env.now(world), e.beast
	local bites = self.bites[foe] or {}
	self.bites[foe] = bites
	bites[beast] = now
	local company = self:company(world, e.account, id)
	if #company == 0 then return 0 end
	local function bitten(list, secs, want)
		for _, c in ipairs(list) do
			if bites[c.beast] and now - bites[c.beast] < secs and (not want or want(c.beast)) then return true end
		end
		return false
	end
	local up = 0
	local t = M.of(beast.species)
	local mates = t and of_kin(company, t) or {}
	if #mates > 0 then
		if t.id == "canine" and bitten(mates, t.secs) then
			up = up + t.up
		elseif t.id == "bear" then
			for _, c in ipairs(mates) do
				if now - (self.hurt[c.beast] or -math.huge) < t.secs then
					up = up + t.up
					break
				end
			end
		elseif t.id == "cat" and self:pounce(world, foe, beast, company, now, t) then
			up = up + t.up
		end
	end
	if not tank(beast) and bitten(company, M.HOLD.secs, tank) then up = up + M.HOLD.up end
	return math.min(up, M.MOST)
end

-- Whether cat `beast` still has its Pounce on `foe`; it begins with a bite while the foe goes for another beast.
function T:pounce(world, foe, beast, company, now, t)
	local on_foe = self.pounces[foe]
	local p = on_foe and on_foe[beast]
	if p and now - p.last < AGAIN_S then
		p.last = now
		return now < p.until_s
	end
	local target = target_of(world, foe)
	for _, c in ipairs(company) do
		if c.id == target then
			on_foe = on_foe or {}
			self.pounces[foe] = on_foe
			on_foe[beast] = { until_s = now + t.secs, last = now }
			return true
		end
	end
	return false
end

-- Seconds a poison of beast entity `id` lasts longer.
function T:longer(world, id, e)
	local t = M.of(e.beast.species)
	if not self:on() or not (t and t.longer) or #of_kin(self:company(world, e.account, id), t) == 0 then return 0 end
	return t.longer
end

-- A hit took `change` (negative) from beast entity `id` (entry `e`): with another of its kin beside it a part comes back.
-- Returns what is left of the hit.
function T:soften(world, id, e, change)
	local t = M.of(e.beast.species)
	if change >= 0 or not (t and t.less) or not self:on() then return change end
	local cur, max = emf.health(world, id)
	if not cur or not max or cur <= 1 then return change end  -- dead, or held up by Second Wind
	for _, c in ipairs(of_kin(self:company(world, e.account, id), t)) do
		if dist(world, id, c.id) <= t.near_m then
			local back = math.min(math.floor(-change * t.less + 0.5), max - cur)
			if back < 1 then return change end
			emf.attribute_add(world, id, "health", back)
			return change + back
		end
	end
	return change
end

-- Beast `beast` was hit.
function T:was_hit(world, beast) self.hurt[beast] = self.env.now(world) end

-- Creature `id` died: the game gives the id out again.
function T:forget(id) self.bites[id], self.pounces[id] = nil, nil end

-- Every server step (it works once a second): what is over is not kept.
function T:step(world)
	local now = self.env.now(world)
	if now < self.next then return end
	self.next = now + 1
	for foe, by in pairs(self.bites) do
		for beast, at in pairs(by) do
			if now - at >= AGAIN_S then by[beast] = nil end
		end
		if next(by) == nil then self.bites[foe] = nil end
	end
	for foe, by in pairs(self.pounces) do
		for beast, p in pairs(by) do
			if now - p.last >= AGAIN_S then by[beast] = nil end
		end
		if next(by) == nil then self.pounces[foe] = nil end
	end
end

-- ---- what a player reads ----

-- Whether tactic `t` is shown (poison needs the abilities).
local function shown(t) return t ~= nil and not (t.longer and not abilities.on) end

-- Whether beasts `a` and `b` do `t` together.
local function pair(t, a, b)
	if t == M.HOLD then return tank(a) ~= tank(b) end
	return M.of(a.species) == t and M.of(b.species) == t
end

local function names(list, room)
	local more = #list > 1 and " +" .. #list - 1 or ""
	return cut(list[1].name, math.max(6, room - #more)) .. more
end

-- For beast `b`: each tactic it has with others now, or could have with the active ones: {t, now = {beasts}, could = {beasts}}.
function T:teams(world, account, b)
	local out = {}
	if not self:on() or species.is_carrier(b.species) then return out end
	local near = world and b.entity and self:company(world, account, b.entity) or {}
	for _, t in ipairs({ M.of(b.species) or false, M.HOLD }) do
		if t and shown(t) then
			local team = { t = t, now = {}, could = {} }
			for _, c in ipairs(near) do
				if pair(t, b, c.beast) then team.now[#team.now + 1] = c.beast end
			end
			table.sort(team.now, function(x, y) return x.name < y.name end)
			for _, x in ipairs(self.env.list(account)) do
				if x ~= b and (x.active or x.out) and not species.is_carrier(x.species) and pair(t, b, x) then team.could[#team.could + 1] = x end
			end
			out[#out + 1] = team
		end
	end
	return out
end

-- Its card's lines ({text, tip}): "Pack hunt: with Grey", "Pack hunt: when out with Grey" or "Pack hunt: needs another of
-- its kind". The mixed team has a line only when there is one to be had.
function T:lines(say, world, account, b)
	local out = {}
	for _, team in ipairs(self:teams(world, account, b)) do
		local t, head = team.t, nil
		local name = say.known(t.name)
		if #team.now > 0 then
			head = say("{tactic}: with {names}", { tactic = name, names = names(team.now, LINE - #say("{tactic}: with {names}", { tactic = name, names = "" })) })
		elseif #team.could > 0 then
			head = say("{tactic}: when out with {names}", { tactic = name,
				names = names(team.could, LINE - #say("{tactic}: when out with {names}", { tactic = name, names = "" })) })
		elseif t ~= M.HOLD then
			head = say("{tactic}: needs another of its kind", { tactic = name })
		end
		if head then out[#out + 1] = { text = head, tip = M.tip(say, t) } end
	end
	return out
end

-- What making `b` active would give with the active ones: "Pack hunt with Grey, Hold and bite with Tusk", or nil.
function T:hint(say, account, b)
	local parts = {}
	for _, team in ipairs(self:teams(nil, account, b)) do
		if #team.could > 0 then
			parts[#parts + 1] = say("{tactic} with {names}", { tactic = say.known(team.t.name), names = names(team.could, LINE) })
		end
	end
	return #parts > 0 and table.concat(parts, ", ") or nil
end

-- The tactics at work among an account's beasts now, for the list: "Pack hunt: Fang, Grey".
function T:working(say, world, account)
	local with, out = {}, {}
	for _, b in ipairs(self.env.list(account)) do
		for _, team in ipairs(self:teams(world, account, b)) do
			if #team.now > 0 then
				local w = with[team.t] or {}
				with[team.t] = w
				w[#w + 1] = b.name
			end
		end
	end
	for _, t in ipairs(M.LIST) do
		if with[t] then out[#out + 1] = say.known(t.name) .. ": " .. table.concat(with[t], ", ") end
	end
	if with[M.HOLD] then out[#out + 1] = say.known(M.HOLD.name) .. ": " .. table.concat(with[M.HOLD], ", ") end
	return out
end

-- The guide's lines.
function M.guide(say)
	local lines = { say("Beasts out together within {m} m of you help each other, by themselves.", { m = M.NEAR_M }) }
	for _, t in ipairs(M.LIST) do
		if shown(t) then lines[#lines + 1] = say.known(t.two, { tactic = say.known(t.name), effect = M.effect(say, t) }) end
	end
	lines[#lines + 1] = say.known(M.HOLD.name) .. ": " .. M.effect(say, M.HOLD) .. "."
	lines[#lines + 1] = say("Together they add at most {n} % to a bite.", { n = math.floor(M.MOST * 100 + 0.5) })
	return lines
end

return M
