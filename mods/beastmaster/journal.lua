-- The journal: every kind of beast a player has had once, each coat a kind of its own; pack beasts are not in it. It
-- keeps a kind when the beast is gone. Kept with the world in the roster's u lines ("u <account> <kind,...>"); a beast
-- of a save without one counts when the save is read (roster.lua).
local species = require("species")
local breeding = require("breeding")

local M = {}

-- The kinds by family, in the order of species.lua's list: { {id, name, kinds = {species, ...}}, ... }, and their number.
local families, total
local function all()
	if families then return families, total end
	local by = {}
	families, total = {}, 0
	for _, sp in ipairs(species.list) do
		if not sp.carrier then
			local id = breeding.family(sp.id)
			if not by[id] then
				by[id] = { id = id, name = (species.by_id(id) or sp).name, kinds = {} }
				families[#families + 1] = by[id]
			end
			local kinds = by[id].kinds
			kinds[#kinds + 1] = sp
			total = total + 1
		end
	end
	return families, total
end

local function had_of(f, had, say)
	local names = {}
	for _, sp in ipairs(f.kinds) do
		if had[sp.id] then names[#names + 1] = species.name(sp, say) end
	end
	return names
end

local function count(had)
	local n = 0
	for _, f in ipairs((all())) do n = n + #had_of(f, had) end
	return n, total
end

M.families, M.count = all, count  -- for the milestones (milestones.lua)

-- `text`, and when `new`: " New in your journal: 7 of 50 kinds.", as a sentence of its own; the first kind also says where
-- the journal is. `say`, here and below: words.lua's, of the player who reads it.
function M.news(say, text, had, new)
	if not new then return text end
	local n, of = count(had)
	return text .. (text:find("%.$") and " " or ". ") .. (n == 1
		and say("New in your journal: {n} of {all} kinds (/beastmaster journal).", { n = n, all = of })
		or say("New in your journal: {n} of {all} kinds.", { n = n, all = of }))
end

-- The whole journal of a player who has had `had` (kind -> true); `more`: lines under its first (the chat shows ten).
function M.text(say, had, more)
	local n, of = count(had)
	local lines = { say("Your journal: {n} of {all} kinds. /beastmaster journal <kind> shows its coats.", { n = n, all = of }), more }
	local missing = {}
	for _, f in ipairs((all())) do
		local names = had_of(f, had, say)
		if #names > 0 then
			lines[#lines + 1] = string.format("%s %d/%d: %s", say.known(f.name), #names, #f.kinds, table.concat(names, ", "))
		else
			missing[#missing + 1] = say.known(f.name)
		end
	end
	if #missing > 0 then lines[#lines + 1] = say("Not yet: {kinds}", { kinds = table.concat(missing, ", ") }) end
	return table.concat(lines, "\n")
end

local function coats(say, f, had)
	local lines = {}
	for _, k in ipairs(f.kinds) do
		local kind = species.name(k, say)
		lines[#lines + 1] = (had[k.id] and "[x] " or "[ ] ") .. (k.bred and say("{kind} (only born at a Breeding Den)", { kind = kind })
			or k.legend and say("{kind} (legendary)", { kind = kind }) or kind)
	end
	return table.concat(lines, "\n")
end

-- For the Beasts window: the heading and a row for each family ({text, tooltip = its coats}).
function M.rows(say, had)
	local n, of = count(had)
	local rows = { { heading = say("Journal: {n} of {all} kinds", { n = n, all = of }) } }
	for _, f in ipairs((all())) do
		local names = had_of(f, had, say)
		rows[#rows + 1] = { text = string.format("%s %d/%d%s", say.known(f.name), #names, #f.kinds,
			#names > 0 and ": " .. table.concat(names, ", ") or ""), tooltip = coats(say, f, had) }
	end
	return rows
end

-- For the window in the game's look: a line for each family ({k, v, tip}).
function M.lines(say, had)
	local lines = {}
	for i, f in ipairs((all())) do
		lines[i] = { k = say.known(f.name), v = string.format("%d/%d", #had_of(f, had), #f.kinds), tip = coats(say, f, had) }
	end
	return lines
end

-- "7 of 50 kinds".
function M.short(say, had)
	local n, of = count(had)
	return say("{n} of {all} kinds", { n = n, all = of })
end

-- The page of the family that a kind called `word` (its name or id, any case) belongs to.
function M.page(say, had, word)
	local w = word:lower()
	for _, f in ipairs((all())) do
		for _, sp in ipairs(f.kinds) do
			if sp.id == w or sp.name:lower() == w or species.name(sp, say):lower() == w then
				return string.format("%s %d/%d\n%s", say.known(f.name), #had_of(f, had), #f.kinds, coats(say, f, had))
			end
		end
	end
	return say("No kind of beast is called {word}.", { word = word })
end

return M
