-- Tips for a new Beastmaster, each told once to a player (kept with the world): how to tame, when they have no beast and
-- one that can be tamed is near; what to do with it, after their first; and that it can be ridden, from the day it can.
-- M.new(env) where env has: setting(key), tell(world, player, text), save(), beasts() (the roster), present() (account ->
-- player entity), near(world, player) (the kind of a wild beast that can be tamed near them, or nil), bait(kind) (its
-- bait's name, or nil), carries(world, player, beast) (it can be ridden now), host(player) (they play on this game: the
-- keys in the settings are theirs)
local species = require("species")
local words = require("words")

local M = {}
local T = {}
T.__index = T

M.EVERY_S = 2
M.GAP_S = 30   -- from one tip of a player to the next, and how long their first beast is out before its tip
M.NEAR_M = 25

function M.new(env)
	return setmetatable({ env = env, next_t = 0, last = {}, out = {} }, T)
end

function T:reset()
	self.next_t, self.last, self.out = 0, {}, {}
end

local function wheel(self, say, player)
	return self.env.host(player) and say("the beast wheel ({key})", { key = self.env.setting("wheel_key") }) or say("the beast wheel")
end

-- The tip for `account` now: its letter in the save and its text, or nil. The letter "n" has no text: they had no beast.
local function pick(self, world, account, player, now, told)
	local list, fighters, say = self.env.beasts():list(account), {}, words.of(player, account)
	for _, b in ipairs(list) do
		if not species.is_carrier(b.species) then fighters[#fighters + 1] = b end  -- a pack beast neither fights nor learns
	end
	if #fighters == 0 then
		if not told:find("n", 1, true) then return "n" end
		local sp = not told:find("w", 1, true) and self.env.near(world, player)
		if sp then
			local bait, feeds = self.env.bait(sp, say), self.env.setting("feed_count")
			local it = { kind = species.word(sp, say), n = self.env.setting("tame_health_pct"), wheel = wheel(self, say, player), bait = bait,
				times = say.n(feeds, "once", "{n} times") }
			return "w", bait and say("The {kind} near you can be yours. Beat it below {n} % health and choose Tame on {wheel}, " ..
				"or choose Feed {times} with {bait} in your bag.", it)
				or say("The {kind} near you can be yours. Beat it below {n} % health and choose Tame on {wheel}.", it)
		end
	elseif #fighters == 1 and told:find("n", 1, true) and not told:find("f", 1, true) then
		local b = fighters[1]
		if not (b.out and b.entity) then
			self.out[account] = nil
		else
			self.out[account] = self.out[account] or now
			if now - self.out[account] >= M.GAP_S then
				return "f", say("{name} follows you and fights for you. Hold {wheel} to call or dismiss it and to choose how it fights. " ..
					"At a stable you give it talents.", { name = b.name, wheel = wheel(self, say, player) })
			end
		end
	end
	if not told:find("r", 1, true) then
		for _, b in ipairs(list) do
			if self.env.carries(world, player, b) then
				local it = { name = b.name, key = self.env.setting("ride_key") }
				return "r", self.env.host(player) and say("{name} lets you ride it now: stand beside it and press {key}.", it)
					or say("{name} lets you ride it now: stand beside it and choose Ride on the beast wheel.", it)
			end
		end
	end
end

function T:step(world, now)
	if now < self.next_t then return end
	self.next_t = now + M.EVERY_S
	if not self.env.setting("tips") then return end
	local tips = self.env.beasts().tips
	for account, player in pairs(self.env.present() or {}) do
		if now - (self.last[account] or -M.GAP_S) >= M.GAP_S then
			local letter, text = pick(self, world, account, player, now, tips[account] or "")
			if letter then
				tips[account] = (tips[account] or "") .. letter
				if text then
					self.last[account] = now
					self.env.tell(world, player, text)
				end
				self.env.save()
			end
		end
	end
end

return M
