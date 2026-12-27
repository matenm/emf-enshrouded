-- Breeding: two beasts of one family (a kind and its coats: a wolf and a white wolf) of one player, both at loyalty
-- MIN_LOYALTY or more, paired at a Breeding Den (the beasts pack's; stable.lua S:dens()) for TREATS of their bait each.
--   After breeding_hours game hours with their owner in the world a young one is born: it takes a place in the
--   collection (with no free place it waits until there is one) and its parents rest from pairing for REST_H game hours.
--   A Den holds one pair, all players together, and YOUNG_ROOM young ones; the pair stays there, and cannot be called,
--   until the birth or until it is parted (the treats are gone; when its Den is taken down its player gets them back).
--   What it inherits (M.inherit; forecast.lua tells the chances before): its kind is one parent's, half and half,
--   or 1 time in 20 another coat of the family;
--   of parents in two different coats, 1 time in 12 a coat that is only born (species_wilds.lua's `bred`);
--   its nature a parent's 7 times in 10, else rolled; each quirk of its parents 1 time in 2, at most two, a good one
--   before a bad one about the same thing.
--   A young one lives at the Den it was born at (at home in the stable when that is gone) and is only looked at, petted
--   and given treats until it is grown, after growing_hours game hours with its owner in the world: it gets bigger in
--   steps (M.size), and starts at loyalty GROWN_LOYALTY.
--   The game hours are game_clock.lua's. The setting `breeding` off: no new pairs; what has begun goes on.
-- Kept on a beast (roster.lua's w, j and f lines): young (game hours until it is grown), den (its Den's key), tired (game
-- hours until it can pair again), family_tree (its parents: two of {species, name, family_tree}, M.DEPTH deep). Kept by
-- this module: the pairs (e lines), the treats owed to players ("bt <account> <kind they were for> <count>") and the known
-- Dens (d lines, known.lua).
-- M.new(env) where env has: now(world), setting(key), beasts() (the roster), dens() (the Dens found now), present()
-- (account -> player entity), place_free(world, account, player) (room for one more beast), pay(world, player, account,
-- beast, count, done, refused) (treats for a beast; nil, or why not), refund(world, player, beast, count) (true
-- when they were given), ready(world, player) (their character is loaded),
-- tell(world, player, text), missed(account, text) (for an owner who is not in the world), save(), log(text), changed(world, beast) (it moved or grew: shown again), random (optional),
-- rest_less(account) (optional: game hours their parents rest less).
local species = require("species")
local pace_mod = require("pace")
local nature = require("nature")
local words_mod = require("words")
local loyalty = require("loyalty")
local known_mod = require("known")
local clock_mod = require("game_clock")

local M = {}
local B = {}
B.__index = B

M.MIN_LOYALTY = 5
M.TREATS = 3
M.REST_H = 72
M.YOUNG_ROOM = 2
M.GROWN_LOYALTY = 2
M.NEAR_M = 50      -- m: a pair is made at a Den this near its owner
M.OTHER_COAT = 0.05
M.BRED_COAT = 1 / 12  -- of parents in two different coats: a coat that is only born
M.PARENT_NATURE = 0.7
M.DEPTH = 2        -- how far back a beast's family tree goes: parents and grandparents
local SAVE_S = 60  -- s: hours that passed are saved at most this often
local MOST_OWED = 999  -- treats for one kind owed to a player at most
local PAY_AFTER_S = 10  -- s after a character is loaded: the treats it is owed are given (welcome.lua tells the news then)
local SIZES = { 0.5, 0.62, 0.75, 0.87 }  -- of its grown size, in each quarter of its growing

-- ---- families and inheritance ----

-- The family of a kind: its animal's id.
function M.family(id)
	local sp = species.by_id(id)
	local base = sp and (sp.colour_of or sp.rare_of or sp.id) or id
	sp = species.by_id(base)
	return sp and sp.family or base  -- a lioness is of the lion's
end

local function clamp_hours(v, default)
	return math.max(1, tonumber(v) or default)
end

-- The rules below draw with `roll`: chance(p) -> true that often, one_of(list) -> one of it, each as likely. A birth
-- draws by luck (M.inherit); forecast.lua runs the same rules through every way the draws can fall, so what a player is
-- told before is what happens.
local function luck(random)
	return {
		chance = function(p) return random() < p end,
		one_of = function(list) return list[math.floor(random() * #list) + 1] end,
	}
end

-- The coats of their family neither `a` nor `b` has, from a content pack one of them comes from (that pack is
-- installed); `bred`: those that are only born, else those that are not.
function M.other_coats(a, b, bred)
	local packs = {}
	for _, p in ipairs({ a, b }) do
		local sp = species.by_id(p.species)
		if sp and sp.pack then packs[sp.pack] = true end
	end
	local others = {}
	for _, sp in ipairs(species.list) do
		if M.family(sp.id) == M.family(a.species) and sp.id ~= a.species and sp.id ~= b.species
			and (sp.bred or false) == (bred or false) and not sp.legend and (not sp.pack or packs[sp.pack]) then
			others[#others + 1] = sp.id
		end
	end
	return others
end

-- The kind a parent of kind `id` passes on: its own; a legend, never born, its family's plain one.
function M.passes_on(id)
	local sp = species.by_id(id)
	return sp and sp.legend and sp.colour_of or id
end

function M.inherit_kind(a, b, roll)
	local id = roll.chance(0.5) and a.species or b.species
	local sa, sb = species.by_id(a.species), species.by_id(b.species)
	-- parents in two coats: now and then one that is only born, never met in the wild
	local bred = a.species ~= b.species and ((sa and sa.colour_of) or (sb and sb.colour_of)) and roll.chance(M.BRED_COAT)
	if bred or roll.chance(M.OTHER_COAT) then
		local others = M.other_coats(a, b, bred)
		if #others > 0 then id = roll.one_of(others) end
	end
	return M.passes_on(id)
end

function M.inherit_nature(a, b, roll)
	if (a.nature or b.nature) and roll.chance(M.PARENT_NATURE) then
		return roll.chance(0.5) and a.nature or b.nature or a.nature
	end
	return roll.one_of(nature.NATURES).id
end

function M.inherit_quirks(a, b, roll)
	local got, about = {}, {}
	for _, good in ipairs({ true, false }) do
		for _, p in ipairs({ a, b }) do
			for _, id in ipairs(p.quirks or {}) do
				local q = nature.find_quirk(id)
				if q and (not q.bad) == good and #got < 2 and not about[q.about] and roll.chance(0.5) then
					got[#got + 1], about[q.about] = q.id, true
				end
			end
		end
	end
	return got
end

-- What a young one of `a` and `b` gets: {species, nature, quirks}. `random`: 0 to under 1.
function M.inherit(a, b, random)
	local roll = luck(random or math.random)
	return { species = M.inherit_kind(a, b, roll), nature = M.inherit_nature(a, b, roll), quirks = M.inherit_quirks(a, b, roll) }
end

-- ---- the family tree ----

local function node(b, depth)
	local n = { species = b.species, name = b.name }
	if depth > 1 and b.family_tree then
		n.family_tree = { node(b.family_tree[1], depth - 1), node(b.family_tree[2], depth - 1) }
	end
	return n
end
function M.tree_of(a, b)
	return { node(a, M.DEPTH), node(b, M.DEPTH) }
end

local function escape(name) return (name:gsub("[^%w]", function(c) return string.format("%%%02X", c:byte()) end)) end
local function unescape(text) return (text:gsub("%%(%x%x)", function(h) return string.char(tonumber(h, 16)) end)) end

-- A tree as one word: "wolf:Rex(wolf:Fang,white_wolf:Luna),wolf:Mira".
function M.format_tree(tree)
	local out = {}
	for i, n in ipairs(tree) do
		out[i] = n.species .. ":" .. escape(n.name) .. (n.family_tree and "(" .. M.format_tree(n.family_tree) .. ")" or "")
	end
	return table.concat(out, ",")
end

-- The word back, or nil when it is not one.
function M.parse_tree(text)
	local at = 1
	local function pair(depth)
		local out = {}
		for i = 1, 2 do
			local id, name, next_at = text:match("^([%w_%-]+):([%w%%]+)()", at)
			if not id then return nil end
			at = next_at
			local n = { species = id, name = unescape(name) }
			if text:sub(at, at) == "(" then
				if depth >= M.DEPTH then return nil end
				at = at + 1
				n.family_tree = pair(depth + 1)
				if not n.family_tree or text:sub(at, at) ~= ")" then return nil end
				at = at + 1
			end
			out[i] = n
			if i == 1 then
				if text:sub(at, at) ~= "," then return nil end
				at = at + 1
			end
		end
		return out
	end
	local tree = pair(1)
	return tree and at > #text and tree or nil
end

local cut = require("text").cut

-- "Rex and Luna", or nil for a beast that was tamed.
function M.parents_text(b, say)
	local t = b.family_tree
	return t and (say or words_mod.speaker())("{a} and {b}", { a = cut(t[1].name, 16), b = cut(t[2].name, 16) }) or nil
end

-- "Rex, a wolf (of Fang and Mira); Luna, a white wolf".
function M.tree_text(b, say)
	local t = b.family_tree
	if not t then return nil end
	say = say or words_mod.speaker()
	local out = {}
	for i, n in ipairs(t) do
		local g = n.family_tree
		out[i] = n.name .. ", " .. species.a(n.species, say)
			.. (g and " " .. say("(of {a} and {b})", { a = g[1].name, b = g[2].name }) or "")
	end
	return table.concat(out, "; ")
end

-- ---- a young one ----

-- How big a beast is of its grown size, 1 when it is grown; `whole`: the setting growing_hours.
function M.size(b, whole)
	if not b.young then return 1 end
	whole = clamp_hours(whole, 48)
	local quarter = math.floor((1 - math.min(1, b.young / whole)) * #SIZES) + 1
	return SIZES[math.min(#SIZES, quarter)]
end

local function hours_text(h, say)
	return (say or words_mod.speaker()).n(math.max(1, math.ceil(h)), "1 game hour", "{n} game hours")
end
M.hours_text = hours_text

-- ---- the pairs ----

function M.new(env)
	local s = setmetatable({ env = env, clock = clock_mod.new(),
		known = known_mod.new("d", { found = env.dens, present = env.present, sure = env.sure }) }, B)
	s:reset()
	return s
end

function B:reset()
	self.pairs = {}     -- each {account, a, b (roster entries), key (the Den's), left (game hours)}
	self.owed = {}      -- account -> kind -> the treats for that kind its player gets back
	self.came = {}      -- account -> since when its player is there, loaded
	self.untaken = {}   -- account -> {n, at}: the game refused its treats n times in a row; the next try
	self.asking = {}    -- account -> true: the treats for a pair are being taken from the bag
	self.known:reset()
	self.clock:reset()
	self.next_check = 0
	self.dirty_at = nil
end

-- `left` game hours less the `hours` that passed, or nil when nothing is left (a rounding's rest is nothing).
local function less(left, hours)
	return left - hours > 0.005 and left - hours or nil
end

local function has(list, b)
	for _, x in ipairs(list) do
		if x == b then return true end
	end
	return false
end

-- The world's data, once the roster is read.
function B:load(text)
	self:reset()
	self.known:load(text)
	for line in (text or ""):gmatch("[^\r\n]+") do
		local owner, kind, count = line:match("^bt (%S+) (%S+) (%d+)$")
		if owner then self:owe(owner, kind, tonumber(count)) end
		local account, left, key, len, names = line:match("^e (%S+) ([%d.]+) (%S+) (%d+) (.+)$")
		left, len = tonumber(left), tonumber(len)
		if account and left and len and len >= 1 and len < #names then
			local roster = self.env.beasts()
			local function named(name)
				for _, b in ipairs(roster:list(account)) do
					if b.name == name then return b end
				end
			end
			local a, b = named(names:sub(1, len)), named(names:sub(len + 2))
			if a and b and a ~= b then
				self.pairs[#self.pairs + 1] = { account = account, a = a, b = b, key = key, left = left }
			end
		end
	end
end

function B:serialize()
	local lines = {}
	local dens = self.known:serialize()
	if dens ~= "" then lines[1] = dens end
	for _, p in ipairs(self.pairs) do
		lines[#lines + 1] = string.format("e %s %.2f %s %d %s %s", p.account, p.left, p.key, #p.a.name, p.a.name, p.b.name)
	end
	for account, kinds in pairs(self.owed) do
		for kind, count in pairs(kinds) do lines[#lines + 1] = string.format("bt %s %s %d", account, kind, count) end
	end
	return table.concat(lines, "\n")
end

-- `count` treats for a beast of `kind` are owed to `account` (from the save too: any number may stand there).
function B:owe(account, kind, count)
	count = math.floor(math.min(count, MOST_OWED))
	if count < 1 then return end
	local kinds = self.owed[account] or {}
	self.owed[account] = kinds
	kinds[kind] = math.min((kinds[kind] or 0) + count, MOST_OWED)
end

-- The treats owed to players in the world, PAY_AFTER_S after their character is loaded (their screen shows the world by
-- then). What the game does not take stays owed and is tried again later and later (pace.lua's M.wait).
function B:pay_back(world, now)
	local present = self.env.present() or {}
	for account in pairs(self.came) do
		if not present[account] then self.came[account], self.untaken[account] = nil, nil end
	end
	for account, player in pairs(present) do
		if not self.came[account] and self.env.ready(world, player) then self.came[account] = now end
		local kinds = self.owed[account]
		local late = self.untaken[account]
		if kinds and self.came[account] and now - self.came[account] >= PAY_AFTER_S and not (late and now < late.at) then
			local refused = false
			for kind, count in pairs(kinds) do
				if self.env.refund(world, player, { species = kind }, count) then
					kinds[kind] = nil
					self.dirty_at = now - SAVE_S  -- saved at this step
				else
					refused = true
				end
			end
			local n = refused and (late and late.n or 0) + 1
			self.untaken[account] = n and { n = n, at = now + pace_mod.wait(n) } or nil
			if next(kinds) == nil then self.owed[account] = nil end
		end
	end
end

function B:dens() return self.known:list() end
function B:key_of(g) return self.known:key_of(g) end

-- The pair beast `b` is in, or nil; and the other one of it.
function B:pair_of(b)
	for i, p in ipairs(self.pairs) do
		if p.a == b then return p, p.b, i end
		if p.b == b then return p, p.a, i end
	end
	return nil
end

-- The Den beast `b` lives at now (a pair's, a young one's while that Den is known), or nil.
function B:den_of(b)
	local p = self:pair_of(b)
	if p then return p.key end
	return b.young and b.den and self.known:at(b.den) and b.den or nil
end

-- What it does there, for its state: "paired, 14 h", "young, 30 h", or nil.
function B:state(b, say)
	local p = self:pair_of(b)
	say = say or words_mod.speaker()
	if p then return p.left > 0 and say("paired, {n} h", { n = math.ceil(p.left) }) or say("waits for a free place") end
	if b.young then return say("young, {n} h", { n = math.max(1, math.ceil(b.young)) }) end
	return nil
end

-- Why beast `b` cannot do what a grown, free one can (be called, train, be made active), or nil.
function B:busy_text(b, say)
	say = say or words_mod.speaker()
	if b.young then return say("{name} is young: it is grown in {time}.", { name = b.name, time = hours_text(b.young, say) }) end
	local p, other = self:pair_of(b)
	if p then return say("{a} is paired with {b} at the Breeding Den: end the pair first.", { a = b.name, b = other.name }) end
	return nil
end

-- Why beast `b` cannot pair with any now, or nil.
function B:refused(b, say)
	say = say or words_mod.speaker()
	if species.is_carrier(b.species) then return say("A pack beast does not breed.") end
	local busy = self:busy_text(b, say)
	if busy then return busy end
	local pace = self.env.setting("loyalty_pace")
	if loyalty.level(b.points, pace) < M.MIN_LOYALTY then
		return say("{name} needs loyalty {n} or more: fight together, or train it.", { name = b.name, n = M.MIN_LOYALTY })
	end
	if b.tired then return say("{name} rests from pairing: again in {time}.", { name = b.name, time = hours_text(b.tired, say) }) end
	if b.out then return say("{name} is out: dismiss it first.", { name = b.name }) end
	if b.training then return say("{name} is training: end its training first.", { name = b.name }) end
	if (b.rest or 0) > 0 then return say("{name} rests after its fall: wait until it is well.", { name = b.name }) end
	return nil
end

-- The beasts of `account` that `b` can pair with now, in list order.
function B:partners(account, b)
	local out = {}
	for _, x in ipairs(self.env.beasts():list(account)) do
		if x ~= b and M.family(x.species) == M.family(b.species) and not self:refused(x) then out[#out + 1] = x end
	end
	return out
end

local function young_at(self, key)
	local n = 0
	local roster = self.env.beasts()
	for _, account in ipairs(roster:accounts()) do
		for _, b in ipairs(roster:list(account)) do
			if b.young and b.den == key then n = n + 1 end
		end
	end
	return n
end

-- Whether the Den `key` takes a pair now.
function B:den_free(key)
	for _, p in ipairs(self.pairs) do
		if p.key == key then return false end
	end
	return young_at(self, key) < M.YOUNG_ROOM
end

-- Why `a` and `b` of `account` cannot be paired by `player` now, or nil and the Den's key.
function B:why_not(world, player, account, a, b)
	local say = words_mod.of(player, account)
	if self.env.setting("breeding") == false then return say("Breeding is off (the setting Beasts can breed).") end
	if a == b then return say("It takes two beasts.") end
	local why = self:refused(a, say) or self:refused(b, say)
	if why then return why end
	if M.family(a.species) ~= M.family(b.species) then
		return say("{a} and {b} are not of one family.", { a = a.name, b = b.name })
	end
	if #self:dens() == 0 then
		return say("No Breeding Den in this world yet: build one in your base (the beasts pack's, crafted at the Workbench).")
	end
	local x, y, z = world:position(player)
	if not x then return say("Your place is not known yet.") end
	local free, near = self.known:nearest(x, y, z, M.NEAR_M, function(k) return self:den_free(k) end)
	if not near then return say("No Breeding Den within {n} m of you: go to one first.", { n = M.NEAR_M }) end
	if not free then
		return say("The Breeding Den at {place} is taken: its pair or its young ones need it now.", { place = known_mod.where(near) })
	end
	if not self.env.place_free(world, account, player) then 
		return say("Your stable is full, and the young one needs a place: release a beast first.")
	end
	return nil, free
end

-- Pairs `a` and `b`: the text to show, or nil (the answer comes as a message, once the treats are paid).
function B:pair(world, player, account, a, b)
	local why = self:why_not(world, player, account, a, b)
	if why then return why end
	local say = words_mod.of(player, account)
	if self.asking[account] then return say("One moment: your bag is being checked.") end
	self.asking[account] = true
	local env = self.env
	local asked = self.asking  -- a world loaded meanwhile has a table of its own
	local function over() asked[account] = nil end
	local function start(w)
		over()
		local roster = env.beasts()
		local own = has(roster:list(account), a) and has(roster:list(account), b)
		local no, key
		if own then no, key = self:why_not(w, player, account, a, b) else no = say("They are not both yours any more.") end
		if no then
			env.refund(w, player, a, M.TREATS)
			env.refund(w, player, b, M.TREATS)
			env.tell(w, player, no)
			return
		end
		self.pairs[#self.pairs + 1] = { account = account, a = a, b = b, key = key,
			left = clamp_hours(env.setting("breeding_hours"), 24) }
		env.save()
		env.changed(w, a)
		env.changed(w, b)
		env.tell(w, player, say("{a} and {b} are paired: a young one in {time}.", { a = a.name, b = b.name,
			time = hours_text(self.pairs[#self.pairs].left, say) }))
	end
	local no = env.pay(world, player, account, a, M.TREATS, function(w)
		local second = env.pay(w, player, account, b, M.TREATS, start, function(w2)
			over()
			env.refund(w2, player, a, M.TREATS)
		end)
		if second then
			over()
			env.refund(w, player, a, M.TREATS)
			env.tell(w, player, second)
		end
	end, over)
	if no then over() end
	return no
end

-- Ends the pair of beast `b`: the other one of it, or nil when it was in none.
function B:part(world, b)
	local p, other, i = self:pair_of(b)
	if not p then return nil end
	table.remove(self.pairs, i)
	self.env.save()
	self.env.changed(world, p.a)
	self.env.changed(world, p.b)
	return other
end

function B:birth(world, player, p, i)
	local env, say = self.env, words_mod.of(player, p.account)
	local got = M.inherit(p.a, p.b, env.random)
	local sp = species.by_id(got.species)
	if not sp then  -- a kind this game no longer has (its file or its pack's version is gone): the other parent's
		sp = species.by_id(M.passes_on(p.a.species)) or species.by_id(M.passes_on(p.b.species))
		if not sp then
			if not p.told then
				p.told = true
				env.tell(world, player, say("{a} and {b}'s young one waits: the pack with their kind is not switched on.",
					{ a = p.a.name, b = p.b.name }), true)
			end
			return nil
		end
		got.species = sp.id
	end
	local young = env.beasts():add(p.account, got.species, sp.name, math.huge)
	young.nature, young.quirks = got.nature, got.quirks
	young.young, young.den = clamp_hours(env.setting("growing_hours"), 48), p.key
	young.family_tree = M.tree_of(p.a, p.b)
	young.origin = { how = "b", by = p.account }
	local rest = math.max(1, M.REST_H - (env.rest_less and env.rest_less(p.account) or 0))
	p.a.tired, p.b.tired = rest, rest
	table.remove(self.pairs, i)
	if env.born then env.born(world, p.account, p.a, p.b, young) end
	env.save()
	env.changed(world, p.a)
	env.changed(world, p.b)
	local words = nature.words(say, young)
	env.tell(world, player, env.news(say("{a} and {b} have a young one: {name}, {kind}. It is grown in {time}.", { a = p.a.name,
		b = p.b.name, name = young.name, kind = species.a(sp, say) .. (words and " (" .. words .. ")" or ""),
		time = hours_text(young.young, say) }), p.account, young, player))
	return young
end

-- `hours` game hours for the pairs and the young ones of the players in the world.
function B:pass(world, hours, now)
	local env = self.env
	local present = env.present() or {}
	-- the young first: one born now starts with its whole growing time
	local whole = env.setting("growing_hours")
	for account, player in pairs(hours > 0 and present or {}) do
		for _, b in ipairs(env.beasts():list(account)) do
			if b.tired then
				b.tired = less(b.tired, hours)
				self.dirty_at = self.dirty_at or now
				if not b.tired then env.save() end
			end
			if b.young then
				local size = M.size(b, whole)
				b.young = less(b.young, hours)
				self.dirty_at = self.dirty_at or now
				if not b.young then
					b.den = nil
					local pace = env.setting("loyalty_pace")
					b.points = math.max(b.points or 0, loyalty.points_for(M.GROWN_LOYALTY, pace))
					env.save()
					env.tell(world, player, words_mod.of(player, account)("{name} is grown: loyalty {n}.",
						{ name = b.name, n = loyalty.level(b.points, pace) }), true)
				end
				if M.size(b, whole) ~= size then env.changed(world, b) end
			end
		end
	end
	for i = #self.pairs, 1, -1 do
		local p = self.pairs[i]
		local player = present[p.account]
		local list = env.beasts():list(p.account)
		if not (has(list, p.a) and has(list, p.b)) then  -- one was let go
			table.remove(self.pairs, i)
			self.dirty_at = self.dirty_at or now
		elseif player and self.known:at(p.key) then
			if hours > 0 and p.left > 0 then
				p.left = less(p.left, hours) or 0
				self.dirty_at = self.dirty_at or now
			end
			if p.left <= 0 then
				if env.place_free(world, p.account, player) then
					if self:birth(world, player, p, i) then self.dirty_at = nil end
				elseif not p.told then
					p.told = true
					env.tell(world, player, words_mod.of(player, p.account)(
						"{a} and {b}'s young one waits: your stable is full. Release a beast to make room.",
						{ a = p.a.name, b = p.b.name }), true)
				end
			end
		end
	end
end

-- The Den `key` was taken down: its pair parts, its player gets the treats back (B:pay_back), its young ones live in the
-- stable.
function B:gone(world, key)
	local present = self.env.present() or {}
	for i = #self.pairs, 1, -1 do
		local p = self.pairs[i]
		if p.key == key then
			table.remove(self.pairs, i)
			local player = present[p.account]
			self:owe(p.account, p.a.species, M.TREATS)
			self:owe(p.account, p.b.species, M.TREATS)
			local text = words_mod.of(player, p.account)(
				"The Breeding Den is gone: {a} and {b} went back to the stable, and you get their treats back.",
				{ a = p.a.name, b = p.b.name })
			if player then self.env.tell(world, player, text) else self.env.missed(p.account, text) end
		end
	end
	self.env.log("breeding: the Breeding Den at " .. key .. " is gone")
end

-- Every step of the server world; once a second.
function B:step(world)
	local now = self.env.now(world)
	if now < self.next_check then return end
	self.next_check = now + 1
	local hours = self.clock:hours(world)
	if self.known:refresh(world, now, function(key) self:gone(world, key) end) then self.env.save() end
	self:pass(world, hours, now)
	self:pay_back(world, now)
	if self.dirty_at and now - self.dirty_at >= SAVE_S then
		self.dirty_at = nil
		self.env.save()
	end
end

-- The pairs and the young ones of `account` (the console's beastmaster.pair with no names).
function B:text(say, account)
	local lines = {}
	for _, p in ipairs(self.pairs) do
		if p.account == account then
			local t = { a = p.a.name, b = p.b.name, place = known_mod.where(p.key), time = hours_text(p.left, say) }
			lines[#lines + 1] = p.left > 0 and say("{a} and {b} are paired at {place}: a young one in {time}", t)
				or say("{a} and {b} are paired at {place}: the young one waits for a free place in your stable", t)
		end
	end
	for _, b in ipairs(self.env.beasts():list(account)) do
		if b.young then lines[#lines + 1] = say("{name} is young: grown in {time}", { name = b.name, time = hours_text(b.young, say) }) end
	end
	return #lines > 0 and table.concat(lines, "\n") or say("None of your beasts is paired or young.")
end

-- The place for home_mod.new (home.lua): the Dens `self` knows are found now, with their pairs and young ones.
local SPOTS = { { x = -0.85, z = 0.55 }, { x = 0.85, z = 0.55 }, { x = -0.55, z = -0.75 }, { x = 0.55, z = -0.75 } }
local FLOOR_X, FLOOR_Z = 1.9, 1.5  -- its floor inside the walls, from the middle
function B:place()
	return {
		name = "Breeding Den",
		log = "breeding",
		room = function() return #SPOTS end,
		phase = 0.9,
		spots = SPOTS,
		floor = function(lx, lz) return math.abs(lx) <= FLOOR_X and math.abs(lz) <= FLOOR_Z end,
		spawn_y = 0.5,
		roam_m = 6,
		places = function() return self.env.dens() end,
		on = function() return true end,
		belongs = function(b) return not b.out and self:den_of(b) ~= nil end,
		fits = function(b, key) return self:den_of(b) == key end,
		key = function(h) return self:key_of(h) end,
	}
end

return M
