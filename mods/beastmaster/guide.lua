-- The guide: how Beastmaster works, in short lines with the numbers of this game's settings. The Guide tab of the Beasts
-- window shows all of it, /beastmaster guide its topics and /beastmaster guide <topic> one of them.
-- M.topics(say, setting, host) -> { {id, name, lines} }: `setting(key)`; `host`: the player plays on this game, so the keys in
-- the settings are theirs (a joined player has keys of their own). A topic whose part is off is left out.
local slots = require("slots")

local M = {}

local function times(say, n) return say.n(n, "once", "{n} times") end

local function minutes(say, s)
	if s < 60 then return say("{n} s", { n = s }) end
	local m = s / 60
	return say("{n} min", { n = m == math.floor(m) and m or string.format("%.1f", m) })
end

-- `say`: words.lua's, of the player who reads it.
function M.topics(say, setting, host)
	local key = host and tostring(setting("wheel_key"))
	local most = 1  -- active slots, by the levels set
	for i = 2, slots.MAX do most = slots.level_for(i, setting) and i or most end
	local out = {}
	local function topic(id, name, lines) out[#out + 1] = { id = id, name = name, lines = lines } end
	topic("tame", say("Tame"), {
		say("Beat a wild beast below {n} % health and stay within {m} m.", { n = setting("tame_health_pct"), m = setting("tame_range_m") }),
		key and say("Hold {key} and choose Tame.", { key = key }) or say("Open the beast wheel and choose Tame."),
		say("Or choose Feed {times}, with its bait in your bag.", { times = times(say, setting("feed_count")) }),
	})
	topic("call", say("Call"), {
		say("Call on the wheel: {n} % of your mana, {s} s between calls.", { n = setting("call_mana_pct"), s = setting("call_cooldown_s") }),
		most > 1 and say("A higher character level gives more active slots, up to {n}.", { n = most }) or say("You have one active slot."),
		setting("rest_s") > 0 and say("A beast that falls rests {time}. You never lose it.", { time = minutes(say, setting("rest_s")) })
			or say("A beast that falls is never lost."),
	})
	topic("fight", say("Fight"), {
		say("They guard you by themselves. Attack sends them at what you look at, Whistle calls them back."),
		say("Mode: Defending, Passive, Assist (they wait for your first hit), Aggressive."),
		say("Look at one of your beasts and choose Stay, Guard here or Follow: only that one does it."),
		say("Mode on its card gives one beast a mode of its own."),
	})
	if setting("tactics") then topic("teams", say("Teams"), require("tactics").guide(say)) end
	topic("loyalty", say("Loyalty"), {
		say("It grows with every enemy a beast helps to beat."),
		say("Each new level gives a talent point: spend it on the beast's card."),
		say("What it does beside you earns it titles: point at Deeds on its card."),
	})
	topic("stable", say("Stable"), {
		say("Press E at a Stable for the Beasts window: choose who is active."),
		say("Store puts a beast into the stable: then it cannot be called."),
		say("In a Large Stable the beasts at home walk about and can be petted."),
		say("Or give one its own place in your base: stand there and choose Live here on the wheel."),
	})
	if setting("happiness") or setting("armour") then
		local lines = {}
		if setting("happiness") then lines[1] = say("A treat heals a beast and makes it happy: it hits a little harder.") end
		if setting("armour") then lines[#lines + 1] = say("Armour from hide, bone or metal takes hits for it until it is worn through.") end
		topic("care", say("Care"), lines)
	end
	topic("training", say("Training"), {
		say("Train on its card, near a Training Grounds: a beast at home learns while you are out."),
		setting("trials") ~= false and say("Trials: stand there with your beasts out and choose Trial on the wheel.") or nil,
	})
	if setting("breeding") then
		topic("breeding", say("Breeding"), {
			say("Two beasts of one family, at loyalty {n}, at home, near a Breeding Den: Pair on a card.",
				{ n = require("breeding").MIN_LOYALTY }),
			say("The young one comes after {n} game hours and grows for {m}.", { n = setting("breeding_hours"), m = setting("growing_hours") }),
		})
	end
	local riding = require("riding")
	if riding.ON then
		topic("riding", say("Riding"), {
			say("From loyalty {n} the big beasts carry you: stand beside one and choose Ride.", { n = riding.FROM_LOYALTY }),
			say("Pack beasts carry you at once, and a bag of things."),
			say("Shared on a beast's card: your friends may ride it too."),
		})
	end
	topic("pack", say("Pack beasts"), {
		say("A llama, camel or mule carries a bag of 16 slots. It never fights and takes no active slot."),
		say("Craft a Llama Harness, Camel Saddle or Mule Harness at the Workbench (the wilds pack's)."),
		say("With it in your bag choose Call in the Beasts window, or type /beastmaster pack."),
	})
	topic("journal", say("Journal"), { say("Every kind you have had, and what you can still find.") })
	return out
end

-- The Guide tab's rows in EMF's own window.
function M.rows(topics)
	local rows = {}
	for _, t in ipairs(topics) do
		rows[#rows + 1] = { heading = t.name }
		for _, l in ipairs(t.lines) do rows[#rows + 1] = { text = l } end
	end
	return rows
end

-- For the window in the game's look: {k, head}, as the journal's lines are.
function M.lines(topics)
	local lines = {}
	for _, t in ipairs(topics) do
		lines[#lines + 1] = { k = t.name, head = true }
		for _, l in ipairs(t.lines) do lines[#lines + 1] = { k = l } end
	end
	return lines
end

-- For the chat: the topics, or the one called `word` (its first letters are enough; also the English ones).
function M.text(say, topics, word)
	word = (word or ""):lower()
	local names = {}
	for i, t in ipairs(topics) do
		if word ~= "" and (t.name:lower():sub(1, #word) == word or t.id:sub(1, #word) == word) then return t.name .. ":\n" .. table.concat(t.lines, "\n") end
		names[i] = t.name:lower()
	end
	local list = { topics = table.concat(names, ", ") }
	return word ~= "" and say("No such topic. /beastmaster guide and one of: {topics}.", list) or say("/beastmaster guide and one of: {topics}.", list)
end

return M
