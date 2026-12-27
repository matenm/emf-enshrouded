-- A beast sent at a creature goes at once (1.37.0). Read from the game's code (build 1326332):
-- - An enemy01 creature looks at its pick (SelectedTargets.targets[1]) only when the pick's changeCounter is not the
--   targetCounter it noted last. Then it goes to Combat from Idle, Roaming, Guard, Sleep, ReturnHome, Investigate and the
--   other calm states alike; from the rest (Hit, Falling, Stunned) nothing comes of it and the count is used up. So a pick
--   written without a new count waited for something else to change it (seen: 1.5 to 9 s, a stroll walked to its end first).
-- - The program that picks drops a pick that is not in the creature's own list (DynamicAggro.targets) as Alarmed, and takes a
--   creature farther than maxNonPlayerTargetDistance off that list. It changes a listed pick only from
--   nextAllowedTargetChangeTime on. allowTargetSwitches alone does not hold a pick: the AI sets it back at each update.
local M = {}

local COMBAT = 6      -- enemy01 state
local ALARMED = 3     -- AggroTargetState
local IN_SIGHT = 1    -- LineOfSightState
local AGGRO = 12      -- the most a creature of the game has (maxCommitment), when its template does not say
local AGAIN_S = 0.5   -- a count that brought no fight is changed again after this
M.HOLD_NS = 2000000000  -- how long the game keeps the pick after the last write

-- What beast `id`'s template says: the most aggro it has, and how far (m) a creature may be (nil: not known).
local function kind(world, id)
	local t = world:template("Enemy01BehaviorState", id)
	local most = t and t.combatCommitmentSetup and t.combatCommitmentSetup.maxCommitment or 0
	local reach = t and t.combatSetup and t.combatSetup.maxNonPlayerTargetDistance or 0
	return most > 0 and most or AGGRO, reach > 0 and reach or nil
end

-- The place of `target` in the list `at`: its own, else a free one, else that of the least aggro.
local function place(at, target)
	local free, least = nil, nil
	for i = 1, #at do
		local t = at[i]
		if t.entityId == target then return t end
		if t.entityId == 0 then free = free or t end
		if not least or t.aggro < least.aggro then least = t end
	end
	return free or least
end

local function alarm(a, target, most, game_now)
	local t = a.targets and place(a.targets, target)
	if not t or (t.entityId == target and t.state == ALARMED and t.aggro >= most / 2) then return end
	if t.entityId ~= target then
		t.entityId = target
		t.reachableState = 0
		t.distanceToTarget = 0
		t.targetPriority = 0
	end
	t.lineOfSightState = IN_SIGHT
	t.lastStateChangeTime = game_now or 0
	t.state = ALARMED
	t.aggro = most
end

-- Beast `id` goes for `target`: written as its pick, held there, and the game told of it. Again and again while its order
-- runs; `again` (seconds, or nil) is what the last call returned: before it, a count is not changed anew. `game_now`: the
-- game's time in ns, nil while it is not known. Nothing for a target that is dead or gone, or too far for the game.
function M.press(world, id, target, now, again, game_now)
	local a = world:get("DynamicAggro", id)
	local s = a and world:get("SelectedTargets", id)
	local ai = s and world:get("DynamicEnemy01BehaviorState", id)
	if not (ai and s.targets) then return again end
	local x, y, z = world:position(id)
	local tx, ty, tz = world:position(target)
	if not (x and tx) or (emf.health(world, target) or 0) <= 0 then return again end
	local most, reach = kind(world, id)
	if reach and (x - tx) ^ 2 + (y - ty) ^ 2 + (z - tz) ^ 2 > reach ^ 2 then return again end
	alarm(a, target, most, game_now)
	if game_now and a.nextAllowedTargetChangeTime < game_now + M.HOLD_NS / 2 then
		a.nextAllowedTargetChangeTime = game_now + M.HOLD_NS
	end
	local t = s.targets[1]
	local new = t.targetEntityId ~= target
	if new then t.targetEntityId = target end
	if t.targetRootEntityId ~= target then t.targetRootEntityId = target end
	if not new and (ai.state == COMBAT or ai.targetCounter ~= t.changeCounter or again and now < again) then return again end
	t.changeCounter = (t.changeCounter + 1) % 65536
	t.flags = 0
	return now + AGAIN_S
end

-- The order is over: the game may change the pick again. `drop`: the target may not be fought any more (dead, or friendly
-- now), so it leaves the beast's list too.
function M.over(world, id, target, drop)
	local a = world:get("DynamicAggro", id)
	if not a then return end
	if a.nextAllowedTargetChangeTime ~= 0 then a.nextAllowedTargetChangeTime = 0 end
	for i = 1, drop and a.targets and #a.targets or 0 do
		local t = a.targets[i]
		if t.entityId == target then t.state, t.aggro = 0, 0 end
	end
end

-- Whether beast `id` is in a fight as the game has it.
function M.fighting(world, id)
	local ai = world:get("DynamicEnemy01BehaviorState", id)
	return ai ~= nil and ai.state == COMBAT
end

return M
