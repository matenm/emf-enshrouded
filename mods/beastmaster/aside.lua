-- Summons that step aside: they leave the world for a while and come back beside their owner, free, when it ends.
-- While a player builds next to them (their owner, or another player within NEAR_M): the game most likely keeps a
-- no-build zone around every creature that runs the enemy AI, whatever its faction (the program
-- add_no_buildzones_enemy, docs/ENGINE_MAP.md; not seen in game), so one at your side would block building and placing
-- there. While their owner is in the air (on the glider, or a fall of AIR_FALL_S): one brought back beside them stood in
-- the air (the game's ground search reaches about 10 m) and fell (a player's report: a wolf died at every glide). And
-- after the aside command, until it is typed again, a summons is called up, or none is left.
-- Building counts once the cursor held a building item for BUILD_HOLD_S, the glider's states once they lasted GLIDE_S:
-- a moment of either (the hotbar scrolled past a placeable item, a state read for a step) sent the beasts aside in a
-- fight or on a road (a player's report from a dedicated server, 1.23).
-- (Necromancer ships its own copy of this rule: mods/necromancer/aside.lua.)
-- M.new(env) where env has setting(key); the setting "make_room" switches stepping aside while building on and off;
-- and riding(player) (optional): one on a beast counts as falling for the game, and is not in the air here.
local M = {}
local A = {}
A.__index = A

local GRACE_S = 3   -- they come back this long after the building stopped (the hammer goes back and forth)
local BUILD_HOLD_S = 1  -- the building cursor holds an item this long before it counts as building
local NEAR_M = 10   -- another player building this close to the summons, or to their owner, counts too
local SPREAD_M = 7  -- and while they are aside for it, that player within NEAR_M + SPREAD_M of the owner keeps them
                    -- aside: summons come back up to about this far from their owner (beside.lua), so they do not come
                    -- back within NEAR_M of the builder and go again
local GLIDE_S = 0.5     -- the glider's states (and the other flying ones) count once they lasted this long
local AIR_FALL_S = 1.5  -- a fall (or a hook swing) this long is being in the air; a jump is not
local AIR_DROP_M = 6    -- and the owner dropped this far since it began (1.5 s of falling is about 11 m; a slide is not)
local AIR_LAND_S = 1    -- they come back this long after their owner landed
local AIR_MOVE_M = 0.5  -- in the air only while the owner moved this far in the last AIR_STILL_S, and on the glider only
local AIR_STILL_S = 2   --   while their height changed this much (a glide sinks or rises; a state the game left over on
                        --   a player standing or walking on flat ground does not count)
-- The game's movement states (DynamicLocomotion.state): in the air at once (Flying 3, HangGliding 4, BuildingFlying 11),
-- or once it lasted AIR_FALL_S (Falling 2, HookPulling 5, HookSwinging 6).
local GLIDE = { [3] = true, [4] = true, [11] = true }
local FALL = { [2] = true, [5] = true, [6] = true }

function M.new(env)
	local a = setmetatable({ env = env }, A)
	a:reset()
	return a
end

-- A new world (or a reload): no one is aside.
function A:reset()
	self.manual = {}   -- account -> true: stepped aside by the command
	self.seen = {}     -- player entity -> when it was last seen building
	self.held = {}     -- player entity -> since when its building cursor holds an item
	self.players = {}  -- the player entities present at the last check (their cursors are read ten times a second)
	self.away = {}     -- account -> why its summons are aside ("build", "near", "air", "command"), as of the last check
	self.near = {}     -- account -> {player, metres}: who builds near, for "near"
	self.told = {}     -- "account why" -> true: told once
	self.air = {}      -- player entity -> {x, y, z, moved, vy, vmoved, since, since_y, up, state, off}: where they were,
	                   -- when they last moved AIR_MOVE_M (and up or down), since when (and from which height) they are
	                   -- off the ground and moving, when they were last counted in the air, their movement state at the
	                   -- last step and whether it was one of the air states
end

-- Ammunition and bait by the game's item names (Ammo_T1_Arrow_..., Ammo_T1_Spell_..., _Ammo_..., Material_..._FishingBait):
-- the game puts them in the building cursor too, while a bow, a staff or a rod is used.
local ammo = {}  -- item id -> whether it is one (ids are a hash of the item's GUID: the same in every world)
local function is_ammo(id)
	if ammo[id] == nil then
		local info = emf.item_info(id)
		if not info then return false end
		ammo[id] = info.name:find("^_?Ammo_") ~= nil or info.name:find("FishingBait", 1, true) ~= nil
	end
	return ammo[id]
end

local function piece(id)
	return id ~= 0 and not is_ammo(id)
end

-- The player holds something to build or place: the game's building cursor has an item that is no ammunition
-- (ServerCursor on the server; NetworkCursor is its copy for the clients). Seen in the game: a block or a chest in hand is
-- in both, an aimed staff's spell too, an aimed bow's arrow in NetworkCursor only; a sword is in neither.
function M.building(world, player)
	local c = world:get("ServerCursor", player)
	if c and piece(c.currentBuildingItemInstance.itemId) then return true end
	local n = world:get("NetworkCursor", player)
	return n ~= nil and piece(n.currentBuildingItemId)
end

-- The player builds: their cursor has held an item for BUILD_HOLD_S.
function A:builds(world, player, now)
	if not M.building(world, player) then
		self.held[player] = nil
		return false
	end
	local since = self.held[player]
	if not since or now < since then
		since = now
		self.held[player] = now
	end
	return now - since >= BUILD_HOLD_S
end

local function recent(t, now)
	return t ~= nil and now >= t and now - t <= GRACE_S
end

local function in_air(a, now)
	return a ~= nil and a.up ~= nil and now >= a.up and now - a.up <= AIR_LAND_S
end

-- Player `p`'s movement this step (its position and the game's movement state): true when it just went into the air.
function A:watch_air(world, p, now)
	local a = self.air[p]
	if not a then
		a = {}
		self.air[p] = a
	end
	local x, y, z = world:position(p)
	if x then
		if a.x == nil then
			a.x, a.y, a.z, a.vy = x, y, z, y
		elseif (x - a.x) ^ 2 + (y - a.y) ^ 2 + (z - a.z) ^ 2 >= AIR_MOVE_M * AIR_MOVE_M then
			a.x, a.y, a.z, a.moved = x, y, z, now
		end
		if math.abs(y - a.vy) >= AIR_MOVE_M then a.vy, a.vmoved = y, now end
	end
	-- a component of another size (a game update) is no error that pauses the mod: just no air
	local ok, loc = pcall(function() return world:get("DynamicLocomotion", p) end)
	local state = ok and loc and loc.state or nil
	a.state, a.off = state, GLIDE[state] or FALL[state] or false
	if a.off and self.env.riding and self.env.riding(p) then a.off = false end
	local moving = a.moved ~= nil and now - a.moved <= AIR_STILL_S
	if not a.off or not moving then  -- on the ground, or a state left over while standing still
		a.since = nil
		return false
	end
	if not a.since then a.since, a.since_y = now, y end
	if GLIDE[state] then
		if now - a.since < GLIDE_S then return false end
		if not a.vmoved or now - a.vmoved > AIR_STILL_S then return false end  -- its height does not change: no glide
	elseif now - a.since < AIR_FALL_S or not y or a.since_y - y < AIR_DROP_M then
		return false
	end
	local was = in_air(a, now)
	a.up = now
	return not was
end

-- Every step: reads the building cursors and the movement of the players present at the last check (a few component
-- reads each). True when one of them started building or went into the air just now: the caller then checks at once
-- instead of at the next second.
function A:watch(world, now)
	local started = false
	for _, p in ipairs(self.players) do
		if self:watch_air(world, p, now) then started = true end
	end
	if not self.env.setting("make_room") then
		self.seen, self.held = {}, {}
		return started
	end
	for _, p in ipairs(self.players) do
		if self:builds(world, p, now) then
			if not recent(self.seen[p], now) then started = true end
			self.seen[p] = now
		end
	end
	return started
end

-- Player `p` is in the air (on the glider, or falling for AIR_FALL_S), or landed less than AIR_LAND_S ago.
function A:in_air(p, now)
	return in_air(self.air[p], now)
end

-- Player `p`'s movement state at the last step (DynamicLocomotion.state, nil: none read), and whether it was one of the
-- air states (gliding, flying, falling, on the hook), however short.
function A:movement(p)
	local a = self.air[p]
	if not a then return nil, false end
	return a.state, a.off == true
end

-- The players present at the last check (entities).
function A:present()
	return self.players
end

-- At each check: the players present now (account -> entity), whose cursors watch reads.
function A:set_players(present)
	local list, here = {}, {}
	for _, e in pairs(present) do
		list[#list + 1] = e
		here[e] = true
	end
	self.players = list
	for _, t in ipairs({ self.seen, self.held, self.air }) do
		for e in pairs(t) do
			if not here[e] then t[e] = nil end
		end
	end
end

-- The distance from entity `a` to (x, y, z) when it is within `reach` metres, else nil.
local function within(world, a, x, y, z, reach)
	local ax, ay, az = world:position(a)
	if ax == nil then return nil end
	local d = math.sqrt((ax - x) ^ 2 + (ay - y) ^ 2 + (az - z) ^ 2)
	return d <= reach and d or nil
end

-- Whether `account`'s summons stay aside now, and why: "build" (their owner builds, or stopped less than GRACE_S ago),
-- "near" (another player does, within NEAR_M of the owner, where they come back, or of one of `spots`, the summons'
-- entity ids in the world; while they are aside for it, within NEAR_M + SPREAD_M of the owner), "air" (their owner is in the air, or landed less than AIR_LAND_S ago), "command" (the aside
-- command).
function A:check(world, account, owner, now, spots)
	local why
	local reach = self.away[account] == "near" and NEAR_M + SPREAD_M or NEAR_M
	self.near[account] = nil
	if self.env.setting("make_room") and owner then
		if self:builds(world, owner, now) then self.seen[owner] = now end
		if recent(self.seen[owner], now) then
			why = "build"
		else
			for _, p in ipairs(self.players) do
				if p ~= owner and recent(self.seen[p], now) then
					local x, y, z = world:position(p)
					local close = x ~= nil and within(world, owner, x, y, z, reach)
					for _, id in ipairs(x and not close and spots or {}) do
						close = within(world, id, x, y, z, NEAR_M)
						if close then break end
					end
					if close then
						why = "near"
						self.near[account] = { p, close }
						break
					end
				end
			end
		end
	end
	if not why and owner and self:in_air(owner, now) then why = "air" end
	if not why and self.manual[account] then why = "command" end
	self.away[account] = why
	return why ~= nil, why
end

-- For "near" at the last check: the player who builds and how far (metres) from the owner or the summons; else nil.
function A:near_by(account)
	local n = self.near[account]
	if not n then return nil end
	return n[1], n[2]
end

-- Building or being in the air keeps them aside now ("build", "near" or "air"), whatever the command says: a call or
-- raise would only go aside.
function A:building(world, account, owner, now, spots)
	local _, why = self:check(world, account, owner, now, spots)
	return why == "build" or why == "near" or why == "air", why
end

-- The aside command: true when the summons step aside now, false when the command's aside ends.
function A:toggle(account)
	self.manual[account] = not self.manual[account] or nil
	if not self.manual[account] and self.away[account] == "command" then self.away[account] = nil end
	return self.manual[account] == true
end

-- A call, raise, gather, the Come back item, or no summons left ends the command's aside: true when it was on.
function A:release(account)
	local was = self.manual[account] == true
	self.manual[account] = nil
	if self.away[account] == "command" then self.away[account] = nil end
	return was
end

-- Aside by the command (until it ends).
function A:by_command(account)
	return self.manual[account] == true
end

-- Aside by the command, while building or while in the air (as the last check saw it).
function A:is_aside(account)
	return self.manual[account] == true or self.away[account] ~= nil
end

-- Why `account`'s summons are aside as of the last check ("build", "near", "air", "command"), or nil.
function A:why(account)
	return self.away[account]
end

-- True the first time `account`'s summons step aside for `why` (to say why once).
function A:first(account, why)
	local key = account .. " " .. tostring(why)
	if self.told[key] then return false end
	self.told[key] = true
	return true
end

return M
