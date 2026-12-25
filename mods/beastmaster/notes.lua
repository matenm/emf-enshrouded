-- Beastmaster's messages for the player at this game: in the box at the bottom left, over the beasts' line, wrapped and
-- there long enough to be read. With the setting notes_at on "top" they go to the loader's own note at the top of the
-- screen (one line, a few seconds).
-- M.new(env) where env has setting(key), hud(id, text, place) and notify(text). N:step(t) wants the seconds of the world
-- the player is in.
local M = {}
local N = {}
N.__index = N

M.WIDE = 62       -- characters a row
M.MOST = 3        -- messages at once: a new one takes the oldest one's room
M.ROWS = 9        -- rows at once (a line of the box holds 160 bytes, so each row is a line of its own: note1 to note9)
M.NEWEST = "#ffd98c"  -- the newest message's colour, and the older ones' while they are still there
M.OLDER = "#a8a08c"
M.LEAST_S = 5
M.LONGEST_S = 14
M.LETTERS_S = 14  -- characters read in a second

local function letters(s) return utf8.len(s) or #s end

-- `text` in rows of at most WIDE characters, broken between words (a longer word has a row of its own).
function M.wrap(text)
	local rows = {}
	for line in (text .. "\n"):gmatch("(.-)\n") do
		local row
		for w in line:gmatch("%S+") do
			if row and letters(row) + 1 + letters(w) > M.WIDE then
				rows[#rows + 1] = row
				row = w
			else
				row = row and row .. " " .. w or w
			end
		end
		if row then rows[#rows + 1] = row end
	end
	return table.concat(rows, "\n")
end

function M.lasts(text)
	return math.max(M.LEAST_S, math.min(M.LONGEST_S, letters(text) / M.LETTERS_S))
end

function M.new(env)
	return setmetatable({ env = env, list = {}, drawn = {} }, N)
end

local function draw(self)
	local rows = {}
	for i, n in ipairs(self.list) do
		for row in n.text:gmatch("[^\n]+") do rows[#rows + 1] = { row, i == #self.list and M.NEWEST or M.OLDER } end
	end
	local skip = math.max(0, #rows - M.ROWS)
	for i = 1, M.ROWS do
		local row = rows[skip + i]
		local as = row and row[1] .. row[2] or ""
		if as ~= (self.drawn[i] or "") then
			self.drawn[i] = as
			self.env.hud("note" .. i, row and row[1] or "", "bottom_left", row and row[2] or nil)
		end
	end
end

function N:add(text)
	if type(text) ~= "string" or text == "" then return end
	if self.env.setting("notes_at") == "top" then return self.env.notify(text) end
	local rows = M.wrap(text)
	for i, n in ipairs(self.list) do  -- the same again: it stays longer, once
		if n.text == rows then table.remove(self.list, i) break end
	end
	self.list[#self.list + 1] = { text = rows, lasts = M.lasts(text) }
	if #self.list > M.MOST then table.remove(self.list, 1) end
	draw(self)
end

function N:clear()
	self.list, self.last = {}, nil
	draw(self)
end

function N:step(t)
	if self.last and t < self.last then return self:clear() end  -- another world's clock
	self.last = t
	for i = #self.list, 1, -1 do
		local n = self.list[i]
		n.till = n.till or t + n.lasts  -- its time starts at the first step that shows it
		if t >= n.till then table.remove(self.list, i) end
	end
	draw(self)
end

return M
