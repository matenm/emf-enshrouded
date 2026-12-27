-- Nature and quirks: what makes two beasts of one kind different. A beast gets both when it is tamed (one from before
-- gets them at the first load after the update): one nature, and 0 to 2 quirks. The numbers are all in the two lists
-- below. They go on top of its role, loyalty and talents, where talents do. A pack beast (species carrier) has none.
--   nature: `up` 10 % more, `down` 10 % less of its health, damage or speed; three change nothing
--   quirks: share (of the monsters in a fight, threat.lua), night / animal (more damage at night, against wild animals:
--     pack.lua follows the clock and its target), learn (an extra loyalty point each LEARN_EVERY), rest (times its rest
--     after a fall), training (times the points it trains for). `about`: two quirks about the same thing never meet
-- Kept with the world in the roster's n lines (roster.lua): "fierce brave,hunter 0" (the last: when it was retrained,
-- os.time, 0 never).
-- `say` in what makes a text is words.lua's, of the player who reads it.
local species = require("species")
local mark = require("words").mark

local M = {}

M.STEP = 0.10
M.NATURES = {
	{ id = "fierce", name = mark("Fierce"), up = "damage", down = "health" },
	{ id = "reckless", name = mark("Reckless"), up = "damage", down = "speed" },
	{ id = "sturdy", name = mark("Sturdy"), up = "health", down = "damage" },
	{ id = "stubborn", name = mark("Stubborn"), up = "health", down = "speed" },
	{ id = "swift", name = mark("Swift"), up = "speed", down = "health" },
	{ id = "skittish", name = mark("Skittish"), up = "speed", down = "damage" },
	{ id = "calm", name = mark("Calm") },
	{ id = "loyal", name = mark("Loyal") },
	{ id = "curious", name = mark("Curious") },
}
local LEARN_EVERY = 8  -- of 8 points a Quick learner has, 7 were earned: about 15 % faster
M.QUIRKS = {
	{ id = "brave", name = mark("Brave"), about = "share", share = 0.10, text = mark("draws 10 % more of the monsters") },
	{ id = "night_eyed", name = mark("Night-eyed"), about = "night", night = 0.10, text = mark("+10 % damage at night") },
	{ id = "quick_learner", name = mark("Quick learner"), about = "learn", learn = true, text = mark("loyalty grows 15 % faster") },
	{ id = "hardy", name = mark("Hardy"), about = "rest", rest = 0.75, text = mark("rests 25 % shorter after a fall") },
	{ id = "hunter", name = mark("Hunter"), about = "animal", animal = 0.10, text = mark("+10 % damage to wild animals that can be tamed") },
	{ id = "lazy", name = mark("Lazy"), about = "learn", bad = true, training = 0.85, text = mark("trains 15 % slower") },
	{ id = "timid", name = mark("Timid"), about = "share", bad = true, share = -0.10, text = mark("draws 10 % fewer of the monsters") },
	{ id = "glutton", name = mark("Glutton"), about = "rest", bad = true, rest = 1.25, text = mark("rests 25 % longer after a fall") },
}
M.CHANCE = { one = 0.32, two = 0.08 }  -- else none
M.GOOD_WEIGHT = 2                      -- a good quirk is this many times as likely as a bad one
M.RETRAIN_S = 24 * 3600                -- s of real time between two retrainings of a beast
local NIGHT_FROM, DAWN = 18, 6         -- the game's night (hours, as home.lua's)

-- Whether natures count (the setting `natures`, main.lua): off, nothing acts or shows; what a beast has is kept.
M.on = true

local nature_by, quirk_by = {}, {}
for _, n in ipairs(M.NATURES) do nature_by[n.id] = n end
for _, q in ipairs(M.QUIRKS) do quirk_by[q.id] = q end

local function key_of(word)
	return (tostring(word or ""):lower():gsub("[%s%-]+", "_"))
end
function M.find(word) return nature_by[key_of(word)] end
function M.find_quirk(word) return quirk_by[key_of(word)] end

local function of(b) return M.on and nature_by[b.nature] or nil end
local function quirks(b) return M.on and b.quirks or {} end

local function pick(list, random, weight)
	local total = 0
	for _, x in ipairs(list) do total = total + weight(x) end
	local r = random() * total
	for _, x in ipairs(list) do
		r = r - weight(x)
		if r < 0 then return x end
	end
	return list[#list]
end
local function even() return 1 end

-- Gives `b` a nature and its quirks (`random`: 0 to under 1); an alpha (`b.alpha`) has one good quirk for sure. False for a beast that has them, or a pack beast.
function M.roll(b, random)
	if b.nature or species.is_carrier(b.species) then return false end
	random = random or math.random
	b.nature = pick(M.NATURES, random, even).id
	b.quirks = {}
	local r = random()
	local n = r < M.CHANCE.two and 2 or r < M.CHANCE.two + M.CHANCE.one and 1 or 0
	if b.alpha then n = math.max(n, 1) end
	local about = {}
	for i = 1, n do
		local free = {}
		for _, q in ipairs(M.QUIRKS) do
			if not about[q.about] then free[#free + 1] = q end
		end
		local q = pick(free, random, function(x) return x.bad and (b.alpha and i == 1 and 0 or 1) or M.GOOD_WEIGHT end)
		about[q.about] = true
		b.quirks[#b.quirks + 1] = q.id
	end
	return true
end

-- Another nature for `b` than the one it has, at `at` (os.time). Its quirks stay.
function M.reroll(b, at, random)
	local others = {}
	for _, n in ipairs(M.NATURES) do
		if n.id ~= b.nature then others[#others + 1] = n end
	end
	b.nature = pick(others, random or math.random, even).id
	b.retrained = at
end

-- Seconds before `b` can be retrained again at `at` (0: now; also when the PC's clock was set back).
function M.retrain_wait(b, at)
	local since = at - (b.retrained or 0)
	return since >= 0 and since < M.RETRAIN_S and M.RETRAIN_S - since or 0
end

local function stat(b, name)
	local n = of(b)
	if not n then return 1 end
	return n.up == name and 1 + M.STEP or n.down == name and 1 - M.STEP or 1
end
function M.health(b) return stat(b, "health") end
function M.speed(b) return stat(b, "speed") end

-- Its damage; `now` (optional): {night = true, animal = true} for its Night-eyed and Hunter.
function M.damage(b, now)
	local f = stat(b, "damage")
	if now then
		for _, id in ipairs(quirks(b)) do
			local q = quirk_by[id]
			if q.night and now.night then f = f * (1 + q.night) end
			if q.animal and now.animal then f = f * (1 + q.animal) end
		end
	end
	return f
end

-- Whether its damage depends on the clock or on its target: "night", "animal" as keys.
function M.depends(b)
	local out
	for _, id in ipairs(quirks(b)) do
		local q = quirk_by[id]
		if q.night or q.animal then
			out = out or {}
			out[q.night and "night" or "animal"] = true
		end
	end
	return out
end

function M.is_night(hour)
	return hour ~= nil and (hour >= NIGHT_FROM or hour < DAWN)
end

local function sum(b, field)
	local s = 0
	for _, id in ipairs(quirks(b)) do s = s + (quirk_by[id][field] or 0) end
	return s
end
local function product(b, field)
	local p = 1
	for _, id in ipairs(quirks(b)) do p = p * (quirk_by[id][field] or 1) end
	return p
end
-- What it draws more (or fewer) of the monsters, its rest and its training as factors.
function M.share(b) return sum(b, "share") end
function M.rest(b) return product(b, "rest") end
function M.training(b) return product(b, "training") end

-- Whether a Quick learner that just reached `points` gets one more.
function M.extra_point(b, points)
	for _, id in ipairs(quirks(b)) do
		if quirk_by[id].learn and points % LEARN_EVERY == 0 then return true end
	end
	return false
end

local STAT = { damage = mark("damage"), health = mark("health"), speed = mark("speed") }
-- "Fierce: +10 % damage, -10 % health", or nil.
function M.text(say, b)
	local n = of(b)
	if not n then return nil end
	if not n.up then return say("{nature}: no stat up or down", { nature = say.known(n.name) }) end
	local pct = math.floor(M.STEP * 100 + 0.5)
	return say("{nature}: +{n} % {up}, -{n} % {down}", { nature = say.known(n.name), n = pct, up = say.known(STAT[n.up]), down = say.known(STAT[n.down]) })
end

-- Its quirks, each as "Brave: draws 10 % more of the monsters".
function M.quirk_texts(say, b)
	local out = {}
	for _, id in ipairs(quirks(b)) do out[#out + 1] = say.known(quirk_by[id].name) .. ": " .. say.known(quirk_by[id].text) end
	return out
end

-- "Fierce, Brave and Hunter" for a message, or nil.
function M.words(say, b)
	local n = of(b)
	if not n then return nil end
	local w = { say.known(n.name) }
	for _, id in ipairs(quirks(b)) do w[#w + 1] = say.known(quirk_by[id].name) end
	return say.list(w)
end

-- A roster line's three fields, or nil without a nature.
function M.format(b)
	if not b.nature then return nil end
	return string.format("%s %s %d", b.nature, b.quirks and #b.quirks > 0 and table.concat(b.quirks, ",") or "-", b.retrained or 0)
end

-- The fields back: {nature, quirks, retrained}, or nil for a nature this version does not know (the beast gets a new
-- one); quirks it does not know are skipped.
function M.parse(nature, list, retrained)
	if not nature_by[nature] then return nil end
	local out = { nature = nature, quirks = {}, retrained = tonumber(retrained) }
	if out.retrained == 0 then out.retrained = nil end
	for id in tostring(list or ""):gmatch("[%w_]+") do
		if quirk_by[id] and #out.quirks < 2 then out.quirks[#out.quirks + 1] = id end
	end
	return out
end

return M
