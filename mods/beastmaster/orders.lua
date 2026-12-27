-- The Orders page: what the beast wheel offers, as a window's list, so that it works with a controller, the arrow keys
-- or the mouse (the loader's wheel follows the mouse only). Its entries are the wheel's own (main.lua's wheel_tree):
-- nothing is listed here. The ring of the orders and the ring of what is done to a wild creature are shown in the list,
-- the other rings (modes, beasts to call or dismiss) open from a row of their own. The most useful entry comes first,
-- where the focus starts.
-- What the player looked at when it opened (aim.lua's remember) counts for every choice: the camera stands still while
-- the page is open, but the creature may walk on. A choice that acts in the world closes the page first; one that only
-- tells or changes something (Inspect, the modes) leaves it open with the answer in it.
--   M.new(env, screen) -> a page (show, on_event, refresh, reset, open: as a Beasts window, so remote.lua can hold either), where
--   env has: tree(world, player, whole) -> entries, what each path does (wheel_tree); run(world, player, account, entry) ->
--   text; tell(world, player, text); ready() (the world's data is here); setting(key); creatures(world, player, range)
--   -> ids; own(id) -> {account, beast} of a beast that is out, or nil; riding(player) -> bool
--   screen: open(world, def, on_event) -> bool, update(world, def) -> bool, close(world); wants_model as beasts_window's
--   M.host_screen(): the page drawn in this game
local words = require("words")
local aim = require("aim")
local species = require("species")
local tame = require("tame")
local fightable = require("pack").fightable
local game_screen = require("game_screen")
local text_mod = require("text")

local M = {}
M.ID = "orders"
M.CLOSE_KEY = "orders_key"
local SAME_PRESS_S = 0.3
local LOOK_M = 40  -- m: what counts as looked at (as far as Attack and the orders reach)

-- An action's place in the list, and whether its ring is shown in the list itself.
local SECTIONS = {
	{ "attack" }, { "come_back" }, { "ride" }, { "order", "go", "whistle", flat = true }, { "trial" }, { "call" }, { "dismiss" }, { "live" },
	{ "tame", "feed", "inspect", "track", flat = true }, { "mode", "beast_mode" }, { "stable_hint" },
}
local SECTION, FLAT = {}, {}
for i, s in ipairs(SECTIONS) do
	for _, action in ipairs(s) do SECTION[action], FLAT[action] = i, s.flat end
end
-- The choices that only tell or change something: the page stays.
local STAYS = { inspect = true, mode = true, beast_mode = true, stable_hint = true }

local W = {}
W.__index = W

function M.new(env, screen)
	-- opening: counts the pages opened (a late event of an earlier one is not the open one's)
	return setmetatable({ env = env, screen = screen or M.host_screen(), opening = 0, open = false }, W)
end

-- This game's screen: in the game's look where the loader draws it, else the plain window.
function M.host_screen()
	local game = game_screen.new()
	local s = { wants_model = game ~= nil }
	local look = false
	local function shape(def)
		if look then return game.full(def.model) end
		return text_mod.window({ title = def.title, width = def.width, place = def.place, rows = def.rows, world = "server",
			close_key = emf.setting(M.CLOSE_KEY) or "" })
	end
	function s.open(world, def, on_event)
		look = game ~= nil and game.shown()
		return emf.window(M.ID, shape(def), on_event)
	end
	function s.update(world, def) return emf.window_update(M.ID, shape(def)) end
	function s.close() emf.window_close(M.ID) end
	return s
end

function W:say() return words.of(self.player, self.account) end

-- What the player looked at: {text, own = a beast of theirs, wild = one that can be tamed, legend, weak = beaten down
-- far enough}.
function W:seen(world)
	local env, say = self.env, self:say()
	local id = aim.pick(world, self.player, LOOK_M, function(e) return env.own(e) ~= nil or fightable(world, e) end)
	if not id then return { text = say("You look at no creature.") } end
	local own = env.own(id)
	if own then
		if own.account ~= self.account then 
			return { text = say("You look at another player's {kind}.", { kind = species.word(own.beast.species, say) }) }
		end
		return { text = say("You look at {name}.", { name = own.beast.name }), own = true }
	end
	local cur, max = emf.health(world, id)
	local pct = cur and max and max > 0 and math.max(1, math.floor(cur * 100 / max + 0.5)) or nil
	local sp = tame.species_of(world, id)
	local what = not sp and say("a creature") or sp.legend and species.name(sp, say) or species.a(sp, say)
	local text = pct and say("You look at {name} ({n} % health).", { name = what, n = pct }) or say("You look at {name}.", { name = what })
	if not sp then return { text = text } end
	return { text = text, wild = true, legend = sp.legend,
		weak = pct ~= nil and pct <= env.setting("tame_health_pct") }
end

-- The page's list from the wheel's entries: {label, path (what it does), ring (its name)} or {label, folded = {such}},
-- in the order of SECTIONS.
function W:read(world)
	local tree, does = self.env.tree(world, self.player, true)
	local list = {}
	local function add(item, action, at) list[#list + 1] = { item = item, section = SECTION[action] or #SECTIONS, at = at } end
	for i, e in ipairs(tree) do
		if type(e) == "table" then
			local action = does[i .. ",1"].entry.action
			local ring = {}
			for j, label in ipairs(e) do ring[j] = { label = label, path = i .. "," .. j, ring = e.label } end
			if FLAT[action] then
				for j, item in ipairs(ring) do add(item, action, i + j / 100) end
			else
				add({ label = e.label, folded = ring }, action, i)
			end
		else
			add({ label = e, path = tostring(i) }, does[tostring(i)].entry.action, i)
		end
	end
	table.sort(list, function(a, b)
		if a.section ~= b.section then return a.section < b.section end
		return a.at < b.at
	end)
	self.does, self.list = does, {}
	for i, x in ipairs(list) do self.list[i] = x.item end
	self.drawing = (self.drawing or 0) + 1  -- a click on a row drawn before says so by its number
end

-- Puts the entry the player most likely wants first.
function W:best_first(seen)
	local function find(action, key)
		for i, item in ipairs(self.list) do
			local entry = self.does[item.path or item.folded[1].path].entry
			if entry.action == action and (not key or entry.key == key) then return i end
		end
	end
	local out = find("order") ~= nil
	local at = find("trial", "stop") and find("attack")  -- in a trial
		or self.env.riding(self.player) and find("ride") or find("come_back")
		or seen.own and (find("ride") or find("order", "stay"))
		or seen.legend and find("feed") or seen.weak and find("tame")
		or out and find("attack") or seen.wild and find("feed") or find("call") or find("tame")
	if at then table.insert(self.list, 1, table.remove(self.list, at)) end
end

-- The rows shown: {key, label, sub}; `group`: the folded entry that is open.
function W:shown()
	local out, say = {}, self:say()
	local n = self.drawing
	local group = self.group and self.list[self.group]
	if group then
		for _, item in ipairs(group.folded) do out[#out + 1] = { key = "o." .. n .. "." .. item.path, label = item.label } end
		out[#out + 1] = { key = "back." .. n, label = say("Back") }
		return out, group.label
	end
	for i, item in ipairs(self.list) do
		out[i] = item.folded and { key = "g." .. n .. "." .. i, label = item.label .. "...", sub = say("{n} choices", { n = #item.folded }) }
			or { key = "o." .. n .. "." .. item.path, label = item.label, sub = item.ring }
	end
	return out
end

function W:def()
	local shown, group = self:shown()
	local text = self.note or self.looked
	local rows, listed = { { text = text } }, {}
	local ring
	for i, r in ipairs(shown) do
		if group == nil and i > 1 and r.sub ~= ring and self.list[i].ring then rows[#rows + 1] = { heading = self.list[i].ring } end
		ring = i > 1 and r.sub or nil
		rows[#rows + 1] = { row = r.key, text = r.label, selected = i == 1 or nil }
		listed[i] = { key = r.key, title = r.label, sub = r.sub, sel = i == 1 or nil }
	end
	local title = group and self:say()("Orders: {name}", { name = group }) or self:say()("Orders")
	return { title = title, width = 24, place = "centre", rows = rows, page = M.ID,
		model = self.screen.wants_model and { title = title, page = M.ID, rows = listed, actions = {}, note = text } or nil }
end

-- Opens the page for `player` (the screen's player). True when it opened.
function W:show(world, player)
	if not self.env.ready() or not player or player == 0 then return false end
	local account = world:account(player)
	if not account then return false end
	self.player, self.account = player, account
	self.group, self.note = nil, nil
	self.look = aim.remember(world, player, LOOK_M, self.env.creatures(world, player, LOOK_M))
	aim.with(self.look, function()
		local seen = self:seen(world)
		self.looked, self.saw = seen.text, seen
		self:read(world)
		self:best_first(seen)
	end)
	self.opening = self.opening + 1
	local opening = self.opening
	self.open = self.screen.open(world, self:def(), function(w, ev)
		if opening == self.opening then self:on_event(w, ev) end
	end) == true
	return self.open
end

-- A new world (or a reload): its entries and what was looked at mean nothing now.
function W:reset()
	if self.open then self.screen.close() end
	self.open = false
	self.opening = self.opening + 1
	self.look, self.does, self.list, self.group, self.note = nil, nil, nil, nil, nil
end

-- The page's key: it opens the page, or closes the one that is open. The game's window closes on its key too (close_key),
-- before or after this: the press that closed it does not open it again.
function W:press(world, player)
	local now = world:tick() / 60
	if self.open then
		self.open = false
		self.opening = self.opening + 1  -- its "closed" comes late
		self.screen.close(world)
		return false
	end
	if self.closed_at and now >= self.closed_at and now - self.closed_at < SAME_PRESS_S then return false end
	return self:show(world, player)
end

-- The page stays as it opened, as a wheel does.
function W:refresh() end

function W:redraw(world)
	if not self.screen.update(world, self:def()) then self.open = false end
end

function W:choose(world, entry)
	local env = self.env
	local function run() return env.run(world, self.player, self.account, entry) end
	if STAYS[entry.action] then
		self.group = nil
		aim.with(self.look, function()
			self.note = run()
			self:read(world)  -- the mode in use says so
			self:best_first(self.saw)  -- in the order it opened with
		end)
		self:redraw(world)
		return
	end
	self.open = false
	self.opening = self.opening + 1  -- its "closed" comes late
	self.screen.close(world)
	local text = aim.with(self.look, run)
	if text then env.tell(world, self.player, text) end
end

function W:on_event(world, ev)
	if not self.open then return end
	if ev.kind == "closed" then
		self.open = false
		self.closed_at = world:tick() / 60
		return
	end
	if ev.kind ~= "click" or not self.env.ready() or world:account(self.player) ~= self.account then return end
	local kind, n, rest = tostring(ev.key):match("^(%a+)%.(%d+)%.?([%d,]*)$")
	if tonumber(n) ~= self.drawing then return end
	if kind == "o" then
		local d = self.does[rest]
		if d then self:choose(world, d.entry) end
	elseif kind == "g" or kind == "back" then
		local item = kind == "g" and self.list[tonumber(rest)]
		self.group = item and item.folded and tonumber(rest) or nil
		self.note = nil
		self:redraw(world)
	end
end

return M
