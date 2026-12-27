-- The Beasts window in the game's look, drawn by the mod loader itself (emf.window with look = "game", Lua 1.45: Kiln
-- 1.0). It is the same window as beasts_window's model (W:model): the list on the left, the selected beast's card on
-- the right, the actions under the card. Every rule stays in beasts_window; this file only lays the model out as rows.
--   M.new(side) -> a screen for beasts_window (open, update, picture, wants_model, shown; full(model): the whole
--   definition), or nil on a host without the look. `side`: the world its events run on, "server" (default) or "client"
--   (a joined player's game: client.lua, with the model the server sent)
--   M.def(model, image) -> the emf.window definition (`image(key)`: a portrait's picture handle, or nil)
local words = require("words")
local text = require("text")

local M = {}
M.NAME_MAX = 20  -- roster.lua's rule for a name

local function button(key, text, off, tip)
	return { button = key, text = text, disabled = off or nil, tooltip = tip }
end

function M.def(m, image)
	image = image or function() return nil end
	local say = words.of(emf.local_player())
	local def = { title = m.title, look = "game", counter = m.counter, rows = {}, detail = {}, actions = {} }
	for _, r in ipairs(m.rows) do
		local row = { text = r.title, subtitle = r.sub, trailing = r.trail, badge = r.badge, icon = r.pic and image(r.pic) or nil,
			selected = r.sel }
		if r.key and not r.off then row.row = r.key else row.disabled = true end
		def.rows[#def.rows + 1] = row
	end
	if m.empty then def.rows[#def.rows + 1] = { text = m.empty, dim = true } end
	if m.pack then def.rows[#def.rows + 1] = button("pack", say("Pack beast: {button}", { button = m.pack.text }), m.pack.off) end
	if m.journal then
		def.rows[#def.rows + 1] = { row = "tab.journal", text = say("Journal"), subtitle = m.journal.sub, selected = m.journal.sel }
	end
	if m.guide then def.rows[#def.rows + 1] = { row = "tab.guide", text = say("Guide"), subtitle = say("How it works"), selected = m.guide.sel } end
	if m.page == "orders" then  -- the Orders page (orders.lua): its list, and what was looked at or answered beside it
		def.detail = { { heading = say("Orders") }, { text = m.note } }
		return def
	end
	local d = def.detail
	local c = m.card
	-- The answer to the last click stands right under the heading: the card scrolls, and at its end nobody would see it.
	local function note()
		if m.note and m.note ~= "" then d[#d + 1] = { text = m.note } end
	end
	local page = m.journal and m.journal.sel and { say("Journal"), m.journal } or m.guide and m.guide.sel and { say("Guide"), m.guide }
	if page then
		d[#d + 1] = { heading = page[1], subtitle = page[2].sub }
		note()
		for _, l in ipairs(page[2].lines) do
			d[#d + 1] = { text = l.k, trailing = l.v, tooltip = l.tip, separator = l.head and true or nil }
		end
	elseif c then
		d[#d + 1] = { heading = c.name, subtitle = c.caption, icon = c.pic and image(c.pic) or nil, fps = c.fps }
		note()
		d[#d + 1] = { bar = "", value = c.loyalty }
		for _, l in ipairs(c.lines) do d[#d + 1] = { text = l.k, trailing = l.v, tooltip = l.tip } end
		local line  -- the card's buttons, side by side in their lines
		for _, b in ipairs(c.care or {}) do
			local row = button(b.key, b.text, b.off, b.tip)
			row.same_line = b.line == line or nil
			line = b.line
			d[#d + 1] = row
		end
		if c.retrain then d[#d + 1] = button("retrain", c.retrain.text, c.retrain.off, c.retrain.tip) end  -- rare, and it costs a loyalty
		d[#d + 1] = { separator = true, text = say("Talents"), trailing = c.talents_sum
			or c.talents_head and (c.talents_head:gsub("^[^:]*: ", "")) }  -- (a server before 1.37.0 sends the whole line only)
		for _, t in ipairs(c.talents) do
			d[#d + 1] = { text = t.text, tooltip = t.tip }
			d[#d + 1] = { button = t.key, text = "+", same_line = true, disabled = t.off or nil, tooltip = t.tip }
		end
		d[#d + 1] = button("reset_talents", say("Reset talents"), c.reset_off)
		d[#d + 1] = { separator = true, text = say("Name") }
		d[#d + 1] = { input = "name", text = c.name, hint = say("A new name, then Enter"), max = M.NAME_MAX }
	else
		d[#d + 1] = { heading = m.title, subtitle = say("No beast selected") }
		note()
		d[#d + 1] = { text = say("Select a beast in the list."), dim = true }
	end
	for _, a in ipairs(m.actions) do def.actions[#def.actions + 1] = button(a.key, a.text, a.off, a.tip) end
	return def
end

function M.new(side)
	if not (emf.window_looks and emf.window_looks().game) then return nil end
	local portraits = {}  -- portrait key -> picture handle (0: none)
	local function image(key)
		if not emf.image then return nil end
		local h = portraits[key]
		if h == nil then
			h = emf.image("portrait:" .. key) or 0
			portraits[key] = h
		end
		return h ~= 0 and h or nil
	end
	local s = { wants_model = true }
	local id
	function s.full(model)
		local d = M.def(model, image)
		d.close_key = emf.setting(model.page == "orders" and "orders_key" or "stable_key") or ""
		d.world = side or "server"
		return text.window(d)
	end
	-- Whether a window opened now is drawn in the look (false with the loader's drawing off: the plain window is better
	-- then, it is laid out for that).
	function s.shown()
		local _, shown = emf.window_looks()
		return shown == true
	end
	function s.open(world, window_id, def, on_event)
		id = window_id
		return emf.window(id, s.full(def.model), function(w, ev)
			if ev.kind == "input" then
				if ev.key == "name" then on_event(w, { kind = "rename", text = ev.text }) end
				return
			end
			on_event(w, ev)
		end)
	end
	function s.update(world, def)
		return emf.window_update(id, s.full(def.model))
	end
	function s.picture() return nil end
	return s
end

return M
