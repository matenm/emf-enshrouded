-- Every player's collection of tamed beasts and their mode, kept with the world (one line per beast, one per mode):
--   b <account> <species> <rest seconds left> <out 0|1> <name>
--   m <account> <passive|assist|defending|aggressive>
--   y <account> <loyalty points> <name>   (a beast with points; none: 0)
--   a <account> <name>                    (an active beast: in one of its owner's active slots)
--   s 1                                   (the world uses a stable: from then on only active beasts are called; stable.lua)
--   t <account> <talent:points,...> <name> (a beast's talent points spent: "strength:2,guard:1", talents.lua)
--   g <account> <fraction> <x,y,z> <name>  (a beast in training at the Training Grounds at x,y,z, with the fraction of
--                                           a loyalty point it has earned there: training.lua)
--   o <account> <finds> <name>  (what it found at home and nobody took yet: finds.lua)
--   z <account> <hunt|forage|gather> <name>  (what it brings when that is not its kind's own: finds.lua)
--   x <account> <text>  (something they missed while away: welcome.lua)
--   l <account> <name>  (it was an alpha in the wild: replace.lua)
--   n <account> <nature> <quirks,...|-> <retrained> <name>  (its nature, quirks and when it was retrained: nature.lua)
--   h <account> <happy s> <armour tier> <share left> <name>  (treats and armour: care.lua)
--   w <account> <game hours> <den|-> <name>  (a young one: until it is grown, the Breeding Den it lives at: breeding.lua)
--   j <account> <game hours> <name>       (it rests from pairing)
--   f <account> <tree> <name>             (its parents: breeding.lua's format_tree)
--   p <account> <t|b> <account> <name>    (tamed or bred, and by whom: a gift keeps it)
--   fm <account> <mode> <name>             (its own way of fighting: modes.lua)
--   sh <account> <name>                   (its owner lets other players ride it: sharing.lua)
--   lh <account> <x,y,z,yaw,x,z> <name>    (its own place in the base, which way it faces, the flame altar: live.lua)
--   rt <account> <treats> <name>           (the treats it had since it fell, while it rests: care.lua)
--   dd <account> <day|-> <title|-> <what:number,...|-> <name>  (what it did, and its title: deeds.lua)
--   u <account> <kind,...>                (the kinds of beast they have had: journal.lua)
--   lg <account> <code>                   (the language their game said it has, of a player with beasts or news: words.lua)
-- account is world:account's text ("0x" + 16 hex digits); the name is last and may hold spaces. A player without an m
-- line is defending.
local modes = require("modes")
local talents = require("talents")
local nature = require("nature")
local care = require("care")
local breeding = require("breeding")
local deeds = require("deeds")
local cut = require("text").cut
local words = require("words")

local M = {}
local R = {}
R.__index = R

M.MODES = modes.LIST
local JOB = { hunt = true, forage = true, gather = true }  -- finds.lua's

function M.new()
	return setmetatable({ by = {}, modes = {}, tips = {}, missed = {}, falls = {}, had = {}, langs = {}, has_stable = false }, R)
end

-- Whether the world has had a stable (it stays so).
function R:stabled()
	return self.has_stable
end

function R:set_stabled()
	self.has_stable = true
end

-- How a player's beasts fight: passive, assist, defending (the first) or aggressive; with `beast`, how that one does (its
-- own mode, else the others').
function R:mode(account, beast)
	return beast and beast.mode or self.modes[account] or "defending"
end

-- Sets it; false for a word that is not a mode.
function R:set_mode(account, mode)
	if not modes.IS[mode] then return false end
	self.modes[account] = mode ~= "defending" and mode or nil
	return true
end

function R:list(account)
	return self.by[account] or {}
end

local function taken(list, name)
	for _, b in ipairs(list) do
		if b.name:lower() == name:lower() then return true end
	end
	return false
end

-- `account` has a beast of `kind` now; true when it is their first of it.
function R:met(account, kind)
	local had = self.had[account] or {}
	self.had[account] = had
	if had[kind] then return false end
	had[kind] = true
	return true
end

-- The kinds `account` has had: kind -> true.
function R:kinds(account)
	return self.had[account] or {}
end

-- Adds a beast (its `first`: the first of its kind that `account` has); nil and why when the collection holds `max` already.
function R:add(account, species_id, base_name, max, say)
	local list = self.by[account] or {}
	if #list >= max then return nil, (say or words.speaker())("the collection is full ({n} beasts)", { n = max }) end
	local name, n = base_name, 1
	while taken(list, name) do
		n = n + 1
		name = base_name .. " " .. n
	end
	local beast = { species = species_id, name = name, rest = 0, out = false, points = 0,
		first = self:met(account, species_id) }
	list[#list + 1] = beast
	self.by[account] = list
	return beast
end

-- By position in the list (1..n) or by name (any case).
function R:find(account, key)
	local list = self.by[account] or {}
	local n = tonumber(key)
	if n then return list[n] end
	if not key then return nil end
	for _, b in ipairs(list) do
		if b.name:lower() == tostring(key):lower() then return b end
	end
	return nil
end

-- Renames a beast: 1-20 printable characters (trimmed), not a number or "all" (commands take a beast's number, and
-- dismiss takes all), not a name the collection has (any case). Nil and why when not.
function R:rename(account, beast, new_name, say)
	say = say or words.speaker()
	local name = tostring(new_name or ""):match("^%s*(.-)%s*$")
	if #name < 1 or #name > 20 or name:find("%c") then return nil, say("A name is 1-20 characters.") end
	if tonumber(name) or name:lower() == "all" then return nil, say("A name cannot be a number or \"all\".") end
	for _, b in ipairs(self.by[account] or {}) do
		if b ~= beast and b.name:lower() == name:lower() then return nil, say("The name {name} is taken.", { name = name }) end
	end
	beast.name = name
	return true
end

function R:remove(account, beast)
	local list = self.by[account] or {}
	for i, b in ipairs(list) do
		if b == beast then
			table.remove(list, i)
			return true
		end
	end
	return false
end

-- `beast` goes from `from`'s collection to `to`'s, stabled, under a name free there.
function R:hand_over(from, to, beast)
	if not self:remove(from, beast) then return false end
	local list = self.by[to] or {}
	local base, name, n = beast.name, beast.name, 1
	while taken(list, name) do
		n = n + 1
		local tail = " " .. n
		name = cut(base, 20 - #tail) .. tail
	end
	beast.name, beast.active, beast.mode, beast.shared, beast.place = name, nil, nil, nil, nil
	beast.first = self:met(to, beast.species)
	list[#list + 1] = beast
	self.by[to] = list
	return true
end

-- Where `beast` of `account` comes from, for its card; nil for one of an older save.
function M.origin_text(beast, account, say)
	local o = beast.origin
	if not o then return nil end
	say = say or words.speaker()
	if o.by ~= account then
		return o.how == "b" and say("A gift, bred by a friend") or say("A gift, tamed by a friend")
	end
	return o.how == "b" and say("Bred by you") or say("Tamed by you")
end

function R:accounts()
	local out = {}
	for account in pairs(self.by) do out[#out + 1] = account end
	table.sort(out)
	return out
end

function R:serialize()
	local lines = {}
	local moded = {}
	for account in pairs(self.modes) do moded[#moded + 1] = account end
	table.sort(moded)
	for _, account in ipairs(moded) do lines[#lines + 1] = string.format("m %s %s", account, self.modes[account]) end
	for _, account in ipairs(self:accounts()) do
		for _, b in ipairs(self.by[account]) do
			lines[#lines + 1] = string.format("b %s %s %d %d %s", account, b.species, math.max(0, math.ceil(b.rest)),
				b.out and 1 or 0, b.name)
		end
	end
	for _, account in ipairs(self:accounts()) do
		for _, b in ipairs(self.by[account]) do
			if (b.points or 0) > 0 then lines[#lines + 1] = string.format("y %s %d %s", account, b.points, b.name) end
			if b.active then lines[#lines + 1] = string.format("a %s %s", account, b.name) end
			local spent = talents.format(b)
			if spent then lines[#lines + 1] = string.format("t %s %s %s", account, spent, b.name) end
			local character = nature.format(b)
			if character then lines[#lines + 1] = string.format("n %s %s %s", account, character, b.name) end
			local cared = care.format(b)
			if cared then lines[#lines + 1] = string.format("h %s %s %s", account, cared, b.name) end
			if (b.found or 0) > 0 then lines[#lines + 1] = string.format("o %s %d %s", account, b.found, b.name) end
			if b.alpha then lines[#lines + 1] = string.format("l %s %s", account, b.name) end
			if b.body and b.entity == b.body.id then  -- its creature in the world, for a reload of the script (pack.lua)
				lines[#lines + 1] = string.format("v %s %d %d %s", account, b.body.id, b.body.stamp, b.name)
			end
			if b.young then lines[#lines + 1] = string.format("w %s %.2f %s %s", account, b.young, b.den or "-", b.name) end
			if b.tired then lines[#lines + 1] = string.format("j %s %.2f %s", account, b.tired, b.name) end
			if b.family_tree then
				lines[#lines + 1] = string.format("f %s %s %s", account, breeding.format_tree(b.family_tree), b.name)
			end
			if b.mode then lines[#lines + 1] = string.format("fm %s %s %s", account, b.mode, b.name) end
			local did = deeds.format(b)
			if did then lines[#lines + 1] = string.format("dd %s %s %s", account, did, b.name) end
			if b.shared then lines[#lines + 1] = string.format("sh %s %s", account, b.name) end
			local at = b.place
			if at then
				lines[#lines + 1] = string.format("lh %s %.2f,%.2f,%.2f,%.0f,%.2f,%.2f %s", account, at.x, at.y, at.z, at.yaw, at.ax, at.az, b.name)
			end
			if b.rest > 0 and (b.eased or 0) > 0 then lines[#lines + 1] = string.format("rt %s %d %s", account, b.eased, b.name) end
			if b.job then lines[#lines + 1] = string.format("z %s %s %s", account, b.job, b.name) end
			if b.origin then lines[#lines + 1] = string.format("p %s %s %s %s", account, b.origin.how, b.origin.by, b.name) end
			if b.training then
				lines[#lines + 1] = string.format("g %s %.4f %s %s", account, b.trained or 0, b.training, b.name)
			end
		end
	end
	local tipped = {}
	for account in pairs(self.tips) do tipped[#tipped + 1] = account end
	table.sort(tipped)
	for _, account in ipairs(tipped) do lines[#lines + 1] = string.format("i %s %s", account, self.tips[account]) end
	for _, f in ipairs(self.falls) do lines[#lines + 1] = string.format("x %s %s", f.account, f.text) end
	local away = {}
	for account in pairs(self.missed) do away[#away + 1] = account end
	table.sort(away)
	for _, account in ipairs(away) do
		for _, text in ipairs(self.missed[account]) do lines[#lines + 1] = string.format("x %s %s", account, text) end
	end
	local met = {}
	for account in pairs(self.had) do met[#met + 1] = account end
	table.sort(met)
	for _, account in ipairs(met) do
		local kinds = {}
		for kind in pairs(self.had[account]) do kinds[#kinds + 1] = kind end
		table.sort(kinds)
		lines[#lines + 1] = string.format("u %s %s", account, table.concat(kinds, ","))
	end
	local speak = {}
	for account in pairs(words.told) do
		if #self:list(account) > 0 or self.missed[account] then speak[#speak + 1] = account end
	end
	table.sort(speak)
	for _, account in ipairs(speak) do lines[#lines + 1] = string.format("lg %s %s", account, words.told[account]) end
	if self.has_stable then lines[#lines + 1] = "s 1" end
	return table.concat(lines, "\n")
end

-- species saved by an earlier version that this one does not have: the beast loads as the species it was made from
-- (Beastmaster 1.1's panther was a small sabretooth)
local RETIRED = { panther = "sabretooth" }

-- The place in an lh line's field, or nil when it is not one.
local function place_of(field)
	local n = {}
	for word in (field .. ","):gmatch("([^,]*),") do
		local v = word:match("^%-?%d+%.?%d*$") and tonumber(word)
		if not v or math.abs(v) > 1e6 then return nil end
		n[#n + 1] = v
	end
	return #n == 6 and { x = n[1], y = n[2], z = n[3], yaw = n[4], ax = n[5], az = n[6] } or nil
end

function M.parse(text)
	local r = M.new()
	local loyal = {}  -- y lines, applied once every beast is read
	local active = {}  -- a lines, the same
	local alphas = {}  -- l lines, the same
	local found = {}   -- o lines, the same
	local bodies = {}  -- v lines, the same
	local spent = {}   -- t lines, the same
	local trains = {}  -- g lines, the same
	local natures = {}  -- n lines, the same
	local cared = {}    -- h lines, the same
	local bred = {}     -- w, j, f, p, z, fm, sh, lh and dd lines, the same: {account, name, field = value}
	for line in (text or ""):gmatch("[^\r\n]+") do
		local y_account, points, y_name = line:match("^y (%S+) (%d+) (.+)$")
		if y_account then loyal[#loyal + 1] = { y_account, tonumber(points), y_name } end
		local a_account, a_name = line:match("^a (%S+) (.+)$")
		if a_account then active[#active + 1] = { a_account, a_name } end
		local q_account, q_n, q_name = line:match("^o (%S+) (%d+) (.+)$")
		if q_account then found[#found + 1] = { q_account, tonumber(q_n), q_name } end
		local v_account, v_id, v_stamp, v_name = line:match("^v (%S+) (%d+) (%d+) (.+)$")
		if v_account then
			bodies[#bodies + 1] = { v_account, { id = math.tointeger(v_id), stamp = math.tointeger(v_stamp) }, v_name }
		end
		local l_account, l_name = line:match("^l (%S+) (.+)$")
		if l_account then alphas[#alphas + 1] = { l_account, l_name } end
		local t_account, t_points, t_name = line:match("^t (%S+) (%S+) (.+)$")
		local t_spent = t_account and talents.parse(t_points)
		if t_spent then spent[#spent + 1] = { t_account, t_spent, t_name } end  -- a field with no known talent: no line
		local g_account, g_fraction, g_key, g_name = line:match("^g (%S+) (%S+) (%S+) (.+)$")
		if g_account and tonumber(g_fraction) and g_key:match("^%-?[%d.]+,%-?[%d.]+,%-?[%d.]+$") then
			trains[#trains + 1] = { g_account, tonumber(g_fraction), g_key, g_name }
		end
		local n_account, n_id, n_quirks, n_at, n_name = line:match("^n (%S+) (%S+) (%S+) (%d+) (.+)$")
		local n = n_account and nature.parse(n_id, n_quirks, n_at)
		if n then natures[#natures + 1] = { n_account, n, n_name } end
		local c_account, c_happy, c_tier, c_plate, c_name = line:match("^h (%S+) (%d+) (%d+) ([%d.]+) (.+)$")
		local c = c_account and care.parse(c_happy, c_tier, c_plate)
		if c then cared[#cared + 1] = { c_account, c, c_name } end
		local w_account, w_hours, w_den, w_name = line:match("^w (%S+) ([%d.]+) (%S+) (.+)$")
		if w_account and (tonumber(w_hours) or 0) > 0 then
			bred[#bred + 1] = { w_account, w_name, young = tonumber(w_hours), den = w_den ~= "-" and w_den or nil }
		end
		local j_account, j_hours, j_name = line:match("^j (%S+) ([%d.]+) (.+)$")
		if j_account and (tonumber(j_hours) or 0) > 0 then bred[#bred + 1] = { j_account, j_name, tired = tonumber(j_hours) } end
		local f_account, f_tree, f_name = line:match("^f (%S+) (%S+) (.+)$")
		local tree = f_account and breeding.parse_tree(f_tree)
		if tree then bred[#bred + 1] = { f_account, f_name, family_tree = tree } end
		local p_account, p_how, p_by, p_name = line:match("^p (%S+) ([tb]) (%S+) (.+)$")
		if p_account then bred[#bred + 1] = { p_account, p_name, origin = { how = p_how, by = p_by } } end
		local z_account, z_job, z_name = line:match("^z (%S+) (%l+) (.+)$")
		if z_account and JOB[z_job] then bred[#bred + 1] = { z_account, z_name, job = z_job } end
		local o_account, o_mode, o_name = line:match("^fm (%S+) (%l+) (.+)$")
		if o_account and modes.IS[o_mode] then bred[#bred + 1] = { o_account, o_name, mode = o_mode } end
		local e_account, e_name = line:match("^sh (%S+) (.+)$")
		if e_account then bred[#bred + 1] = { e_account, e_name, shared = true } end
		local h_account, h_at, h_name = line:match("^lh (%S+) (%S+) (.+)$")
		local place = h_account and place_of(h_at)
		if place then bred[#bred + 1] = { h_account, h_name, place = place } end
		local r_account, e_treats, r_name = line:match("^rt (%S+) (%d) (.+)$")
		if r_account then bred[#bred + 1] = { r_account, r_name, eased = tonumber(e_treats) } end
		local d_account, d_day, d_title, d_counts, d_name = line:match("^dd (%S+) (%S+) (%S+) (%S+) (.+)$")
		if d_account then bred[#bred + 1] = { d_account, d_name, deeds = deeds.parse(d_day, d_title, d_counts) } end
		if line == "s 1" then r.has_stable = true end
		local i_account, i_told = line:match("^i (%S+) (%l+)$")
		if i_account then r.tips[i_account] = i_told end  -- the tips told (tips.lua)
		local x_account, x_text = line:match("^x (%S+) (.+)$")
		if x_account then  -- what they missed while away (welcome.lua)
			r.missed[x_account] = r.missed[x_account] or {}
			table.insert(r.missed[x_account], x_text)
		end
		local lg_account, lg_code = line:match("^lg (%S+) (%S+)$")
		if lg_account then r.langs[lg_account] = lg_code end
		local u_account, u_kinds = line:match("^u (%S+) (%S+)$")
		for kind in (u_kinds or ""):gmatch("[%w_%-]+") do r:met(u_account, kind) end
		local m_account, mode = line:match("^m (%S+) (%S+)$")
		if m_account then r:set_mode(m_account, mode) end
		local account, species, rest, out, name = line:match("^b (%S+) (%S+) (%d+) ([01]) (.+)$")
		if account then
			local list = r.by[account] or {}
			species = RETIRED[species] or species
			list[#list + 1] = { species = species, name = name, rest = tonumber(rest), out = out == "1", points = 0 }
			r.by[account] = list
			r:met(account, species)
		end
	end
	for _, y in ipairs(loyal) do  -- by name only (a name that looks like a number is not a place in the list)
		for _, b in ipairs(r.by[y[1]] or {}) do
			if b.name == y[3] then b.points = y[2] end
		end
	end
	for _, a in ipairs(active) do
		for _, b in ipairs(r.by[a[1]] or {}) do
			if b.name == a[2] then b.active = true end
		end
	end
	for _, t in ipairs(spent) do
		for _, b in ipairs(r.by[t[1]] or {}) do
			if b.name == t[3] then b.talents = t[2] end
		end
	end
	for _, q in ipairs(found) do
		for _, b in ipairs(r.by[q[1]] or {}) do
			if b.name == q[3] then b.found = q[2] end
		end
	end
	for _, v in ipairs(bodies) do
		for _, b in ipairs(r.by[v[1]] or {}) do
			if b.name == v[3] and v[2].id and v[2].stamp then b.left = v[2] end
		end
	end
	for _, l in ipairs(alphas) do
		for _, b in ipairs(r.by[l[1]] or {}) do
			if b.name == l[2] then b.alpha = true end
		end
	end
	for _, n in ipairs(natures) do
		for _, b in ipairs(r.by[n[1]] or {}) do
			if b.name == n[3] then b.nature, b.quirks, b.retrained = n[2].nature, n[2].quirks, n[2].retrained end
		end
	end
	for _, c in ipairs(cared) do
		for _, b in ipairs(r.by[c[1]] or {}) do
			if b.name == c[3] then b.happy, b.armour, b.plate = c[2].happy, c[2].armour, c[2].plate end
		end
	end
	for _, x in ipairs(bred) do
		for _, b in ipairs(r.by[x[1]] or {}) do
			if b.name == x[2] then
				for _, field in ipairs({ "young", "den", "tired", "family_tree", "origin", "job", "mode", "shared", "eased", "place", "deeds" }) do b[field] = x[field] or b[field] end
			end
		end
	end
	for _, g in ipairs(trains) do
		for _, b in ipairs(r.by[g[1]] or {}) do
			if b.name == g[4] and not b.out then b.training, b.trained = g[3], math.max(0, math.min(g[2], 1)) end
		end
	end
	return r
end

return M
