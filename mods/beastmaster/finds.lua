-- Finds: what the beasts at home bring while their owner is about. At each dawn (home.lua counts the days) up to
-- A_DAY of an account's beasts at home find something, those with the fewest finds first; a beast keeps at most MOST.
-- In a world with a Large Stable only. The owner's pet of a beast there hands over what all of theirs at home found
-- (home.lua's env.collect), into the inventory; what does not fit drops at their feet. A find is one item of its kind's
-- list (by the food its kind is tamed with), EACH of it and one more from a happy beast (care.lua).
-- Kept with the world in the roster's q lines: "q <account> <finds> <name>".
-- M.new(env) where env has: setting(key), beasts() (the roster), homes() (the Large Stables), present() (account ->
-- player entity, nil before the first check), at_home(beast) (it may find something), bait(species), tell(world, player, text), save().
local care = require("care")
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

function M.new(env)
	return setmetatable({ env = env, told = {}, next_t = 0 }, F)
end

function F:reset()
	self.told, self.next_t = {}, 0
end

-- "Animal Fur" for "Material_T1_Animal_Fur".
local function word(item)
	return care.food_word((item:gsub("^Material_T%d+_", ""):gsub("^Food_T%d+_raw_%l+_", "")))
end

-- A new game day.
function F:dawn()
	self.told = {}
	if not self.env.setting("home_finds") or #self.env.homes() == 0 then return end
	local any = false
	for _, account in ipairs(self.env.beasts():accounts()) do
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

-- Hands `player` what `account`'s beasts at home found: "4 Lean Meat and 2 Bones", or nil when nothing waits.
function F:collect(world, player, account)
	if not self.env.setting("home_finds") then return nil end
	local order, count = {}, {}
	for _, b in ipairs(self.env.beasts():list(account)) do
		if (b.found or 0) > 0 and self.env.at_home(b) then
			local sp = species.by_id(b.species)
			local list = {}
			for _, name in ipairs(sp and M.LISTS[self.env.bait(sp)] or M.OTHERS) do
				if emf.item(name) then list[#list + 1] = name end
			end
			for _ = 1, #list > 0 and b.found or 0 do
				local name = list[math.random(#list)]
				if not count[name] then order[#order + 1] = name end
				count[name] = (count[name] or 0) + M.EACH + (care.is_happy(b) and 1 or 0)
			end
			b.found = nil
		end
	end
	if #order == 0 then return nil end
	local words = {}
	for _, name in ipairs(order) do
		local item, n = emf.item(name), count[name]
		local queued = emf.put(world, player, item, n, function(w, added)
			if added < n then emf.give(w, player, item, n - added) end
		end)
		if not queued then emf.give(world, player, item, n) end
		words[#words + 1] = n .. " " .. word(name)
	end
	self.env.save()
	local last = table.remove(words)
	return #words > 0 and table.concat(words, ", ") .. " and " .. last or last
end

-- Once a second: an owner who comes home hears that something waits.
function F:step(world, now)
	if now < self.next_t then return end
	self.next_t = now + 1
	local homes = self.env.setting("home_finds") and self.env.homes() or {}
	if #homes == 0 then return end
	for account, player in pairs(self.env.present() or {}) do
		local x, y, z = world:position(player)
		if x and not self.told[account] then
			for _, h in ipairs(homes) do
				if (h.x - x) ^ 2 + (h.y - y) ^ 2 + (h.z - z) ^ 2 <= M.NEAR_M * M.NEAR_M then
					local n = waiting(self, account)
					if n > 0 then
						self.told[account] = true
						self.env.tell(world, player, string.format("%s at home found something: pet a beast at the Large Stable to get it.",
							n == 1 and "One of your beasts" or n .. " of your beasts"))
					end
					break
				end
			end
		end
	end
end

return M
