-- Milestones: goals for a player who collects beasts (M.LIST), each reached once and kept for good. What counts is what
-- the save proves (the journal's kinds, the beasts they have now), so a player of an older version gets theirs a moment
-- after they come, in one message. Most give a small reward, never a stronger beast: more places in the stable, a longer
-- happy time from a treat, a shorter rest from pairing for parents. Each reward's size is a setting (REWARDS); the
-- setting milestone_rewards off: none of them counts, the goals stay. The last one reached in the list is their title.
-- Kept with the world in lines of its own: "ms <account> <milestone,...>".
-- M.new(env) where env has: setting(key), now(world), beasts() (the roster), present() (account -> player entity),
-- ready(world, player) (their character is loaded), tell(world, player, text), save(), trials(account) (how many they won:
-- trials.lua).
local species = require("species")
local loyalty = require("loyalty")
local journal = require("journal")

local M = {}
local G = {}
G.__index = G

M.EVERY_S = 2
M.WAIT_S = 15      -- after a player came: what they have done so far comes after the welcome (welcome.lua)
M.LEAST_COATS = 3  -- a family counts with this many coats or more
M.NAMED = 3        -- so many milestones are named in one message; the rest is counted

-- `need` nil: every kind. `what`: the fact it counts (facts below).
M.LIST = {
	{ id = "friend", name = "Beast Friend", goal = "Have had 5 kinds of beast", what = "kinds", need = 5, reward = "treats" },
	{ id = "alpha", name = "Alpha Tamer", goal = "Tame an alpha", what = "alpha", need = 1, reward = "treats" },
	{ id = "collector", name = "Collector", goal = "Have had 15 kinds of beast", what = "kinds", need = 15, reward = "places" },
	{ id = "breeder", name = "Breeder", goal = "Breed a young one", what = "bred", need = 1, reward = "rest" },
	{ id = "bond", name = "Sworn Friend", goal = "Bring a beast of your own to loyalty 10", what = "loyalty", need = loyalty.MAX, reward = "treats" },
	{ id = "keeper", name = "Beast Keeper", goal = "Have had 30 kinds of beast", what = "kinds", need = 30, reward = "places" },
	{ id = "legend", name = "Legend Seeker", goal = "Have had a legendary beast", what = "legend", need = 1, reward = "places" },
	{ id = "bloodline", name = "Bloodline", goal = "Have had every coat of one family", what = "coats", reward = "rest" },
	{ id = "trials", name = "Trial Champion", goal = "Win every trial at a Training Grounds", what = "trials", need = 3, reward = "treats" },
	{ id = "master", name = "Beastmaster", goal = "Have had every kind of beast", what = "kinds", reward = "places" },
}

-- Each reward: the setting with its size, the setting that turns off what it is about (optional), and its words.
M.REWARDS = {
	places = { size = "milestone_places", one = "1 more place in your stable", many = "%d more places in your stable" },
	treats = { size = "milestone_treat_min", on = "happiness", one = "a treat's happy time is 1 min longer",
		many = "a treat's happy time is %d min longer" },
	rest = { size = "milestone_rest_h", on = "breeding", one = "parents rest 1 game hour less from pairing",
		many = "parents rest %d game hours less from pairing" },
}
local ORDER = { "places", "treats", "rest" }

function M.new(env)
	local g = setmetatable({ env = env }, G)
	g:reset()
	return g
end

function G:reset()
	self.done = {}  -- account -> milestone id -> true
	self.came = {}  -- account -> when they were first seen ready
	self.next_t = 0
end

function G:load(text)
	self:reset()
	for line in (text or ""):gmatch("[^\r\n]+") do
		local account, ids = line:match("^ms (%S+) (%S+)$")
		if account then
			local done = self.done[account] or {}
			self.done[account] = done
			for id in ids:gmatch("[%w_]+") do done[id] = true end  -- also one that only a newer version has
		end
	end
end

function G:serialize()
	local lines = {}
	for account, done in pairs(self.done) do
		local ids = {}
		for id in pairs(done) do ids[#ids + 1] = id end
		table.sort(ids)
		if #ids > 0 then lines[#lines + 1] = string.format("ms %s %s", account, table.concat(ids, ",")) end
	end
	table.sort(lines)
	return table.concat(lines, "\n")
end

-- ---- how far a player is ----

-- What the save proves for `account`: fact -> {have, need (nil: the milestone's own), note}. A beast somebody gave them
-- counts for the journal only.
function G:facts(account)
	local roster, pace = self.env.beasts(), self.env.setting("loyalty_pace")
	local had = roster:kinds(account)
	local kinds, total = journal.count(had)
	local f = { kinds = { kinds, total }, coats = { 0, M.LEAST_COATS }, alpha = { 0 }, bred = { 0 }, loyalty = { 0 }, legend = { 0 },
		trials = { self.env.trials and self.env.trials(account) or 0 } }
	for _, family in ipairs((journal.families())) do
		local n, all = 0, #family.kinds
		for _, sp in ipairs(family.kinds) do
			if had[sp.id] then n = n + 1 end
			if had[sp.id] and sp.legend then f.legend[1] = 1 end
		end
		if n > 0 and all >= M.LEAST_COATS and n / all > f.coats[1] / f.coats[2] then f.coats = { n, all, family.name } end
	end
	for _, b in ipairs(roster:list(account)) do
		local o = b.origin
		if not species.is_carrier(b.species) and (not o or o.by == account) then  -- no origin: from an older save
			if b.alpha then f.alpha[1] = 1 end
			if o and o.how == "b" or not o and (b.family_tree or b.young) then f.bred[1] = 1 end
			f.loyalty[1] = math.max(f.loyalty[1], loyalty.level(b.points, pace))
		end
	end
	return f
end

local function progress(m, facts)
	local f = facts[m.what]
	return f[1], m.need or f[2], f[3]
end

local function done_of(self, account) return self.done[account] or {} end

function G:count(account)
	local n, done = 0, done_of(self, account)
	for _, m in ipairs(M.LIST) do n = n + (done[m.id] and 1 or 0) end
	return n
end

-- Their title: the last milestone of the list they reached, or nil.
function G:title(account)
	local done, title = done_of(self, account), nil
	for _, m in ipairs(M.LIST) do title = done[m.id] and m.name or title end
	return title
end

-- ---- the rewards ----

local function size(self, kind)
	local r = M.REWARDS[kind]
	if self.env.setting("milestone_rewards") == false or r.on and self.env.setting(r.on) == false then return 0 end
	return math.max(0, math.floor(tonumber(self.env.setting(r.size)) or 0))
end

-- All that `account` has of reward `kind`: "places", "treats" (minutes) or "rest" (game hours).
function G:sum(account, kind)
	local n, done = 0, done_of(self, account)
	for _, m in ipairs(M.LIST) do n = n + (done[m.id] and m.reward == kind and 1 or 0) end
	return n > 0 and n * size(self, kind) or 0
end

local function words(kind, n)
	if n <= 0 then return nil end
	return n == 1 and M.REWARDS[kind].one or string.format(M.REWARDS[kind].many, n)
end

-- "2 more places in your stable; a treat's happy time is 10 min longer", or nil.
function G:rewards_text(account)
	local out = {}
	for _, kind in ipairs(ORDER) do out[#out + 1] = words(kind, self:sum(account, kind)) end
	return #out > 0 and table.concat(out, "; ") or nil
end

-- How many beasts `account`'s stable holds.
function G:places(account)
	return self.env.setting("collection_max") + self:sum(account, "places")
end

-- ---- what a player sees ----

-- "7/15", or "done"
local function mark(m, done, facts)
	if done[m.id] then return "done" end
	local have, need = progress(m, facts)
	return string.format("%d/%d", math.min(have, need), need)
end

local function tip(self, m, done, facts)
	local _, _, note = progress(m, facts)
	local reward = words(m.reward, size(self, m.reward))
	return m.goal .. (note and not done[m.id] and " (nearest: " .. note .. ")" or "") .. "." .. (reward and " Reward: " .. reward .. "." or "")
end

local function head(self, account)
	local title = self:title(account)
	return string.format("%d of %d", self:count(account), #M.LIST), title
end

-- For the chat, in the journal: "Milestones: 2 of 9, your title: Collector. ...", with how far the others are.
function G:text(account)
	local n, title = head(self, account)
	local done, facts, open = done_of(self, account), self:facts(account), {}
	for _, m in ipairs(M.LIST) do
		if not done[m.id] then open[#open + 1] = m.name .. " " .. mark(m, done, facts) end
	end
	return "Milestones: " .. n .. (title and ", your title: " .. title or "") .. ". /beastmaster journal milestones shows them." ..
		(#open > 0 and "\nTo reach: " .. table.concat(open, ", ") or "")
end

-- /beastmaster journal milestones.
function G:page(account)
	local n, title = head(self, account)
	local done, facts = done_of(self, account), self:facts(account)
	local rewards = self:rewards_text(account)
	local lines = { "Milestones: " .. n .. (title and ", your title: " .. title or "") .. (rewards and ". Yours so far: " .. rewards .. "." or "") }
	for _, m in ipairs(M.LIST) do
		lines[#lines + 1] = string.format("%s %s%s: %s", done[m.id] and "[x]" or "[ ]", m.name,
			done[m.id] and "" or " " .. mark(m, done, facts), tip(self, m, done, facts))
	end
	return table.concat(lines, "\n")
end

-- For the Beasts window, over the journal's rows.
function G:rows(account)
	local n, title = head(self, account)
	local done, facts = done_of(self, account), self:facts(account)
	local rows = { { heading = "Milestones: " .. n .. (title and " (" .. title .. ")" or "") } }
	for _, m in ipairs(M.LIST) do
		rows[#rows + 1] = { text = m.name .. " " .. mark(m, done, facts), tooltip = tip(self, m, done, facts), dim = not done[m.id] or nil }
	end
	rows[#rows + 1] = { separator = true }
	return rows
end

-- For the window in the game's look, over the journal's lines ({k, v, tip}; `head`: a part's name).
function G:lines(account)
	local n, title = head(self, account)
	local done, facts = done_of(self, account), self:facts(account)
	local lines = { { k = "Milestones", v = n, head = true } }
	if title then lines[2] = { k = "Your title", v = title, tip = self:rewards_text(account) } end
	for _, m in ipairs(M.LIST) do
		lines[#lines + 1] = { k = m.name, v = mark(m, done, facts), tip = tip(self, m, done, facts) }
	end
	lines[#lines + 1] = { k = "Kinds", v = journal.short(self.env.beasts():kinds(account)), head = true }
	return lines
end

-- ---- reaching them ----

-- What a player hears when they reached `new` (milestones, at least one).
function G:told(account, new)
	if #new == 1 then
		local reward = words(new[1].reward, size(self, new[1].reward))
		return "Milestone reached: " .. new[1].name .. "." .. (reward and " Your reward: " .. reward .. "." or "") ..
			" (/beastmaster journal milestones)"
	end
	local names = {}
	for i = 1, math.min(M.NAMED, #new) do names[i] = new[i].name end
	local more = #new - #names
	local listed = more > 0 and table.concat(names, ", ") .. " and " .. more .. " more"
		or table.concat(names, ", ", 1, #names - 1) .. " and " .. names[#names]
	local rewards = self:rewards_text(account)
	return string.format("What you have done so far reached %d milestones: %s.%s (/beastmaster journal milestones)", #new, listed,
		rewards and " Your rewards: " .. rewards .. "." or "")
end

-- Every step of the server world; every EVERY_S for the players in it.
function G:step(world, now)
	if now < self.next_t then return end
	self.next_t = now + M.EVERY_S
	local present = self.env.present() or {}
	for account in pairs(self.came) do
		if not present[account] then self.came[account] = nil end
	end
	for account, player in pairs(present) do
		if not self.came[account] and self.env.ready(world, player) then self.came[account] = now end
		if self.came[account] and now - self.came[account] >= M.WAIT_S then
			local done, facts, new = done_of(self, account), self:facts(account), {}
			for _, m in ipairs(M.LIST) do
				local have, need = progress(m, facts)
				if not done[m.id] and have >= need then new[#new + 1] = m end
			end
			if #new > 0 then
				self.done[account] = done
				for _, m in ipairs(new) do done[m.id] = true end
				self.env.save()
				self.env.tell(world, player, self:told(account, new))
			end
		end
	end
end

return M
