-- Finds: what the beasts at home bring while their owner is about. At each dawn (home.lua counts the days) up to
-- A_DAY of an account's beasts at home find something, those with the fewest finds first; a beast keeps at most MOST.
-- Only while their owner is in the world, and once a Large Stable was seen in it. The owner's pet of a beast there hands
-- over what all of theirs at home found (home.lua's env.collect), and so does /beastmaster finds there (theirs may have
-- no room in it, or be pack beasts, which do not live there), into the inventory; what does not fit drops at their feet. A find is one item of its kind's
-- list (by the food its kind is tamed with), EACH of it and one more from a happy beast (care.lua). Its owner may send
-- it for another list (b.job, one of M.JOBS; kept in the roster's z lines): one less a find.
-- Kept with the world in the roster's o lines: "o <account> <finds> <name>".
-- M.new(env) where env has: setting(key), beasts() (the roster), homes() (the Large Stables), present() (account ->
-- player entity, nil before the first check), at_home(beast) (it may find something), bait(species),
-- shown(account) (one of theirs is at a Large Stable now), tell(world, player, text), save().
local care = require("care")
local words_mod = require("words")
local mark = words_mod.mark
local species = require("species")

local M = {}
local F = {}
F.__index = F

M.A_DAY = 4
M.MOST = 3
M.EACH = 2
M.NEAR_M = 30  -- the owner this near a Large Stable is told that finds wait, once a day

local HUNTED = { "Food_T1_raw_bad_meat_LeanMeat", "Food_T1_raw_bad_meat_WolfMeat", "Material_T1_Animal_Fur", "Material_T1_Bones" }
M.LISTS = {
	Food_T1_raw_bad_meat_LeanMeat = HUNTED,
	Food_T2_Cat_Bait = HUNTED,
	Food_T2_Dog_Bait = HUNTED,
	Food_T1_raw_fruit_Red_Berries = { "Food_T1_raw_fruit_Red_Berries", "Food_T1_raw_sweets_Honey",
		"Food_T1_raw_mushroom_Mushroom_brown" },
}
M.OTHERS = { "Material_T1_Twigs", "Material_T1_Resin", "Material_T1_Wood_Logs" }  -- the grazers and pack beasts
M.JOBS = {
	{ id = "hunt", things = mark("meat and hides"), list = HUNTED },
	{ id = "forage", things = mark("berries and honey"), list = M.LISTS.Food_T1_raw_fruit_Red_Berries },
	{ id = "gather", things = mark("wood and resin"), list = M.OTHERS },
}

function M.job(id)
	for _, j in ipairs(M.JOBS) do
		if j.id == id then return j end
	end
end

function M.new(env)
	return setmetatable({ env = env, told = {}, next_t = 0, items = {} }, F)
end

function F:reset()
	self.told, self.next_t, self.seen = {}, 0, false
end

-- "Animal Fur" for "Material_T1_Animal_Fur".
local WORDS = { Food_T1_raw_mushroom_Mushroom_brown = "Brown Mushrooms" }
local function word(item, say)
	if WORDS[item] then return say.known(WORDS[item]) end
	return care.food_word((item:gsub("^Material_T%d+_", ""):gsub("^Food_T%d+_raw_bad_meat_", ""):gsub("^Food_T%d+_raw_%l+_", "")), say)
end

-- The game's item of a name, looked up once (the game's whole list is searched each time); nil when it has none.
function F:item(name)
	if self.items[name] == nil then self.items[name] = emf.item(name) or false end
	return self.items[name] or nil
end

-- Whether `player` is within NEAR_M of a Large Stable.
function F:near(world, player)
	local x, y, z = world:position(player)
	if not x then return false end
	for _, h in ipairs(self.env.homes()) do
		if (h.x - x) ^ 2 + (h.y - y) ^ 2 + (h.z - z) ^ 2 <= M.NEAR_M * M.NEAR_M then return true end
	end
	return false
end

-- A new game day.
function F:dawn()
	self.told = {}
	if not self.env.setting("home_finds") or not (self.seen or #self.env.homes() > 0) then return end
	local any = false
	for account in pairs(self.env.present() or {}) do
		local free = {}
		for i, b in ipairs(self.env.beasts():list(account)) do
			if (b.found or 0) < M.MOST and self.env.at_home(b) then free[#free + 1] = { b = b, i = i } end
		end
		table.sort(free, function(x, y)
			local a, c = x.b.found or 0, y.b.found or 0
			if a ~= c then return a < c end
			return x.i < y.i
		end)
		for i = 1, math.min(M.A_DAY, #free) do
			free[i].b.found = (free[i].b.found or 0) + 1
			any = true
		end
	end
	if any then self.env.save() end
end

local function waiting(self, account)
	local n = 0
	for _, b in ipairs(self.env.beasts():list(account)) do
		if (b.found or 0) > 0 and self.env.at_home(b) then n = n + 1 end
	end
	return n
end

-- What beast `b` brings, and what its kind is best at: two of M.JOBS.
function F:job(b)
	local sp = species.by_id(b.species)
	if sp and sp.rare_of then sp = species.by_id(sp.rare_of) or sp end  -- a rare one has a bait of its own, and hunts as its kind
	local list, own = sp and M.LISTS[self.env.bait(sp)] or M.OTHERS, nil
	for _, j in ipairs(M.JOBS) do
		if j.list == list then own = j end
	end
	return M.job(b.job) or own, own
end

-- Why beast `b` brings nothing that could be chosen, or nil.
function F:no_job(say, b)
	if not self.env.setting("home_finds") then return say("Beasts at home find nothing (the setting is off).") end
	if b.young then return say("{name} is young: it brings something once it is grown.", { name = b.name }) end
end

-- Sends beast `b` for job `id` (nil: the one after its job now): what to tell its owner.
function F:send(say, b, id)
	local why = self:no_job(say, b)
	if why then return why end
	local job, own = self:job(b)
	if id then
		job = M.job(id)
	else
		for i, j in ipairs(M.JOBS) do
			if j == job then job = M.JOBS[i % #M.JOBS + 1] break end
		end
	end
	b.job = job ~= own and job.id or nil
	self.env.save()
	local it = { name = b.name, things = say.known(job.things), best = own.id }
	return job == own and say("{name} brings {things} now, what it is best at.", it)
		or say("{name} brings {things} now: one less a find than what it is best at ({best}).", it)
end

-- /beastmaster job <beast>
function F:job_text(say, b)
	local why = self:no_job(say, b)
	if why then return why end
	local job, own = self:job(b)
	local others = {}
	for _, j in ipairs(M.JOBS) do
		if j ~= job then others[#others + 1] = j.id end
	end
	local it = { name = b.name, things = say.known(job.things), best = own.id, others = table.concat(others, ", ") }
	return job == own and say("{name} brings {things}, its own choice. Others: {others}.", it)
		or say("{name} brings {things} (best at: {best}). Others: {others}.", it)
end

-- The button on its card (beasts_window.lua), or nil.
function F:button(say, b)
	if self:no_job(say, b) then return nil end
	local job, own = self:job(b)
	return { key = "job", text = say("Brings {things}", { things = say.known(job.things) }), line = 9,
		tip = job == own and say("At home, for you to pick up at the Large Stable. Click for something else; this is what it is best at")
			or say("At home, for you to pick up at the Large Stable. Click for something else; it is best at {things}, and brings one less of this",
				{ things = say.known(own.things) }) }
end

-- How many of `account`'s beasts have finds for it; without `all`, 0 when it was told so since dawn.
function F:count(account, all)
	if not self.env.setting("home_finds") or (self.told[account] and not all) then return 0 end
	return waiting(self, account)
end

-- Hands `player` what `account`'s beasts at home found: "4 Lean Meat and 2 Bones", or nil when nothing waits.
function F:collect(world, player, account)
	if not self.env.setting("home_finds") then return nil end
	local order, count = {}, {}
	for _, b in ipairs(self.env.beasts():list(account)) do
		if (b.found or 0) > 0 and self.env.at_home(b) then
			local job, own = self:job(b)
			local list = {}
			for _, name in ipairs(job.list) do
				if self:item(name) then list[#list + 1] = name end
			end
			for _ = 1, #list > 0 and b.found or 0 do
				local name = list[math.random(#list)]
				if not count[name] then order[#order + 1] = name end
				count[name] = (count[name] or 0) + M.EACH + (care.is_happy(b) and 1 or 0) - (job == own and 0 or 1)
			end
			b.found = nil
		end
	end
	if #order == 0 then return nil end
	local things, say = {}, words_mod.of(player, account)
	for _, name in ipairs(order) do
		local item, n = self:item(name), count[name]
		local queued = emf.put(world, player, item, n, function(w, added)
			if added < n then emf.give(w, player, item, n - added) end
		end)
		if not queued then emf.give(world, player, item, n) end
		things[#things + 1] = n .. " " .. word(name, say)
	end
	self.env.save()
	return say.list(things)
end

-- /beastmaster finds: what to tell `player`.
function F:ask(world, player, account)
	local say = words_mod.of(player, account)
	if not self.env.setting("home_finds") then return say("Beasts at home find nothing (the setting is off).") end
	if not self:near(world, player) then
		return say("Go to your Large Stable (within {n} m): what your beasts at home find waits there.", { n = M.NEAR_M })
	end
	local found = self:collect(world, player, account)
	return found and say("Your beasts at home found {things} for you.", { things = found })
		or say("Your beasts at home have nothing for you yet: they find something each morning.")
end

-- Once a second: an owner who comes home hears that something waits.
function F:step(world, now)
	if now < self.next_t then return end
	self.next_t = now + 1
	if not self.env.setting("home_finds") or #self.env.homes() == 0 then return end
	self.seen = true
	for account, player in pairs(self.env.present() or {}) do
		if not self.told[account] and self:near(world, player) then
			local n = waiting(self, account)
			if n > 0 then
				self.told[account] = true
				local say = words_mod.of(player, account)
				self.env.tell(world, player, self.env.shown(account)
					and say.n(n, "One of your beasts at home found something: pet a beast of yours at the Large Stable to get it.",
						"{n} of your beasts at home found something: pet a beast of yours at the Large Stable to get it.")
					or say.n(n, "One of your beasts at home found something: type /beastmaster finds to get it.",
						"{n} of your beasts at home found something: type /beastmaster finds to get it."))
			end
		end
	end
end

return M
