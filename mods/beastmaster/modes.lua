-- How beasts fight: a player's mode for all of them (roster.lua, R:mode) and a beast's own (beast.mode, nil: as the
-- others), said in words, and the button on a beast's card.
local species = require("species")

local M = {}

M.LIST = { "passive", "assist", "defending", "aggressive" }
M.WORDS = "passive, assist, defending or aggressive"
M.IS = {}
for _, m in ipairs(M.LIST) do M.IS[m] = true end

M.ALL = {
	passive = "Your beasts are passive: they ignore fights, take half the damage and follow you (Attack still sends them).",
	assist = "Your beasts are on assist: they hold back until you hit something, then all go for it.",
	defending = "Your beasts are defending: they fight what attacks you or them.",
	aggressive = "Your beasts are aggressive: they also go after hostile creatures near you.",
}
local ONE = {
	passive = "%s is passive: it ignores fights, takes half the damage and follows you (Attack still sends it).",
	assist = "%s is on assist: it holds back until you hit something, then goes for it.",
	defending = "%s is defending: it fights what attacks you or your beasts.",
	aggressive = "%s is aggressive: it also goes after hostile creatures near you.",
}

local NAMED = 5  -- so many beasts are named; the rest is counted (a reply is cut at 511 bytes)

-- The mode of all, `mode`, and which beasts of `list` fight in another one: "... Not Fang (passive)."
function M.all_text(mode, list)
	local own = {}
	for _, b in ipairs(list) do
		if b.mode and b.mode ~= mode then own[#own + 1] = string.format("%s (%s)", b.name, b.mode) end
	end
	local more = #own - NAMED
	if more > 0 then own = { table.concat(own, ", ", 1, NAMED) .. " and " .. more .. " more" } end
	return M.ALL[mode] .. (#own > 0 and " Not " .. table.concat(own, ", ") .. "." or "")
end

-- `b`'s way of fighting, its owner's mode for all being `mode`.
function M.text(b, mode)
	if species.is_carrier(b.species) then return b.name .. " never fights: it carries your things." end
	return b.mode and string.format(ONE[b.mode], b.name) or string.format("%s fights as the others (%s).", b.name, mode)
end

-- The next one the card's button gives: as the others (nil), then each mode in turn.
function M.next(own)
	if not own then return M.LIST[1] end
	for i, m in ipairs(M.LIST) do
		if m == own then return M.LIST[i + 1] end
	end
end

function M.button(b, mode)
	if species.is_carrier(b.species) then return nil end
	return { key = "own_mode", line = 9, text = "Mode: " .. (b.mode and b.mode .. " (its own)" or "as the others (" .. mode .. ")"),
		tip = "How it fights. Click for a mode of its own, whatever the Mode on the wheel says" }
end

return M
