-- Tips for a new Beastmaster, each told once to a player (kept with the world): how to tame, when they have no beast and
-- one that can be tamed is near; what to do with it, after their first; and that it can be ridden, from the day it can.
-- M.new(env) where env has: setting(key), tell(world, player, text), save(), beasts() (the roster), present() (account ->
-- player entity), near(world, player) (the kind of a wild beast that can be tamed near them, or nil), bait(kind) (its
-- bait's name, or nil), carries(world, player, beast) (it can be ridden now), host(player) (they play on this game: the
-- keys in the settings are theirs)
local M = {}
local T = {}
T.__index = T

M.EVERY_S = 2
M.GAP_S = 30   -- from one tip of a player to the next, and from their first beast to its tip
M.NEAR_M = 25

function M.new(env)
	return setmetatable({ env = env, next_t = 0, last = {}, had = {} }, T)
end

function T:reset()
	self.next_t, self.last, self.had = 0, {}, {}
end

local function wheel(self, player)
	return self.env.host(player) and string.format("the beast wheel (%s)", self.env.setting("wheel_key")) or "the beast wheel"
end

-- The tip for `account` now: its letter in the save and its text, or nil.
local function pick(self, world, account, player, now, told)
	local list = self.env.beasts():list(account)
	if #list == 0 then
		self.had[account] = false
		local sp = not told:find("w", 1, true) and self.env.near(world, player)
		if not sp then return nil end
		local bait = self.env.bait(sp)
		return "w", string.format("The %s near you can be yours. Beat it below %d %% health and choose Tame on %s%s.",
			sp.name:lower(), self.env.setting("tame_health_pct"), wheel(self, player),
			bait and ", or choose Feed three times with " .. bait .. " in your bag" or "")
	end
	if #list == 1 and not told:find("f", 1, true) then
		if self.had[account] == false then self.had[account] = now end  -- it came just now: the taming's own message first
		if self.had[account] and now - self.had[account] >= M.GAP_S then
			local b = list[1]
			return "f", string.format("%s follows you and fights for you. Hold %s to call it, send it home or choose how it fights. " ..
				"At a stable you give it talents.", b.name, wheel(self, player))
		end
	end
	if not told:find("r", 1, true) then
		for _, b in ipairs(list) do
			if self.env.carries(world, player, b) then
				return "r", string.format("%s lets you ride it now: stand beside it and %s.", b.name,
					self.env.host(player) and "press " .. self.env.setting("ride_key") or "choose Ride on the beast wheel")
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
				self.last[account] = now
				self.env.tell(world, player, text)
				self.env.save()
			end
		end
	end
end

return M
