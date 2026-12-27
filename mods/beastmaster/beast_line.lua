-- The beast line at the bottom left ("Beasts (defending): Wolf (out), Bear (rests 1:20)"): its parts, made on the
-- server, and its text, drawn by the host's game or by a joined player's game (which counts the rests down itself:
-- the server sends the line only when it changed, remote.lua).
local care = require("care")
local modes = require("modes")
local words = require("words")
local mark = words.mark

local M = {}

local DRIFT_S = 2  -- s: a rest whose end moved more than this since the line was sent sends it again

-- What the line says for each reason the beasts stepped aside (aside.lua); the aside command: nothing.
M.WHY = { build = mark("aside, building"), near = mark("aside, a player builds near"), air = mark("aside, in the air") }

-- The parts of a player's line: their beasts resting (with the seconds left; also one out that comes back after its
-- rest) and out ("out", or "aside" while they stepped aside, with `why`, the reason), in list order. `post_of(b)`
-- (optional): "stay" or "guard" for a beast on a post, "quiet" while its owner sneaks (pack.lua), shown instead of "out". A beast with a mode of
-- its own (modes.lua) has it named. One out without a creature (the game took it, or refuses it) is `coming`: it is
-- brought back every second.
M.POSTS = { stay = mark("stays"), guard = mark("guards"), quiet = mark("quiet") }
function M.parts(list, why, post_of)
	local parts = {}
	for _, b in ipairs(list) do
		if b.rest > 0 then
			parts[#parts + 1] = { name = b.name, state = "rest", rest = b.rest }
		elseif b.out then
			local post = not why and post_of and post_of(b) or nil
			local coming = not why and not b.entity or nil
			parts[#parts + 1] = { name = b.name, state = why and "aside" or "out", why = M.WHY[why] and why or nil,
				post = M.POSTS[post] and post or nil, happy = care.is_happy(b) or nil,
				mode = not why and b.mode or nil, coming = coming }
		end
	end
	return parts
end

-- The line's start: with the player's mode, or without one (no account yet). `say`, here and below: words.lua's, of
-- the player who reads it (none: English).
function M.head(mode, say)
	say = say or words.speaker()
	return (mode and say("Beasts ({mode}):", { mode = modes.name(say, mode) }) or say("Beasts:")) .. " "
end

-- The line `elapsed` seconds after its parts were made; "" when no part shows (a rest that ran out goes).
function M.text(head, parts, elapsed, say)
	say = say or words.speaker()
	local shown = {}
	for _, p in ipairs(parts) do
		if p.state == "rest" then
			local left = p.rest - (elapsed or 0)
			if left > 0 then
				shown[#shown + 1] = p.name .. " " .. say("(rests {time})", { time = string.format("%d:%02d", math.floor(left / 60), math.floor(left % 60)) })
			end
		elseif p.state == "aside" then
			local why = M.WHY[p.why]
			shown[#shown + 1] = p.name .. " (" .. (why and say.known(why) or say("aside")) .. ")"
		elseif p.coming then
			shown[#shown + 1] = p.name .. " (" .. say("on its way") .. ")"
		else
			shown[#shown + 1] = p.name .. " (" .. (M.POSTS[p.post] and say.known(M.POSTS[p.post]) or say("out"))
				.. (modes.IS[p.mode] and ", " .. modes.name(say, p.mode) or "") .. (p.happy and ", " .. say("happy") or "") .. ")"
		end
	end
	return #shown > 0 and (head .. table.concat(shown, ", ")) or ""
end

-- What was sent at `now`, to compare the next line with.
function M.snapshot(head, parts, now)
	local s = { head = head, parts = {} }
	for i, p in ipairs(parts) do s.parts[i] = { name = p.name, state = p.state, why = p.why, post = p.post, happy = p.happy, mode = p.mode, coming = p.coming, ends = p.rest and now + p.rest } end
	return s
end

-- Whether the line (head, parts at `now`) differs from the one sent (`sent`, nil: none): another head, other beasts,
-- states, posts or reasons, or a rest whose end moved by more than DRIFT_S.
function M.changed(sent, head, parts, now)
	if not sent or sent.head ~= head or #sent.parts ~= #parts then return true end
	for i, p in ipairs(parts) do
		local q = sent.parts[i]
		if q.name ~= p.name or q.state ~= p.state or q.why ~= p.why or q.post ~= p.post or q.happy ~= p.happy or q.mode ~= p.mode or q.coming ~= p.coming then return true end
		if p.rest and (not q.ends or math.abs(now + p.rest - q.ends) > DRIFT_S) then return true end
	end
	return false
end

return M
