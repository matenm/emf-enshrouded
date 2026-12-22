-- Timings of Beastmaster's own parts, for a player's report or a live check (beastmaster.perf): while on, each part of
-- a world step and each event handler is timed with os.clock (milliseconds; the host pauses a script whose call runs
-- longer than 250 ms). Off, a part is called as it is, with nothing in between.
local M = {}

M.on = false
local parts = {}   -- name -> {n = calls, total = ms, worst = ms}
local order = {}   -- names in the order first seen
local since = nil  -- os.clock() when the timings began

local function add(name, ms)
	local p = parts[name]
	if not p then
		p = { n = 0, total = 0, worst = 0 }
		parts[name] = p
		order[#order + 1] = name
	end
	p.n = p.n + 1
	p.total = p.total + ms
	if ms > p.worst then p.worst = ms end
end

local function finish(name, t, ...)
	add(name, (os.clock() - t) * 1000)
	return ...
end

-- Calls fn(...) and returns what it returns; while on, adds its time to part `name`. Errors pass through as they are.
function M.run(name, fn, ...)
	if not M.on then return fn(...) end
	return finish(name, os.clock(), fn(...))
end

-- A time measured by the caller (a whole step).
function M.add(name, ms)
	if M.on then add(name, ms) end
end

function M.start()
	parts, order, since = {}, {}, os.clock()
	M.on = true
end

function M.stop()
	M.on = false
end

M.SHOWN = 8  -- parts shown besides the whole step (a reply has room for a dozen lines)

local function line(n)
	local p = parts[n]
	return string.format("%s: worst %.0f, average %.2f, %d calls", n, p.worst, p.total / p.n, p.n)
end

-- The timings so far: the whole step, then the parts with the slowest calls (M.SHOWN of them).
function M.text()
	if not since then return "No timings yet: beastmaster.perf on starts them." end
	local names = {}
	for _, n in ipairs(order) do
		if n ~= "whole step" then names[#names + 1] = n end
	end
	table.sort(names, function(a, b)
		if parts[a].worst ~= parts[b].worst then return parts[a].worst > parts[b].worst end
		return parts[a].total > parts[b].total
	end)
	local lines = { string.format("Beastmaster's timings over %.0f s (%s; ms):", os.clock() - since,
		M.on and "still on" or "off") }
	if parts["whole step"] then lines[#lines + 1] = line("whole step") end
	for i = 1, math.min(#names, M.SHOWN) do lines[#lines + 1] = line(names[i]) end
	return table.concat(lines, "\n")
end

return M
