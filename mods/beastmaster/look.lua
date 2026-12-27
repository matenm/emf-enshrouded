-- How a beast looks in its armour: a kind may have a body of its own for a tier of armour (`armoured` of its entry in
-- species.lua's lists: { [care.lua's tier] = template GUID }), the same creature on the same animation graph and at the
-- same size, with the armour on it. A beast that wears that tier is put into the world as that body, whole or broken
-- (hide on a young beast breaks after a few bites); a bare one and one of a kind (or a game) without it as its plain one.
-- The body is chosen at the spawn, so
-- a beast whose armour changed while it is in the world is spawned anew (pack.lua's P:dress, home.lua's check).
-- The setting armour_shows turns it off. A body the game does not have (its pack is not installed: it refused it
-- REFUSALS times in a row and never made one) is not asked for again until the next world load.
local care = require("care")
local pace = require("pace")

local M = {}

local REFUSALS = 3

local absent = {}   -- template GUID -> true: the game has no such body
local made = {}     -- template GUID -> true: it has: one was spawned since the world was loaded
local refused = {}  -- template GUID -> how often in a row the game refused it

-- A new world.
function M.reset() absent, made, refused = {}, {}, {} end

-- The template beast `b` of species `sp` is spawned from now.
function M.template(b, sp, setting)
	local t = sp.armoured and setting("armour_shows") ~= false and not b.young and care.tier(b) and sp.armoured[b.armour]
	return t and not absent[t] and t or sp.template
end

-- The game refused body `template` of `sp`: a moment's refusal, or it has none.
local function no_body(template, sp)
	refused[template] = (refused[template] or 0) + 1
	if made[template] or refused[template] < REFUSALS then return end
	absent[template] = true
	emf.log(string.format("the game has no %s in armour (its pack is not installed): it stays plain until the next world load",
		sp.name:lower()))
end

-- Spawns `b` as it looks now, `...` as emf.spawn's after the template; its plain body when the game does not have the
-- other. `again`: it is in the world already, plain, so nothing is spawned then. Returns the entity id (nil or 0: none)
-- and the template it was made from.
function M.spawn(world, b, sp, setting, again, ...)
	local t = M.template(b, sp, setting)
	local id = emf.spawn(world, t, ...)
	if t == sp.template then return id, t end
	if id and id ~= 0 then
		made[t], refused[t] = true, nil
		return id, t
	end
	if again then
		no_body(t, sp)
		return nil
	end
	id = emf.spawn(world, sp.template, ...)
	if id and id ~= 0 then no_body(t, sp) end  -- the place is fine: it is the body
	return id, sp.template
end

-- After a refused change to `want` the next try waits (pace.lua's M.wait, the second one a second too). `r` is what
-- M.later gave for that beast's creature, or nil.
function M.waits(r, want, now) return r ~= nil and r.want == want and now < r.at and r.at - now <= 60 end
function M.later(r, want, now)
	local n = r and r.want == want and r.n + 1 or 1
	return { want = want, n = n, at = now + pace.wait(n - 1) }
end

return M
