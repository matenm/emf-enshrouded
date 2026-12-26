-- Deeds: what a beast did beside its owner (counted from Beastmaster 1.36.0 on), and the titles it earns with them: "Fang
-- the Guardian". A title makes it no stronger. It is something to do with a beast that is at the highest loyalty.
--   Counted, only when one of these happens: the foes it helped to beat (as for loyalty: it hit the foe in its last 30 s), the
--   bosses and mini-bosses among them, those beaten beside an owner under LOW of their health, its falls, the foes since its
--   last fall and the most without one, the trials it won standing, the Champion trials among them, its young ones.
--   The days together are the world's (trial_day.lua counts its dawns): only the day it came is kept.
-- A title counts as earned while the numbers say so, and they never go down. The first one is worn at once; a beast's card
-- and /beastmaster title change it.
-- Kept with the world in the roster's lines "dd <account> <day it came|-> <title|none|-> <what:number,...|-> <name>"; the day
-- with a + : it was there before its days were counted.
--   beast.deeds = { since, least (the +), title (id, "none": its owner wants none, nil: none yet), n = {what -> number} }
local species = require("species")

local M = {}

M.LOW = 0.25    -- the owner's health, a share
M.NEAR_M = 30   -- m: the owner is this near the beast
M.TITLES = {
	{ id = "champion", name = "the Champion", goal = "win the Champion trial and still stand", what = "champion", need = 1 },
	{ id = "elder", name = "the Elder", goal = "have 3 young ones", what = "young", need = 3 },
	{ id = "slayer", name = "the Slayer", goal = "help to beat 5 bosses", what = "boss", need = 5 },
	{ id = "guardian", name = "the Guardian", goal = "beat 10 foes beside you while you are under a quarter of your health",
		what = "saved", need = 10 },
	{ id = "unfallen", name = "the Unfallen", goal = "help to beat 100 foes without a fall", what = "best", need = 100 },
	{ id = "mighty", name = "the Mighty", goal = "help to beat 500 foes", what = "foes", need = 500 },
	{ id = "renowned", name = "the Renowned", goal = "earn 4 of the other titles", need = 4 },
}
local BY = {}
for _, t in ipairs(M.TITLES) do BY[t.id] = t end
local WHAT = { "foes", "boss", "saved", "falls", "run", "best", "trials", "champion", "young" }
local IS = {}
for _, k in ipairs(WHAT) do IS[k] = true end
local MOST = 9999999

local function of(b)
	b.deeds = b.deeds or { n = {} }
	return b.deeds
end

local function count(b, what) return b.deeds and b.deeds.n[what] or 0 end

-- How far `b` is with title `t`.
local function have(b, t)
	if t.what then return count(b, t.what) end
	local n = 0
	for _, x in ipairs(M.TITLES) do n = n + (x.what and count(b, x.what) >= x.need and 1 or 0) end
	return n
end

-- The titles `b` has earned, in the list's order.
function M.earned(b)
	local out = {}
	for _, t in ipairs(b.deeds and M.TITLES or {}) do
		if have(b, t) >= t.need then out[#out + 1] = t end
	end
	return out
end

-- The title `b` wears, or nil.
function M.title(b)
	local t = b.deeds and BY[b.deeds.title]
	return t and have(b, t) >= t.need and t or nil
end

-- "Fang the Guardian", or its name alone.
function M.name(b)
	local t = M.title(b)
	return t and b.name .. " " .. t.name or b.name
end

-- ---- counting ----

-- `b` did `what` ({foes = 1, boss = 1, ...}). The titles it earned with that.
function M.add(b, what)
	if species.is_carrier(b.species) then return {} end
	local before = {}
	for _, t in ipairs(M.earned(b)) do before[t.id] = true end
	local n = of(b).n
	for k, v in pairs(what) do n[k] = math.min((n[k] or 0) + v, MOST) end
	if what.foes then
		n.run = math.min((n.run or 0) + what.foes, MOST)
		n.best = math.max(n.best or 0, n.run)
	end
	if what.falls then n.run = nil end
	local new = {}
	for _, t in ipairs(M.earned(b)) do
		if not before[t.id] then new[#new + 1] = t end
	end
	if #new > 0 and not b.deeds.title then b.deeds.title = new[#new].id end
	return new
end

-- `b` came to its owner on `day`; `least`: that day or before.
function M.came(b, day, least)
	if species.is_carrier(b.species) then return end
	local d = of(b)
	d.since, d.least = day, least or nil
end

-- The beasts of `roster` whose day nobody knows were there by `day`.
function M.follow(roster, day)
	for _, account in ipairs(roster:accounts()) do
		for _, b in ipairs(roster:list(account)) do
			if not (b.deeds and b.deeds.since) then M.came(b, day, true) end
		end
	end
end

-- What its owner hears of `new` titles, or nil.
function M.news(b, new)
	if #new == 0 then return nil end
	local names = {}
	for i, t in ipairs(new) do names[i] = t.name end
	local worn = M.title(b)
	return string.format("%s earned a title: %s. %s", b.name, table.concat(names, " and "),
		worn == new[#new] and "It is " .. M.name(b) .. " now." or "Choose it on its card.")
end

-- ---- choosing ----

-- `b` wears title `id` ("none": none). What to say of it.
function M.wear(b, id)
	local t = BY[id]
	if t and have(b, t) < t.need then
		return string.format("%s is not %s yet: %s (%d/%d).", b.name, t.name, t.goal, have(b, t), t.need)
	end
	if t or b.deeds and #M.earned(b) > 0 then of(b).title = t and t.id or "none" end
	return t and string.format("It is %s now.", M.name(b)) or b.name .. " goes without a title."
end

-- The card's button: the next title it earned, and after the last one none.
function M.step(b)
	local earned, worn = M.earned(b), M.title(b)
	local at = 0
	for i, t in ipairs(earned) do at = t == worn and i or at end
	return M.wear(b, earned[at + 1] and earned[at + 1].id or "none")
end

function M.button(b)
	if #M.earned(b) == 0 then return nil end
	local t = M.title(b)
	return { key = "title", line = 10, text = "Title: " .. (t and t.name or "none"), tip = "Click for the next title it earned, or none" }
end

-- A title by its name, with or without "the" (any case), or "none"; nil for another word.
function M.find(word)
	local w = tostring(word or ""):lower():gsub("^the%s+", "")
	return w == "none" and w or BY[w] and w or nil
end

-- ---- what a player reads ----

local function many(n, one, more) return string.format("%d %s", n, n == 1 and one or more) end

-- For the card, short: "214 foes, 2 bosses, 4 falls". Nil for a pack beast: it never fights.
function M.short(b)
	if species.is_carrier(b.species) then return nil end
	local out = { many(count(b, "foes"), "foe", "foes") }
	if count(b, "boss") > 0 then out[#out + 1] = many(count(b, "boss"), "boss", "bosses") end
	out[#out + 1] = many(count(b, "falls"), "fall", "falls")
	return table.concat(out, ", ")
end

-- All of it, a line each, with the titles; `day`: the world's day now.
function M.lines(b, day)
	if species.is_carrier(b.species) then return { b.name .. " never fights: it earns no titles." } end
	local d, lines = b.deeds, {}
	if d and d.since then
		lines[1] = string.format("Together for %s%s", d.least and "at least " or "", many(math.max(0, day - d.since), "day", "days"))
	end
	lines[#lines + 1] = string.format("Beaten: %s, %s", many(count(b, "foes"), "foe", "foes"), many(count(b, "boss"), "boss", "bosses"))
	lines[#lines + 1] = string.format("Falls: %d (%s since the last)", count(b, "falls"), many(count(b, "run"), "foe", "foes"))
	lines[#lines + 1] = string.format("Trials won: %d, young ones: %d", count(b, "trials"), count(b, "young"))
	for _, t in ipairs(M.TITLES) do
		local n = have(b, t)
		lines[#lines + 1] = n >= t.need and "[x] " .. t.name or string.format("[ ] %s: %s (%d/%d)", t.name, t.goal, n, t.need)
	end
	return lines
end

-- ---- the save ----

-- "<day> <title> <counts>", or nil when there is nothing to keep.
function M.format(b)
	local d = b.deeds
	if not d then return nil end
	local n = {}
	for _, k in ipairs(WHAT) do
		if (d.n[k] or 0) > 0 then n[#n + 1] = k .. ":" .. string.format("%d", d.n[k]) end
	end
	if #n == 0 and not d.since then return nil end
	return string.format("%s %s %s", d.since and string.format("%d%s", d.since, d.least and "+" or "") or "-", d.title or "-",
		#n > 0 and table.concat(n, ",") or "-")
end

function M.parse(since, title, counts)
	local d = { n = {} }
	local day, plus = since:match("^(%d+)(%+?)$")
	if day and #day <= 9 then d.since, d.least = math.tointeger(tonumber(day)), plus == "+" or nil end
	d.title = (BY[title] or title == "none") and title or nil
	for k, v in counts:gmatch("(%l+):(%d+)") do
		if IS[k] then d.n[k] = math.tointeger(math.min(tonumber(v), MOST)) end
	end
	return d
end

return M
