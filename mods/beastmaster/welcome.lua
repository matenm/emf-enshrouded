-- Welcome: what a player hears some seconds after they came into the world. First what happened to their beasts while
-- they were away (a Training Grounds or Breeding Den another player took down; at most KEEP, kept with the world in the
-- roster's x lines: "x <account> <text>"), then, with the setting welcome, how things stand at home: finds that wait, the
-- young ones and pairs with their hours, who is training. Nothing at home goes on while its owner is away, so there is
-- nothing else to report. The same any time: /beastmaster news.
-- M.new(env) where env has: setting(key), beasts() (the roster), present() (account -> player entity), ready(world,
-- player) (their character is loaded), pairs() (breeding.lua's), finds(account, all) (how many of their beasts have
-- finds; without `all` 0 when they were just told so), tell(world, player, text), save().
local breeding = require("breeding")
local words_mod = require("words")

local M = {}
local W = {}
W.__index = W

M.WAIT_S = 10  -- after their character is loaded: the screen shows the world by then
M.GONE_S = 60  -- out of the world this long: they are welcomed again
M.KEEP = 3
M.NAMED = 3    -- so many young ones and pairs, and names of beasts in training, are named; the rest is counted

function M.new(env)
	return setmetatable({ env = env, next_t = 0, came = {}, seen = {}, told = {} }, W)
end

function W:reset()
	self.next_t, self.came, self.seen, self.told = 0, {}, {}, {}
end

-- Something `account` would have been told, was it here.
function W:missed(account, text)
	local all = self.env.beasts().missed
	local list = all[account] or {}
	all[account] = list
	list[#list + 1] = (text:gsub("%s+", " "))
	if #list > M.KEEP then table.remove(list, 1) end
	self.env.save()
end

-- How things stand at home for `account`: "Pip is grown in 30 game hours; Fang is training", or nil.
function W:home(say, account, all)
	local out, coming, training = {}, {}, {}
	local n = self.env.finds(account, all)
	if n > 0 then
		out[1] = say.n(n, "one of your beasts has finds for you at the Large Stable", "{n} of your beasts have finds for you at the Large Stable")
	end
	for _, p in ipairs(self.env.pairs()) do
		if p.account == account then
			local two = { a = p.a.name, b = p.b.name, time = breeding.hours_text(p.left, say) }
			coming[#coming + 1] = { left = p.left, text = p.left > 0 and say("{a} and {b} have a young one in {time}", two)
				or say("the young one of {a} and {b} waits for a free place", two) }
		end
	end
	for _, b in ipairs(self.env.beasts():list(account)) do
		if b.young then
			coming[#coming + 1] = { left = b.young, text = say("{name} is grown in {time}", { name = b.name, time = breeding.hours_text(b.young, say) }) }
		end
		if b.training then training[#training + 1] = b.name end
	end
	for i, c in ipairs(coming) do c.i = i end
	table.sort(coming, function(x, y)
		if x.left ~= y.left then return x.left < y.left end
		return x.i < y.i
	end)
	for i = 1, math.min(M.NAMED, #coming) do out[#out + 1] = coming[i].text end
	if #coming > M.NAMED then out[#out + 1] = say("{n} more at the Breeding Den", { n = #coming - M.NAMED }) end
	if #training > 0 then
		local more = #training - M.NAMED
		local names = table.move(training, 1, math.min(M.NAMED, #training), 1, {})
		if more > 0 then names[#names + 1] = say("{n} more", { n = more }) end
		out[#out + 1] = say.n(#training, "{names} is training", "{names} are training", { names = say.list(names) })
	end
	return #out > 0 and table.concat(out, "; ") or nil
end

-- /beastmaster news
function W:news(say, account)
	local home = self:home(say, account, true)
	return home and say("At home: {news}.", { news = home }) or say("All is quiet at home.")
end

-- Whether `account` was welcomed (or had nothing to hear): other news of the world's start come after it.
function W:greeted(account) return self.told[account] == true end

function W:step(world, now)
	if now < self.next_t then return end
	self.next_t = now + 1
	local present = self.env.present() or {}
	for account, at in pairs(self.seen) do
		if not present[account] and now - at >= M.GONE_S then
			self.seen[account], self.came[account], self.told[account] = nil, nil, nil
		end
	end
	for account, player in pairs(present) do
		self.seen[account] = now
		local missed = self.env.beasts().missed  -- also news of an absence too short for another welcome
		if (missed[account] or not self.told[account]) and self.env.ready(world, player) then
			self.came[account] = self.came[account] or now
			if now - self.came[account] >= M.WAIT_S then
				local say = words_mod.of(player, account)
				if missed[account] then
					self.env.tell(world, player, say("While you were away: {news}", { news = table.concat(missed[account], " ") }))
					missed[account] = nil
					self.env.save()
				end
				local home = not self.told[account] and self.env.setting("welcome") and self:home(say, account)
				self.told[account] = true
				if home then self.env.tell(world, player, say("Welcome back. At home: {news}.", { news = home })) end
			end
		end
	end
end

return M
