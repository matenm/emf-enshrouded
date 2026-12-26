-- Where a beast comes to its owner (a call, its return after stepping aside or a rest, the leash's teleport): behind
-- them, out of the way of their blows and of the foe's. Beasts brought 2 m east of their owner stood in front of them
-- now and then, took their blows or the foe's and fell at once (a player's report from a dedicated server, 1.23).
-- The spot, in order:
-- 1. ground the owner walked over a moment ago, TRAIL_MIN_M to TRAIL_MAX_M from them (the newest such point), unless it
--    lies where their camera looks (within about 75 degrees of it): a spot the beast can stand on;
-- 2. BEHIND_M behind them, opposite where their camera looks (PlayerInput's camera, aim.lua);
-- 3. without a camera, BESIDE_M east of them (the spot before 1.23).
-- The second, third and fourth beast stand SIDE_M to either side of that spot (across the way from it).
local aim = require("aim")

local M = {}
local B = {}
B.__index = B

local STEP_M = 1        -- a trail point each metre walked
local KEEP = 12         -- trail points kept per player
local TRAIL_MIN_M = 2.5
local TRAIL_MAX_M = 6
local FRONT_COS = 0.25  -- a point whose direction is this close to the camera's (cosine) lies in front
local BEHIND_M = 2.5
local BESIDE_M = 2
local SIDE = { 0, 1.5, -1.5, 3 }  -- metres across, by the beast's number

function M.new()
	return setmetatable({ trails = {} }, B)
end

-- Player `p` stands at (x, y, z) this step, on the ground (`ground`) or not: a trail point each STEP_M on the ground.
function B:note(p, x, y, z, ground)
	if not (ground and x) then return end
	local t = self.trails[p]
	if not t then
		t = {}
		self.trails[p] = t
	end
	local last = t[#t]
	if last and (x - last[1]) ^ 2 + (y - last[2]) ^ 2 + (z - last[3]) ^ 2 < STEP_M * STEP_M then return end
	t[#t + 1] = { x, y, z }
	if #t > KEEP then table.remove(t, 1) end
end

-- Only the players in `here` (entity -> true) keep their trails.
function B:keep(here)
	for p in pairs(self.trails) do
		if not here[p] then self.trails[p] = nil end
	end
end

-- The camera's direction along the ground for player `p` (unit x, z), or nil.
local function facing(world, p)
	local ray = aim.ray(world, p)
	if not ray then return nil end
	local h = math.sqrt(ray.dx * ray.dx + ray.dz * ray.dz)
	if h < 1e-6 then return nil end
	return ray.dx / h, ray.dz / h
end

-- The spot for player `p`'s `n`th beast (1 for the first): x, y (the ground's height there: add the half metre a spawn
-- or teleport needs), z; nil when the player's position is not known. `dir` (optional, a unit x, z): behind them is
-- away from it, not from where their camera looks; `past` (optional): this many metres farther behind.
function B:spot(world, p, n, dir, past)
	local x, y, z = world:position(p)
	if not x then return nil end
	past = past or 0
	local fx, fz
	if dir then fx, fz = dir.x, dir.z else fx, fz = facing(world, p) end
	local sx, sy, sz, ax, az  -- the spot, and the way across (unit x, z)
	local t = self.trails[p] or {}
	for i = #t, 1, -1 do
		local q = t[i]
		local dx, dy, dz = q[1] - x, q[2] - y, q[3] - z
		local d = math.sqrt(dx * dx + dy * dy + dz * dz)
		local h = math.sqrt(dx * dx + dz * dz)
		if d >= TRAIL_MIN_M + past and d <= TRAIL_MAX_M + past and h >= 1e-6 then
			if not fx or (dx * fx + dz * fz) / h <= FRONT_COS then
				sx, sy, sz = q[1], q[2], q[3]
				ax, az = -dz / h, dx / h
				break
			end
		end
	end
	if not sx and fx then
		sx, sy, sz = x - fx * (BEHIND_M + past), y, z - fz * (BEHIND_M + past)
		ax, az = fz, -fx
	elseif not sx then
		sx, sy, sz = x + BESIDE_M, y, z
		ax, az = 0, 1
	end
	local side = SIDE[n] or 0
	return sx + ax * side, sy, sz + az * side
end

return M
