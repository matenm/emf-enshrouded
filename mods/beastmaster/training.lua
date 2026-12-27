-- Training: beasts their owners sent to a Training Grounds (the beasts pack's; stable.lua S:grounds()) train there and
-- earn loyalty points by the game's clock (game_clock.lua): the setting training_points a game day (24 game hours),
-- counted once a second for the beasts of the players in the world, wherever they are (exploring counts; the beasts of
-- players who are not in the world do not train), whole points through env.gain (the loyalty note, talents and size
-- follow). A beast at loyalty 10 earns nothing more.
--   A beast trains at one Training Grounds (its key: known.lua), which holds training_room beasts, all players together:
--   sending one more is refused. A beast is sent only to a Training Grounds within SEND_M of its owner. When one is taken
--   down its beasts go back to the stable, with a note to their owners in the world. A beast whose Training Grounds is
--   not known (nothing found yet) earns nothing.
--   A beast stops training when it is called (main.lua's leave_home), brought back (back), or released (it leaves the
--   roster).
-- Kept with the world: the roster's g lines (roster.lua: the beast, its fraction of a point, its Training Grounds) and
-- the known Training Grounds' q lines.
-- M.new(env) where env has: now(world), setting(key), beasts() (the roster), grounds() (stable.lua S:grounds(): the
-- Training Grounds found now, {x, y, z, q}), present() (account -> player entity, nil before the first check),
-- gain(world, account, beast) (a loyalty point), tell(world, player, text), missed(account, text) (for an owner who is
-- not in the world), save(), log(text).
local loyalty = require("loyalty")
local words = require("words")
local nature = require("nature")
local known_mod = require("known")
local clock_mod = require("game_clock")

local M = {}
local T = {}
T.__index = T

M.SEND_M = 50      -- m: a beast is sent only to a Training Grounds this near its owner
local SAVE_S = 60  -- s: the fractions earned are saved at most this often (a point saves at once)
M.key = known_mod.key

function M.new(env)
	local t = setmetatable({ env = env, clock = clock_mod.new(),
		known = known_mod.new("q", { found = env.grounds, present = env.present, sure = env.sure }) }, T)
	t:reset()
	return t
end

-- A new world (or a reload): the known Training Grounds come from the world's data (load).
function T:reset()
	self.known:reset()
	self.clock:reset()
	self.next_check = 0
	self.dirty_at = nil  -- a fraction changed since the last save, first at this time
end

function T:load(text)
	self:reset()
	self.known:load(text)
end

function T:serialize() return self.known:serialize() end
-- The known Training Grounds, {x, y, z, q, key}, sorted by key.
function T:grounds() return self.known:list() end
function T:key_of(g) return self.known:key_of(g) end
-- "x, y, z" of the Training Grounds `key`, rounded, for the replies.
function T:where(key) return known_mod.where(key) end

-- How many beasts (all players) train at the Training Grounds `key`.
function T:count(key)
	local n = 0
	local roster = self.env.beasts()
	for _, account in ipairs(roster:accounts()) do
		for _, b in ipairs(roster:list(account)) do
			if b.training == key then n = n + 1 end
		end
	end
	return n
end

function T:room()
	local r = tonumber(self.env.setting("training_room")) or 2
	return math.max(1, math.min(4, math.floor(r)))
end

-- The known Training Grounds within `within` metres of (x, y, z) nearest it with room, or nil; and the nearest of them
-- with room or not (nil when none is that near).
function T:nearest(x, y, z, within)
	return self.known:nearest(x, y, z, within, function(k) return self:count(k) < self:room() end)
end

-- Sends beast `b` to the Training Grounds `key`: true, or false and why.
function T:send(b, key)
	if b.out then return false, "out" end
	if not self.known:at(key) then return false, "unknown" end
	if b.training == key then return true end
	if self:count(key) >= self:room() then return false, "full" end
	b.training, b.trained = key, 0
	self.env.save()
	return true
end

-- Beast `b` stops training (brought back, called, sent away): true when it was training.
function T:back(b)
	if not b.training then return false end
	b.training, b.trained = nil, nil
	self.env.save()
	return true
end

-- The Training Grounds `key` was taken down: its beasts go back to the stable.
function T:gone(world, key, present)
	local roster = self.env.beasts()
	for _, account in ipairs(roster:accounts()) do
		for _, b in ipairs(roster:list(account)) do
			if b.training == key then
				b.training, b.trained = nil, nil
				local owner = present[account]
				local text = words.of(owner, account)("{name}'s Training Grounds is gone: it went back to the stable.",
					{ name = b.name })
				if owner and self.env.tell then
					self.env.tell(world, owner, text)
				elseif not owner and self.env.missed then
					self.env.missed(account, text)
				end
			end
		end
	end
	self.env.log("training: the Training Grounds at " .. key .. " is gone; its beasts went back to the stable")
end

-- The points of the game hours `hours` for the beasts in training of the players in the world.
function T:count_points(world, hours, now)
	if hours <= 0 then return end
	local per_day = tonumber(self.env.setting("training_points")) or 3
	if per_day <= 0 then return end
	local pace = self.env.setting("loyalty_pace")
	local roster = self.env.beasts()
	for account in pairs(self.env.present() or {}) do
		for _, b in ipairs(roster:list(account)) do
			if b.training and self.known:at(b.training) then
				if loyalty.level(b.points, pace) >= loyalty.MAX then
					b.trained = 0
				else
					b.trained = (b.trained or 0) + hours * per_day / 24 * nature.training(b)
					self.dirty_at = self.dirty_at or now
					while b.trained >= 1 and loyalty.level(b.points, pace) < loyalty.MAX do
						b.trained = b.trained - 1
						self.env.gain(world, account, b)  -- saves
						self.dirty_at = nil
					end
				end
			end
		end
	end
end

-- Every step of the server world; once a second: the clock, the Training Grounds, the points.
function T:step(world)
	local now = self.env.now(world)
	if now < self.next_check then return end
	self.next_check = now + 1
	local hours = self.clock:hours(world)
	if self.known:refresh(world, now, function(key) self:gone(world, key, self.env.present() or {}) end) then self.env.save() end
	self:count_points(world, hours, now)
	if self.dirty_at and now - self.dirty_at >= SAVE_S then
		self.dirty_at = nil
		self.env.save()
	end
end

-- Where `account`'s beasts train (the console's beastmaster.train with no name).
function T:text(say, account)
	local lines = {}
	local pace = self.env.setting("loyalty_pace")
	for _, b in ipairs(self.env.beasts():list(account)) do
		if b.training then
			local at = known_mod.where(b.training)
			local lv = loyalty.level(b.points, pace)
			local t = { name = b.name, place = at, n = lv, part = math.floor((b.trained or 0) * 100) }
			lines[#lines + 1] = (lv < loyalty.MAX
				and say("{name} trains at the Training Grounds at {place} (loyalty {n}, {part} % of a point)", t)
				or say("{name} trains at the Training Grounds at {place} (loyalty {n}, the most)", t))
				.. (self.known:at(b.training) and "" or ": " .. say("that Training Grounds is not found yet"))
		end
	end
	if #lines == 0 then return say("None of your beasts is training.") end
	return table.concat(lines, "\n")
end

return M
