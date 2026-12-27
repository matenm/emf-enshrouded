-- The Beasts window (the host presses E at a stable), with three tabs: Stable (the active slots and every beast of the
-- collection) the selected beast's own (its stats and talents) and Journal (journal.lua). Selecting a beast (its row or its slot) opens its
-- tab; Stable goes back. Both have Make active, Store and Release for the selected beast; Release asks for a second click
-- within CONFIRM_S. The window is drawn again after every click, and once a second when what it shows changed (a beast
-- fell, rests, came).
-- M.new(env) where env has: setting(key), now(world), beasts() (the roster), level(world, player), state(beast, account, say)
-- ("out", "at home", "rests 1:20"), mode(account, beast) (how it fights), wind_left(world, beast) (seconds before Second
-- Wind works again), and the stable's
-- actions, each returning what it did: make_active(world, account, player, beast), store(world, account, beast),
-- release(world, account, beast), spend(world, account, beast, talent), reset_talents(world, account, beast),
-- title(beast) (its next title: deeds.lua; day(): the world's day), and
-- optionally (1.21) can_train() (a Training Grounds is known: Train and Back show),
-- train(world, account, player, beast) and untrain(world, account, beast), and milestones (milestones.lua's: the
-- Journal tab shows them, and they add places to the stable), pack(world, player, account) (calls or dismisses the pack
-- beast; a second result true: the answer comes later, as a message) and harness(world, player) (the kind of pack beast
-- whose harness they carry, or nil).
-- M.new(env, screen): where the window is drawn (nil: M.host_screen(), EMF's overlay in this game); a screen has
-- open(world, def, on_event) -> bool, update(world, def) -> bool (false: it is closed) and picture(sp) -> the fields a
-- picture row of kind `sp` gets, or nil (none). def = {title, width, place, rows}. A screen with counts_down = true
-- counts the rows' countdowns down itself: a change of them alone does not draw the window again. A screen with
-- wants_model = true gets def.model too (W:model: the same window as a list and a card, for a screen that lays it out
-- itself: kiln_screen.lua), and a "rename" event ({kind = "rename", text}) renames the selected beast (env.rename).
local species = require("species")
local loyalty = require("loyalty")
local nature = require("nature")
local care = require("care")
local roster = require("roster")
local breeding = require("breeding")
local forecast = require("forecast")
local journal = require("journal")
local guide = require("guide")
local words = require("words")
local cut = require("text").cut
local abilities = require("abilities")
local slots = require("slots")
local talents = require("talents")
local deeds = require("deeds")
local threat = require("threat")
local pack_mod = require("pack")
local kiln_screen = require("kiln_screen")
local game_screen = require("game_screen")

local M = {}
M.ID = "stable"
local CONFIRM_S = 5

-- The countdowns a row's text can hold ("rests 1:20", "again in 0:45", "rests for 1:20"): a joined player's game counts
-- them down itself, so a window drawn there is sent again only when something else changed.
local COUNTDOWNS = { "([Rr]ests )(%d+):(%d%d)", "(again in )(%d+):(%d%d)", "([Rr]ests for )(%d+):(%d%d)" }
local COUNTDOWN_RESEND_S = 15  -- s: countdowns alone draw a joined player's window again this often (a game that does
                               -- not count them itself, Beastmaster 1.15.0, still sees them move)

-- Whether `text` holds a countdown.
function M.has_countdown(text)
	for _, p in ipairs(COUNTDOWNS) do
		if text:find(p) then return true end
	end
	return false
end

-- `text` with its countdowns `elapsed` seconds further on (not below 0:00).
function M.count_down(text, elapsed)
	for _, p in ipairs(COUNTDOWNS) do
		text = text:gsub(p, function(lead, m, s)
			if #m > 4 then return nil end  -- no real countdown (left as it is)
			local left = math.max(0, tonumber(m) * 60 + tonumber(s) - elapsed)
			return string.format("%s%d:%02d", lead, math.floor(left / 60), math.floor(left % 60))
		end)
	end
	return text
end

-- Whether a text anywhere in `v` (a window's model) holds a countdown, and `v` with all of them `elapsed` s further on.
function M.has_countdown_in(v)
	if type(v) == "string" then return M.has_countdown(v) end
	if type(v) ~= "table" then return false end
	for _, x in pairs(v) do
		if M.has_countdown_in(x) then return true end
	end
	return false
end

function M.count_down_in(v, elapsed)
	if type(v) == "string" then return M.count_down(v, elapsed) end
	if type(v) ~= "table" then return v end
	local out = {}
	for k, x in pairs(v) do out[k] = k == "key" and x or M.count_down_in(x, elapsed) end
	return out
end

-- `text` with its countdowns' numbers left out (what a window shows apart from them).
local function masked(text)
	for _, p in ipairs(COUNTDOWNS) do text = text:gsub(p, "%1#") end
	return text
end
local PORTRAIT_LINES = 6  -- the picture's height in text lines: the last row (the buttons) still fits on a 1080p screen
local PORTRAIT_FPS = 8    -- its 24 frames (mod.json "portraits"): one turn in 3 s

local W = {}
W.__index = W

function M.new(env, screen)
	-- opening: counts the windows opened (kept over resets)
	local w = setmetatable({ env = env, opening = 0, screen = screen or M.host_screen() }, W)
	w:reset()
	return w
end

-- The host's screen: EMF's overlay in this game (emf.window, its events on the server world), the pictures EMF drew
-- from this game at the start (mod.json "portraits", key beastmaster.<id>), asked once per kind (the cache only changes
-- at a start; no emf.image (Lua before 1.15, whose windows refuse a picture row): none).
function M.host_screen()
	local plain = M.plain_screen()
	local game = game_screen.new()
	local kiln = kiln_screen.new(emf.libraries, emf.log)
	if not kiln and not game then return plain end
	-- The loader draws it in the game's look where it can (emf.window's look = "game", Kiln 1.0); else Beastmaster
	-- Window does when that mod is there; else, and when that cannot after all, the plain window.
	local s = { wants_model = true }
	local now = plain
	local function plain_def(def)
		local d = {}
		for k, v in pairs(def) do if k ~= "model" then d[k] = v end end
		return d
	end
	function s.open(world, def, on_event)
		if game and game.shown() then
			now = game
			if game.open(world, M.ID, def, on_event) then return true end
		end
		now = plain
		if not kiln then return plain.open(world, plain_def(def), on_event) end
		now = kiln
		if kiln.open(world, def, on_event, function(w)
			now = plain
			if not plain.open(w, plain_def(def), on_event) then on_event(w, { kind = "closed", reason = "core" }) end
		end) then
			return true
		end
		now = plain
		return plain.open(world, plain_def(def), on_event)
	end
	function s.update(world, def)
		if now == kiln then return kiln.update(world, def) end
		if now == game then return game.update(world, def) end
		return plain.update(world, plain_def(def))
	end
	function s.picture(sp)
		return plain.picture(sp)
	end
	return s
end

-- EMF's own window (emf.window): rows, top to bottom.
function M.plain_screen()
	local portraits = {}  -- species id -> picture handle (0: none)
	local s = {}
	local function full(def)
		def.close_key = emf.setting("stable_key") or ""
		def.world = "server"
		return def
	end
	function s.open(world, def, on_event)
		return emf.window(M.ID, full(def), on_event)
	end
	function s.update(world, def)
		return emf.window_update(M.ID, full(def))
	end
	function s.picture(sp)
		if not (sp and emf.image) then return nil end
		local h = portraits[sp.id]
		if h == nil then
			h = emf.image("portrait:beastmaster." .. sp.id) or 0
			portraits[sp.id] = h
		end
		return h ~= 0 and { image = h } or nil
	end
	return s
end

-- A new world: no window.
function W:reset()
	self.open = false
	self.account, self.player = nil, nil
	self.selected = nil  -- the selected beast's name
	self.tab = "stable"  -- "stable", "beast" (the selected beast's), "journal" or "guide"
	self.confirm = nil   -- {name, at}: Release clicked once
	self.pairing = nil   -- the beast whose partner is being picked (its name)
	self.note = nil      -- the line under the buttons: what the last click did
	self.drawn = nil     -- what the window shows now (to draw it again only when that changed)
	self.drawn_full = nil  -- the same with its countdowns (a screen that counts them down)
	self.drawn_at = nil    -- when it was drawn last
end

function W:loyalty_of(b)
	return loyalty.level(b.points, self.env.setting("loyalty_pace"))
end

-- The active beasts of the window's account, in list order.
function W:active_list()
	local out = {}
	for _, b in ipairs(self.env.beasts():list(self.account)) do
		if b.active then out[#out + 1] = b end
	end
	return out
end

function W:selection()
	return self.selected and self.env.beasts():find(self.account, self.selected) or nil
end

-- How many beasts the stable holds.
function W:places()
	return self.env.milestones and self.env.milestones:places(self.account) or self.env.setting("collection_max")
end

-- What says a text in the language of the player at the window (words.lua).
function W:say() return words.of(self.player, self.account) end

function W:guide_topics()
	return guide.topics(self:say(), self.env.setting, self.env.host and self.env.host(self.player))
end

function W:journal_lines(had)
	local lines = self.env.milestones and self.env.milestones:lines(self:say(), self.account) or {}
	for _, l in ipairs(journal.lines(self:say(), had)) do lines[#lines + 1] = l end
	return lines
end

function W:open_slots(world)
	return slots.unlocked(self.env.level(world, self.player), self.env.setting)
end

-- The tab buttons: Stable, the selected beast's name, and Journal; the `open` one lit.
local function tabs(say, rows, sel, open)
	rows[#rows + 1] = { button = "tab.stable", text = say("Stable"), selected = open == "stable" }
	if sel then
		rows[#rows + 1] = { button = "tab.beast", text = sel.name, same_line = true, selected = open == "beast" }
	end
	rows[#rows + 1] = { button = "tab.journal", text = say("Journal"), same_line = true, selected = open == "journal" }
	rows[#rows + 1] = { button = "tab.guide", text = say("Guide"), same_line = true, selected = open == "guide" }
	rows[#rows + 1] = { separator = true }
end

-- Make active, Store and Release for the selection, and the line saying what the last click did.
function W:actions(sel)
	local out, say = {}, self:say()
	local busy = sel and self.env.busy and self.env.busy(sel, say)  -- young, or paired
	out[#out + 1] = { key = "make_active", text = say("Make active"), off = not (sel and not sel.active) or busy ~= nil,
		tip = busy or sel and not sel.active and self.env.team_hint and self.env.team_hint(say, self.account, sel) or nil }
	out[#out + 1] = { key = "store", text = say("Store"), off = not (sel and sel.active) }
	if self.env.can_train and self.env.can_train() then
		if sel and sel.training then
			out[#out + 1] = { key = "untrain", text = say("End training"), off = false,
				tip = say("It stops training and comes back to the stable") }
		else
			out[#out + 1] = { key = "train", text = say("Train"), off = not sel or sel.out == true or busy ~= nil,  -- four buttons on a line: short words
				tip = say("It trains at the nearest Training Grounds and earns loyalty by the game's clock") }
		end
	end
	out[#out + 1] = { key = "release", text = say("Release"), off = not sel, tip = say("Let the beast go for good (click twice)") }  -- last: for good
	return out
end

function W:action_rows(rows, sel)
	local all = self:actions(sel)
	for i, a in ipairs(all) do  -- four are too wide for one line: Release has its own then
		rows[#rows + 1] = { button = a.key, text = a.text, same_line = i > 1 and (i < 4 or nil) or nil, disabled = a.off, tooltip = a.tip }
	end
	if self.note then rows[#rows + 1] = { text = self.note } end
end

local function mmss(s)
	return string.format("%d:%02d", math.floor(s / 60), math.floor(s % 60))
end

-- The card's buttons for breeding: Pair (then one for each beast it can pair with, and Cancel), or Part.
local PAIR_LINE, PARTNERS_A_LINE = 3, 3
function W:pair_buttons(b)
	local env, say = self.env, self:say()
	if species.is_carrier(b.species) or b.young then return {} end
	if env.part and env.den_of(b) then  -- also with breeding off: what has begun can end
		return { { key = "part", text = say("End pair"), line = PAIR_LINE, tip = say("Ends the pair: the treats are gone (click twice)") } }
	end
	if not (env.can_breed and env.can_breed()) then return {} end
	local why = env.pair_refused(b, say)
	local partners = why and {} or env.partners(self.account, b)
	if self.pairing ~= b.name or #partners == 0 then
		return { { key = "pair", text = say("Pair"), line = PAIR_LINE, off = #partners == 0,
			tip = why or #partners == 0 and say("It needs another beast of its family, also at loyalty {n}", { n = breeding.MIN_LOYALTY })
				or say("Pick a partner: a young one, for {n} treats each", { n = breeding.TREATS }) } }
	end
	local out = {}
	for i, x in ipairs(partners) do
		out[i] = { key = "pair.with." .. x.name, text = cut(x.name, 12),
			line = PAIR_LINE + math.floor((i - 1) / PARTNERS_A_LINE),
			tip = say("{name}, {kind}, loyalty {n}", { name = x.name, kind = species.word(x.species, say), n = self:loyalty_of(x) }) ..
				(nature.words(say, x) and " (" .. nature.words(say, x) .. ")" or "") ..
				"\n" .. forecast.tip(say, b, x) }
	end
	out[#out + 1] = { key = "pair.cancel", text = say("Cancel"), line = PAIR_LINE + math.ceil(#partners / PARTNERS_A_LINE) }
	return out
end

-- What the window says about beast `b`: its kind and level, loyalty, what its role, loyalty and talents make of its
-- health, damage and speed, the monsters it draws, where it is, and its talents (each {key, text, off, spend_tip, tip}).
-- The selected beast's tab (W:beast_rows: its picture (turning), these, a + per talent, Reset talents and its actions)
-- and the model's card show the same.
function W:facts(world, b)
	local env, say = self.env, self:say()
	local pace = env.setting("loyalty_pace")
	local sp = species.by_id(b.species)
	local role_health, role_damage = species.role(sp)
	local lvl = self:loyalty_of(b)
	local f = loyalty.factor(lvl)
	local out = {}
	local level = env.level(world, self.player)
	local kind = sp and (sp.legend and species.word(sp, say):gsub("^%l", string.upper) or species.name(sp, say)) or species.word(b.species, say)
	out.kind = level > 0 and say("{kind}, level {n}", { kind = kind, n = level }) or kind
	local title = deeds.title(b)
	if title then out.kind = say.known(title.name) .. " - " .. out.kind end
	out.deeds = deeds.short(say, b)
	-- not beside the partners' forecasts: a joined player's window has to fit one message
	out.deeds_tip = self.pairing ~= b.name and env.day and table.concat(deeds.lines(say, b, env.day()), "\n") or nil
	if lvl >= loyalty.MAX then
		out.loyalty = say("Loyalty {n} (the highest)", { n = lvl })
	else
		local kills = loyalty.points_for(lvl + 1, pace) - (b.points or 0)
		out.loyalty = say.n(kills, "Loyalty {a}: {n} kill to loyalty {b}", "Loyalty {a}: {n} kills to loyalty {b}", { a = lvl, b = lvl + 1 })
		out.loyalty_tip = say("A kill counts when an enemy it hit dies within 30 s")
	end
	local health, damage = pack_mod.strength(env.setting)
	out.strength = say("Health x{health}, damage x{damage}, speed x{speed}", {
		health = string.format("%.2f", role_health * f * talents.health(b) * nature.health(b) * care.health(b) * health),
		damage = string.format("%.2f", role_damage * f * talents.damage(b) * nature.damage(b) * care.damage(b) * damage),
		speed = string.format("%.2f", talents.speed(b) * nature.speed(b)) })
	out.strength_tip = say("Its role, loyalty, talents and nature together, with the Beast health and Beast damage settings")
	if not env.setting("threat") then
		out.threat = say("Draws no monsters (Beasts draw monsters is off)")
	elseif env.mode(self.account, b) == "passive" then
		out.threat = say("Draws no monsters (passive mode)")
	else
		out.threat = say("Draws {n} % of the monsters in a fight", { n = math.floor(threat.share(b, env.setting) * 100 + 0.5) })
		out.threat_tip = say("All your beasts together at most {n} %, of a boss at most {m} %",
			{ n = env.setting("beasts_share_max_pct"), m = env.setting("boss_share_max_pct") })
	end
	local state = env.state(b, self.account, say)
	local at_den = env.den_of and env.den_of(b)
	state = { state = state:sub(1, 1):upper() .. state:sub(2) }
	out.state = at_den and say("{state}, at the Breeding Den", state) or b.active and say("{state}, active", state)
		or say("{state}, in the stable", state)
	out.parents, out.tree = breeding.parents_text(b, say), breeding.tree_text(b, say)
	out.origin = roster.origin_text(b, self.account, say)
	out.nature, out.quirks = nature.text(say, b), nature.quirk_texts(say, b)
	if out.nature and env.retrain then
		local wait = nature.retrain_wait(b, os.time())
		out.retrain = { key = "retrain", text = say("Retrain"), off = lvl <= 1 or wait > 0,
			tip = lvl <= 1 and say("From loyalty 2: a new nature for one loyalty level")
				or wait > 0 and say("Once a day: it was retrained less than a day ago")
				or say("A new nature; it goes back to loyalty {n} (click twice)", { n = lvl - 1 }) }
	end
	out.ability = abilities.text(say, b, lvl)
	out.teams = env.teams and env.teams(say, world, self.account, b) or {}
	out.mood, out.armour = care.mood_text(say, b), care.armour_text(say, b)
	-- the buttons: what is used every day first, what is rare last
	local care_for = env.care and care.buttons(say, b, env.treat_food(b), env.milestones and env.milestones:sum(self.account, "treats") * 60) or {}
	out.care = {}
	for _, x in ipairs(care_for) do out.care[#out.care + 1] = x.line == 1 and x or nil end  -- Treat, Repair
	out.care[#out.care + 1] = env.mode_button and env.mode_button(say, self.account, b)
	out.care[#out.care + 1] = env.job_button and env.job_button(say, b)
	out.care[#out.care + 1] = env.share_button and env.share_button(say, b)
	out.care[#out.care + 1] = env.live_button and env.live_button(say, b)
	out.care[#out.care + 1] = deeds.button(say, b)
	for _, x in ipairs(self:pair_buttons(b)) do out.care[#out.care + 1] = x end
	for _, x in ipairs(care_for) do out.care[#out.care + 1] = x.line ~= 1 and x or nil end  -- new armour
	out.talents_head = say("Talents: {talents}", { talents = talents.summary(say, b, pace) })
	out.talents = {}
	local left = talents.left(b, pace)
	for _, t in ipairs(talents.LIST) do
		local n = talents.rank(b, t.id)
		local text = talents.row_text(say, b, t)
		if t.heal and n > 0 and b.out then
			local wait = env.wind_left(world, b)
			text = text .. " " .. (wait > 0 and say("(again in {time})", { time = mmss(wait) }) or say("(ready)"))
		end
		out.talents[#out.talents + 1] = { key = "talent." .. t.id, label = talents.label(say, b, t), text = text, off = n >= t.max or left <= 0,
			spend_tip = say("Spend a point on {talent}", { talent = say.known(t.name) }), tip = say("{talent}: {effect} (at most {n})", { talent = say.known(t.name), effect = talents.effect(say, t, 0), n = t.max }) }
	end
	out.reset_off = talents.spent(b) == 0
	return out
end

function W:beast_rows(world, rows, b)
	local f, say = self:facts(world, b), self:say()
	rows[#rows + 1] = { heading = b.name }
	local pic = self.screen.picture(species.by_id(b.species))
	if pic then
		local row = { height = PORTRAIT_LINES, fps = PORTRAIT_FPS }
		for k, v in pairs(pic) do row[k] = v end
		rows[#rows + 1] = row
	end
	rows[#rows + 1] = { text = f.kind }
	rows[#rows + 1] = { text = f.loyalty, tooltip = f.loyalty_tip }
	rows[#rows + 1] = { text = f.strength, tooltip = f.strength_tip }
	rows[#rows + 1] = { text = f.threat, tooltip = f.threat_tip }
	rows[#rows + 1] = { text = f.state }
	if f.ability then rows[#rows + 1] = { text = say("Ability: {ability}", { ability = f.ability }),
		tooltip = say("It works by itself when the beast bites, then rests {n} s", { n = abilities.REST_S }) } end
	for _, t in ipairs(f.teams) do rows[#rows + 1] = { text = t.text, tooltip = t.tip } end
	if f.nature then
		rows[#rows + 1] = { text = f.nature, tooltip = say("Its nature") }
		if f.retrain then
			rows[#rows + 1] = { button = "retrain", text = f.retrain.text, same_line = true, disabled = f.retrain.off, tooltip = f.retrain.tip }
		end
	end
	for _, q in ipairs(f.quirks) do rows[#rows + 1] = { text = q, tooltip = say("A quirk") } end
	if f.origin then rows[#rows + 1] = { text = say("Origin: {text}", { text = f.origin }) } end
	if f.deeds then rows[#rows + 1] = { text = say("Deeds: {text}", { text = f.deeds }), tooltip = f.deeds_tip } end
	if f.parents then rows[#rows + 1] = { text = say("Parents: {names}", { names = f.parents }), tooltip = f.tree } end
	if f.mood then rows[#rows + 1] = { text = f.mood, tooltip = say("Its mood") } end
	if f.armour then rows[#rows + 1] = { text = say("Armour: {text}", { text = f.armour }) } end
	local line
	for _, a in ipairs(f.care) do
		rows[#rows + 1] = { button = a.key, text = a.text, disabled = a.off or nil, tooltip = a.tip, same_line = a.line == line or nil }
		line = a.line
	end
	rows[#rows + 1] = { separator = true }
	rows[#rows + 1] = { heading = f.talents_head }
	for _, t in ipairs(f.talents) do
		rows[#rows + 1] = { button = t.key, text = "+", disabled = t.off, tooltip = t.spend_tip }
		rows[#rows + 1] = { text = t.text, same_line = true, tooltip = t.tip }
	end
	rows[#rows + 1] = { button = "reset_talents", text = say("Reset talents"), disabled = f.reset_off, tooltip = say("Every point back, free") }
	rows[#rows + 1] = { separator = true }
	self:action_rows(rows, b)
	return rows
end

-- The account's pack beast (species carrier), which has a slot of its own; with none, the kind that the harness or saddle
-- its player carries makes, and that in words.
function W:pack_slot(world)
	for _, b in ipairs(self.env.beasts():list(self.account)) do
		if species.is_carrier(b.species) then return b end
	end
	local sp = self.env.harness and self.env.harness(world, self.player)
	if sp then return nil, sp, self:say()("Your {item} makes {kind}.", { item = self:say().known(sp.harness_word), kind = species.a(sp, self:say()) }) end
end

-- The window's rows for its account: the open tab.
function W:rows(world)
	local env = self.env
	local list = env.beasts():list(self.account)
	local active = self:active_list()
	local open = self:open_slots(world)
	local sel = self:selection()
	local rows, say = {}, self:say()
	local tab = self.tab == "beast" and not sel and "stable" or self.tab
	tabs(say, rows, sel, tab)
	if tab == "journal" then
		for _, row in ipairs(env.milestones and env.milestones:rows(say, self.account) or {}) do rows[#rows + 1] = row end
		for _, row in ipairs(journal.rows(say, env.beasts():kinds(self.account))) do rows[#rows + 1] = row end
		return rows
	end
	if tab == "guide" then
		for _, row in ipairs(guide.rows(self:guide_topics())) do rows[#rows + 1] = row end
		return rows
	end
	if tab == "beast" then return self:beast_rows(world, rows, sel) end
	rows[#rows + 1] = { heading = say("Active {n}/{m}", { n = #active, m = open }) }
	local shown = 0
	for i = 1, slots.MAX do
		local unlock = slots.level_for(i, env.setting)
		local row
		if i <= open then
			local b = active[i]
			if b then
				row = { slot = "active." .. i, text = b.name, count = self:loyalty_of(b), selected = b == sel,
					tooltip = say("{kind}, loyalty {n}, {state}", { kind = species.word(b.species, say),
						n = self:loyalty_of(b), state = env.state(b, self.account, say) }) }
			else
				row = { slot = "active." .. i, text = say("Empty"), empty = true, tooltip = say("Select a beast and Make active") }
			end
		elseif unlock then
			row = { slot = "active." .. i, text = say("Level {n}", { n = unlock }), locked = true,
				tooltip = say("Opens at character level {n}", { n = unlock }) }
		end
		if row then
			shown = shown + 1
			if shown > 1 then row.same_line = true end
			rows[#rows + 1] = row
		end
	end
	for _, b in ipairs(active) do  -- an active beast's rest, counted down (it is not in the stable list)
		if (b.rest or 0) > 0 then
			rows[#rows + 1] = { text = b.name .. " " .. env.state(b, self.account, say), dim = true }
		end
	end
	local carrier, first, makes = self:pack_slot(world)
	if carrier or first then  -- the pack beast is called or sent home here
		rows[#rows + 1] = { heading = say("Pack beast") }
		rows[#rows + 1] = { text = makes or string.format("%s (%s)", carrier.name, env.state(carrier, self.account, say)) }
		rows[#rows + 1] = { button = "pack", text = carrier and carrier.out and say("Dismiss") or say("Call"), same_line = true,
			disabled = env.pack == nil }
	end
	rows[#rows + 1] = { separator = true }
	-- the stable: the beasts not in a slot (it holds W:places() of them besides the active ones)
	local stored = {}
	for _, b in ipairs(list) do
		if not b.active and not species.is_carrier(b.species) then stored[#stored + 1] = b end
	end
	rows[#rows + 1] = { heading = say("Stable {n}/{m}", { n = #stored, m = self:places() }) }
	if #list == 0 then
		rows[#rows + 1] = { text = say("No beasts yet: tame one (beat it down, or feed it its bait)."), dim = true }
	end
	for _, b in ipairs(stored) do
		rows[#rows + 1] = { row = "beast." .. b.name, selected = b == sel,
			text = say("{name} ({kind}, loyalty {n}, {state})", { name = b.name, kind = species.word(b.species, say),
				n = self:loyalty_of(b), state = env.state(b, self.account, say) }) }
	end
	rows[#rows + 1] = { separator = true }
	self:action_rows(rows, sel)
	return rows
end

-- The same window for a screen that lays it out itself (wants_model): the list on the left (`rows`: the active slots,
-- the pack beast, the stable; each `title`, `sub`, `trail`, `badge`, `pic` (its portrait's key), `sel`, and a beast's
-- `key`; `off`: not clickable; `counter`: how full the slots and the stable are) and the selected beast's
-- card on the right (`card`: `name`, `caption`, `pic`, `fps`, `loyalty` 0..1 to the next loyalty, `lines` of {k, v, tip},
-- `talents_head`, `talents` of {key, text, off, tip}, `reset_off`), the `actions` ({key, text, off, tip}), the pack
-- beast's button (`pack`: {text, off}), the `journal` ({sub, sel, lines = {k, v, tip} while it is open}) and the `note`. A click sends the key back, as a row's or a button's does.
function W:model(world)
	local env, say = self.env, self:say()
	local pace = env.setting("loyalty_pace")
	local list = env.beasts():list(self.account)
	local active = self:active_list()
	local open = self:open_slots(world)
	local paged, guided = self.tab == "journal", self.tab == "guide"
	local sel = not (paged or guided) and self:selection() or nil
	local m = { title = say("Beasts"), note = self.note, rows = {}, actions = self:actions(sel) }
	local rows = m.rows
	local function pic(b)
		local sp = species.by_id(b.species)
		return sp and ("beastmaster." .. sp.id) or nil
	end
	local function beast_row(key, b)
		return { key = key, title = b.name, sub = say("{kind}, loyalty {n}", { kind = species.word(b.species, say), n = self:loyalty_of(b) }),
			trail = env.state(b, self.account, say), pic = pic(b), sel = b == sel or nil }
	end
	local locked = false
	for i = 1, slots.MAX do
		local unlock = slots.level_for(i, env.setting)
		if i <= open then
			local b = active[i]
			local row = b and beast_row("active." .. i, b)
				or { title = say("Empty slot"), sub = say("Select a beast and Make active"), off = true }
			row.badge = say("Active")
			rows[#rows + 1] = row
		elseif unlock and not locked then  -- the next slot to open
			locked = true
			rows[#rows + 1] = { title = say("Locked slot"), sub = say("Opens at character level {n}", { n = unlock }), off = true }
		end
	end
	local b, first, makes = self:pack_slot(world)
	if b then
		rows[#rows + 1] = { title = b.name, sub = species.word(b.species, say), badge = say("Pack beast"), trail = env.state(b, self.account, say), pic = pic(b), off = true }
	elseif first then
		rows[#rows + 1] = { title = species.name(first, say), sub = makes, badge = say("Pack beast"), pic = "beastmaster." .. first.id, off = true }
	end
	if b or first then m.pack = { text = b and b.out and say("Dismiss") or say("Call"), off = env.pack == nil } end
	local stored = {}
	for _, b in ipairs(list) do
		if not b.active and not species.is_carrier(b.species) then stored[#stored + 1] = b end
	end
	m.counter = say("Active {n}/{m}, stable {k}/{l}", { n = #active, m = open, k = #stored, l = self:places() })
	for _, b in ipairs(stored) do rows[#rows + 1] = beast_row("beast." .. b.name, b) end
	local had = env.beasts():kinds(self.account)
	m.journal = { sub = journal.short(say, had), sel = paged or nil, lines = paged and self:journal_lines(had) or nil }
	m.guide = { sel = guided or nil, lines = guided and guide.lines(self:guide_topics()) or nil }
	if #list == 0 then m.empty = say("No beasts yet: tame one (beat it down, or feed it its bait).") end
	if sel then
		local f = self:facts(world, sel)
		local lvl = self:loyalty_of(sel)
		local frac = 1
		if lvl < loyalty.MAX then
			local from, to = loyalty.points_for(lvl, pace), loyalty.points_for(lvl + 1, pace)
			frac = to > from and math.max(0, math.min(1, ((sel.points or 0) - from) / (to - from))) or 0
		end
		local card = { name = sel.name, caption = f.kind, pic = pic(sel), fps = PORTRAIT_FPS, loyalty = frac,
			lines = { { k = say("Loyalty"), v = f.loyalty, tip = f.loyalty_tip }, { k = say("Strength"), v = f.strength, tip = f.strength_tip },
				{ k = say("Monsters"), v = f.threat, tip = f.threat_tip }, { k = say("State"), v = f.state } },
			talents_head = f.talents_head, talents = {}, reset_off = f.reset_off }
		if f.ability then card.lines[#card.lines + 1] = { k = say("Ability"), v = f.ability } end
		for _, t in ipairs(f.teams) do card.lines[#card.lines + 1] = { k = say("Team"), v = t.text, tip = t.tip } end
		if f.nature then card.lines[#card.lines + 1] = { k = say("Nature"), v = f.nature } end
		for _, q in ipairs(f.quirks) do card.lines[#card.lines + 1] = { k = say("Quirk"), v = q } end
		if f.origin then card.lines[#card.lines + 1] = { k = say("Origin"), v = f.origin } end
		if f.deeds then card.lines[#card.lines + 1] = { k = say("Deeds"), v = f.deeds, tip = f.deeds_tip } end
		if f.parents then card.lines[#card.lines + 1] = { k = say("Parents"), v = f.parents, tip = f.tree } end
		if f.mood then card.lines[#card.lines + 1] = { k = say("Mood"), v = f.mood } end
		if f.armour then card.lines[#card.lines + 1] = { k = say("Armour"), v = f.armour } end
		card.retrain, card.care = f.retrain, #f.care > 0 and f.care or nil
		for i, t in ipairs(f.talents) do
			-- "Strength 0/5" on the card, the whole line ("...: +4 % damage a point") when pointed at
			card.talents[i] = { key = t.key, text = t.label, off = t.off, tip = t.text }
		end
		m.card = card
	end
	return m
end

function W:def(world)
	local def = { title = self:say()("Beasts"), width = 30, place = "centre", rows = self:rows(world) }
	if self.screen.wants_model then def.model = self:model(world) end
	return def
end

-- The rows as one text: the window is drawn again only when this changed (`counts_down`: apart from the countdowns).
local function signature(rows, counts_down)
	local parts = {}
	for _, r in ipairs(rows) do
		local keys = {}
		for k in pairs(r) do keys[#keys + 1] = k end
		table.sort(keys)
		for _, k in ipairs(keys) do
			local v = r[k]
			if counts_down and type(v) == "string" then v = masked(v) end
			parts[#parts + 1] = k .. "=" .. tostring(v)
		end
		parts[#parts + 1] = "|"
	end
	return table.concat(parts, ";")
end

-- The model as one text, for the same (a screen that lays the window out itself shows more than the open tab's rows).
local function model_signature(v, counts_down, parts)
	parts = parts or {}
	if type(v) == "table" then
		local keys = {}
		for k in pairs(v) do keys[#keys + 1] = k end
		table.sort(keys, function(a, b) return tostring(a) < tostring(b) end)
		for _, k in ipairs(keys) do
			parts[#parts + 1] = tostring(k) .. "{"
			model_signature(v[k], counts_down, parts)
			parts[#parts + 1] = "}"
		end
	else
		parts[#parts + 1] = (counts_down and type(v) == "string") and masked(v) or tostring(v)
	end
	return parts
end

local function def_signature(def, counts_down)
	local sig = signature(def.rows, counts_down)
	if def.model then sig = sig .. "#" .. table.concat(model_signature(def.model, counts_down)) end
	return sig
end

-- Opens the window for `player` (the screen's player), on beast `name`'s tab when given; not while it is open (one E
-- press can reach both the stable's prompt and the E key). Each opening answers only its own events: a window from
-- before (a world loaded again under it) that closes late leaves the one opened since alone. True when it opened.
function W:show(world, player, name)
	if self.open then return false end
	local account = world:account(player)
	if not account then return false end
	self:reset()
	self.account, self.player = account, player
	local b = name and self.env.beasts():find(account, name)
	if b then self:select(b) end
	local def = self:def(world)
	self.opening = self.opening + 1
	local opening = self.opening
	if not self.screen.open(world, def, function(w, ev)
		if opening == self.opening then self:on_event(w, ev) end
	end) then
		self:reset()
		return false
	end
	self.open = true
	self.drawn = def_signature(def, self.screen.counts_down)
	self.drawn_full = def_signature(def)
	self.drawn_at = self.env.now(world)
	return true
end

-- Draws the window again when what it shows changed (`force`: always); on a screen that counts the countdowns down,
-- when only they moved, every COUNTDOWN_RESEND_S.
function W:refresh(world, force)
	if not self.open then return end
	local def = self:def(world)
	local counts = self.screen.counts_down
	local sig = def_signature(def, counts)
	local full = def_signature(def)
	local now = self.env.now(world)
	if not force and sig == self.drawn then
		if not counts or full == self.drawn_full then return end
		local at = self.drawn_at or now
		if now >= at and now - at < COUNTDOWN_RESEND_S then return end
	end
	if self.screen.update(world, def) then
		self.drawn, self.drawn_full, self.drawn_at = sig, full, now
	else
		self.open = false  -- the player closed it meanwhile
	end
end

-- ---- clicks ----
-- Selects `b` and opens its tab (nil: none, the Stable tab).
function W:select(b)
	self.selected = b and b.name or nil
	self.tab = b and "beast" or "stable"
	self.confirm = nil
	self.pairing = nil
	self.note = nil
end

function W:release(world, b)
	local now = self.env.now(world)
	local c = self.confirm
	if c and not c.retrain and not c.part and c.name == b.name and now - c.at <= CONFIRM_S then
		self.selected, self.confirm, self.tab = nil, nil, "stable"
		self.note = self.env.release(world, self.account, b, self.player)
		return
	end
	self.confirm = { name = b.name, at = now }
	self.note = self:say()("Click Release again within {n} s to let {name} go for good.", { n = CONFIRM_S, name = b.name })
end

-- A new nature for `b` (two clicks: it costs a loyalty).
function W:retrain(world, b)
	local now = self.env.now(world)
	local c = self.confirm
	if c and c.retrain and c.name == b.name and now - c.at <= CONFIRM_S then
		self.confirm = nil
		self.note = self.env.retrain(self:say(), world, self.account, b)
		return
	end
	local why = self.env.retrain_refused(self:say(), b)
	self.confirm = not why and { name = b.name, at = now, retrain = true } or nil
	self.note = why or self:say()("Click Retrain again within {n} s: {name} gets a new nature and goes back to loyalty {m}.",
		{ n = CONFIRM_S, name = b.name, m = self:loyalty_of(b) - 1 })
end

-- Ends the pair of `b` (two clicks: its treats are gone).
function W:part(world, b)
	local now = self.env.now(world)
	local c = self.confirm
	if c and c.part and c.name == b.name and now - c.at <= CONFIRM_S then
		self.confirm = nil
		self.note = self.env.part(world, self.account, b)
		return
	end
	self.confirm = { name = b.name, at = now, part = true }
	self.note = self:say()("Click End pair again within {n} s: the pair ends, its treats are gone.", { n = CONFIRM_S })
end

-- The buttons of W:pair_buttons.
function W:pair_click(world, sel, key)
	self.confirm = nil
	self.note = nil
	if key == "pair" then
		self.pairing = sel.name
		self.note = self:say()("Pick a partner for {name}: point at one to see what their young one can be.", { name = sel.name })
	elseif key == "pair.cancel" then
		self.pairing = nil
	else
		local other = self.env.beasts():find(self.account, key:sub(#"pair.with." + 1))
		self.pairing = nil
		if other then self.note = self.env.pair(world, self.player, self.account, sel, other) end
	end
end

function W:on_event(world, ev)
	if ev.kind == "closed" then
		self.open = false
		return
	end
	if ev.kind == "rename" and self.open then  -- a screen with a name box (kiln_screen.lua)
		local b = self:selection()
		if b and self.env.rename then
			self.confirm = nil
			self.note = self.env.rename(world, self.account, b, ev.text)
			self.selected = b.name
			self:refresh(world, true)
		end
		return
	end
	if ev.kind ~= "click" or not self.open then return end
	local key = ev.key or ""
	local slot = key:match("^active%.(%d+)$")
	local name = key:match("^beast%.(.+)$")
	local talent = talents.find(key:match("^talent%.(.+)$"))
	local sel = self:selection()
	if key == "tab.stable" then
		self.tab, self.confirm = "stable", nil
	elseif key == "tab.journal" then
		self.tab, self.confirm = "journal", nil
	elseif key == "tab.guide" then
		self.tab, self.confirm = "guide", nil
	elseif key == "tab.beast" then
		if sel then self.tab, self.confirm = "beast", nil end
	elseif slot then
		local b = self:active_list()[tonumber(slot)]
		if b then self:select(b) end
	elseif name then
		local b = self.env.beasts():find(self.account, name)
		if b then self:select(b) end
	elseif key == "pack" and self.env.pack then
		self.confirm = nil
		local text, later = self.env.pack(world, self.player, self.account)
		self.note = not later and text or nil
	elseif sel and key == "make_active" then
		self.confirm = nil
		self.note = self.env.make_active(world, self.account, self.player, sel)
	elseif sel and key == "store" then
		self.confirm = nil
		self.note = self.env.store(world, self.account, sel)
	elseif sel and key == "release" then
		self:release(world, sel)
	elseif sel and key == "retrain" and self.env.retrain then
		self:retrain(world, sel)
	elseif sel and self.env.care and (key == "treat" or key == "repair" or key:match("^armour%.%d$")) then
		self.confirm = nil
		self.note = self.env.care(world, self.account, self.player, sel, key)
	elseif sel and key == "job" and self.env.next_job then
		self.confirm = nil
		self.note = self.env.next_job(self:say(), sel)
	elseif sel and key == "own_mode" and self.env.next_mode then
		self.confirm = nil
		self.note = self.env.next_mode(world, self.account, sel)
	elseif sel and key == "title" and self.env.title then
		self.confirm = nil
		self.note = self.env.title(sel, self:say())
	elseif sel and key == "share" and self.env.share then
		self.confirm = nil
		self.note = self.env.share(world, self.account, sel, not sel.shared)
	elseif sel and key == "live" and self.env.live_back then
		self.confirm = nil
		self.note = self.env.live_back(self:say(), sel)
	elseif sel and self.env.pair and (key == "pair" or key:match("^pair%.")) then
		self:pair_click(world, sel, key)
	elseif sel and key == "part" and self.env.part and self.env.den_of(sel) and not sel.young then
		self:part(world, sel)
	elseif sel and key == "train" and self.env.train then
		self.confirm = nil
		self.note = self.env.train(world, self.account, self.player, sel)
	elseif sel and key == "untrain" and self.env.untrain then
		self.confirm = nil
		self.note = self.env.untrain(world, self.account, sel)
	elseif sel and talent then
		self.confirm = nil
		self.note = self.env.spend(self:say(), world, self.account, sel, talent)
	elseif sel and key == "reset_talents" then
		self.confirm = nil
		self.note = self.env.reset_talents(world, self.account, sel)
	end
	self:refresh(world, true)
end

return M
