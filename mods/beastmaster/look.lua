-- How a beast looks in its armour: a kind may have a body of its own for a tier of armour (`armoured` of its entry in
-- species.lua's lists: { [care.lua's tier] = template GUID }), the same creature on the same animation graph and at the
-- same size, with the armour on it. A beast that wears that tier is put into the world as that body, whole or broken
-- (hide on a young beast breaks after a few bites); without a body for its tier, as that of the next lower tier there is;
-- a bare one and one of a kind (or a game) without any as its plain one. The body is chosen at the spawn, so a beast whose
-- armour changed while it is in the world is spawned anew (pack.lua's P:dress, home.lua's check).
-- The setting armour_shows turns it off. A body the game does not have (its pack is not installed or an older one: it
-- refused it REFUSALS times in a row and never made one) is not asked for again until the next world load.
local care = require("care")
local pace = require("pace")

local M = {}

local REFUSALS = 3

local absent = {}   -- template GUID -> true: the game has no such body
local made = {}     -- template GUID -> true: it has: one was spawned since the world was loaded
local refused = {}  -- template GUID -> how often in a row the game refused it

-- A new world.
function M.reset() absent, made, refused = {}, {}, {} end

-- The body of the highest tier up to `tier` that species `sp` has and the game may have, and its tier; its plain one and 0.
local function body(sp, tier)
	for i = tier, 1, -1 do
		local t = sp.armoured[i]
		if t and not absent[t] then return t, i end
	end
	return sp.template, 0
end

-- The template beast `b` of species `sp` is spawned from now, and the tier it shows (0: its plain body).
function M.template(b, sp, setting)
	if not sp.armoured or setting("armour_shows") == false or b.young or not care.tier(b) then return sp.template, 0 end
	return body(sp, b.armour)
end

-- The game refused `sp`'s body `template` for armour `tier`: a moment's refusal, or it has none.
local function no_body(template, tier, sp)
	refused[template] = (refused[template] or 0) + 1
	if made[template] or refused[template] < REFUSALS then return end
	absent[template] = true
	emf.log(string.format("the game has no %s in %s armour (the armour pack is missing or an older one): it shows a lower one or none until the next world load",
		sp.name:lower(), care.TIERS[tier].low))
end

-- Spawns `b` as it looks now, `...` as emf.spawn's after the template; as a lower tier or plain when the game does not
-- have the body. `again`: it is in the world already, so only the look it should have is tried then. Returns the entity id
-- (nil or 0: none) and the template it was made from.
function M.spawn(world, b, sp, setting, again, ...)
	local t, tier = M.template(b, sp, setting)
	local not_made = {}
	while tier > 0 do
		local id = emf.spawn(world, t, ...)
		if id and id ~= 0 then
			made[t], refused[t] = true, nil
			for _, r in ipairs(not_made) do no_body(r[1], r[2], sp) end  -- the place is fine: it is the body
			return id, t
		end
		if again then
			no_body(t, tier, sp)
			return nil
		end
		not_made[#not_made + 1] = { t, tier }
		t, tier = body(sp, tier - 1)
	end
	local id = emf.spawn(world, sp.template, ...)
	if id and id ~= 0 then
		for _, r in ipairs(not_made) do no_body(r[1], r[2], sp) end
	end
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
