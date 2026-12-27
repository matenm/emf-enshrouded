-- What a young one of two beasts can be, with the chances: shown before they are paired (the tooltip of each partner on
-- the card, beasts_window.lua, and /beastmaster pair Rex with Luna odds). No odds are written here: breeding.lua's own
-- rules (inherit_kind, inherit_nature, inherit_quirks) are run once for every way their draws can fall, and the chances
-- of those ways are added up.
local species = require("species")
local nature = require("nature")
local breeding = require("breeding")

local M = {}

-- Runs `rule(roll)` once for every way its draws can fall: seen(what it gave, the chance of that way).
function M.every(rule, seen)
	local path = {}  -- each draw's {i (the way taken now), n (how many it has)}
	repeat
		local at, p = 0, 1
		local function take(n, share)
			at = at + 1
			path[at] = path[at] or { i = 1, n = n }
			p = p * share(path[at].i)
			return path[at].i
		end
		local got = rule({
			chance = function(c) return take(2, function(i) return i == 1 and c or 1 - c end) == 1 end,
			one_of = function(list) return list[take(#list, function() return 1 / #list end)] end,
		})
		if p > 0 then seen(got, p) end
		-- the last draw with a way left takes the next one, the draws after it start over
		while #path > 0 and path[#path].i == path[#path].n do path[#path] = nil end
		if #path > 0 then path[#path].i = path[#path].i + 1 end
	until #path == 0
end

-- The chances (id -> 0 to 1) of what a rule gives: an id, or a list of ids; and that of an empty list.
local function chances(rule)
	local by, none = {}, 0
	M.every(rule, function(got, p)
		if type(got) ~= "table" then got = { got } end
		if #got == 0 then none = none + p end
		for _, id in ipairs(got) do by[id] = (by[id] or 0) + p end
	end)
	return by, none
end

local kinds_of = {}  -- "wolf|white_wolf" -> the chances of its kinds (the window asks every second)

-- {kinds, natures, quirks} (each id -> chance) and no_quirk (the chance of none), for a young one of `a` and `b`.
function M.of(a, b)
	local key = a.species .. "|" .. b.species
	kinds_of[key] = kinds_of[key] or chances(function(roll) return breeding.inherit_kind(a, b, roll) end)
	local quirks, none = chances(function(roll) return breeding.inherit_quirks(a, b, roll) end)
	return { kinds = kinds_of[key], natures = chances(function(roll) return breeding.inherit_nature(a, b, roll) end),
		quirks = quirks, no_quirk = none }
end

-- `say`, here and below: words.lua's, of the player who reads it.
local function pct(say, p)
	return p < 0.01 and say("under 1 %") or string.format("%d %%", math.floor(p * 100 + 0.5))
end

-- "Brave 75 %" for each of `list` ({id, name}) that `by` has and `skip` (optional) has not, the likeliest first.
local function named(say, list, by, skip)
	local found = {}
	for i, x in ipairs(list) do
		if by[x.id] and not (skip and skip(x)) then found[#found + 1] = { text = say.known(x.name) .. " " .. pct(say, by[x.id]), p = by[x.id], i = i } end
	end
	table.sort(found, function(x, y)
		if math.abs(x.p - y.p) > 1e-9 then return x.p > y.p end
		return x.i < y.i
	end)
	for i, x in ipairs(found) do found[i] = x.text end
	return found
end

local function kind_lines(say, a, b, by, out)
	local of_a, of_b = breeding.passes_on(a.species), breeding.passes_on(b.species)
	local function parent(sp) return sp.id == of_a or sp.id == of_b end
	local list = named(say, species.list, by, function(sp) return not parent(sp) end)
	local other, names = 0, {}
	for _, sp in ipairs(species.list) do
		if by[sp.id] and not sp.bred and not parent(sp) then
			other = other + by[sp.id]
			names[#names + 1] = species.name(sp, say)
		end
	end
	if #names > 0 then list[#list + 1] = say("another coat {chance} ({names})", { chance = pct(say, other), names = table.concat(names, ", ") }) end
	if #list > 0 then out[#out + 1] = say("Kind: {kinds}", { kinds = table.concat(list, ", ") }) end
	local born = named(say, species.list, by, function(sp) return not sp.bred or parent(sp) end)
	if #born > 0 then
		out[#out + 1] = say("Only born, never met in the wild: {kinds}", { kinds = table.concat(born, ", ") })
	elseif #breeding.other_coats(a, b, true) > 0 then
		out[#out + 1] = say("Two parents in different coats can also have a coat that is only born.")
	end
	for i, p in ipairs({ a, b }) do
		local sp = species.by_id(p.species)
		if sp and sp.legend and not (i == 2 and a.species == b.species) then
			out[#out + 1] = say("A legend is never born: from {name} it is {kind}.", { name = species.name(sp, say), kind = species.a(sp.colour_of, say) })
		end
	end
end

-- The forecast as lines for the player. Natures and quirks are left out while they do not count (the setting).
function M.lines(say, a, b)
	local f = M.of(a, b)
	local out = {}
	kind_lines(say, a, b, f.kinds, out)
	if not nature.on then return out end
	local other = 0
	local function neither(n) return n.id ~= a.nature and n.id ~= b.nature end
	for _, n in ipairs(nature.NATURES) do
		if neither(n) then other = other + (f.natures[n.id] or 0) end
	end
	local natures = named(say, nature.NATURES, f.natures, neither)
	natures[#natures + 1] = say("another {chance}", { chance = pct(say, other) })
	out[#out + 1] = say("Nature: {natures}", { natures = table.concat(natures, ", ") })
	local quirks = named(say, nature.QUIRKS, f.quirks)
	if #quirks == 0 then
		out[#out + 1] = say("Quirks: none (its parents have none)")
	else
		quirks[#quirks + 1] = say("none {chance}", { chance = pct(say, f.no_quirk) })
		out[#out + 1] = say("Quirks: {quirks}", { quirks = table.concat(quirks, ", ") })
	end
	return out
end

-- For the partner's tooltip.
function M.tip(say, a, b)
	return say("Their young one can be:") .. "\n" .. table.concat(M.lines(say, a, b), "\n")
end

-- The two beasts in `words` (what stands after /beastmaster pair; `find(name or number)`: a beast or nil), and whether
-- only their odds are asked: "odds" at the end, when it is not a part of the second one's name.
function M.asked(words, find)
	local function two(text)
		local first, second = text:match("^(.-) [Ww][Ii][Tt][Hh] (.+)$")
		if not first then first, second = text:match("^(%S+) (%S+)$") end
		return find(first), find(second)
	end
	local a, b = two(words)
	local rest = words:match("^(.+) [Oo][Dd][Dd][Ss]$")
	if (a and b) or not rest then return a, b, false end
	a, b = two(rest)
	return a, b, true
end

-- The answer to "/beastmaster pair Rex with Luna odds"; `refused(beast)`: why it cannot pair now, or nil.
function M.text(say, a, b, refused)
	if a == b then return say("It takes two beasts.") end
	if species.is_carrier(a.species) or species.is_carrier(b.species) then return say("A pack beast does not breed.") end
	if breeding.family(a.species) ~= breeding.family(b.species) then
		return say("{a} and {b} are not of one family.", { a = a.name, b = b.name })
	end
	local out = { say("A young one of {a} and {b} can be:", { a = a.name, b = b.name }) }
	for _, l in ipairs(M.lines(say, a, b)) do out[#out + 1] = l end
	local why = refused(a) or refused(b)
	if why then out[#out + 1] = say("Not now: {why}", { why = why }) end
	return table.concat(out, "\n")
end

return M
