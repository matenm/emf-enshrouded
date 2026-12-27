-- The pack beast's bag (GitHub #48): E Open at the pack beast (a llama, a camel or a mule) shows the game's chest screen of its own inventory (the
-- llama's template carries a 16-slot InventorySetup); what is in it is kept with the world as lines
-- "c <account> <item> <count> <level> <rarity>" and put back when the llama is called again (the creature itself is not
-- saved by the game). Gear (a stack with its own item entity) keeps its level and rarity; its wear is mended.
--
-- M.new(env) where env has: now(world), tell(world, player, text), save(), and (set once the pack exists)
-- owns(id, account): `id` is still that account's pack beast out in the world; players(world) (optional, census.lua's:
-- account -> player entity; without it every entity of the world is looked at).
local species = require("species")
local words = require("words")

local M = {}
local B = {}
B.__index = B

local OFFER = { verb = "Open", sequence = "chest", range = 6 }  -- sequence "chest": EMF's Lua 1.42
local OFFER_EVERY_S = 5   -- offered again this often while EMF no longer holds the offer (the game may drop it)
local REFUSED_WAIT_S = 30 -- a refused offer is tried again after this long
local PUT_WAIT_S = 30     -- a new llama's inventory may take this long to be set up; then its items wait for the next call
local GUARD_M = 8         -- another player this near: the bag is not offered (the game's chest screen opens for anyone)
local GUARD_EVERY_S = 1   -- how often who stands near is looked at
local ASK_AGAIN_S = 60    -- a harness the game did not know is looked up again after this long (a lookup reads its whole item list)

function M.new(env)
	return setmetatable({
		env = env,
		stacks = {},    -- account -> { {item, count, level, rarity}, ... } as kept with the world
		left = {},      -- account -> gear that fitted nowhere: into the next pack beast (its bag now does not hold it)
		live = {},      -- llama entity -> { account, owner, spawned_at, asked, waiting, restored, offered, ... }
		harnesses = {}, -- harness -> its item's id, as far as the game knows it
		no_chest = false,  -- an older EMF Lua: no bag (said once in the log)
	}, B)
end

function B:reset()
	self.stacks, self.left, self.live = {}, {}, {}
	self.ask_after = nil
end

-- The kind of pack beast `player` carries the harness or saddle of (the first in species.lua's order, as
-- /beastmaster pack takes them), or nil.
function B:harness(world, player)
	local t = self.env.now(world)
	local ask = not self.ask_after or t >= self.ask_after
	if ask then self.ask_after = t + ASK_AGAIN_S end
	local kinds = {}
	for _, sp in ipairs(species.list) do
		if sp.carrier and sp.harness then
			if ask and not self.harnesses[sp.harness] then
				local ok, id = pcall(emf.item, sp.harness)
				self.harnesses[sp.harness] = ok and id or nil
			end
			if self.harnesses[sp.harness] then kinds[#kinds + 1] = sp end
		end
	end
	if #kinds == 0 then return nil end
	local has = {}
	for _, st in ipairs(M.read(world, player) or {}) do has[st.item] = true end
	for _, sp in ipairs(kinds) do
		if has[self.harnesses[sp.harness]] then return sp end
	end
	return nil
end

-- All that is kept for `account`, what fitted nowhere too, as one list.
function B:kept(account)
	local all = {}
	for _, list in ipairs({ self.stacks[account] or {}, self.left[account] or {} }) do
		for _, st in ipairs(list) do all[#all + 1] = st end
	end
	return all
end

-- The stacks in llama `id`'s inventory now, or nil while the game has not set it up.
function M.read(world, id)
	local setup = world:get("InventorySetup", id)
	if not setup or not setup.isInitialized then return nil end
	local out = {}
	local links = setup.linksEntities
	for i = 1, #links do
		local inv_id = links[i]
		local inv = inv_id ~= 0 and world:get("Inventory", inv_id)
		if inv then
			for j = 1, #inv.slots do
				local s = inv.slots[j]
				if s.id ~= 0 and s.data.count > 0 then
					local st = { item = s.id, count = s.data.count, level = 0, rarity = 0 }
					local pide = s.data.pide
					local state = pide ~= 0 and world:get("ItemState", pide)
					if state then st.level, st.rarity = state.itemLevelUi or 0, tonumber(state.itemRarityUi) or 0 end
					out[#out + 1] = st
				end
			end
		end
	end
	return out
end

local function same(a, b)
	if #a ~= #b then return false end
	for i = 1, #a do
		local x, y = a[i], b[i]
		if x.item ~= y.item or x.count ~= y.count or x.level ~= y.level or x.rarity ~= y.rarity then return false end
	end
	return true
end

-- The llama `id` of `account` came into the world beside `owner`: its kept items go back in once the game has set up its
-- inventory, and only then is its bag offered.
function B:spawned(world, account, id, owner)
	self.live[id] = { account = account, owner = owner, spawned_at = self.env.now(world) }
end

-- Whether `id` is still this entry's llama, alive: a fallen llama, or an id the game gave to something else, is left
-- alone (its last snapshot stands).
function B:still(world, id, l)
	if self.env.owns and not self.env.owns(id, l.account) then return false end
	local cur = emf.health(world, id)
	-- a new pack beast reads 0 health for its first moments, until the game fills it in (seen live): only 0 after it
	-- was alive is a fall
	if cur ~= nil and cur > 0 then l.alive = true end
	return not (l.alive and cur ~= nil and cur <= 0)
end

-- Its owner's bag is offered while no other player stands near (the game's chest screen would open for them too).
function B:guard(world, id, l, now)
	if self.no_chest or now < (l.guard_at or 0) then return end
	l.guard_at = now + GUARD_EVERY_S
	local x, y, z = world:position(id)
	if not x then return end
	local other = false
	if self.env.players then  -- the census's (census.lua): account -> player entity
		for account, p in pairs(self.env.players(world)) do
			if account ~= l.account then
				local px, py, pz = world:position(p)
				if px and (px - x) ^ 2 + (py - y) ^ 2 + (pz - z) ^ 2 <= GUARD_M * GUARD_M then other = true end
			end
		end
	else
		for _, p in ipairs(world:entities()) do
			if world:get("PlayerState", p) and world:account(p) ~= l.account then
				local px, py, pz = world:position(p)
				if px and (px - x) ^ 2 + (py - y) ^ 2 + (pz - z) ^ 2 <= GUARD_M * GUARD_M then other = true end
			end
		end
	end
	if other then
		if l.offered then
			emf.offer_remove(world, id)
			l.offered = false
		end
		return
	end
	local dropped = l.offered and emf.offered and not emf.offered(world, id)
	if (not l.offered or dropped) and now >= (l.offer_at or 0) then self:offer(world, id, l, now) end
end

function B:offer(world, id, l, now)
	local ok, res = pcall(emf.offer, world, id, OFFER, function(w, player, entity) self:opened(w, player, entity) end)
	if not ok then
		if tostring(res):find("sequence", 1, true) then
			self.no_chest = true  -- an older Lua: no chest sequence
			emf.log("the pack beast's bag needs EMF's Lua 1.42 or newer (" .. tostring(res) .. ")")
		else
			emf.log("the pack beast's bag could not be offered: " .. tostring(res))
		end
		l.offer_at = now + REFUSED_WAIT_S
		return
	end
	if res then
		l.offered, l.offer_at = true, now + OFFER_EVERY_S
	else
		l.offered, l.offer_at = false, now + REFUSED_WAIT_S  -- the game's or another mod's offer is on it
	end
end

-- E at the llama: its owner's chest screen opens by the game's own sequence; anyone else is told whose bag it is.
function B:opened(world, player, entity)
	local l = self.live[entity]
	if not l then return end
	local acct = world:account(player)
	if acct and acct ~= l.account then
		local name, say = l.owner and world.character_name and world:character_name(l.owner), words.of(player, acct)
		self.env.tell(world, player, name and say("Only {name} opens this bag.", { name = name }) or say("Only its owner opens this bag."))
	end
end

-- Puts the kept items into a new llama once its inventory is set up (what does not go in goes to its owner); then
-- follows what is in it, and offers its bag.
function B:step(world)
	local now = self.env.now(world)
	for id, l in pairs(self.live) do
		if not self:still(world, id, l) then
			self.live[id] = nil
		elseif not l.restored then
			if not l.asked then
				local setup = world:get("InventorySetup", id)
				if setup and setup.isInitialized then
					l.asked = true
					local stacks = self:kept(l.account)
					self.stacks[l.account], self.left[l.account] = stacks, nil
					l.waiting = #stacks
					if l.waiting == 0 then l.restored = true end
					for _, st in ipairs(stacks) do
						emf.put(world, id, st.item, st.count, function(w, added)
							if self.live[id] ~= l then return end  -- it left meanwhile: all of it is still kept
							added = added or 0
							if added < st.count and l.owner and st.level == 0 then
								emf.give(w, l.owner, st.item, st.count - added)
							elseif added < st.count and l.owner then
								self:hand(w, l.account, l.owner, { item = st.item, count = st.count - added, level = st.level, rarity = st.rarity })
							end
							l.waiting = l.waiting - 1
							if l.waiting <= 0 then l.restored = true end
						end, st.level > 0 and { level = st.level, rarity = st.rarity } or nil)
					end
				elseif now - l.spawned_at > PUT_WAIT_S then
					self.live[id] = nil  -- never offered: its items wait for the next call
				end
			end
		else
			self:snapshot(world, id)
			self:guard(world, id, l, now)
		end
	end
end

-- What is in llama `id` now becomes what is kept (saved when it changed). Only once its kept items went back in: a new
-- llama's empty bag never replaces them.
function B:snapshot(world, id)
	local l = self.live[id]
	if not l or not l.restored or not self:still(world, id, l) then return end
	local now = M.read(world, id)
	if not now then return end
	if not same(now, self.stacks[l.account] or {}) then
		self.stacks[l.account] = now
		self.env.save()
	end
end

-- The llama `id` leaves the world (sent home, aside, its owner left): its bag as it is now is kept.
function B:gone(world, id)
	if not self.live[id] then return end
	self:snapshot(world, id)
	self.live[id] = nil
end

-- The llama was released for good: what it carried goes to its owner (what does not fit drops at their feet). Without
-- the owner's entity the items stay kept (a new llama brings them).
function B:release(world, account, owner)
	if not owner then return end
	local stacks = self:kept(account)
	self.stacks[account], self.left[account] = nil, nil
	for _, st in ipairs(stacks) do self:hand(world, account, owner, st) end
	self.env.save()
end

-- Stack `st` to player `owner`: what does not fit drops at their feet. Gear would lose its level and rarity there: it
-- stays kept, for their next pack beast.
function B:hand(world, account, owner, st)
	local gear = st.level > 0
	emf.put(world, owner, st.item, st.count, function(w, added)
		local rest = st.count - (added or 0)
		if rest <= 0 then return end
		if not gear then
			emf.give(w, owner, st.item, rest)
			return
		end
		local left = self.left[account] or {}
		self.left[account] = left
		left[#left + 1] = { item = st.item, count = rest, level = st.level, rarity = st.rarity }
		self.env.save()
		self.env.tell(w, owner, words.of(owner, account)("Your bag is full: some gear stays in the pack bag. Your next pack beast brings it."))
	end, gear and { level = st.level, rarity = st.rarity } or nil)
end

function B:serialize()
	local lines = {}
	local accounts = {}
	for account in pairs(self.stacks) do accounts[account] = true end
	for account in pairs(self.left) do accounts[account] = true end
	for account in pairs(accounts) do
		for _, st in ipairs(self:kept(account)) do
			lines[#lines + 1] = string.format("c %s %d %d %d %d", account, st.item, st.count, st.level, st.rarity)
		end
	end
	table.sort(lines)
	return table.concat(lines, "\n")
end

function B:load(text)
	self:reset()
	for line in (text or ""):gmatch("[^\r\n]+") do
		local account, item, count, level, rarity = line:match("^c (0x%x+) (%d+) (%d+) (%d+) (%d+)%s*$")
		if account then
			local list = self.stacks[account] or {}
			list[#list + 1] = { item = tonumber(item), count = tonumber(count), level = tonumber(level),
				rarity = tonumber(rarity) }
			self.stacks[account] = list
		end
	end
end

return M
