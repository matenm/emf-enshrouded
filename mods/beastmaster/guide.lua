-- The guide: how Beastmaster works, in short lines with the numbers of this game's settings. The Guide tab of the Beasts
-- window shows all of it, /beastmaster guide its topics and /beastmaster guide <topic> one of them.
-- M.topics(setting, host) -> { {id, name, lines} }: `setting(key)`; `host`: the player plays on this game, so the keys in
-- the settings are theirs (a joined player has keys of their own). A topic whose part is off is left out.
local slots = require("slots")

local M = {}

local function times(n) return n == 1 and "once" or n .. " times" end

local function minutes(s)
	if s < 60 then return string.format("%d s", s) end
	local m = s / 60
	return m == math.floor(m) and string.format("%d min", m) or string.format("%.1f min", m)
end

function M.topics(setting, host)
	local wheel = host and "Hold " .. tostring(setting("wheel_key")) or "Open the beast wheel"
	local most = 1  -- active slots, by the levels set
	for i = 2, slots.MAX do most = slots.level_for(i, setting) and i or most end
	local out = {}
	local function topic(id, name, lines) out[#out + 1] = { id = id, name = name, lines = lines } end
	topic("tame", "Tame", {
		string.format("Beat a wild beast below %d %% health and stay within %d m.", setting("tame_health_pct"), setting("tame_range_m")),
		wheel .. " and choose Tame.",
		string.format("Or choose Feed %s, with its bait in your bag.", times(setting("feed_count"))),
	})
	topic("call", "Call", {
		string.format("Call on the wheel: %d %% of your mana, %d s between calls.", setting("call_mana_pct"), setting("call_cooldown_s")),
		most > 1 and string.format("A higher character level gives more active slots, up to %d.", most) or "You have one active slot.",
		setting("rest_s") > 0 and string.format("A beast that falls rests %s. You never lose it.", minutes(setting("rest_s")))
			or "A beast that falls is never lost.",
	})
	topic("fight", "Fight", {
		"They guard you by themselves. Attack sends them at what you look at, Whistle calls them back.",
		"Mode: Defending, Passive, Assist (they wait for your first hit), Aggressive.",
		"Look at one of your beasts and choose Stay, Guard here or Follow: only that one does it.",
		"Mode on its card gives one beast a mode of its own.",
	})
	if setting("tactics") then topic("teams", "Teams", require("tactics").guide()) end
	topic("loyalty", "Loyalty", {
		"It grows with every enemy a beast helps to beat.",
		"Each new level gives a talent point: spend it on the beast's card.",
		"What it does beside you earns it titles: point at Deeds on its card.",
	})
	topic("stable", "Stable", {
		"Press E at a Stable for the Beasts window: choose who is active.",
		"Store puts a beast into the stable: then it cannot be called.",
		"In a Large Stable the beasts at home walk about and can be petted.",
		"Or give one its own place in your base: stand there and choose Live here on the wheel.",
	})
	if setting("happiness") or setting("armour") then
		local lines = {}
		if setting("happiness") then lines[1] = "A treat heals a beast and makes it happy: it hits a little harder." end
		if setting("armour") then lines[#lines + 1] = "Armour from hide, bone or metal takes hits for it until it is worn through." end
		topic("care", "Care", lines)
	end
	topic("training", "Training", {
		"Train on its card, near a Training Grounds: a beast at home learns while you are out.",
		setting("trials") ~= false and "Trials: stand there with your beasts out and choose Trial on the wheel." or nil,
	})
	if setting("breeding") then
		topic("breeding", "Breeding", {
			string.format("Two beasts of one family, at loyalty %d, at home, near a Breeding Den: Pair on a card.",
				require("breeding").MIN_LOYALTY),
			string.format("The young one comes after %d game hours and grows for %d.", setting("breeding_hours"), setting("growing_hours")),
		})
	end
	topic("riding", "Riding", {
		string.format("From loyalty %d the big beasts carry you: stand beside one and choose Ride.", require("riding").FROM_LOYALTY),
		"Pack beasts carry you at once, and a bag of things.",
		"Shared on a beast's card: your friends may ride it too.",
	})
	topic("pack", "Pack beasts", {
		"A llama, camel or mule carries a bag of 16 slots. It never fights and takes no active slot.",
		"Craft a Llama Harness, Camel Saddle or Mule Harness at the Workbench (the wilds pack's).",
		"With it in your bag choose Call in the Beasts window, or type /beastmaster pack.",
	})
	topic("journal", "Journal", { "Every kind you have had, and what you can still find." })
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

-- For the chat: the topics, or the one called `word` (its first letters are enough).
function M.text(topics, word)
	word = (word or ""):lower()
	local names = {}
	for i, t in ipairs(topics) do
		if word ~= "" and t.name:lower():sub(1, #word) == word then return t.name .. ":\n" .. table.concat(t.lines, "\n") end
		names[i] = t.name:lower()
	end
	return (word ~= "" and "No such topic. " or "") .. "/beastmaster guide and one of: " .. table.concat(names, ", ") .. "."
end

return M
