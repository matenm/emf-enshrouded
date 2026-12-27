-- The server owner's limits on beasts out, on top of the active slots (slots.lua); 0, the default: no limit.
--   player_beasts_max: beasts out per player. A pack beast (species carrier) is not counted, as it takes no slot.
--   server_beasts_max: beasts out in the whole world, of the players in it, pack beasts too (each is one more creature).
-- A beast keeps its place while it rests after a fall or stepped aside, so it can come back; a player who leaves gives
-- their beasts' places up, and those come back only where there is room when the player does. What is over a limit goes
-- home (as when dismissed: nothing is lost) and its owner is told why:
--   over a player's limit: the last in their list. Over the server's (lowered): the last beast of whoever has most out,
--   again and again; pack beasts, which hold their owners' things, last of all. A ridden beast stays until its rider is off.
-- M.new(env) where env has: setting(key), beasts() (the roster), present() (account -> player entity, nil: not known
-- yet), ridden(id), dismiss(world, account, beast), tell(world, player, text).
local species = require("species")
local words = require("words")

local M = {}
local L = {}
L.__index = L

function M.new(env)
	local l = setmetatable({ env = env }, L)
	l:reset()
	return l
end

function L:reset() self.placed = setmetatable({}, { __mode = "k" }) end  -- beast -> true: it has a place in the world

function L:max(key)
	local n = tonumber(self.env.setting(key)) or 0
	return n > 0 and n or nil
end

-- `beast` is out in the world now.
function L:place(beast) self.placed[beast] = true end

-- The places taken in the world, and the beasts `account` has out (no pack beast), both without `but`.
function L:taken(but)
	local n = 0
	for account in pairs(self.env.present() or {}) do
		for _, b in ipairs(self.env.beasts():list(account)) do
			if b.out and b ~= but and self.placed[b] then n = n + 1 end
		end
	end
	return n
end
function L:out(account, but)
	local n = 0
	for _, b in ipairs(self.env.beasts():list(account)) do
		if b.out and b ~= but and not species.is_carrier(b.species) then n = n + 1 end
	end
	return n
end

local function per_player(say, n)
	return say.n(n, "this server allows 1 beast out per player", "this server allows {n} beasts out per player")
end
local function in_all(say, n)
	return say.n(n, "this server allows 1 beast out in all", "this server allows {n} beasts out in all")
end

-- Why `beast` of `account` (nil: any but a pack beast) cannot be out as well, or nil. `say`: words.lua's.
function L:refused(say, account, beast)
	local each, all = self:max("player_beasts_max"), self:max("server_beasts_max")
	if each and not (beast and species.is_carrier(beast.species)) and self:out(account, beast) >= each then
		return per_player(say, each)
	end
	if all and self:taken(beast) >= all then return say("{limit}, and they are out", { limit = in_all(say, all) }) end
end

-- How many more beasts `account` may have out by the limits.
function L:free(account)
	local each, all = self:max("player_beasts_max"), self:max("server_beasts_max")
	return math.max(0, math.min(each and each - self:out(account) or math.huge, all and all - self:taken() or math.huge))
end

-- What /beastmaster slots adds, "" without limits.
function L:text(say)
	local each, all = self:max("player_beasts_max"), self:max("server_beasts_max")
	if not each and not all then return "" end
	local own = each and say.n(each, "1 beast out per player", "{n} beasts out per player")
	local whole = all and say.n(all, "1 beast out in all ({now} now)", "{n} beasts out in all ({now} now)", { now = self:taken() })
	return ". " .. say("This server allows {beasts}.",
		{ beasts = own and whole and say("{a} and {b}", { a = own, b = whole }) or own or whole })
end

-- `why(say, max)`: per_player or in_all.
function L:home(world, account, owner, beast, why, max)
	local say = words.of(owner, account)
	self.env.dismiss(world, account, beast)
	self.placed[beast] = nil
	self.env.tell(world, owner, say("{name} goes home: {why}.", { name = beast.name, why = why(say, max) }), true)  -- several may go at once: none pushes another out unread
end

function L:ridden(b) return b.entity ~= nil and self.env.ridden(b.entity) end

function L:fit_player(world, account, owner, max)
	local room = max
	for _, b in ipairs(self.env.beasts():list(account)) do
		if b.out and self:ridden(b) and not species.is_carrier(b.species) then room = room - 1 end
	end
	for _, b in ipairs(self.env.beasts():list(account)) do
		if b.out and not self:ridden(b) and not species.is_carrier(b.species) then
			room = room - 1
			if room < 0 then self:home(world, account, owner, b, per_player, max) end
		end
	end
end

-- The beast that goes first when the server has too many out: its account and itself, or nil (all are ridden).
function L:first_to_go(accounts, present, carriers)
	local account, beast, most
	for _, a in ipairs(accounts) do
		local n, last = 0, nil
		for _, b in ipairs(present[a] and self.env.beasts():list(a) or {}) do
			if b.out then
				n = n + 1
				if species.is_carrier(b.species) == carriers and not self:ridden(b) then last = b end
			end
		end
		if last and (not most or n > most) then account, beast, most = a, last, n end
	end
	if beast or carriers then return account, beast end
	return self:first_to_go(accounts, present, true)
end

-- At each check, before the beasts that come back do. `present`: account -> player entity, the players in the world.
function L:step(world, present)
	local roster = self.env.beasts()
	local accounts = roster:accounts()
	local each, all = self:max("player_beasts_max"), self:max("server_beasts_max")
	for _, account in ipairs(accounts) do
		local owner = present[account]
		if owner and each then self:fit_player(world, account, owner, each) end
		for _, b in ipairs(roster:list(account)) do
			if not owner or not b.out then self.placed[b] = nil end
		end
	end
	local n = self:taken()
	for _, carriers in ipairs({ true, false }) do  -- who came back: their pack beast first
		for _, account in ipairs(accounts) do
			local owner = present[account]
			for _, b in ipairs(owner and roster:list(account) or {}) do
				if b.out and not self.placed[b] and species.is_carrier(b.species) == carriers then
					if all and n >= all then
						self:home(world, account, owner, b, in_all, all)
					else
						self:place(b)
						n = n + 1
					end
				end
			end
		end
	end
	while all and n > all do
		local account, b = self:first_to_go(accounts, present, false)
		if not b then break end
		self:home(world, account, present[account], b, in_all, all)
		n = n - 1
	end
end

return M
