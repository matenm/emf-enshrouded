-- How beasts fight: a player's mode for all of them (roster.lua, R:mode) and a beast's own (beast.mode, nil: as the
-- others), said in words, and the button on a beast's card.
local species = require("species")
local mark = require("words").mark

local M = {}

M.LIST = { "passive", "assist", "defending", "aggressive" }
M.WORDS = "passive, assist, defending or aggressive"
M.IS = {}
for _, m in ipairs(M.LIST) do M.IS[m] = true end

local NAMES = { passive = mark("passive"), assist = mark("assist"), defending = mark("defending"), aggressive = mark("aggressive") }
-- `mode` as its player reads it.
function M.name(say, mode) return say.known(NAMES[mode]) end

M.ALL = {
	passive = mark("Your beasts are passive: they ignore fights, take half the damage and follow you (Attack still sends them)."),
	assist = mark("Your beasts are on assist: they hold back until you hit something, then all go for it."),
	defending = mark("Your beasts are defending: they fight what attacks you or them."),
	aggressive = mark("Your beasts are aggressive: they also go after enemies near you."),
}
local ONE = {
	passive = mark("{name} is passive: it ignores fights, takes half the damage and follows you (Attack still sends it)."),
	assist = mark("{name} is on assist: it holds back until you hit something, then goes for it."),
	defending = mark("{name} is defending: it fights what attacks you or your beasts."),
	aggressive = mark("{name} is aggressive: it also goes after enemies near you."),
}

local NAMED = 5  -- so many beasts are named; the rest is counted (a reply is cut at 511 bytes)

-- The mode of all, `mode`, and which beasts of `list` fight in another one: "... Not Fang (passive)."
function M.all_text(say, mode, list)
	local own = {}
	for _, b in ipairs(list) do
		if b.mode and b.mode ~= mode then own[#own + 1] = string.format("%s (%s)", b.name, M.name(say, b.mode)) end
	end
	local more = #own - NAMED
	if more > 0 then own = { say("{names} and {n} more", { names = table.concat(own, ", ", 1, NAMED), n = more }) } end
	return say.known(M.ALL[mode]) .. (#own > 0 and " " .. say("Not {names}.", { names = table.concat(own, ", ") }) or "")
end

-- `b`'s way of fighting, its owner's mode for all being `mode`.
function M.text(say, b, mode)
	if species.is_carrier(b.species) then return say("{name} never fights: it carries your things.", { name = b.name }) end
	return b.mode and say.known(ONE[b.mode], { name = b.name })
		or say("{name} fights as the others ({mode}).", { name = b.name, mode = M.name(say, mode) })
end

-- The next one the card's button gives: as the others (nil), then each mode in turn.
function M.next(own)
	if not own then return M.LIST[1] end
	for i, m in ipairs(M.LIST) do
		if m == own then return M.LIST[i + 1] end
	end
end

function M.button(say, b, mode)
	if species.is_carrier(b.species) then return nil end
	local t = { mode = M.name(say, b.mode or mode) }
	return { key = "own_mode", line = 9, text = b.mode and say("Mode: {mode} (its own)", t) or say("Mode: as the others ({mode})", t),
		tip = say("How it fights. Click for a mode of its own, whatever the Mode on the wheel says") }
end

return M
