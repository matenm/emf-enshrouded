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

local function had_of(f, had)
	local names = {}
	for _, sp in ipairs(f.kinds) do
		if had[sp.id] then names[#names + 1] = sp.name end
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
-- the journal is.
function M.news(text, had, new)
	if not new then return text end
	local n, of = count(had)
	return text .. (text:find("%.$") and "" or ".") .. string.format(" New in your journal: %d of %d kinds%s.", n, of,
		n == 1 and " (/beastmaster journal)" or "")
end

-- The whole journal of a player who has had `had` (kind -> true); `more`: lines under its first (the chat shows ten).
function M.text(had, more)
	local lines = { string.format("Your journal: %d of %d kinds. /beastmaster journal <kind> shows its coats.", count(had)), more }
	local missing = {}
	for _, f in ipairs((all())) do
		local names = had_of(f, had)
		if #names > 0 then
			lines[#lines + 1] = string.format("%s %d/%d: %s", f.name, #names, #f.kinds, table.concat(names, ", "))
		else
			missing[#missing + 1] = f.name
		end
	end
	if #missing > 0 then lines[#lines + 1] = "Not yet: " .. table.concat(missing, ", ") end
	return table.concat(lines, "\n")
end

local function coats(f, had)
	local lines = {}
	for _, k in ipairs(f.kinds) do
		lines[#lines + 1] = (had[k.id] and "[x] " or "[ ] ") .. k.name .. (k.bred and " (only born at a Breeding Den)" or k.legend and " (legendary)" or "")
	end
	return table.concat(lines, "\n")
end

-- For the Beasts window: the heading and a row for each family ({text, tooltip = its coats}).
function M.rows(had)
	local rows = { { heading = string.format("Journal: %d of %d kinds", count(had)) } }
	for _, f in ipairs((all())) do
		local names = had_of(f, had)
		rows[#rows + 1] = { text = string.format("%s %d/%d%s", f.name, #names, #f.kinds,
			#names > 0 and ": " .. table.concat(names, ", ") or ""), tooltip = coats(f, had) }
	end
	return rows
end

-- For the window in the game's look: a line for each family ({k, v, tip}).
function M.lines(had)
	local lines = {}
	for i, f in ipairs((all())) do
		lines[i] = { k = f.name, v = string.format("%d/%d", #had_of(f, had), #f.kinds), tip = coats(f, had) }
	end
	return lines
end

-- "7 of 50 kinds".
function M.short(had)
	return string.format("%d of %d kinds", count(had))
end

-- The page of the family that a kind called `word` (its name or id, any case) belongs to.
function M.page(had, word)
	local w = word:lower()
	for _, f in ipairs((all())) do
		for _, sp in ipairs(f.kinds) do
			if sp.id == w or sp.name:lower() == w then
				return string.format("%s %d/%d\n%s", f.name, #had_of(f, had), #f.kinds, coats(f, had))
			end
		end
	end
	return "No kind of beast is called " .. word .. "."
end

return M
