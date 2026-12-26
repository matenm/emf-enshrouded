-- Beastmaster's messages for the player at this game: in the box at the bottom left, over the beasts' line, wrapped and
-- there long enough to be read. With the setting notes_at on "top" they go to the loader's own note at the top of the
-- screen (one line, a few seconds).
-- One long message (over LONG rows) at a time: news (what can wait: a tip, how things stand at home, a milestone) stays in
-- a line until the long one before it was read. Anything else comes at once and takes a long one's place; news that was
-- not read for half its time by then comes again after it.
-- M.new(env) where env has setting(key), hud(id, text, place) and notify(text). N:step(t) wants the seconds of the world
-- the player is in.
local M = {}
local N = {}
N.__index = N

M.WIDE = 62       -- characters a row
M.MOST = 3        -- messages at once: a new one takes the oldest one's room
M.LONG = 2        -- rows: a message with more of them is a long one
M.WAITING = 6     -- news in line at most: then the oldest goes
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
	return setmetatable({ env = env, list = {}, line = {}, drawn = {} }, N)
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

-- The message shown as number `i` goes; news nobody had the time to read stands first in the line again.
local function drop(self, i)
	local n = table.remove(self.list, i)
	if n.news and not (n.till and self.last and n.till - self.last <= n.lasts / 2) then
		n.till = nil
		table.insert(self.line, 1, n)
	end
end

-- Whether news has to wait: a long message is on the screen (at the top of the screen: any message).
local function busy(self)
	for _, n in ipairs(self.list) do
		if n.long or n.top then return true end
	end
	return false
end

local function show(self, n)
	if self.env.setting("notes_at") == "top" then
		self.env.notify(n.raw)
		self.list = { { text = "", lasts = n.lasts, top = true } }  -- the loader draws it: only its time counts here
		return
	end
	for i = #self.list, 1, -1 do  -- the same again: it stays longer, once
		if self.list[i].text == n.text then table.remove(self.list, i) end
	end
	for i = #self.list, 1, -1 do
		if n.long and self.list[i].long then drop(self, i) end
	end
	self.list[#self.list + 1] = n
	if #self.list > M.MOST then drop(self, 1) end
	draw(self)
end

-- `news`: it can wait (else it is an answer, or happens now).
function N:add(text, news)
	if type(text) ~= "string" or text == "" then return end
	local rows = M.wrap(text)
	local n = { raw = text, text = rows, lasts = M.lasts(text), long = select(2, rows:gsub("\n", "")) >= M.LONG, news = news or nil }
	if not news or not (busy(self) or #self.line > 0) then return show(self, n) end
	for _, w in ipairs(self.line) do
		if w.text == rows then return end
	end
	self.line[#self.line + 1] = n
	if #self.line > M.WAITING then table.remove(self.line, 1) end
end

function N:clear()
	self.list, self.line, self.last = {}, {}, nil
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
	-- (news that would push out other news stays in the line: the two would take turns for ever)
	if #self.line > 0 and #self.list < M.MOST and not busy(self) then show(self, table.remove(self.line, 1)) end
	draw(self)
end

return M
