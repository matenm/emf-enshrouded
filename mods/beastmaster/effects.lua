-- What players see of what a beast does: the game's own short effects (templates every install has), shown at a creature.
-- They are only seen: nothing is dealt or healed by them, and each goes away by itself. One the game refuses (a game
-- update took it out) is not tried again until the next world, logged once.
-- M.new(env) where env has: setting(key), log(text).
local M = {}
local E = {}
E.__index = E

-- What happens -> the template and how far over the creature's feet it is shown (m).
M.LIST = {
	bleed = { "155a3096-7dbf-429c-b909-4f6096f7e1ec", 0.7 },   -- VFX_WeaponGem_GemOfBleeding_Debuff_Tick
	beaten = { "155a3096-7dbf-429c-b909-4f6096f7e1ec", 0.7 },  -- the same, for a trial's animal as it goes
	poison = { "eee801de-8da6-4e11-b5f7-159205ffb139", 0.7 },  -- VFX_Debuff_Poison_GemPerk_DamageOverTime
	joy = { "2c411630-8a38-41a3-b3d2-a263609a1bdb", 0.5 },     -- VFX_Resource_Increase_Health
}

function M.new(env)
	return setmetatable({ env = env, off = {} }, E)
end

function E:reset()
	self.off = {}
end

-- Shows `what` at creature `id`.
function E:show(world, what, id)
	local fx = M.LIST[what]
	if not fx or self.off[what] or not self.env.setting("effects") then return end
	local x, y, z = world:position(id)
	if not x then return end
	local new = emf.spawn(world, fx[1], x, y + fx[2], z)
	if new and new ~= 0 then return end
	self.off[what] = true
	self.env.log("the effect " .. what .. " is not shown until the next world load: the game refused it")
end

return M
