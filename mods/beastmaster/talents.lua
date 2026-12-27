-- Talents: a beast gets a talent point for each loyalty above 1 (9 at loyalty 10) and spends them at a stable. The
-- numbers are all in LIST below: change them there.
--   strength, toughness, swiftness: per point, +damage, +health, +speed (on top of its role and loyalty)
--   second_wind: a killing blow leaves it at `heal` of its health; then `cooldown_s` before it works again
--   ambush: per point, its first hit in a fight deals `bonus` more (0.5: +50 %)
--   guard: it takes no damage for the first `guard_s[points]` seconds of a fight, at most once every `cooldown_s`
--   menace: per point, it draws `share` more of the monsters in a fight (threat.lua)
--   taunt: when a monster hits its owner within `radius_m` of it, it roars: the monsters of the fight within `radius_m`
--     of it turn on it for `hold_s`; then `taunt_cooldown_s[points]` before it roars again (threat.lua)
-- A beast's points spent are kept with the world in the roster's t lines (roster.lua): "strength:2,guard:1".
-- `say` in what makes a text is words.lua's, of the player who reads it.
local loyalty = require("loyalty")
local mark = require("words").mark

local M = {}

M.LIST = {
	{ id = "strength", name = mark("Strength"), max = 5, damage = 0.04 },
	{ id = "toughness", name = mark("Toughness"), max = 5, health = 0.05 },
	{ id = "swiftness", name = mark("Swiftness"), max = 3, speed = 0.04 },
	{ id = "second_wind", name = mark("Second Wind"), max = 1, heal = 0.20, cooldown_s = 300 },
	{ id = "ambush", name = mark("Ambush"), max = 2, bonus = 0.50 },
	{ id = "guard", name = mark("Guard"), max = 2, guard_s = { 3, 5 }, cooldown_s = 30 },
	{ id = "menace", name = mark("Menace"), max = 3, share = 0.10 },
	{ id = "taunt", name = mark("Taunt"), max = 2, radius_m = 10, hold_s = 6, taunt_cooldown_s = { 45, 30 } },
}

-- A fight starts with the first hit to or from a beast after this many seconds without any.
M.FIGHT_GAP_S = 10

-- Swiftness multiplies these entries of the creature's Movement storage (Lua indices): 2 is Movement's multiplier (1
-- normally; the taming hold sets it to 0 to keep a beast still). The speeds per gait are 4 (walk) and 5 (run), 3 sneak,
-- 6 sprint, 7 combat.
M.SPEED_ENTRIES = { 2 }
M.RUN_ENTRY = 5

local by_id = {}
for _, t in ipairs(M.LIST) do by_id[t.id] = t end

local function key_of(word)
	return (tostring(word or ""):lower():gsub("[%s_]", ""))
end

-- A talent by its id or name (the English one, and with `say` the one the player reads), any case, spaces and underscores ignored ("second wind", "Second_Wind"); nil when none.
function M.find(word, say)
	local k = key_of(word)
	if k == "" then return nil end
	for _, t in ipairs(M.LIST) do
		if key_of(t.id) == k or key_of(t.name) == k or say and key_of(say.known(t.name)) == k then return t end
	end
	return nil
end

local NAME_WORDS = 8  -- a talent's name has at most so many (a translated one can have more than the English two)

-- "Wolf 2 second wind" -> "Wolf 2", second_wind: the talent named by the last words (the longest name that fits), and the
-- rest (the beast's name or number); the whole text and nil when it ends with no talent.
function M.split(say, text)
	local words = {}
	for w in tostring(text or ""):gmatch("%S+") do words[#words + 1] = w end
	for n = math.min(NAME_WORDS, #words - 1), 1, -1 do
		local t = M.find(table.concat(words, " ", #words - n + 1), say)
		if t then return table.concat(words, " ", 1, #words - n), t end
	end
	return table.concat(words, " "), nil
end

function M.rank(b, id)
	return b.talents and b.talents[id] or 0
end

-- The points loyalty gives: one for each loyalty above 1.
function M.points(b, pace)
	return loyalty.level(b.points, pace) - 1
end

function M.spent(b)
	local n = 0
	for _, t in ipairs(M.LIST) do n = n + M.rank(b, t.id) end
	return n
end

function M.left(b, pace)
	return math.max(0, M.points(b, pace) - M.spent(b))
end

-- Points spent beyond what loyalty gives now (loyalty set lower, or a slower pace): they stay until a reset.
function M.over(b, pace)
	return math.max(0, M.spent(b) - M.points(b, pace))
end

function M.health(b)
	return 1 + M.rank(b, "toughness") * by_id.toughness.health
end

function M.damage(b)
	return 1 + M.rank(b, "strength") * by_id.strength.damage
end

function M.speed(b)
	return 1 + M.rank(b, "swiftness") * by_id.swiftness.speed
end

-- Ambush's bonus share for its first hit in a fight (0: none).
function M.ambush(b)
	return M.rank(b, "ambush") * by_id.ambush.bonus
end

-- Guard's seconds at the start of a fight (0: none).
function M.guard_s(b)
	local n = M.rank(b, "guard")
	return n > 0 and by_id.guard.guard_s[math.min(n, #by_id.guard.guard_s)] or 0
end

-- Seconds after Guard worked before it can work again.
function M.guard_cooldown_s()
	return by_id.guard.cooldown_s or 0
end

-- Menace's share of the monsters (0: none).
function M.menace(b)
	return M.rank(b, "menace") * by_id.menace.share
end

-- Taunt's entry when the beast has it (else nil), and its cooldown for the beast's points.
function M.taunt(b)
	local n = M.rank(b, "taunt")
	if n <= 0 then return nil end
	local t = by_id.taunt
	return t, t.taunt_cooldown_s[math.min(n, #t.taunt_cooldown_s)]
end

-- Second Wind's entry when the beast has it, else nil.
function M.second_wind(b)
	return M.rank(b, "second_wind") > 0 and by_id.second_wind or nil
end

local function points_text(say, n) return say.n(n, "{n} point", "{n} points") end

local function pct(x)
	return math.floor(x * 100 + 0.5)
end

-- What `n` points of talent `t` do; with 0, what a point does.
function M.effect(say, t, n)
	if t.damage then
		local v = { n = pct(t.damage * math.max(n, 1)) }
		return n == 0 and say("+{n} % damage a point", v) or say("+{n} % damage", v)
	elseif t.health then
		local v = { n = pct(t.health * math.max(n, 1)) }
		return n == 0 and say("+{n} % health a point", v) or say("+{n} % health", v)
	elseif t.speed then
		local v = { n = pct(t.speed * math.max(n, 1)) }
		return n == 0 and say("+{n} % speed a point", v) or say("+{n} % speed", v)
	elseif t.heal then
		return say("a killing blow leaves it at {n} % health, then {m} min before it works again", { n = pct(t.heal),
			m = math.floor(t.cooldown_s / 60 + 0.5) })
	elseif t.bonus then
		if n == 0 then return say("+{n} % damage a point on its first hit in a fight", { n = pct(t.bonus) }) end
		return say("+{n} % damage on its first hit in a fight", { n = pct(t.bonus * n) })
	elseif t.share then
		if n == 0 then return say("draws {n} % more of the monsters a point", { n = pct(t.share) }) end
		return say("draws {n} % more of the monsters", { n = pct(t.share * n) })
	elseif t.taunt_cooldown_s then
		local cd = t.taunt_cooldown_s
		local v = { m = t.radius_m, hold = t.hold_s, s = cd[math.max(1, math.min(n, #cd))], less = cd[#cd], points = #cd }
		if n == 0 and #cd > 1 then
			return say("roars when a monster near it hits you: the monsters within {m} m turn on it for {hold} s, every {s} s ({less} s with {points} points)", v)
		end
		return say("roars when a monster near it hits you: the monsters within {m} m turn on it for {hold} s, every {s} s", v)
	elseif t.guard_s then
		local v = { s = t.guard_s[math.max(1, math.min(n, #t.guard_s))], more = t.guard_s[#t.guard_s], points = #t.guard_s }
		local text = n == 0 and #t.guard_s > 1 and say("no damage for the first {s} s of a fight ({more} s with {points} points)", v)
			or say("no damage for the first {s} s of a fight", v)
		return (t.cooldown_s or 0) > 0 and say("{text}, once every {s} s", { text = text, s = t.cooldown_s }) or text
	end
	return ""
end

-- "Strength 2/5"
function M.label(say, b, t)
	return string.format("%s %d/%d", say.known(t.name), M.rank(b, t.id), t.max)
end

-- "Strength 2/5: +8 % damage"
function M.row_text(say, b, t)
	return M.label(say, b, t) .. ": " .. M.effect(say, t, M.rank(b, t.id))
end

-- "3 points (1 left)", "1 point (2 too many: reset to choose again)", "no points yet (one for each loyalty above 1)"
function M.summary(say, b, pace)
	local points, spent = M.points(b, pace), M.spent(b)
	if points <= 0 and spent == 0 then return say("no points yet (one for each loyalty above 1)") end
	local over = M.over(b, pace)
	if over > 0 then return say("{points} ({n} too many: reset to choose again)", { points = points_text(say, points), n = over }) end
	return say("{points} ({n} left)", { points = points_text(say, points), n = M.left(b, pace) })
end

-- Spends a point of talent `t` on `b`: true and what it does now, or false and why not.
function M.spend(say, b, t, pace)
	local n = M.rank(b, t.id)
	if n >= t.max then return false, say("{name}'s {talent} is full ({n}/{m}).", { name = b.name, talent = say.known(t.name), n = n, m = t.max }) end
	local over = M.over(b, pace)
	if over > 0 then
		return false, say.n(over, "{name} has {n} talent point spent too many: reset to choose again.",
			"{name} has {n} talent points spent too many: reset to choose again.", { name = b.name })
	end
	if M.left(b, pace) <= 0 then
		return false, say("{name} has no talent point left ({n} of {m} spent).", { name = b.name, n = M.spent(b), m = M.points(b, pace) })
	end
	b.talents = b.talents or {}
	b.talents[t.id] = n + 1
	return true, say("{name}: {talent}, {effect} ({points} left).", { name = b.name, talent = M.label(say, b, t),
		effect = M.effect(say, t, n + 1), points = points_text(say, M.left(b, pace)) })
end

-- Every point back; returns how many were spent.
function M.reset(b)
	local n = M.spent(b)
	b.talents = nil
	return n
end

-- The points spent as a roster line's field ("strength:2,guard:1", in LIST order), or nil when none.
function M.format(b)
	if not b.talents then return nil end
	local parts = {}
	for _, t in ipairs(M.LIST) do
		local n = M.rank(b, t.id)
		if n > 0 then parts[#parts + 1] = t.id .. ":" .. n end
	end
	return #parts > 0 and table.concat(parts, ",") or nil
end

-- A roster line's field back: talents this version does not know are skipped, a rank over a talent's max is cut to it.
-- nil when nothing is left.
function M.parse(text)
	local out
	for id, n in tostring(text or ""):gmatch("([%w_]+):(%d+)") do
		local t = by_id[id]
		n = tonumber(n)
		if t and n and n > 0 then
			out = out or {}
			out[id] = math.min(n, t.max)
		end
	end
	return out
end

return M
