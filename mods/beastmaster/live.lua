-- Live here (1.35.0): a beast at home can have a place of its own in the base: by the fire, at the gate, in the yard.
-- Its owner stands there and says so (/beastmaster live, the wheel); it lives round that spot instead of the Large
-- Stable (home.lua shows it there the same way: its strolls and rests, the Pet prompt, home_guards), also without one.
--   A place is on the ground, within BASE_M (stable.lua's) of a flame altar, SIDE_M or more from another beast's, and not
-- where only a narrow way leads through (a door: env.narrow, sidestep.lua's; its answer can take a moment, then the
-- player hears a message).
--   It is let go, with a message, when no flame altar is within BASE_M any more: only while a player is within SEE_M of
-- where the last one stood, for GONE_S (far from everybody the world is not loaded, and says nothing). Its beast lives
-- in the stable again.
-- Kept on the beast (roster.lua's lh lines): beast.place = {x, y, z, yaw (where its owner looked), ax, az (the flame
-- altar)}. The same table is the home that home.lua shows it at: q, own (the beast) and entity (the mark it guards, as
-- pack.lua's posts have; there only while it is shown), account.
-- M.new(env) where env has: setting(key), now(world), beasts() (the roster), altars() (stable.lua's), present(),
-- tell(world, player, text), missed(account, text), save() (also for a new mark: left.lua), narrow(world, player), on_ground(world, player),
-- away(b) (where it is instead for now: "the Breeding Den", in English, or nil).
local aim = require("aim")
local species = require("species")
local pack_mod = require("pack")
local stable_mod = require("stable")
local health_mod = require("health")
local words_mod = require("words")

local M = {}
local L = {}
L.__index = L

M.SIDE_M = 1.2
M.SEE_M = 30
M.GONE_S = 90
local ASK_S = 5   -- s: no answer about a narrow way by then: it is none
local ON_WHEEL = 12
local NAMED = 4  -- beasts named in the message about a base that is gone

function M.new(env)
	local l = setmetatable({ env = env }, L)
	l:reset()
	return l
end

-- A new world (or a reload): entity ids from before mean nothing now.
function L:reset()
	self.marks = {}    -- place -> its mark's entity
	self.missing = {}  -- place -> since when its flame altar is gone
	self.asked = {}    -- account -> {player, beast, at}: waits for the answer about a narrow way
	self.next_t = 0
end

-- The flame altar nearest to (x, z) within BASE_M, or nil.
function L:altar(x, z)
	local best, best_d
	for _, a in ipairs(self.env.altars()) do
		local d = (a.x - x) ^ 2 + (a.z - z) ^ 2
		if d <= stable_mod.BASE_M ^ 2 and (not best_d or d < best_d) then best, best_d = a, d end
	end
	return best
end

-- The home of beast `b` at its own place, or nil. Its field ready: a search of the world found its base (a flame altar),
-- so the world there is loaded: the beast is shown from then on, as at a Large Stable.
function L:home(b)
	local p = b.place
	if p and p.own ~= b then
		local half = math.rad(p.yaw) / 2
		p.own, p.q = b, { x = 0, y = math.sin(half), z = 0, w = math.cos(half) }
	end
	if p and not p.ready then p.ready = self:altar(p.x, p.z) ~= nil end
	return p
end

-- Every beast's place that is ready, all players' together.
function L:homes()
	local out, roster = {}, self.env.beasts()
	for _, account in ipairs(roster:accounts()) do
		for _, b in ipairs(roster:list(account)) do
			local h = self:home(b)
			if h and h.ready then
				h.account = account
				out[#out + 1] = h
			end
		end
	end
	return out
end

local function on_spot(world, id, p)
	local x, y, z = world:position(id)
	return x and math.abs(x - p.x) < 0.5 and math.abs(y - p.y) < 0.5 and math.abs(z - p.z) < 0.5
end

-- The mark at place `p`: what its beast guards; spawned when it is not there. nil when the game refused it.
function L:mark(world, p)
	local id = self.marks[p]
	if not (id and on_spot(world, id, p)) then
		id = emf.spawn(world, pack_mod.POST_MARK, p.x, p.y, p.z)
		if id == 0 then id = nil end
		if id then self.env.save() end  -- (written at the end of the step)
	end
	self.marks[p], p.entity = id, id
	return id
end

-- The marks of the places whose beast is not shown (`shown`: place -> true) leave the world.
function L:tidy(world, shown)
	for p, id in pairs(self.marks) do
		if not shown[p] then
			if on_spot(world, id, p) then health_mod.destroy(world, id) end
			self.marks[p], p.entity = nil, nil
		end
	end
end

-- Why `b` cannot live at (x, y, z), or nil.
function L:refused(say, world, player, b, x, y, z)
	if not self.env.setting("home_beasts") then return say("Beasts at home are not shown in this world (the setting is off).") end
	if species.is_carrier(b.species) then return say("{name} carries your things: a pack beast has no place at home.", { name = b.name }) end
	if not x then return say("Your place is not known yet.") end
	if not self.env.on_ground(world, player) then return say("Stand on the ground where it shall live.") end
	if not self:altar(x, z) then return say("Stand in your base (within {n} m of its flame altar).", { n = stable_mod.BASE_M }) end
	for _, h in ipairs(self:homes()) do
		if h.own ~= b and (h.x - x) ^ 2 + (h.y - y) ^ 2 + (h.z - z) ^ 2 < M.SIDE_M ^ 2 then
			return say("{name} lives here: go a step aside.", { name = h.own.name })
		end
	end
end

-- `b` lives where `player` stands: the text to show, or nil (the answer comes as a message).
function L:give(world, player, account, b)
	local text = self:try(world, player, account, b)
	if text then self.asked[account] = nil end
	return text
end

function L:try(world, player, account, b)
	local say = words_mod.of(player, account)
	local x, y, z = world:position(player)
	local why = self:refused(say, world, player, b, x, y, z)
	if why then return why end
	local now, asked = self.env.now(world), self.asked[account]
	local narrow = self.env.narrow(world, player)
	if narrow == nil then
		if not (asked and asked.beast == b) then asked = { player = player, beast = b, at = now } end
		if now >= asked.at and now - asked.at < ASK_S then
			self.asked[account] = asked
			return nil
		end
	end
	if narrow then return say("It would block the way here: choose a place with room to walk past.") end
	local ray, a = aim.ray(world, player), self:altar(x, z)
	b.place = { x = x, y = y, z = z, yaw = ray and math.deg(math.atan(ray.dx, ray.dz)) or 0, ax = a.x, az = a.z }
	self.env.save()
	if b.out then return say("{name} lives here now: it comes when you dismiss it.", { name = b.name }) end
	local away = self.env.away(b)
	return away and say("{name} lives here now: it comes when it leaves {place}.", { name = b.name, place = say.known(away) })
		or say("{name} lives here now.", { name = b.name })
end

-- Whoever waits for an answer about a place for `b` gets none.
function L:forget(b)
	for account, a in pairs(self.asked) do
		if a.beast == b then self.asked[account] = nil end
	end
end

-- `b` lives in the stable again: the text to show.
function L:back(say, b)
	if not b.place then return say("{name} has no place of its own.", { name = b.name }) end
	self:forget(b)
	b.place = nil
	self.env.save()
	return say("{name} lives in the stable again.", { name = b.name })
end

-- "live" with `words` after it: a beast's name or number, "stable" after it to send it back; nothing: who lives where.
function L:order(world, player, account, words)
	local say = words_mod.of(player, account)
	if not account then return say("Your account is not known yet.") end
	if words == "" then return self:text(world, player, account) end
	local roster = self.env.beasts()
	local b = roster:find(account, words)
	if b then return self:give(world, player, account, b) end
	local name = words:match("^(.+) [Ss][Tt][Aa][Bb][Ll][Ee]$")  -- a name may end in "stable"
	b = name and roster:find(account, name)
	return b and self:back(say, b) or say("No such beast (/beastmaster list shows yours).")
end

function L:text(world, player, account)
	local lines, say = {}, words_mod.of(player, account)
	local x, y, z = world:position(player or 0)
	for _, b in ipairs(self.env.beasts():list(account)) do
		local p = b.place
		if p then
			local at = { name = b.name, spot = string.format("%d, %d, %d", math.floor(p.x + 0.5), math.floor(p.y + 0.5), math.floor(p.z + 0.5)),
				n = x and math.floor(math.sqrt((p.x - x) ^ 2 + (p.y - y) ^ 2 + (p.z - z) ^ 2) + 0.5) }
			lines[#lines + 1] = x and say("{name} has its place at {spot} ({n} m from you)", at) or say("{name} has its place at {spot}", at)
		end
	end
	if #lines == 0 then
		return say("None of your beasts has a place of its own: stand where one shall live and type /beastmaster live and its name.")
	end
	return table.concat(lines, "\n")
end

-- The beasts for the wheel's Live here while `player` stands in a base: those at home that do not live right there, the ones
-- without a place of their own first.
function L:choices(world, player, account)
	local out = {}
	local x, y, z = world:position(player or 0)
	if not (x and account and self.env.setting("home_beasts") and self:altar(x, z)) then return out end
	local settled = {}
	for _, b in ipairs(self.env.beasts():list(account)) do
		local p = b.place
		if not b.out and not species.is_carrier(b.species) and not self.env.away(b)
			and not (p and (p.x - x) ^ 2 + (p.y - y) ^ 2 + (p.z - z) ^ 2 < M.SIDE_M ^ 2) then
			local list = p and settled or out
			list[#list + 1] = b
		end
	end
	table.move(settled, 1, #settled, #out + 1, out)
	for i = #out, ON_WHEEL + 1, -1 do out[i] = nil end
	return out
end

-- The button on the card of one that has a place (beasts_window.lua), or nil.
function M.button(say, b)
	return b.place and { key = "live", line = 11, text = say("Back to the stable"),
		tip = say("It has a place of its own in your base. Click: it lives in the stable again") } or nil
end

-- Whether a player is within SEE_M of (x, z).
local function seen(world, present, x, z)
	for _, player in pairs(present) do
		local px, _, pz = world:position(player)
		if px and (px - x) ^ 2 + (pz - z) ^ 2 <= M.SEE_M ^ 2 then return true end
	end
	return false
end

-- The places of `account`'s beasts `list` are let go: nothing of the base is there any more.
function L:let_go(world, account, list, present)
	local names = {}
	for i, b in ipairs(list) do
		self:forget(b)
		b.place = nil
		if i <= NAMED then names[i] = b.name end
	end
	local say = words_mod.of(present[account], account)
	if #list > NAMED then names[#names + 1] = say("{n} more", { n = #list - NAMED }) end
	local text = say.n(#list, "The base {names} lived in is gone: it lives in the stable again.",
		"The base {names} lived in is gone: they live in the stable again.", { names = say.list(names) })
	if present[account] then self.env.tell(world, present[account], text) else self.env.missed(account, text) end
	self.env.save()
end

function L:step(world, now)
	for account, a in pairs(self.asked) do
		local mine = false  -- (it may have been given away or let go since)
		for _, b in ipairs(self.env.beasts():list(account)) do mine = mine or b == a.beast end
		local text = mine and (self.env.present() or {})[account] == a.player and self:give(world, a.player, account, a.beast)
		if text then self.env.tell(world, a.player, text) elseif text == false then self.asked[account] = nil end
	end
	if now < self.next_t then return end
	self.next_t = now + 1
	local present, roster, missing = self.env.present() or {}, self.env.beasts(), {}
	for _, account in ipairs(roster:accounts()) do
		local gone = {}
		for _, b in ipairs(roster:list(account)) do
			local p = b.place
			local a = p and self:altar(p.x, p.z)
			if a then
				if math.abs(a.x - p.ax) > 0.01 or math.abs(a.z - p.az) > 0.01 then  -- (kept in centimetres)
					p.ax, p.az = a.x, a.z
					self.env.save()
				end
			elseif p and seen(world, present, p.ax, p.az) then
				missing[p] = self.missing[p] or now
				if now - missing[p] >= M.GONE_S then gone[#gone + 1] = b end
			end
		end
		if #gone > 0 then self:let_go(world, account, gone, present) end
	end
	self.missing = missing
end

return M
