-- Sneak together (1.34.0): while a player sneaks, their beasts out start no fight on their own. pack.lua keeps them calm
-- then, as passive ones, and sends none hunting; a beast that is bitten still defends itself, and one on Guard keeps
-- guarding its spot. It ends at once when the player strikes a creature, is hit by one, or gives Attack, and begins
-- again LOUD_S after the last hit of that fight while they still sneak.
-- Sneaking is the game's actor state InSneakMode (Actor.currentState), read as the game reads it: with what the running
-- action sequence sets and clears.
-- M.new(env) where env has: now(world), setting(key), account_of(world, id) (whose side a player or a beast is on).
local M = {}
local Q = {}
Q.__index = Q

local SNEAK = 1 << 21  -- actor StateFlag InSneakMode
local LOUD_S = 10
local PLAYER_SIDE = { [7] = true, [8] = true, [11] = true }  -- Player, AutomatedPlayer, PlayerAlly

function M.new(env)
	local q = setmetatable({ env = env }, Q)
	q:reset()
	return q
end

function Q:reset()
	self.on = {}    -- account -> true: their beasts are quiet now
	self.loud = {}  -- account -> until when they are not
end

-- A 64 bit field as Lua's whole number (from 2^63 up it is read as a float: its lowest bits are lost, not this one).
local function bits(v) return math.type(v) == "integer" and v or math.tointeger(v - 2.0 ^ 64) or 0 end

-- Whether player `p` sneaks. (A component of another size, after a game update, is no error that pauses the mod: they
-- do not sneak then.)
function M.sneaks(world, p)
	local ok, yes = pcall(function()
		local a = world:get("Actor", p)
		if not a then return false end
		local v, run = bits(a.currentState), a.currentAction.playbackContext
		if run.state & 1 ~= 0 then v = (v | bits(run.setStateMask)) & ~bits(run.unsetStateMask) end
		return v & SNEAK ~= 0
	end)
	return ok and yes
end

function Q:is(account) return self.on[account] == true end

-- `account`'s beasts may fight now (Attack, or the player's fight).
function Q:wake(world, account)
	self.on[account] = nil
	self.loud[account] = self.env.now(world) + LOUD_S
end

local function creature(world, id)
	local f = world:get("Faction", id)
	return f ~= nil and not PLAYER_SIDE[f.faction]
end

-- A hit: a player's on a creature, or a creature's on a player. A beast's own only counts in a fight that is on.
function Q:on_hit(world, source, target)
	if not source or source == 0 or source == target then return end
	for mine, other in pairs({ [source] = target, [target] = source }) do
		local account = self.env.account_of(world, mine)
		if account and creature(world, other) and (world:get("PlayerState", mine) or not self.on[account]) then
			self:wake(world, account)
		end
	end
end

-- Every server step: `owners` account -> player entity.
function Q:step(world, owners)
	local now, on = self.env.now(world), {}
	if self.env.setting("sneak_quiet") ~= false then
		for account, p in pairs(owners) do
			if now >= (self.loud[account] or -math.huge) and M.sneaks(world, p) then on[account] = true end
		end
	end
	self.on = on
end

return M
