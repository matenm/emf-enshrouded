-- What is not installed: Beastmaster works alone, but some of its settings need a content pack, and riding a C# mod. One
-- message, WAIT_S after the host's character is loaded (on a dedicated server: the first player's there), names what is
-- missing and what it would give. Once in a world for each M.VERSION of the message (kept with the world: "mp <version>"),
-- with the setting tips.
-- The packs are known by an item each has. The bear pack has none, and only a spawn would tell: it is not looked for.
-- M.new(env) where env has: setting(key), tell(world, player, text), save(), present() (account -> player entity),
-- ready(world, player) (their character is loaded), stable() (the game has the beasts pack's Stable), no_rides(world)
-- (the core takes C# mods and the Rides mod is not there).
local species = require("species")
local words = require("words")

local M = {}
local P = {}
P.__index = P

M.VERSION = 1
M.WAIT_S = 20

function M.new(env)
	return setmetatable({ env = env, told = 0 }, P)
end

function P:load(text)
	self.told, self.since, self.done = 0, nil, nil
	for v in ("\n" .. (text or "")):gmatch("\nmp (%d+)") do self.told = tonumber(v) end
end

function P:serialize()
	return self.told > 0 and "mp " .. self.told or ""
end

-- Whether the game has one of the wilds pack's harnesses.
local function harness()
	for _, sp in ipairs(species.list) do
		if sp.harness then
			local ok, id = pcall(emf.item, sp.harness)
			if ok and id then return true end
		end
	end
	return false
end

-- What is missing that the settings ask for, each with what it gives.
local function list(self, world, say)
	local on, out = self.env.setting, {}
	if emf.item then
		if (on("home_beasts") or on("breeding") or on("wild_bears")) and not self.env.stable() then
			out[#out + 1] = say("the beasts pack (a Stable, Training Grounds and Breeding Den to build, wild aurochs and snakes)")
		end
		if on("wild_replace_pct") > 0 and not harness() then
			out[#out + 1] = say("the wilds pack (foxes, big cats and more in the wild, pack beasts)")
		end
	end
	if self.env.no_rides(world) then out[#out + 1] = say("Beastmaster Rides (riding your beasts)") end
	return out
end

local function to_whom(self, world)
	local host = emf.local_player()
	if host and host ~= 0 then return self.env.ready(world, host) and host or nil end
	for _, player in pairs(self.env.present() or {}) do
		if self.env.ready(world, player) then return player end
	end
end

function P:step(world, now)
	if self.done or self.told >= M.VERSION or not self.env.setting("tips") then return end
	local player = to_whom(self, world)
	if not player then
		self.since = nil
		return
	end
	self.since = self.since or now
	if now - self.since < M.WAIT_S then return end
	self.done = true
	local say = words.of(player, world:account(player))
	local all = list(self, world, say)
	if #all == 0 then return end
	self.env.tell(world, player, say.n(#all,
		"Not installed or switched off: {parts}. It is in Beastmaster's download; the rest works without it.",
		"Not installed or switched off: {parts}. They are in Beastmaster's download; the rest works without them.",
		{ parts = say.list(all) }))
	self.told = M.VERSION
	self.env.save()
end

return M
