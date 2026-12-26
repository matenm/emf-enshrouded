-- What a player looks at: the camera ray from PlayerInput.fromClient.camera on the host's server world (the same
-- rule as the C++ SDK's emf/aim.hpp): the candidate within `range` of the player, in front of the camera, at most
-- `max_ray` metres from the ray, the closest to it (near ties: the nearer one along the ray).
local M = {}
local FIX = 4294967296.0  -- 1 m in the game's fixed-point positions
local MAX_RAY = 1.5       -- m: this close to the ray is under the crosshair
local BODY = 0.5          -- a creature's point: its position plus half a metre

local held = nil  -- the look that counts now for its player (M.with): {player, ray, ids, off = {id -> metres from the ray},
                  -- along = {id -> metres along it}, born = {id -> its creature's SpawnTime}}

function M.ray(world, player)
	if held and held.player == player then return held.ray end
	local input = world:get("PlayerInput", player)
	if not input then return nil end
	local cam = input.fromClient.camera
	local q = cam.orientation
	local fx = 2 * (q.x * q.z + q.w * q.y)  -- the camera's +z axis
	local fy = 2 * (q.y * q.z - q.w * q.x)
	local fz = 1 - 2 * (q.x * q.x + q.y * q.y)
	local len = math.sqrt(fx * fx + fy * fy + fz * fz)
	if len < 1e-9 then return nil end
	return { ox = cam.position.x / FIX, oy = cam.position.y / FIX, oz = cam.position.z / FIX,
		dx = fx / len, dy = fy / len, dz = fz / len }
end

-- How far the point (x, y, z) is from `ray`, and how far along it (0 or less: behind the camera).
local function from_ray(ray, x, y, z)
	local vx, vy, vz = x - ray.ox, y - ray.oy, z - ray.oz
	local t = vx * ray.dx + vy * ray.dy + vz * ray.dz
	local ex, ey, ez = vx - ray.dx * t, vy - ray.dy * t, vz - ray.dz * t
	return math.sqrt(ex * ex + ey * ey + ez * ez), t
end

-- When the creature on entity `id` came into the world, or nil.
local function born(world, id)
	local s = world:get("SpawnTime", id)
	local t = s and s.spawnTime or 0
	return t > 0 and t or nil
end

-- What `player` looks at now, for M.with: their camera's ray and the creatures of `ids` under the crosshair, within
-- `range` m. Nil when their camera is not known.
function M.remember(world, player, range, ids)
	local ray = M.ray(world, player)
	local px, py, pz = world:position(player)
	if not ray or not px then return nil end
	local look = { player = player, ray = ray, ids = {}, off = {}, along = {}, born = {} }
	for _, id in ipairs(ids) do
		local x, y, z = world:position(id)
		if x and id ~= player and math.sqrt((x - px) ^ 2 + (y + BODY - py) ^ 2 + (z - pz) ^ 2) <= range then
			local off, along = from_ray(ray, x, y + BODY, z)
			if along > 0 and off <= MAX_RAY then
				look.ids[#look.ids + 1] = id
				look.off[id], look.along[id], look.born[id] = off, along, born(world, id)
			end
		end
	end
	return look
end

-- fn(), with `look` (M.remember) as what its player looks at: M.ray is the camera of then, and M.pick finds what was
-- under the crosshair then, wherever it went since (still within the range asked for; not a new creature on its
-- id, which the game gives out again). Nil: as they look now.
function M.with(look, fn)
	local before = held
	held = look
	local ok, res = pcall(fn)
	held = before
	if not ok then error(res, 0) end
	return res
end

-- Where the player's crosshair meets level ground at height `y`: x, z, or nil when that is nowhere within `range` m of
-- them (they look up, or too far off). `ray` (optional): the one to follow (M.ray's), else where they look now.
function M.level(world, player, y, range, ray)
	ray = ray or M.ray(world, player)
	local px, _, pz = world:position(player)
	if not ray or not px or ray.dy > -0.01 then return nil end
	local t = (y - ray.oy) / ray.dy
	local x, z = ray.ox + ray.dx * t, ray.oz + ray.dz * t
	if t <= 0 or (x - px) ^ 2 + (z - pz) ^ 2 > range * range then return nil end
	return x, z
end

-- The entity under the player's crosshair for which filter(id) is true, or nil. `ids` (optional): the entities to look
-- at (census.lua's creatures); without it every entity of the world.
function M.pick(world, player, range, filter, max_ray, ids)
	local ray = M.ray(world, player)
	if not ray then return nil end
	local px, py, pz = world:position(player)
	if not px then return nil end
	max_ray = max_ray or MAX_RAY
	local look = held and held.player == player and held or nil
	local best, best_perp, best_t
	for _, id in ipairs(look and look.ids or ids or world:entities()) do
		local other = look and look.born[id] and born(world, id) ~= look.born[id]
		if id ~= player and not other then
			local x, y, z = world:position(id)
			if x then
				y = y + BODY
				if math.sqrt((x - px) ^ 2 + (y - py) ^ 2 + (z - pz) ^ 2) <= range then
					local perp, t
					if look then perp, t = look.off[id], look.along[id] else perp, t = from_ray(ray, x, y, z) end
					if t > 0 and perp <= max_ray and filter(id) then
						if not best or perp < best_perp - 0.25 or (math.abs(perp - best_perp) <= 0.25 and t < best_t) then
							best, best_perp, best_t = id, perp, t
						end
					end
				end
			end
		end
	end
	return best
end

-- The nearest entity (to the player) within `range` of them for which filter(id) is true, seen from the camera at most
-- `half_deg` degrees off where it looks; nil when there is none. `ids` (optional): as M.pick's.
function M.cone(world, player, range, half_deg, filter, ids)
	local ray = M.ray(world, player)
	if not ray then return nil end
	local px, py, pz = world:position(player)
	if not px then return nil end
	local min_cos = math.cos(math.rad(half_deg))
	local best, best_d
	for _, id in ipairs(ids or world:entities()) do
		if id ~= player then
			local x, y, z = world:position(id)
			if x then
				local d = math.sqrt((x - px) ^ 2 + (y - py) ^ 2 + (z - pz) ^ 2)
				if d <= range and (not best_d or d < best_d) then
					local vx, vy, vz = x - ray.ox, y + BODY - ray.oy, z - ray.oz
					local len = math.sqrt(vx * vx + vy * vy + vz * vz)
					if len > 1e-6 and (vx * ray.dx + vy * ray.dy + vz * ray.dz) / len >= min_cos and filter(id) then
						best, best_d = id, d
					end
				end
			end
		end
	end
	return best
end

return M
