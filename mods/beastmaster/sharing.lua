-- A beast its owner shares (beast.shared, off at the start; kept with the world: roster.lua's sh lines): any other
-- player in the world may ride it, with the rules the owner has (riding.lua), and tell it to Stay or to Follow. It stays
-- its owner's: it is called, sent home, sent to fight and looked after by them alone, its kills are theirs, and a pack
-- beast's bag opens for them only (bag.lua).
--   Follow, from a friend, sends it back to its owner. A friend who gets off farther than leash_m from the owner leaves it
--   waiting there (a Stay post with `lent`, the friend's account): it comes back to its owner once that friend is farther
--   than post_far_m from the spot, or left the world (pack.lua). Nearer to the owner it goes to them at once.
-- M.new(env) where env has: ids() (entity id -> {account, beast}, the beasts out: pack.lua), pack() (its posts and
-- orders), riding() (riding.lua's), setting(key), now(world), tell(world, player, text), creatures(world, x, z, range) (census.lua's), save().
local aim = require("aim")
local cut = require("text").cut
local riding_mod = require("riding")

local M = {}
local S = {}
S.__index = S

M.ORDER_M = 8       -- m: a friend's order reaches this far
M.NAME_M = 40       -- m: a shared beast named by a friend is looked for this near
local TOLD_S = 60   -- s: the owner hears at most this often who rides a beast

function M.new(env)
	return setmetatable({ env = env, told = setmetatable({}, { __mode = "k" }) }, S)
end

function S:reset() self.told = setmetatable({}, { __mode = "k" }) end

function M.button(b)
	return { key = "share", line = 10, text = "Shared: " .. (b.shared and "yes" or "no"),
		tip = "Shared: other players may ride it and tell it to Stay or Follow. It stays yours" }
end

local function apart(world, a, b)
	local x, y, z = world:position(a)
	local u, v, w = world:position(b)
	return x and u and math.sqrt((x - u) ^ 2 + (y - v) ^ 2 + (z - w) ^ 2) or math.huge
end

local function lent_to(e, account) return e ~= nil and e.beast.shared and account ~= nil and e.account ~= account end

-- The owner shares `b`, or not any more (`on` false): a friend on it gets off, and it comes back to its owner.
function S:set(world, account, b, on)
	b.shared = on or nil
	self.env.save()
	if on then return b.name .. " is shared: other players may ride it and tell it to Stay or Follow." end
	local pack, riding = self.env.pack(), self.env.riding()
	local owner = pack:owner(world, account)
	local rider = b.entity and riding:rider(b.entity)
	if rider and rider ~= owner then riding:finish(world, rider) end
	if pack:lent(b) and owner then pack:follow(world, owner, b) end
	return b.name .. " is yours alone again."
end

-- The entries {account, beast} of the beasts shared with `player` within `range` m of them, the nearest first.
function S:near(world, player, account, range)
	local out = {}
	for id, e in pairs(self.env.ids()) do
		if lent_to(e, account) then
			local d = apart(world, player, id)
			if d <= range then out[#out + 1] = { d = d, id = id, e = e } end
		end
	end
	table.sort(out, function(a, b) return a.d < b.d or a.d == b.d and a.id < b.id end)
	for i, o in ipairs(out) do out[i] = o.e end
	return out
end

-- The one under their crosshair within ORDER_M, the one named `name` within NAME_M; or nil.
function S:aimed(world, player, account)
	local ids = self.env.ids()
	local x, _, z = world:position(player)
	if not x then return nil end
	local id = aim.pick(world, player, M.ORDER_M, function(e) return lent_to(ids[e], account) end, nil,
		self.env.creatures(world, x, z, M.ORDER_M))
	return id and ids[id] or nil
end
function S:named(world, player, account, name)
	for _, e in ipairs(self:near(world, player, account, M.NAME_M)) do
		if e.beast.name:lower() == name:lower() then return e end
	end
end

-- The nearest one that can carry `player` now, or nil.
function S:mount(world, player, account)
	local riding = self.env.riding()
	for _, e in ipairs(self:near(world, player, account, riding_mod.REACH_M)) do
		if not riding:refusal(world, player, e.beast) then return e end
	end
end

-- A friend's "stay" or "follow" for entry `e`. What it did.
function S:order(world, account, e, word)
	local pack, b = self.env.pack(), e.beast
	local owner = pack:owner(world, e.account)
	if not owner then return b.name .. "'s owner is not here." end
	if pack:ridden(b.entity) then return b.name .. " is being ridden." end
	if word == "follow" then
		return pack:follow(world, owner, b) and b.name .. " goes back to its owner." or b.name .. " follows its owner already."
	end
	local ok, why = pack:post(world, e.account, b, "stay", nil, account)
	if not ok then return "That did not work: " .. tostring(why) .. "." end
	return b.name .. " stays here. Follow sends it back to its owner."
end

-- A friend sits on it: its owner hears who.
function S:began(world, id, ride)
	local e, now = self.env.ids()[id], self.env.now(world)
	local owner = e and self.env.pack():owner(world, e.account)
	if not owner or now - (self.told[e.beast] or -math.huge) < TOLD_S then return end
	self.told[e.beast] = now
	local name = world.character_name and world:character_name(ride.rider)
	name = name and cut(tostring(name):gsub("%c", ""), 24)
	self.env.tell(world, owner, string.format("%s rides %s.", name and name ~= "" and name or "Another player", e.beast.name))
end

-- A friend got off.
function S:ended(world, id, ride)
	local e = self.env.ids()[id]
	if not (e and e.beast == ride.beast and e.beast.shared) or world:account(ride.rider) ~= ride.lent then return end
	local pack = self.env.pack()
	local owner = pack:owner(world, e.account)
	if not owner or apart(world, owner, id) <= self.env.setting("leash_m") then return end
	if pack:post(world, e.account, e.beast, "stay", nil, ride.lent) then
		self.env.tell(world, ride.rider, e.beast.name .. " waits here for you. Follow sends it back to its owner.")
	end
end

return M
