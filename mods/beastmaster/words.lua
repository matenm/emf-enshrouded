-- The texts in the player's language. The English text stays where it is used and is its own key; languages/<code>.txt
-- (languages/de.txt, or pt_br.txt before pt.txt) has the translations, and what it lacks or has wrong is shown in
-- English: nothing in such a file can raise an error.
--   local say = words.of(player, account)
--   say("{name} rests.", { name = b.name })
--   say.n(#list, "{names} comes.", "{names} come.", { names = names })   (one, many; {n} is the count)
--   say.list(names)                                                       "Fang, Rex and Tusk"
--   name = words.mark("Strength")  ...  say.known(t.name)                 a text that stands in a table
-- The names `say` and `mark` and the texts written out in the call are what tools/beastmaster_texts.py finds them by.
-- MODDING.md ("Translating") has the file's form.
local M = { told = {} }  -- told: account -> the language that player's game gave (M.heard)

-- Which of "one", "few" and "many" goes with a count, by language; the others say "one" for 1 only, as English does.
local function slavic(n)
	local d, h = n % 10, n % 100
	return d >= 2 and d <= 4 and (h < 12 or h > 14) and "few" or "many"
end
local function east(n) return n % 10 == 1 and n % 100 ~= 11 and "one" or slavic(n) end
local function always() return "many" end
local FORM = {
	pl = function(n) return n == 1 and "one" or slavic(n) end,
	ru = east, uk = east,
	cs = function(n) return n == 1 and "one" or n >= 2 and n <= 4 and "few" or "many" end,
	ro = function(n) return n == 1 and "one" or (n == 0 or n % 100 >= 1 and n % 100 <= 19) and "few" or "many" end,
	fr = function(n) return n < 2 and "one" or "many" end,
	ja = always, ko = always, zh = always, th = always, vi = always, id = always, ms = always,
}
local function english(n) return n == 1 and "one" or "many" end

local SAME = { nb = "no" }  -- the game's nb_no and no_no read one file

function M.mark(text) return text end

-- `text` with `values` in its {places} (a whole number without ".0"); a place without a value stays as it is.
local function fill(text, values)
	if not values then return text end
	return (text:gsub("{(%w+)}", function(k)
		local v = values[k]
		if math.type(v) == "float" and v % 1 == 0 then v = math.tointeger(v) or v end
		return v ~= nil and tostring(v) or nil
	end))
end

-- Why `text` cannot stand for the English `key`, or nil: a place too many, or one left out. `one`: the form for 1, which
-- may do without {n} ("a beast comes").
local function wrong(text, key, one)
	if not utf8.len(text) then return "not UTF-8" end
	for place in text:gmatch("{(%w+)}") do
		if not key:find("{" .. place .. "}", 1, true) then return "{" .. place .. "} is not in the English text" end
	end
	for place in key:gmatch("{(%w+)}") do
		if not (one and place == "n") and not text:find("{" .. place .. "}", 1, true) then return "{" .. place .. "} is missing" end
	end
end

-- The translations in `content`, a language file's text: English text -> { one, few, many } (a text without a count has
-- only "many"), a form with a mistake false (it is shown in English); and a list of what was left out.
function M.parse(content)
	local out, bad = {}, {}
	local key, number = nil, 0
	for line in (content:gsub("^\xEF\xBB\xBF", "") .. "\n"):gmatch("(.-)\r?\n") do
		number = number + 1
		local tag, text = line:match("^%s*(%a+)%s*:%s*(.-)%s*$")
		text = text and text:gsub("\\n", "\n")
		if tag == "en" then
			key = text
		elseif tag == "to" or tag == "one" or tag == "few" or tag == "many" then
			local form = tag == "to" and "many" or tag
			local why = not key and "no English text before it" or text ~= "" and wrong(text, key, form == "one")
			if why then bad[#bad + 1] = string.format("line %d: %s", number, why) end
			if key and text ~= "" then
				out[key] = out[key] or {}
				out[key][form] = not why and text or out[key][form] or false
			end
		elseif line:find("%S") and not line:find("^%s*#") then
			bad[#bad + 1] = string.format("line %d: starts with none of en: to: one: few: many: #", number)
		end
	end
	return out, bad
end

-- Adds languages/<name>.txt to `texts`.
local function read(name, texts)
	local ok, err = pcall(function()
		local f = io.open(emf.dir .. "/languages/" .. name .. ".txt", "rb")
		if not f then return end
		local content = f:read("a")
		f:close()
		local found, bad = M.parse(content or "")
		for k, forms in pairs(found) do
			texts[k] = texts[k] or {}
			for form, v in pairs(forms) do texts[k][form] = v or texts[k][form] or false end
		end
		if #bad > 0 then
			emf.log(string.format("languages/%s.txt: %d lines not used: %s", name, #bad, table.concat(bad, "; ", 1, math.min(#bad, 5))))
		end
	end)
	if not ok then emf.log("languages/" .. name .. ".txt could not be read: " .. tostring(err)) end
end

local speakers = {}  -- language code -> its say

-- The say of a language ("de_de"; nil or one without a file: English).
function M.speaker(code)
	code = type(code) == "string" and #code <= 8 and code:match("^%l%l_%w+$") or "en_us"
	if speakers[code] then return speakers[code] end
	local first, texts = code:sub(1, 2), {}
	first = SAME[first] or first
	if first ~= "en" then
		read(first, texts)
		read(code, texts)
	end
	local form = FORM[first] or english
	local function plain(text, values) return fill(texts[text] and texts[text].many or text, values) end
	local say
	say = setmetatable({
		n = function(n, one, many, values)
			local t = { n = n }
			for k, v in pairs(values or {}) do t[k] = v end
			local own = texts[many] or {}
			local text = own[form(n)]
			if text == nil then text = own.many end
			return fill(text or n == 1 and one or many, t)
		end,
		list = function(names)
			if #names < 2 then return names[1] end
			return say("{names} and {last}", { names = table.concat(names, ", ", 1, #names - 1), last = names[#names] })
		end,
		known = plain,
	}, { __call = function(_, text, values) return plain(text, values) end })
	speakers[code] = say
	return say
end

-- The languages the game has. Only one of these is taken from another player's game.
M.CODES = {}
for code in ("en_us en_gb de_de nl_nl fr_fr it_it es_es es_mx ru_ru pl_pl ja_jp id_id ko_kr ms_my pt_pt pt_br th_th tr_tr vi_vn " ..
	"zh_cn zh_tw fr_ca es_419 bg_bg cs_cz da_dk fi_fi el_gr hu_hu no_no nb_no ro_ro sv_se uk_ua"):gmatch("%S+") do M.CODES[code] = true end

-- The language of `account`'s game, as that game says it (remote.lua). It is kept while they are away: what waits for
-- them is written in it too, and the world's save has it (roster.lua).
function M.heard(account, code) M.told[account] = M.CODES[code] and code or nil end

-- The languages a save has (account -> code): only for those whose game has not said it since this script was loaded.
function M.recall(saved)
	for account, code in pairs(saved) do
		if not M.told[account] then M.heard(account, code) end
	end
end

-- The say for `player` (entity) of `account`: the game's own language for the player at this game, what their game said
-- for one who joined; English until that is known.
function M.of(player, account)
	local here = player and player ~= 0 and player == emf.local_player() and emf.language
	return M.speaker(here and emf.language() or account and M.told[account])
end

return M
