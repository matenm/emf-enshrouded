-- Looking after a beast: treats make it happy, armour takes hits for it. Nothing here makes a beast weaker than it is
-- without them. The numbers are all in the lists below. A pack beast (species carrier) has neither.
--   A treat is one of the food its kind is tamed with (tame.lua's bait; M.TREAT for a kind without one). It heals
--     TREAT_HEAL of a beast that is out and makes it happy for HAPPY_S of play (its owner in the world): HAPPY_UP more
--     health and damage, on top of its role, loyalty, talents and nature. Another treat starts the time again.
--     Given to a beast that rests after a fall it also halves the rest that is left, EASE times a fall (1.34.0; the
--     count is kept in the roster's rt line).
--   Armour is a second pool, a share of the beast's full health: what a hit takes is given back from it (as Guard does,
--     fight.lua) until it is worn through. A blow bigger than the beast's health kills it all the same. Repair costs a
--     part of its price, by how worn it is. It stays on the beast when it falls.
-- Kept with the world in the roster's h lines (roster.lua): "<happy s> <tier> <share of the armour left>".
-- M.new(env) where env has: setting(key), now(world), tell(world, player, text), owner(world, account), accounts(),
-- list(account), has(account, beast), save(), changed(world, beast) (its strength follows), bait(species),
-- `say` in what makes a text is words.lua's, of the player who reads it.
-- and optionally show(world, what, id) (effects.lua's) and happy_more(account) (s: a treat of theirs lasts longer).
local species = require("species")
local words = require("words")
local mark = words.mark

local M = {}
local C = {}
C.__index = C

M.HAPPY_S = 30 * 60
M.HAPPY_MOST_S = 2 * 60 * 60  -- with every milestone (milestones.lua) at its longest: more in a save is cut to this
M.HAPPY_UP = 0.05
M.TREAT_HEAL = 0.25
M.EASE = 2
M.TREAT = "Food_T1_raw_bad_meat_LeanMeat"
M.TIERS = {
	{ name = mark("Hide"), low = mark("hide"), share = 0.15, item = "Material_T1_Dried_Fur", word = mark("Dried Fur"), price = 10, repair = 3 },
	{ name = mark("Bone"), low = mark("bone"), share = 0.25, item = "Material_T1_Bones", word = mark("Bones"), price = 20, repair = 6 },
	{ name = mark("Metal"), low = mark("metal"), share = 0.35, item = "Material_T4_Iron_Bar", word = mark("Iron Bars"), price = 10, repair = 3 },
}
local BUSY_S = 5         -- s: the bag's answer is waited for this long before another payment for the beast
local SAVE_S = 30        -- s: worn armour and the happy time are saved at least this often

-- Whether each part counts (the settings `happiness` and `armour`, main.lua): off, it does nothing and is not shown.
M.happiness, M.armour = true, true
function M.follow(setting)
	M.happiness, M.armour = setting("happiness") ~= false, setting("armour") ~= false
end

local function cares(b) return not species.is_carrier(b.species) end

function M.is_happy(b) return M.happiness and (b.happy or 0) > 0 and cares(b) end
local function up(b) return M.is_happy(b) and 1 + M.HAPPY_UP or 1 end
M.health, M.damage = up, up

function M.tier(b) return M.armour and cares(b) and M.TIERS[b.armour or 0] or nil end

local function pct(f) return math.floor(f * 100 + 0.5) end

-- The food and finds a player is told of, as food_word names them (a translation should use the game's own name).
M.ITEMS = { mark("Lean Meat"), mark("Dog Bait"), mark("Cat Bait"), mark("Goat Bait"), mark("Turkey Bait"), mark("Yak Bait"),
	mark("Game"), mark("Red Berries"), mark("Wolf Meat"), mark("Animal Fur"), mark("Bones"), mark("Honey"),
	mark("Brown Mushrooms"), mark("Twigs"), mark("Resin"), mark("Wood Logs") }

-- "Dog Bait" for "Food_T2_Dog_Bait", "Lean Meat" for "Food_T1_raw_bad_meat_LeanMeat".
function M.food_word(item, say)
	local w = tostring(item):gsub("^Food_T%d+_", ""):gsub("^raw_bad_meat_", ""):gsub("^raw_fruit_", "")
	return (say or words.speaker()).known((w:gsub("(%l)(%u)", "%1 %2"):gsub("_", " ")))
end

-- What the card says of its mood and its armour, or nil where that part is off.
function M.mood_text(say, b)
	if not M.happiness or not cares(b) then return nil end
	if not M.is_happy(b) then return say("Content (a treat makes it happy)") end
	return say("Happy, {m} min: +{n} % damage and health", { m = math.ceil(b.happy / 60), n = pct(M.HAPPY_UP) })
end
function M.armour_text(say, b)
	if not M.armour or not cares(b) then return nil end
	local t = M.tier(b)
	if not t then return say("None") end
	if (b.plate or 0) <= 0 then return say("{armour}, broken", { armour = say.known(t.name) }) end
	return say("{armour}, {n} % left", { armour = say.known(t.name), n = math.max(1, pct(b.plate)) })
end

-- What a repair of `b`'s armour costs now (0: it is whole, or it has none).
function M.repair_price(b)
	local t = M.tier(b)
	if not t then return 0 end
	return math.ceil(t.repair * (1 - (b.plate or 0)) - 1e-6)
end

-- The card's buttons: {key, text, off, tip}, in two lines (`line`); `more`: happy_more's seconds.
function M.buttons(say, b, food, more)
	local out = {}
	if M.happiness and cares(b) then
		local tip = say("Costs 1 {item}: heals it {n} % and makes it happy for {m} min. After a fall it halves the rest left, {times} times",
			{ item = M.food_word(food, say), n = pct(M.TREAT_HEAL), m = (M.HAPPY_S + (more or 0)) // 60, times = M.EASE })
		out[#out + 1] = { key = "treat", text = say("Treat"), line = 1, tip = tip }
	end
	if M.armour and cares(b) then
		local has, price = M.tier(b), M.repair_price(b)
		if has then
			out[#out + 1] = { key = "repair", text = say("Repair"), line = 1, off = price == 0,
				tip = price == 0 and say("Its armour is whole") or say("Costs {n} {item}", { n = price, item = say.known(has.word) }) }
		end
		for i = (b.armour or 0) + 1, #M.TIERS do  -- only better armour than it wears
			local t = M.TIERS[i]
			local name = say.known(t.name)
			out[#out + 1] = { key = "armour." .. i, line = 2,
				text = out[#out] and out[#out].line == 2 and name or say("Armour: {armour}", { armour = name }),
				tip = say("{armour} armour, for {n} {item}: takes hits up to {m} % of its health, then needs a repair",
					{ armour = name, n = t.price, item = say.known(t.word), m = pct(t.share) }) }
		end
	end
	return out
end

-- A roster line's three fields, or nil for a beast without either; and back.
function M.format(b)
	if (b.happy or 0) <= 0 and not b.armour then return nil end
	return string.format("%d %d %.4f", math.ceil(b.happy or 0), b.armour or 0, b.armour and b.plate or 0)
end
function M.parse(happy, tier, plate)
	happy, tier, plate = tonumber(happy), tonumber(tier), tonumber(plate)
	if not (happy and tier and plate) then return nil end
	local out = {}
	if happy > 0 then out.happy = math.min(happy, M.HAPPY_MOST_S) end
	if M.TIERS[tier] then out.armour, out.plate = tier, math.max(0, math.min(plate, 1)) end
	return out
end

function M.new(env)
	return setmetatable({ env = env, busy = setmetatable({}, { __mode = "k" }) }, C)
end

function C:reset()
	self.last, self.next_save, self.dirty = nil, nil, false
	self.busy = setmetatable({}, { __mode = "k" })
end

-- Takes `count` of `item` from the player's bag for `b`, then done(world). Nil, or why not now. The answer comes later;
-- a beast that is not theirs any more by then: the things go back. `word`: the item's, in the player's language. failed(world) (optional): not paid after all.
function C:pay(world, player, account, b, item, word, count, done, failed)
	local now, say = self.env.now(world), words.of(player, account)
	if now < (self.busy[b] or 0) then return say("One moment: your bag is being checked.") end
	self.busy[b] = now + BUSY_S
	-- emf.take raises an error for an item name the game does not know (a typo in a bait setting, a game update)
	local called, queued = pcall(emf.take, world, player, item, count, function(w, taken)
		self.busy[b] = nil
		if (taken or 0) < count then
			self.env.tell(w, player, say("You need {n} {item} in your bag.", { n = count, item = word }))
			if failed then failed(w) end
			return
		end
		if not self.env.has(account, b) then
			pcall(emf.give, w, player, item, count)
			if failed then failed(w) end
			return
		end
		done(w)
		self.env.save()
	end)
	if called and queued then return nil end
	self.busy[b] = nil
	return called and say("Your bag could not be checked just now; try again.") or say("The game has no item called {item}.", { item = item })
end

-- A treat for `b`: nil (the answer comes as a message), or why not.
function C:treat(world, player, account, b)
	local say = words.of(player, account)
	if not M.happiness then return say("Treats are off (the setting Beasts can be happy).") end
	if not cares(b) then return say("A pack beast takes no treats.") end
	local rests = (b.rest or 0) > 0
	if rests and (b.eased or 0) >= M.EASE then return say("{name} had {n} treats since it fell: let it rest now.", { name = b.name, n = M.EASE }) end
	local cur, max
	if b.entity then cur, max = emf.health(world, b.entity) end
	local hurt = cur and max and cur > 0 and cur < max
	local whole = M.HAPPY_S + (self.env.happy_more and self.env.happy_more(account) or 0)
	if not rests and not hurt and (b.happy or 0) > whole - 60 then return say("{name} just had a treat.", { name = b.name }) end
	local food = self.env.bait(species.by_id(b.species)) or M.TREAT
	return self:pay(world, player, account, b, food, M.food_word(food, say), 1, function(w)
		local was = M.is_happy(b)
		b.happy = whole
		if not was then self.env.changed(w, b) end
		if b.entity and self.env.show then self.env.show(w, "joy", b.entity) end
		if b.entity then
			local c, m = emf.health(w, b.entity)
			if c and m and c > 0 and c < m then
				emf.attribute_add(w, b.entity, "health", math.min(m - c, math.floor(m * M.TREAT_HEAL + 0.5)))
			end
		end
		if (b.rest or 0) > 0 and (b.eased or 0) < M.EASE then
			b.rest, b.eased = b.rest / 2, (b.eased or 0) + 1
			self.env.tell(w, player, say("{name} liked that: it rests only {time} more.", { name = b.name,
				time = string.format("%d:%02d", math.floor(b.rest / 60), math.floor(b.rest % 60)) }))
			return
		end
		self.env.tell(w, player, say("{name} liked that: happy for {n} min.", { name = b.name, n = whole // 60 }))
	end)
end

-- Armour of tier `i` for `b`, and a repair: as a treat.
function C:wear(world, player, account, b, i)
	local say = words.of(player, account)
	if not M.armour then return say("Armour is off (the setting Beasts can wear armour).") end
	if not cares(b) then return say("A pack beast wears no armour.") end
	local t = M.TIERS[i]
	if not t then return say("Armour is hide, bone or metal.") end
	if i <= (b.armour or 0) then return say("{name} wears {armour} armour already.", { name = b.name, armour = say.known(M.TIERS[b.armour].low) }) end
	return self:pay(world, player, account, b, t.item, say.known(t.word), t.price, function(w)
		if i <= (b.armour or 0) then  -- a better one meanwhile
			pcall(emf.give, w, player, t.item, t.price)
			return
		end
		b.armour, b.plate = i, 1
		self.env.tell(w, player, say("{name} wears {armour} armour now.", { name = b.name, armour = say.known(t.low) }))
	end)
end
function C:repair(world, player, account, b)
	local t, say = M.tier(b), words.of(player, account)
	if not t then return say("{name} wears no armour.", { name = b.name }) end
	local price = M.repair_price(b)
	if price == 0 then return say("{name}'s armour is whole.", { name = b.name }) end
	return self:pay(world, player, account, b, t.item, say.known(t.word), price, function(w)
		b.plate = 1
		self.env.tell(w, player, say("{name}'s armour is whole again.", { name = b.name }))
	end)
end

-- A hit took `change` (negative) from beast entity `id` (entry `e`): its armour gives back what it can.
function C:absorb(world, id, e, change)
	local b = e.beast
	local t = M.tier(b)
	if not t or change >= 0 or (b.plate or 0) <= 0 then return end
	local cur, max = emf.health(world, id)
	if not cur or not max or cur <= 1 or max <= 0 then return end  -- dead, or held up by Second Wind
	local pool = t.share * max
	local amount = math.floor(math.min(-change, max - cur, b.plate * pool + 0.5))
	if amount >= 1 then emf.attribute_add(world, id, "health", amount) end
	b.plate = b.plate - amount / pool
	if b.plate * pool < 1 then
		b.plate = 0
		local owner = self.env.owner(world, e.account)
		if owner then
			local say = words.of(owner, e.account)
			self.env.tell(world, owner, say("{name}'s armour is broken: repair it on its card at a stable.", { name = b.name }))
		end
	end
	self.dirty = true
end

-- Every server step (it works once a second): the happy time runs while the owner is in the world.
function C:step(world)
	local now = self.env.now(world)
	local dt = self.last and now - self.last or 0
	if self.last and dt >= 0 and dt < 1 then return end
	self.last = now
	if dt > 0 and M.happiness then
		for _, account in ipairs(self.env.accounts()) do
			local here  -- asked once, and only for a player with a happy beast
			for _, b in ipairs(self.env.list(account)) do
				if (b.happy or 0) > 0 then
					if here == nil then here = self.env.owner(world, account) ~= nil end
					if here then
						b.happy = math.max(0, b.happy - dt)
						self.dirty = true
						if b.happy == 0 then
							b.happy = nil
							self.env.changed(world, b)
						end
					end
				end
			end
		end
	end
	self.next_save = self.next_save or now + SAVE_S
	if self.dirty and now >= self.next_save then
		self.dirty, self.next_save = false, now + SAVE_S
		self.env.save()
	end
end

return M
