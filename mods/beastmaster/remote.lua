-- Beastmaster's screens for players who joined, the server's side of the beastmaster/ui channel (wire.lua): notes
-- instead of chat lines, and the Beasts window (one per player, built here as the host's is and drawn on their game).
-- The server decides everything; a player's game only shows what it is sent and sends back what was clicked, and every
-- message from it is checked here as the chat commands are checked.
-- M.new(env) where env has: now(world), log(text), present() (account -> player entity, the players in the world;
-- nil before the first check), loaded() (the world's data is here), save(), make_window(screen) (a beasts_window drawn on
-- `screen`), make_orders(screen) (an Orders page, orders.lua, the same way), stable_key(world, player) (a stable without the game's prompt is under that player's crosshair: their
-- stable key opens the window there), report(world, player, list) (the stables their game shows), wheel_items(world,
-- player) -> labels, entries (that player's wheel), wheel_tree(world, player) -> entries, what each path does (the same with rings), run(world, player, account, entry) -> text (a wheel pick done),
-- at_stable(world) (such a window opened), tell(world, player, text), line(world, account) -> head, parts (beast_line.lua).
local wire = require("wire")
local rings = require("rings")
local beast_line = require("beast_line")
local words = require("words")
local countdown = require("countdown")
local text = require("text")

local M = {}

local R = {}
R.__index = R

-- What each kind of message from a player's game does: fn(self, world, player, account, msg).
local on = {}

local REPORT_EVERY_S = 2  -- s: a player's stables reports are taken at most this often (a game sends one on a change)
local LANG_EVERY_S = 2     -- s: a player's language changes at most this often (a game says it at most every 5 s)
local LANG_SAVE_S = 60     -- s: a language that changed has the world's save written at most this often
local CLOSE_TRIES = 10    -- a close that does not go is tried again once a second this often

function M.new(env)
	-- n, seq: the last window's and wheel's numbers (they count up, kept over resets); closing: account -> {player, n,
	-- tries}, a window to close on that player's game (its update did not go); pending: account -> {player, list}, the
	-- last stables report that came before the world's data (taken once it is here); looks: account -> true, their game
	-- draws windows in the game's look; pages: account -> true, their game knows the Orders page (both kept over resets,
	-- as pending is)
	local r = setmetatable({ env = env, n = 0, seq = 0, closing = {}, pending = {}, looks = {}, pages = {} }, R)
	r:reset()
	return r
end

-- A new world: no player's screen.
function R:reset()
	self.windows = {}  -- account -> {w (the window), n (its number), player}
	self.wheels = {}   -- account -> {seq, labels, entries, player}: the wheel sent last, until a pick from it
	self.lines = {}    -- account -> the beast line sent last (beast_line.snapshot)
	self.reported_at = {}  -- account -> when their last stables report was taken (one every REPORT_EVERY_S)
	self.lang_at = {}      -- account -> when their language was taken last
	self.lang_saved = nil  -- when a changed language was saved last (lang_new: one waits for it)
end

-- Whether `player` gets Beastmaster's screens on their own game: a player who joined (not this game's own) whose game
-- has the channel at this version.
function R:is_remote(world, player)
	if not player or player == 0 or player == emf.local_player() then return false end
	return wire.peer(world, player)
end

-- A note on `player`'s screen (`news`: it can wait there until the one before it was read); false when their game does not take it (they get a chat line instead).
function R:note(world, player, text, news)
	return self:is_remote(world, player) and wire.send_to(world, player, { t = "note", text = text, news = news })
end

-- Leaves the forecasts (forecast.lua) out of the partners' tooltips in window message `msg`, one after another until it
-- fits: the rows' first (with a model they are only for a game whose drawing is off), then the card's, each from the
-- last partner on. The partners' own line stays. Still too long: the rows' other tooltips go, from the last on. With a
-- card then the rows' partners, with another model the rows' texts (the guide's, the journal's), from the last on: only a
-- game whose drawing is off would show them. Last, the tooltips of the card's own lines, buttons and talents.
local function shorten(msg)
	local card = msg.model and msg.model.card
	for _, l in ipairs({ { msg.rows, "button", "tooltip" }, { card and card.care or {}, "key", "tip" } }) do
		local list, key, tip = l[1], l[2], l[3]
		for i = #list, 1, -1 do
			if tostring(list[i][key]):find("^pair%.with%.") then
				list[i][tip] = list[i][tip]:match("^[^\n]*")
				if wire.fits(msg) then return end
			end
		end
		if list == msg.rows then
			for i = #list, 1, -1 do
				if list[i].tooltip then
					list[i].tooltip = nil
					if wire.fits(msg) then return end
				end
			end
		end
	end
	for i = msg.model and #msg.rows or 0, 1, -1 do
		local r = msg.rows[i]
		if card and tostring(r.button):find("^pair%.with%.") or not card and r.text and not (r.button or r.slot or r.row) then
			table.remove(msg.rows, i)
			if wire.fits(msg) then return end
		end
	end
	for _, list in ipairs(card and { card.lines, card.care or {}, card.talents } or {}) do
		for i = #list, 1, -1 do
			if list[i].tip then
				list[i].tip = nil
				if wire.fits(msg) then return end
			end
		end
	end
end

-- The screen of window `n` on `player`'s game: messages. Its pictures go by name (beastmaster.<species id>): each game
-- draws its own (a picture handle is this game's only).
-- With `look` (that game draws windows in the game's look and said so in its stables report) the window's model goes
-- along (beasts_window's W:model); the rows still do, for a game whose drawing is off just then.
local function screen(player, account, n, look)
	local s = { wants_model = look or nil }
	local function win(def, open)
		local model = def.model and text.model(def.model)
		def = text.window(def)  -- their game may be of a version that does not cut what its loader refuses
		local msg = { t = "win", n = n, open = open, title = def.title, width = def.width, place = def.place, rows = def.rows,
			model = model, page = def.page, counts = countdown.leads(words.of(player, account)) }
		if not wire.fits(msg) then
			local rows = {}  -- as they are: shorten leaves some out where there is a model
			for i, r in ipairs(msg.rows) do
				rows[i] = {}
				for k, v in pairs(r) do rows[i][k] = v end
			end
			shorten(msg)
			if msg.model and not wire.fits(msg) then  -- too much for one message: the plain window, whole
				msg.model, msg.rows = nil, rows
				if not wire.fits(msg) then shorten(msg) end
			end
		end
		return msg
	end
	function s.open(world, def)
		return wire.send_to(world, player, win(def, true))
	end
	function s.update(world, def)
		return wire.send_to(world, player, win(def, nil))
	end
	function s.close(world)
		return wire.send_to(world, player, { t = "close", n = n })
	end
	function s.picture(sp)
		return sp and { portrait = sp.id } or nil
	end
	s.counts_down = true  -- the player's game counts the rests down (a change of them alone sends nothing)
	return s
end

-- Opens the Beasts window on `player`'s game (a new one: one opened before is replaced there), on beast `name`'s tab
-- when given. False when the world's data is not here, the player has no account, or the message did not go.
function R:open_window(world, player, name)
	return self:open_with(world, player, self.env.make_window, name)
end

-- Whether `player`'s game knows the Orders page.
function R:has_orders(world, player)
	local account = world:account(player)
	return account ~= nil and self.pages[account] == true and self:is_remote(world, player)
end

-- The Orders page on `player`'s game, as the Beasts window above; false too when that game does not know the page.
function R:open_orders(world, player)
	local account = world:account(player)
	return account ~= nil and self.pages[account] == true and self:open_with(world, player, self.env.make_orders)
end

function R:open_with(world, player, make, name)
	if not self.env.loaded() then return false end
	local account = world:account(player)
	if not account then return false end
	self.n = self.n + 1
	local n = self.n
	local w = make(screen(player, account, n, self.looks[account]))
	if not w:show(world, player, name) then return false end
	self.windows[account] = { w = w, n = n, player = player }
	self.closing[account] = nil  -- the new one replaces it there
	return true
end

-- Once a second on the server world: a window whose player left (or came back as another entity) or that closed is
-- forgotten (one whose update did not go is closed on that player's game); the others are drawn again when what they
-- show changed. A stables report that came before the world's data is taken now.
function R:step(world)
	local known = self.env.present()
	local present = known or {}
	for account, s in pairs(self.windows) do
		if present[account] ~= s.player then
			self.windows[account] = nil
		elseif not s.w.open then
			self.windows[account] = nil
			self.closing[account] = { player = s.player, n = s.n, tries = 0 }
		else
			s.w:refresh(world)
		end
	end
	for account, c in pairs(self.closing) do
		if present[account] ~= c.player or wire.send_to(world, c.player, { t = "close", n = c.n }) then
			self.closing[account] = nil
		else
			c.tries = c.tries + 1
			if c.tries >= CLOSE_TRIES then self.closing[account] = nil end
		end
	end
	if known and self.env.loaded() then
		for account, p in pairs(self.pending) do
			self.pending[account] = nil
			if present[account] == p.player then
				self.reported_at[account] = self.env.now(world)
				self.env.report(world, p.player, p.list)
			end
		end
	end
	if self.lang_new and self.env.loaded() then
		local t, last = self.env.now(world), self.lang_saved
		if not last or t < last or t - last >= LANG_SAVE_S then
			self.lang_new, self.lang_saved = nil, t
			self.env.save()
		end
	end
	for account, s in pairs(self.wheels) do
		if present[account] ~= s.player then self.wheels[account] = nil end
	end
	-- each joined player's beast line, when it changed (the first only when it shows something)
	local now = self.env.now(world)
	for account, player in pairs(present) do
		if self:is_remote(world, player) then
			local head, parts = self.env.line(world, account)
			local sent = self.lines[account]
			if (sent or #parts > 0) and beast_line.changed(sent, head, parts, now) then
				if wire.send_to(world, player, { t = "line", head = head, parts = parts }) then
					self.lines[account] = beast_line.snapshot(head, parts, now)
				end
			end
		else
			self.lines[account] = nil  -- not (or no longer) a peer: a new hello gets the line again
		end
	end
	for account in pairs(self.lines) do
		if not present[account] then self.lines[account] = nil end
	end
end

-- A click in window `n` (only the window open now, on that player's own game, counts). Each handler answers "bad"
-- when the message's fields are not what its kind has (logged once per kind).
function on.click(self, world, player, account, msg)
	if type(msg.n) ~= "number" or type(msg.key) ~= "string" or #msg.key > 80 then return "bad" end
	local s = self.windows[account]
	if not (s and s.n == msg.n and s.player == player) then return end
	s.w:on_event(world, { kind = "click", key = msg.key })
end

-- The name typed for the selected beast in window `n` (a window in the game's look has a box for it).
function on.rename(self, world, player, account, msg)
	if type(msg.n) ~= "number" or type(msg.text) ~= "string" or #msg.text > 80 then return "bad" end
	local s = self.windows[account]
	if not (s and s.n == msg.n and s.player == player) then return end
	s.w:on_event(world, { kind = "rename", text = msg.text })
end

-- Window `n` was closed on the player's game (or could not open there).
function on.closed(self, world, player, account, msg)
	if type(msg.n) ~= "number" then return "bad" end
	local s = self.windows[account]
	if not (s and s.n == msg.n) then return end
	s.w:on_event(world, { kind = "closed" })
	self.windows[account] = nil
end

-- The stable key on the player's game near a stable it shows: the window, when the server sees them at one without
-- the game's prompt (with the prompt, the prompt opens it).
function on.open(self, world, player, account, msg)
	if self.env.stable_key(world, player) and self:open_window(world, player) then self.env.at_stable(world) end
end

-- The Orders key on the player's game: the page, for what they look at now.
function on.orders(self, world, player, account, msg)
	self.pages[account] = true
	self.looks[account] = msg.look == true or nil
	if not self:open_orders(world, player) then wire.send_to(world, player, { t = "orders" }) end  -- not now
end

-- The ride key on the player's game: they climb on the beast beside them, or get off.
function on.ride(self, world, player, account, msg)
	if not self.env.loaded() then return end
	local text = self.env.run(world, player, account, { action = "ride" })
	if text then self.env.tell(world, player, text) end
end

-- The whistle key on the player's game: their beasts come (at most one whistle every 2 s counts: whistle.lua).
function on.whistle(self, world, player, account, msg)
	if not self.env.loaded() then return end
	local text = self.env.run(world, player, account, { action = "whistle" })
	if text then self.env.tell(world, player, text) end
end

-- The wheel key on the player's game: their wheel's items (as the host's are made, for their account).
function on.wheel(self, world, player, account, msg)
	self.seq = self.seq + 1
	if msg.rings == true then  -- their wheel has rings: the host's ring wheel, when it fits one message
		local tree, does = self.env.wheel_tree(world, player)
		local reply = { t = "wheel", seq = self.seq, tree = rings.pack(tree) }
		if wire.fits(reply) then
			self.wheels[account] = { seq = self.seq, does = does, player = player }
			wire.send_to(world, player, reply)
			return
		end
	end
	local labels, entries = self.env.wheel_items(world, player)
	self.wheels[account] = { seq = self.seq, labels = labels, entries = entries, player = player }
	wire.send_to(world, player, { t = "wheel", seq = self.seq, labels = labels })
end

-- A pick on that wheel: item i (with rings: `path`, "3" or "3,2"), as it was shown (the label must be the one sent
-- there); done once.
function on.pick(self, world, player, account, msg)
	local i = msg.i
	local path = type(msg.path) == "string" and msg.path or nil
	if type(msg.seq) ~= "number" or type(msg.label) ~= "string"
		or not path and (type(i) ~= "number" or i ~= math.floor(i)) then
		return "bad"
	end
	local s = self.wheels[account]
	if not (s and s.player == player and msg.seq == s.seq) then return end
	local entry
	if s.does then
		local d = path and s.does[path]
		entry = d and rings.short(d.label) == msg.label and d.entry or nil
	else
		entry = not path and s.labels[i] == msg.label and s.entries[i] or nil
	end
	if not entry then return end
	self.wheels[account] = nil
	local text = self.env.run(world, player, account, entry)
	if text then self.env.tell(world, player, text) end
end

-- The language the player's game shows text in: what the server writes for them is in it from now on, where languages/ has
-- it. Only a code the game has; no answer.
function on.lang(self, world, player, account, msg)
	if type(msg.code) ~= "string" or not words.CODES[msg.code] then return "bad" end
	if words.told[account] == msg.code then return end
	local t, last = self.env.now(world), self.lang_at[account]
	if last and t >= last and t - last < LANG_EVERY_S then return end
	self.lang_at[account] = t
	words.heard(account, msg.code)
	self.lang_new = true
end

-- The stables the player's game shows (the server has no render models). One before the world's data waits for it.
function on.stables(self, world, player, account, msg)
	if type(msg.list) ~= "table" then return "bad" end
	self.looks[account] = msg.look == true or nil
	self.pages[account] = msg.orders == true or nil
	if not self.env.loaded() then
		self.pending[account] = { player = player, list = msg.list }
		return
	end
	self.pending[account] = nil  -- this one is newer
	local t, last = self.env.now(world), self.reported_at[account]
	if last and t >= last and t - last < REPORT_EVERY_S then return end
	self.reported_at[account] = t
	self.env.report(world, player, msg.list)
end

-- A message from a player's game (the core's handler, on the server world).
function R:on_message(world, from, data)
	local account = from and from.account or "?"
	local msg, why = wire.decode(data)
	if not msg then
		wire.log_once("dropped: " .. why, string.format("a message from %s was dropped: %s", account, why))
		return
	end
	local player = from.player
	if not player or player == 0 or world:account(player) ~= account then
		wire.log_once("dropped: not in the world",
			string.format("a message from %s was dropped: that player is not in the world", account))
		return
	end
	local fn = on[msg.t]
	if not fn then
		wire.log_once("dropped: an unknown kind", string.format("a message from %s was dropped: an unknown kind (%s)",
			account, msg.t:sub(1, 16):gsub("[^%w_]", "?")))
		return
	end
	if fn(self, world, player, account, msg) == "bad" then
		wire.log_once("dropped: bad fields in " .. msg.t,
			string.format("a message from %s was dropped: bad fields in a %s message", account, msg.t))
	end
end

return M
