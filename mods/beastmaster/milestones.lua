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
local words = require("words")
local mark = words.mark

local M = {}
local G = {}
G.__index = G

M.EVERY_S = 2
M.WAIT_S = 15      -- after a player came: what they have done so far comes after the welcome (welcome.lua)
M.LEAST_COATS = 3  -- a family counts with this many coats or more
M.NAMED = 3        -- so many milestones are named in one message; the rest is counted

-- `need` nil: every kind. `what`: the fact it counts (facts below).
M.LIST = {
	{ id = "friend", name = mark("Beast Friend"), goal = mark("Have had 5 kinds of beast"), what = "kinds", need = 5, reward = "treats" },
	{ id = "alpha", name = mark("Alpha Tamer"), goal = mark("Tame an alpha"), what = "alpha", need = 1, reward = "treats" },
	{ id = "collector", name = mark("Collector"), goal = mark("Have had 15 kinds of beast"), what = "kinds", need = 15, reward = "places" },
	{ id = "breeder", name = mark("Breeder"), goal = mark("Breed a young one"), what = "bred", need = 1, reward = "rest" },
	{ id = "bond", name = mark("Sworn Friend"), goal = mark("Bring a beast of your own to loyalty 10"), what = "loyalty", need = loyalty.MAX, reward = "treats" },
	{ id = "keeper", name = mark("Beast Keeper"), goal = mark("Have had 30 kinds of beast"), what = "kinds", need = 30, reward = "places" },
	{ id = "legend", name = mark("Legend Seeker"), goal = mark("Have had a legendary beast"), what = "legend", need = 1, reward = "places" },
	{ id = "bloodline", name = mark("Bloodline"), goal = mark("Have had every coat of one family"), what = "coats", reward = "rest" },
	{ id = "trials", name = mark("Trial Champion"), goal = mark("Win every trial at a Training Grounds"), what = "trials", need = 3, reward = "treats" },
	{ id = "master", name = mark("Beastmaster"), goal = mark("Have had every kind of beast"), what = "kinds", reward = "places" },
}

-- Each reward: the setting with its size, the setting that turns off what it is about (optional), and its words.
M.REWARDS = {
	places = { size = "milestone_places",
		text = function(say, n) return say.n(n, "1 more place in your stable", "{n} more places in your stable") end },
	treats = { size = "milestone_treat_min", on = "happiness",
		text = function(say, n) return say.n(n, "a treat's happy time is 1 min longer", "a treat's happy time is {n} min longer") end },
	rest = { size = "milestone_rest_h", on = "breeding",
		text = function(say, n) return say.n(n, "parents rest 1 game hour less from pairing", "parents rest {n} game hours less from pairing") end },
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

local function reward_words(say, kind, n)
	return n > 0 and M.REWARDS[kind].text(say, n) or nil
end

-- "2 more places in your stable; a treat's happy time is 10 min longer", or nil.
function G:rewards_text(say, account)
	local out = {}
	for _, kind in ipairs(ORDER) do out[#out + 1] = reward_words(say, kind, self:sum(account, kind)) end
	return #out > 0 and table.concat(out, "; ") or nil
end

-- How many beasts `account`'s stable holds.
function G:places(account)
	return self.env.setting("collection_max") + self:sum(account, "places")
end

-- ---- what a player sees (`say`: words.lua's, of that player) ----

-- "7/15", or "done"
local function how_far(say, m, done, facts)
	if done[m.id] then return say("done") end
	local have, need = progress(m, facts)
	return string.format("%d/%d", math.min(have, need), need)
end

local function tip(self, say, m, done, facts)
	local _, _, note = progress(m, facts)
	local reward = reward_words(say, m.reward, size(self, m.reward))
	local goal = say.known(m.goal)
	return (note and not done[m.id] and say("{goal} (nearest: {family}).", { goal = goal, family = say.known(note) }) or goal .. ".") ..
		(reward and " " .. say("Reward: {reward}.", { reward = reward }) or "")
end

local function head(self, say, account)
	local title = self:title(account)
	return say("{n} of {all}", { n = self:count(account), all = #M.LIST }), title and say.known(title)
end

-- For the chat, in the journal: "Milestones: 2 of 9, your title: Collector. ...", with how far the others are.
function G:text(say, account)
	local n, title = head(self, say, account)
	local done, facts, open = done_of(self, account), self:facts(account), {}
	for _, m in ipairs(M.LIST) do
		if not done[m.id] then open[#open + 1] = say.known(m.name) .. " " .. how_far(say, m, done, facts) end
	end
	return (title and say("Milestones: {n}, your title: {title}. /beastmaster journal milestones shows them.", { n = n, title = title })
		or say("Milestones: {n}. /beastmaster journal milestones shows them.", { n = n })) ..
		(#open > 0 and "\n" .. say("To reach: {milestones}", { milestones = table.concat(open, ", ") }) or "")
end

-- /beastmaster journal milestones.
function G:page(say, account)
	local n, title = head(self, say, account)
	local done, facts = done_of(self, account), self:facts(account)
	local rewards = self:rewards_text(say, account)
	local lines = { title and say("Milestones: {n}, your title: {title}", { n = n, title = title }) or say("Milestones: {n}", { n = n }) }
	if rewards then lines[1] = lines[1] .. ". " .. say("Yours so far: {rewards}.", { rewards = rewards }) end
	for _, m in ipairs(M.LIST) do
		lines[#lines + 1] = string.format("%s %s%s: %s", done[m.id] and "[x]" or "[ ]", say.known(m.name),
			done[m.id] and "" or " " .. how_far(say, m, done, facts), tip(self, say, m, done, facts))
	end
	return table.concat(lines, "\n")
end

-- For the Beasts window, over the journal's rows.
function G:rows(say, account)
	local n, title = head(self, say, account)
	local done, facts = done_of(self, account), self:facts(account)
	local rows = { { heading = say("Milestones: {n}", { n = n }) .. (title and " (" .. title .. ")" or "") } }
	for _, m in ipairs(M.LIST) do
		rows[#rows + 1] = { text = say.known(m.name) .. " " .. how_far(say, m, done, facts), tooltip = tip(self, say, m, done, facts), dim = not done[m.id] or nil }
	end
	rows[#rows + 1] = { separator = true }
	return rows
end

-- For the window in the game's look, over the journal's lines ({k, v, tip}; `head`: a part's name).
function G:lines(say, account)
	local n, title = head(self, say, account)
	local done, facts = done_of(self, account), self:facts(account)
	local lines = { { k = say("Milestones"), v = n, head = true } }
	if title then lines[2] = { k = say("Your title"), v = title, tip = self:rewards_text(say, account) } end
	for _, m in ipairs(M.LIST) do
		lines[#lines + 1] = { k = say.known(m.name), v = how_far(say, m, done, facts), tip = tip(self, say, m, done, facts) }
	end
	lines[#lines + 1] = { k = say("Kinds"), v = journal.short(say, self.env.beasts():kinds(account)), head = true }
	return lines
end

-- ---- reaching them ----

-- What a player hears when they reached `new` (milestones, at least one).
function G:told(say, account, new)
	if #new == 1 then
		local reward = reward_words(say, new[1].reward, size(self, new[1].reward))
		return say("Milestone reached: {milestone}.", { milestone = say.known(new[1].name) }) ..
			(reward and " " .. say("Your reward: {reward}.", { reward = reward }) or "")
	end
	local names = {}
	for i = 1, math.min(M.NAMED, #new) do names[i] = say.known(new[i].name) end
	if #new > #names then names[#names + 1] = say("{n} more", { n = #new - #names }) end
	local rewards = self:rewards_text(say, account)
	return say("You reached {n} milestones with what you did so far: {names}.", { n = #new, names = say.list(names) }) .. " " ..
		(rewards and say("Your rewards: {rewards}.", { rewards = rewards }) .. " " or "") .. say("See your Journal.")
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
				self.env.tell(world, player, self:told(words.of(player, account), account, new))
			end
		end
	end
end

return M
