-- What we add to a value the game changes too (Movement's and DamageMod's multipliers). The game does not write such a
-- value anew when a path, slow ground or an effect begins or ends: it adds an amount, remembers it, and takes exactly
-- that amount off again. So what we keep is the amount we added ourselves, never "the game's value" of an earlier moment:
-- the game's part is always what is there now without our amount. (Taking a changed value as the game's own, ours
-- included, and multiplying it again made a beast faster or slower with every border it crossed.)
-- `s` is what is kept for one value of one creature: {} at the start, then added (our amount) and wrote (what was there
-- after our last write).
local M = {}

local SAME = 1e-4  -- the game stores 32 bit numbers

-- Whether the game changed the value since our last write.
function M.changed(s, cur)
	return s.wrote ~= nil and math.abs(cur - s.wrote) > SAME
end

-- The game's part of `cur`, the value there now.
function M.game(s, cur)
	return cur - (s.added or 0)
end

-- Entry `i` of `store` becomes `want`, `game` of it the game's part.
function M.put(s, store, i, want, game)
	if math.abs(store[i] - want) > SAME then store[i] = want end
	s.wrote = store[i]
	s.added = s.wrote - game
end

-- Our amount comes off entry `i`, whatever the game changed since; what is there is the game's then: also below 0 (slow
-- ground and an effect at once), since the game puts back exactly what it took off.
function M.off(s, store, i)
	if math.abs(s.added or 0) > SAME then store[i] = store[i] - s.added end
	s.added, s.wrote = nil, nil
end

-- Whether some of ours is on the value.
function M.any(s)
	return math.abs(s.added or 0) > SAME
end

-- The game's part of `id`'s damage multiplier (DamageMod's entry 3), `cur` there now. An effect adds an amount as above;
-- the rescale to a level alone sets it outright, and notes what it set in DynamicEnemyScaling.lastDamageMultiplier:
-- then nothing of ours is in it any more, also when an effect added to it since (the note is another one than before:
-- `s.last`).
function M.damage(world, id, s, cur)
	local first = s.wrote == nil
	if first or M.changed(s, cur) then
		local scaling = world:get("DynamicEnemyScaling", id)
		local last = scaling and (scaling.lastDamageMultiplier or 0)
		if last and not first and (math.abs(cur - last) <= SAME or s.last and math.abs(last - s.last) > SAME) then s.added = nil end
		s.last = last
	end
	return M.game(s, cur)
end

return M
