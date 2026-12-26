-- The checks and the `like` shortcut of species_extra.lua's entries (species.lua reads the file).
local M = {}

local NEEDED = { "id", "name", "template", "graph" }
-- The abilities an entry may name (abilities.lua's list), and which of them are breaths.
M.ABILITIES = { hamstring = true, pin = true, rend = true, venom = true, sunder = true, frost = true, fire = true, poison = true }
M.BREATHS = { frost = true, fire = true, poison = true }

local function number(v) return type(v) == "number" and v > 0 and v < math.huge end

local function guid(v)
	return type(v) == "string" and v:match("^%x+%-%x+%-%x+%-%x+%-%x+$") ~= nil and #v == 36
end

local function factions(v)
	if type(v) ~= "table" or next(v) == nil then return false end
	for k, on in pairs(v) do
		if math.type(k) ~= "integer" or on ~= true then return false end
	end
	return true
end

local function breath(v)
	return type(v) == "table" and M.BREATHS[v[1]] == true and number(v[2]) and number(v[3])
end

local function chance(v) return type(v) == "number" and v >= 0 and v <= 1 end

local function bonus(v)
	if type(v) ~= "table" or type(v.runes) ~= "table" then return false end
	local lo, hi = v.runes[1], v.runes[2]
	return math.type(lo) == "integer" and math.type(hi) == "integer" and lo >= 1 and lo <= hi
		and chance(v.rune2) and chance(v.gear) and type(v.gear_rarity) == "string"
end

-- { [tier of armour] = template GUID } (look.lua)
local function armoured(v)
	if type(v) ~= "table" or next(v) == nil then return false end
	for tier, t in pairs(v) do
		if math.type(tier) ~= "integer" or tier < 1 or tier > 3 or not guid(t) then return false end
	end
	return true
end

local cut = require("text").cut
local NAME_MAX = 20

local NUMBER = { number, "must be a number above 0" }
local FLAG = { function(v) return type(v) == "boolean" end, "must be true or false" }
local TEXT = { function(v) return type(v) == "string" and v ~= "" and not v:find("%c") end, "must be text" }
local GUID = { guid, "must be a GUID" }

local FIELDS = {
	id = TEXT, name = TEXT, plural = TEXT, pack = TEXT, bait = TEXT, family = TEXT, ability = TEXT, creature = TEXT,
	colour_of = TEXT, rare_of = TEXT, like = TEXT, harness = TEXT, harness_word = TEXT,
	template = GUID, graph = GUID, also = GUID, young = GUID, model = GUID,
	scale = NUMBER, min_scale = NUMBER, max_scale = NUMBER, health_mul = NUMBER, role_health = NUMBER,
	role_damage = NUMBER, chance = NUMBER,
	tank = FLAG, sleeps = FLAG, stays = FLAG, small = FLAG, carrier = FLAG, legend = FLAG, bred = FLAG, wilds = FLAG,
	factions = { factions, "must look like { [6] = true }" },
	breath = { breath, 'must look like { "fire", 1.0, 0.8 }' },
	armoured = { armoured, 'must look like { [1] = "<GUID>" } (1 hide, 2 bone, 3 metal)' },
	bonus = { bonus, 'must look like { runes = { 3, 5 }, rune2 = 0.1, gear = 0.05, gear_rarity = "epic" }' },
}

local function sorted_keys(t)
	local keys = {}
	for k in pairs(t) do keys[#keys + 1] = tostring(k) end
	table.sort(keys)
	return keys
end

-- What `like` takes over: how the kind plays. What tells a wild one apart goes along only with its graph.
local PLAYS = { "role_health", "role_damage", "health_mul", "tank", "sleeps", "stays", "small", "bait" }
local KNOWN_BY = { "also", "factions", "min_scale", "max_scale" }

-- Fills `s` from the beast its `like` names. Returns why not, or nil and a warning (or nil).
local function fill(s, by_id)
	if s.like == nil then return nil end
	if type(s.like) ~= "string" then return "like must be text" end
	local from = by_id[s.like:lower()]
	if not from then return "like names no beast (" .. s.like .. ")" end
	if from.carrier then return "like names a pack beast (" .. from.id .. ")" end
	for _, key in ipairs(PLAYS) do
		if s[key] == nil then s[key] = from[key] end
	end
	s.ability_like = from.id  -- abilities.lua: unless the entry has an ability or a breath of its own
	if s.bait == nil then s.bait_like = from.bait_like or from.id end  -- the other's bait is a setting
	if s.graph ~= nil then return nil end
	s.graph = from.graph
	local own = s.factions ~= nil or s.min_scale ~= nil or s.max_scale ~= nil
	if own then
		-- a size of its own replaces both of the other's limits
		if s.factions == nil then s.factions = from.factions end
		return nil
	end
	for _, key in ipairs(KNOWN_BY) do s[key] = from[key] end
	s.unseen = true
	return nil, string.format("runs the %s's graph and gives no min_scale, max_scale or factions: a wild one is taken for a %s",
		from.name:lower(), from.name:lower())
end

-- Checks entry `s` against the beasts known so far (`by_id`) and fills it in. Returns why it cannot be used, or nil and
-- the list of things worth a line in the log.
function M.entry(s, by_id)
	if type(s) ~= "table" then return "not a table" end
	local said = {}
	local why, warn = fill(s, by_id)
	if why then return why end
	for _, key in ipairs(NEEDED) do
		if s[key] == nil or s[key] == "" then return "it has no " .. key end
	end
	for _, key in ipairs(sorted_keys(s)) do
		local rule = FIELDS[key]
		if rule and not rule[1](s[key]) then return key .. " " .. rule[2] end
		if not rule and key ~= "bait_like" and key ~= "ability_like" and key ~= "unseen" then
			said[#said + 1] = "has a field Beastmaster does not know: " .. key
		end
	end
	-- the id is one word of a line in the world's data (roster.lua)
	if s.id:find("[^%w_%-]") then return "its id may only have letters, digits, _ and -" end
	if by_id[s.id:lower()] then return "the id " .. s.id .. " is taken" end
	for _, key in ipairs({ "colour_of", "rare_of" }) do
		if s[key] and not by_id[s[key]] then return key .. " names no beast (" .. s[key] .. ")" end
	end
	if s.legend and not s.colour_of then return "a legend needs colour_of" end
	if s.rare_of and not s.chance then return "rare_of needs chance" end
	if s.ability and not M.ABILITIES[s.ability] then
		return "ability names none of Beastmaster's (" .. s.ability .. ")"
	end
	if #s.name > NAME_MAX then  -- a tamed one gets it as its name
		s.name = cut(s.name, NAME_MAX)
		said[#said + 1] = "has a name over " .. NAME_MAX .. " characters: cut to " .. s.name
	end
	if warn then said[#said + 1] = warn end
	return nil, said
end

return M
