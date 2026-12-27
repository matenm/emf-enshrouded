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
-- `say` in what makes a text is words.lua's, of the player who reads it.
local species = require("species")
local mark = require("words").mark

local M = {}

M.LOW = 0.25    -- the owner's health, a share
M.NEAR_M = 30   -- m: the owner is this near the beast
M.TITLES = {
	{ id = "champion", name = mark("the Champion"), goal = mark("win the Champion trial and still stand"), what = "champion", need = 1 },
	{ id = "elder", name = mark("the Elder"), goal = mark("have 3 young ones"), what = "young", need = 3 },
	{ id = "slayer", name = mark("the Slayer"), goal = mark("help to beat 5 bosses"), what = "boss", need = 5 },
	{ id = "guardian", name = mark("the Guardian"), goal = mark("beat 10 foes beside you while you are under a quarter of your health"),
		what = "saved", need = 10 },
	{ id = "unfallen", name = mark("the Unfallen"), goal = mark("help to beat 100 foes without a fall"), what = "best", need = 100 },
	{ id = "mighty", name = mark("the Mighty"), goal = mark("help to beat 500 foes"), what = "foes", need = 500 },
	{ id = "renowned", name = mark("the Renowned"), goal = mark("earn 4 of the other titles"), need = 4 },
}
local BY = {}
for _, t in ipairs(M.TITLES) do BY[t.id] = t end
local WHAT = { "foes", "boss", "saved", "falls", "run", "best", "trials", "champion", "young" }
local IS = {}
for _, k in ipairs(WHAT) do IS[k] = true end
local MOST = 9999999
local NEAREST = 3  -- titles still to earn in the card's tooltip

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
function M.name(say, b)
	local t = M.title(b)
	return t and say("{name} {title}", { name = b.name, title = say.known(t.name) }) or b.name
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
function M.news(say, b, new)
	if #new == 0 then return nil end
	local titles = say.known(new[1].name)
	for i = 2, #new do titles = say("{names} and {last}", { names = titles, last = say.known(new[i].name) }) end
	return say("{name} earned a title: {titles}.", { name = b.name, titles = titles }) .. " " ..
		(M.title(b) == new[#new] and say("It is {name} now.", { name = M.name(say, b) }) or say("Choose it on its card."))
end

-- ---- choosing ----

-- `b` wears title `id` ("none": none). What to say of it.
function M.wear(say, b, id)
	local t = BY[id]
	if t and have(b, t) < t.need then
		return say("{name} is not {title} yet: {goal} ({n}/{m}).", { name = b.name, title = say.known(t.name), goal = say.known(t.goal),
			n = have(b, t), m = t.need })
	end
	if t or b.deeds and #M.earned(b) > 0 then of(b).title = t and t.id or "none" end
	return t and say("It is {name} now.", { name = M.name(say, b) }) or say("{name} goes without a title.", { name = b.name })
end

-- The card's button: the next title it earned, and after the last one none.
function M.step(say, b)
	local earned, worn = M.earned(b), M.title(b)
	local at = 0
	for i, t in ipairs(earned) do at = t == worn and i or at end
	return M.wear(say, b, earned[at + 1] and earned[at + 1].id or "none")
end

function M.button(say, b)
	if #M.earned(b) == 0 then return nil end
	local t = M.title(b)
	return { key = "title", line = 10, text = t and say("Title: {title}", { title = say.known(t.name) }) or say("Title: none"),
		tip = say("Click for the next title it earned, or none") }
end

-- A title by its name as the player reads it or in English, there with or without "the" (any case), or "none"; nil for
-- another word.
function M.find(say, word)
	local w = tostring(word or ""):lower()
	for _, t in ipairs(M.TITLES) do
		if say.known(t.name):lower() == w then return t.id end
	end
	w = w:gsub("^the%s+", "")
	return w == "none" and w or BY[w] and w or nil
end

-- ---- what a player reads ----

local function foes(say, n) return say.n(n, "{n} foe", "{n} foes") end
local function bosses(say, n) return say.n(n, "{n} boss", "{n} bosses") end

-- For the card, short: "214 foes, 2 bosses, 4 falls". Nil for a pack beast: it never fights.
function M.short(say, b)
	if species.is_carrier(b.species) then return nil end
	local out = { foes(say, count(b, "foes")) }
	if count(b, "boss") > 0 then out[#out + 1] = bosses(say, count(b, "boss")) end
	out[#out + 1] = say.n(count(b, "falls"), "{n} fall", "{n} falls")
	return table.concat(out, ", ")
end

-- The counts, a line each; `day`: the world's day now.
local function counts(say, b, day)
	local d, lines = b.deeds, {}
	if d and d.since then
		local n = math.max(0, day - d.since)
		lines[1] = d.least and say.n(n, "Together for at least {n} day", "Together for at least {n} days")
			or say.n(n, "Together for {n} day", "Together for {n} days")
	end
	lines[#lines + 1] = say("Beaten: {foes}, {bosses}", { foes = foes(say, count(b, "foes")), bosses = bosses(say, count(b, "boss")) })
	lines[#lines + 1] = say("Falls: {n} ({foes} since the last)", { n = count(b, "falls"), foes = foes(say, count(b, "run")) })
	lines[#lines + 1] = say("Trials won: {n}, young ones: {m}", { n = count(b, "trials"), m = count(b, "young") })
	return lines
end

local function title_line(say, b, t)
	local n = have(b, t)
	return n >= t.need and "[x] " .. say.known(t.name)
		or string.format("[ ] %s: %s (%d/%d)", say.known(t.name), say.known(t.goal), n, t.need)
end

local function no_deeds(say, b)
	return species.is_carrier(b.species) and say("{name} never fights: it earns no titles.", { name = b.name }) or nil
end

-- All of it, a line each, with the titles.
function M.lines(say, b, day)
	local none = no_deeds(say, b)
	if none then return { none } end
	local lines = counts(say, b, day)
	for _, t in ipairs(M.TITLES) do lines[#lines + 1] = title_line(say, b, t) end
	return lines
end

-- For its tooltip on the card: the counts, the titles it has, and of the others the NEAREST, the nearest first, as many of
-- them as go into `most` bytes (all seven are over what a tooltip holds).
function M.tip(say, b, day, most)
	local none = no_deeds(say, b)
	if none then return none end
	local lines, ahead = counts(say, b, day), {}
	for i, t in ipairs(M.TITLES) do
		local share = have(b, t) / t.need
		if share >= 1 then lines[#lines + 1] = title_line(say, b, t) else ahead[#ahead + 1] = { t = t, share = share, i = i } end
	end
	table.sort(ahead, function(x, y) return x.share > y.share or x.share == y.share and x.i < y.i end)
	local text = table.concat(lines, "\n")
	for i = 1, math.min(#ahead, NEAREST) do
		local more = "\n" .. title_line(say, b, ahead[i].t)
		if #text + #more <= most then text = text .. more end
	end
	return text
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
