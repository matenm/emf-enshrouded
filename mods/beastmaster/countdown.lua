-- The countdowns a window's texts can hold ("rests 1:20", "again in 0:45"): a joined player's game counts them down
-- itself, so a window drawn there is sent again only when something else changed.
-- A time counts when it stands behind one of LEADS, or as `also` says: M.leads(say) of the player's language, which goes
-- along with the window (the server may have a translation the player's game has not). A time in a beast's name, or a best
-- time, is none.
local M = {}

local LEADS = { "rests ", "again in ", "rests for " }  -- or with a capital
-- The texts they stand in, for the other languages.
local TEXTS = { "rests {time}", "(rests {time})", "rests {time}, then comes back", "rests {time}, training", "(again in {time})",
	"{name} rests for {time}.", "{name} rests for {time}, then comes back by itself." }
M.LONGEST = 80  -- bytes before or behind a time
M.MOST = 16

local cache = setmetatable({}, { __mode = "k" })  -- say -> its leads

-- What stands around the times in the language of `say`: { {before, behind} }, or nil when all of them are English.
function M.leads(say)
	local out = cache[say]
	if out == nil then
		out = {}
		for _, text in ipairs(TEXTS) do
			local own = say.known(text)
			local before, behind = own:match("^(.-){time}(.*)$")
			if own ~= text and before then
				before, behind = before:match("[^}]*$"), behind:match("^[^{]*")
				if (before .. behind):find("%S") and #before <= M.LONGEST and #behind <= M.LONGEST then out[#out + 1] = { before, behind } end
			end
		end
		out = #out > 0 and out or false
		cache[say] = out
	end
	return out or nil
end

-- The leads in a message from the server, or nil: anything can be in it.
function M.checked(list)
	if type(list) ~= "table" then return nil end
	local out = {}
	for i = 1, math.min(#list, M.MOST) do
		local l = list[i]
		if type(l) == "table" and type(l[1]) == "string" and type(l[2]) == "string" and #l[1] <= M.LONGEST and #l[2] <= M.LONGEST
			and (l[1] .. l[2]):find("%S") then
			out[#out + 1] = { l[1], l[2] }
		end
	end
	return #out > 0 and out or nil
end

local function capital(s) return (s:gsub("^%l", string.upper)) end

local function counts(text, from, to, also)
	local function before(lead) return lead == "" or text:sub(math.max(1, from - #lead), from - 1) == lead end
	for _, lead in ipairs(LEADS) do
		if before(lead) or before(capital(lead)) then return true end
	end
	for _, l in ipairs(also or {}) do
		if (before(l[1]) or before(capital(l[1]))) and text:sub(to, to + #l[2] - 1) == l[2] then return true end
	end
	return false
end

-- `text` with fn(minutes, seconds) (texts) for each of its countdowns; nil leaves it.
local function each(text, also, fn)
	if not text:find("%d:%d%d") then return text end
	return (text:gsub("()(%d+):(%d%d)()", function(from, m, s, to) return counts(text, from, to, also) and fn(m, s) or nil end))
end

-- Whether `text` holds a countdown.
function M.has(text, also)
	local found = false
	each(text, also, function() found = true end)
	return found
end

-- `text` with its countdowns `elapsed` seconds further on (not below 0:00).
function M.down(text, elapsed, also)
	return each(text, also, function(m, s)
		if #m > 4 then return nil end  -- no real countdown (left as it is)
		local left = math.max(0, tonumber(m) * 60 + tonumber(s) - elapsed)
		return string.format("%d:%02d", math.floor(left / 60), math.floor(left % 60))
	end)
end

-- `text` with its countdowns' numbers left out (what a window shows apart from them).
function M.masked(text, also) return each(text, also, function() return "#" end) end

-- The same two for every text in `v` (a window's model).
function M.has_in(v, also)
	if type(v) == "string" then return M.has(v, also) end
	if type(v) ~= "table" then return false end
	for _, x in pairs(v) do
		if M.has_in(x, also) then return true end
	end
	return false
end

function M.down_in(v, elapsed, also)
	if type(v) == "string" then return M.down(v, elapsed, also) end
	if type(v) ~= "table" then return v end
	local out = {}
	for k, x in pairs(v) do out[k] = k == "key" and x or M.down_in(x, elapsed, also) end
	return out
end

return M
