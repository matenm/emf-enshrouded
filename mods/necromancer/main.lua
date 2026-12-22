-- Necromancer: raise skeleton warriors (and, with the undead pack, a lich, a bone golem, bone wolves and ten more undead) that stay and
-- follow you; cast raging spirits that rush your foe.
-- Tests: tests/test_necromancer.cpp.
local minions_mod = require("minions")
local spirits_mod = require("spirits")
local aim = require("aim")

emf.emits({ "StartGuardingEvent", "AddThreatTargetEvent" })

local SKELETON = "b3e66f3b-7b13-4fa0-a68c-d2a41d8c84d9"  -- Enemy_Skeleton_Melee01, made an ally
local LICH = "c4e1a7d2-6b3f-4d8e-9a10-5f2b7c3d9e02"      -- Necromancer_Lich (emf_necromancer_undead: a skeleton mage copy)
local GOLEM = "e7b3c9d1-2a4f-4e6b-8c15-9d2f4a6b8e02"     -- Necromancer_BoneGolem (the undead pack: a heavy skeleton copy)
local BONE_WOLF = "a6cec2a9-fc9e-4e40-8ea5-bef4aa716603" -- Necromancer_BoneWolf (the undead pack: a wolf copy)
local GRAVE_HULK = "97371de7-9180-4303-979c-64dc62fc3eed"  -- Necromancer_GraveHulk (the undead pack: a Vukah elite copy)
local BARROW_GIANT = "7cfac059-fdd4-42c4-a3bc-ba0b9344025d"  -- Necromancer_BarrowGiant (the undead pack: a Vukah elite copy)
local GHOUL = "38824674-bd20-43c4-bad1-2b637f37607f"  -- Necromancer_Ghoul (the undead pack: a scavenger bully copy)
local DRAUGR = "3e78e1f6-f7e0-4135-b497-779ecf28e4fd"  -- Necromancer_Draugr (the undead pack: a scavenger bully copy)
local MUMMY = "a101e950-e417-4b38-b07c-bba76e117333"  -- Necromancer_Mummy (the undead pack: a scavenger bully copy)
local REVENANT = "f5f1452c-3ce1-463f-ad45-3a7447aebab4"  -- Necromancer_Revenant (the undead pack: a scavenger bully copy)
local DEATH_KNIGHT = "219b8da9-1952-4323-9de6-7effbbaea829"  -- Necromancer_DeathKnight (the undead pack: a skeleton knight copy)
local GRAVE_WARDEN = "38260a97-aaa8-43f8-a5f2-5562b14eec4f"  -- Necromancer_GraveWarden (the undead pack: a skeleton knight copy)
local BANSHEE = "a28d8513-4e9a-4b0a-a36e-a427d7261d8c"  -- Necromancer_Banshee (the undead pack: a skeleton mage copy)
local GRAVE_HAG = "ace4bf3b-6efc-4469-96c9-3d814abe58e8"  -- Necromancer_GraveHag (the undead pack: a skeleton mage copy)
local SPIRIT = "442ac9a3-ea47-4129-878d-73659f94f9d4"    -- Player_Companion_FlyingSkull
local SPIRIT_AIM_M, SPIRIT_NEAR_M = 30, 12
local ATTACK_RANGE_M, HIT_MEMORY_S = 40, 10

local loaded = false   -- the world's data has arrived (saving before that could overwrite it)
local last_hit = {}    -- player entity -> {id, at}: what hit them last (attack's choice without a crosshair target)
local minions          -- the skeletons (made below)

local function setting(key)
	return emf.setting(key)
end

local function now(world)
	return world:tick() / 60
end

-- A note for a player: on screen for the host, a chat line for a player who joined.
local function tell(world, player, text)
	if player == emf.local_player() then emf.notify(text) else emf.tell(world, player, text) end
end

local function save()
	if loaded then emf.save_world_data(minions:serialize()) end
end

-- The kinds of undead, in wheel order. Their ids are saved: never rename one.
local KINDS = {
	{ id = "skeleton", name = "skeleton", title = "Skeleton", plural = "Skeletons", template = SKELETON,
	  cap = "skeleton_cap", mana = "raise_mana_pct" },
	{ id = "lich", name = "lich", title = "Lich", plural = "Liches", template = LICH, cap = "lich_cap",
	  mana = "lich_mana_pct", health_mul = 1.5, pack = "the Necromancer undead pack" },
	{ id = "golem", name = "bone golem", title = "Bone Golem", plural = "Bone Golems", template = GOLEM,
	  cap = "golem_cap", mana = "golem_mana_pct", health_mul = 2, pack = "the Necromancer undead pack" },
	{ id = "wolf", name = "bone wolf", title = "Bone Wolf", plural = "Bone Wolves", template = BONE_WOLF,
	  cap = "wolf_cap", mana = "wolf_mana_pct", health_mul = 1.5, pack = "the Necromancer undead pack" },
	{ id = "hulk", name = "grave hulk", title = "Grave Hulk", plural = "Grave Hulks", template = GRAVE_HULK,
	  cap = "hulk_cap", mana = "hulk_mana_pct", health_mul = 2, pack = "the Necromancer undead pack" },
	{ id = "barrow", name = "barrow giant", title = "Barrow Giant", plural = "Barrow Giants", template = BARROW_GIANT,
	  cap = "barrow_cap", mana = "barrow_mana_pct", health_mul = 2, pack = "the Necromancer undead pack" },
	{ id = "ghoul", name = "ghoul", title = "Ghoul", plural = "Ghouls", template = GHOUL,
	  cap = "ghoul_cap", mana = "ghoul_mana_pct", health_mul = 1.5, pack = "the Necromancer undead pack" },
	{ id = "draugr", name = "draugr", title = "Draugr", plural = "Draugar", template = DRAUGR,
	  cap = "draugr_cap", mana = "draugr_mana_pct", health_mul = 1.5, pack = "the Necromancer undead pack" },
	{ id = "mummy", name = "mummy", title = "Mummy", plural = "Mummies", template = MUMMY,
	  cap = "mummy_cap", mana = "mummy_mana_pct", health_mul = 1.5, pack = "the Necromancer undead pack" },
	{ id = "revenant", name = "revenant", title = "Revenant", plural = "Revenants", template = REVENANT,
	  cap = "revenant_cap", mana = "revenant_mana_pct", health_mul = 1.5, pack = "the Necromancer undead pack" },
	{ id = "deathknight", name = "death knight", title = "Death Knight", plural = "Death Knights", template = DEATH_KNIGHT,
	  cap = "deathknight_cap", mana = "deathknight_mana_pct", pack = "the Necromancer undead pack" },
	{ id = "warden", name = "grave warden", title = "Grave Warden", plural = "Grave Wardens", template = GRAVE_WARDEN,
	  cap = "warden_cap", mana = "warden_mana_pct", pack = "the Necromancer undead pack" },
	{ id = "banshee", name = "banshee", title = "Banshee", plural = "Banshees", template = BANSHEE,
	  cap = "banshee_cap", mana = "banshee_mana_pct", health_mul = 1.5, pack = "the Necromancer undead pack" },
	{ id = "hag", name = "grave hag", title = "Grave Hag", plural = "Grave Hags", template = GRAVE_HAG,
	  cap = "hag_cap", mana = "hag_mana_pct", health_mul = 1.5, pack = "the Necromancer undead pack" },
}

minions = minions_mod.new({ setting = setting, now = now, tell = tell, save = save, kinds = KINDS })
local spirits = spirits_mod.new({ setting = setting, now = now, template = SPIRIT })

emf.on_world_data(function(world, text)
	minions:parse(text)
	minions:reset()
	spirits:reset()
	last_hit = {}
	loaded = true
end)

-- Who a command is for: the player who typed it in the chat, else the host. Returns entity, account text.
local function who(world)
	local s = emf.sender()
	if s and s.chat then return s.entity, s.account end
	local p = emf.local_player()
	return p, p and world:account(p) or nil
end

-- A foe for attack orders and spirits: a living creature of a monster faction (Fogger 2, Vukah 3, Scavenger 4, Wildlife 5,
-- WildBeast 6, Skeleton 10, Cyclops 13, Drak 14, Ancients 15). Never a player, the player side, a farm animal, or a base
-- object with health (Environment 0: training dummies, HitAll 1: the player's own mines, HitOthers 9).
local MONSTERS = { [2] = true, [3] = true, [4] = true, [5] = true, [6] = true, [10] = true, [13] = true, [14] = true, [15] = true }
local function foe(world, id)
	if world:get("PlayerState", id) then return false end
	local f = world:get("Faction", id)
	local cur = emf.health(world, id)
	return f ~= nil and MONSTERS[f.faction] == true and cur ~= nil and cur > 0
end

-- What the player looks at within 40 m, else what hit them in the last 10 s.
local function target_of(world, player)
	local t = aim.pick(world, player, ATTACK_RANGE_M, function(id) return foe(world, id) end)
	local h = last_hit[player]
	if not t and h and now(world) - h.at <= HIT_MEMORY_S and foe(world, h.id) then
		local px, py, pz = world:position(player)
		local x, y, z = world:position(h.id)
		if px and x and math.sqrt((x - px) ^ 2 + (y - py) ^ 2 + (z - pz) ^ 2) <= ATTACK_RANGE_M then t = h.id end
	end
	return t
end

-- The spirits' target: what the player looks at within 30 m, else the nearest foe within 12 m of them, else nil.
local function spirit_target(world, player)
	local t = aim.pick(world, player, SPIRIT_AIM_M, function(id) return foe(world, id) end)
	if t then return t end
	local px, py, pz = world:position(player)
	if not px then return nil end
	local best, best_d
	for _, id in ipairs(world:entities()) do
		if id ~= player then
			local x, y, z = world:position(id)
			if x then
				local d = math.sqrt((x - px) ^ 2 + (y - py) ^ 2 + (z - pz) ^ 2)
				if d <= SPIRIT_NEAR_M and (not best or d < best_d) and foe(world, id) then best, best_d = id, d end
			end
		end
	end
	return best
end

-- ---- actions: each returns the text to show (a command's reply, or a note after a wheel pick) ----
local actions = {}

function actions.spirits(world, player, account)
	if not account then return "Your account is not known yet." end
	return spirits:cast(world, player, account, spirit_target(world, player))
end

function actions.raise(world, player, account, args)
	if not account then return "Your account is not known yet." end
	local word = args and #args > 0 and table.concat(args, " ") or nil  -- "bone golem" is two words
	return minions:raise(world, player, account, word)
end

function actions.list(world, player, account)
	if not account then return "Your account is not known yet." end
	local text = "Your undead: " .. minions:summary(account) .. "."
	if minions.aside:by_command(account) then
		text = text .. " They stepped aside: Come back on the wheel, Gather or /necromancer aside brings them back."
	elseif minions.aside:why(account) == "air" then
		text = text .. " They step aside while you are in the air and come back once you land."
	elseif minions.aside:is_aside(account) then
		text = text .. " They step aside while someone builds next to them."
	end
	return text
end

-- No word or "all": every minion; a kind ("skeleton", "lich", "bone golem"): the newest of that kind.
function actions.dismiss(world, player, account, args)
	if not account then return "Your account is not known yet." end
	local word = args and #args > 0 and table.concat(args, " ") or nil
	if not word or word:lower() == "all" then return minions:dismiss_all(world, account) end
	local kind = minions:kind(word)
	if not kind then
		local names = {}
		for _, k in ipairs(KINDS) do names[#names + 1] = k.id end
		return "Dismiss what? " .. table.concat(names, " | ") .. " | all"
	end
	return minions:dismiss_one(world, account, kind)
end

function actions.gather(world, player, account)
	if not account then return "Your account is not known yet." end
	local busy, why = minions:building(world, account, player)
	if busy then return minions:waits(why, "they come back") end
	if minions.aside:release(account) then return minions:coming_back(world, account, player) end
	local n = minions:gather(world, player, account)
	return n > 0 and string.format("Your undead gather to you (%d).", n) or "You have no undead."
end

function actions.attack(world, player, account)
	if not account then return "Your account is not known yet." end
	local target = target_of(world, player)
	if not target then return "Look at a creature to attack (within 40 m)." end
	local n = minions:attack(world, account, target)
	return n > 0 and string.format("Your undead attack (%d).", n) or "You have no undead."
end

-- The players' commands are also words of the bare /necromancer (players who joined type "/necromancer raise").
local words, word_list = {}, {}
local function command(word, help, action)
	local fn = function(world, args)
		local player, account = who(world)
		emf.reply(action(world, player, account, args))
	end
	emf.command(word, help, fn, { players = true })
	words[word] = fn
	word_list[#word_list + 1] = word
end

command("raise", "[skeleton|lich|golem|wolf|...]: raise a skeleton warrior (or, with the undead pack, one of its undead: "
	.. "raise ? names them) beside you (mana)", actions.raise)
command("spirits", ": raging spirits rush the creature you look at, or the nearest foe (mana)", actions.spirits)
command("list", ": your undead", actions.list)
command("gather", ": your undead come to you (also after aside)", actions.gather)
command("attack", ": your undead attack the creature you look at (else what hit you)", actions.attack)
command("aside", ": your undead step aside (leave for now) or come back; while you build they do it on their own",
	function(world, player, account)
		if not account then return "Your account is not known yet." end
		return minions:toggle_aside(world, account, player)
	end)
command("dismiss", "[skeleton|lich|golem|wolf|...|all]: one undead of that kind returns to the ground (the newest); nothing or "
	.. "all: every one", actions.dismiss)

emf.command(emf.id, "<word>: " .. table.concat(word_list, ", "), function(world, args)
	local word = args[1] and args[1]:lower()
	local fn = word and words[word]
	if not fn then
		emf.reply("/necromancer " .. table.concat(word_list, " | "))
		return
	end
	fn(world, { table.unpack(args, 2) })
end, { players = true })

-- ---- the wheel (the host; players who join use the chat commands) ----
-- The "summons" wheel group (lua 1.9): with shared_wheel on, the Undead section is on the one wheel that every class
-- mod's key opens (Beastmaster's too); off, Necromancer keeps its own wheel and is not on the shared one.
local GROUP = "summons"
local wheel_entries = {}  -- what each wheel item does: {action name, args}
local pending = nil       -- the host's pick, run on the server world's next step

local recent = {}       -- label -> {entry, at}: what each label published in the last 2 minutes meant
local own_entries = {}  -- the own wheel's entries as they were when it opened

-- A pick on the shared wheel: by the label that was shown (the list may have moved since the wheel opened: a raise or a
-- fall adds or takes away a Dismiss item).
local tree_does = {}    -- with rings: what each entry without sub-entries does, by its path ("1,2"): {entry, label}
local own_does = {}     -- the own wheel's, as they were when it opened

-- A wheel with rings (Lua 1.44 on Kiln): entries can have sub-entries, shown as a ring outside them.
local function rings()
	return emf.wheel_rings ~= nil and emf.wheel_rings() >= 3
end

-- With rings `path` says where the pick was: it counts when the entry there still has that label.
local function picked(world, choice, label, path)
	if path and next(tree_does) then
		local d = tree_does[table.concat(path, ",")]
		local r = label and recent[label]
		pending = d and d.label == label and d.entry or (r and not r.twice and r.entry) or nil
		return
	end
	local r = label and recent[label]
	pending = r and r.entry or (choice and wheel_entries[choice]) or nil
end

-- A pick on Necromancer's own wheel: by its place in the list as it was when the wheel opened.
local function picked_own(world, choice, path)
	if path and next(own_does) then
		local d = own_does[table.concat(path, ",")]
		pending = d and d.entry or nil
		return
	end
	pending = choice and own_entries[choice] or nil
end

-- Short labels: a name of at most 20 characters, a detail in brackets of at most 13 (the wheel's slices are narrow).
-- More than FOLD_OVER kinds to raise, or to dismiss, are one item that opens a second wheel with them: the first wheel
-- stays one page, with Gather and Attack on it.
local FOLD_OVER = 3

-- The kinds that can be raised and the kinds that are out: {label, entry} each, the label without its verb.
local function kind_items(world)
	local account = world:account(emf.local_player())
	local raise, dismiss, total = {}, {}, 0
	for _, k in ipairs(KINDS) do
		local cap = setting(k.cap)
		local n = account and minions:count(account, k.id) or 0
		if cap > 0 then
			raise[#raise + 1] = { string.format("%s (%d/%d)", k.title, n, cap), { "raise", { k.id } } }
		end
		if n > 0 then
			total = total + n
			dismiss[#dismiss + 1] = { k.title, { "dismiss", { k.id } } }
		end
	end
	if total > 1 then dismiss[#dismiss + 1] = { "all", { "dismiss", { "all" } } } end
	return raise, dismiss, account
end

local function wheel_items(world)
	local raise, dismiss, account = kind_items(world)
	local labels, entries = {}, {}
	local function add(label, entry)
		labels[#labels + 1] = label
		entries[#entries + 1] = entry
	end
	local function group(verb, items, kinds)
		if kinds > FOLD_OVER then
			add(verb .. " ...", { "menu", { verb } })
		else
			for _, it in ipairs(items) do add(verb .. " " .. it[1], it[2]) end
		end
	end
	group("Raise", raise, #raise)
	add(string.format("Raging Spirits (%d %% mana)", setting("spirit_mana_pct")), { "spirits", {} })
	add(account and minions.aside:by_command(account) and "Come back" or "Gather", { "gather", {} })  -- Gather ends an aside
	add("Attack", { "attack", {} })
	group("Dismiss", dismiss, #dismiss > 1 and #dismiss - 1 or #dismiss)  -- "all" is no kind
	return labels, entries
end

-- The second wheel behind "Raise ..." or "Dismiss ...": the kinds as they are when it opens, picked with a click.
local menu_entries = {}
local function picked_menu(world, choice)
	pending = choice and menu_entries[choice] or nil
end

local function open_menu(world, verb)
	local raise, dismiss = kind_items(world)
	local labels, entries = {}, {}
	for _, it in ipairs(verb == "Raise" and raise or dismiss) do
		labels[#labels + 1] = it[1] == "all" and "All" or it[1]
		entries[#entries + 1] = it[2]
	end
	menu_entries = entries
	if #labels > 0 then emf.wheel(verb, labels, "", picked_menu) end
end

-- The same for a wheel with rings: the kinds to raise are one entry with a ring of its own, and so are the kinds to
-- dismiss (no second wheel). Returns the entries for emf.wheel and emf.wheel_section and what each pick does by its path.
local function wheel_tree(world)
	local raise, dismiss, account = kind_items(world)
	local tree, does = {}, {}
	local function leaf(list, at, label, entry)
		list[#list + 1] = label
		does[at .. #list] = { entry = entry, label = label }
	end
	local function group(verb, items)
		if #items == 1 then
			leaf(tree, "", verb .. " " .. items[1][1], items[1][2])
		elseif #items > 1 then
			local g = { label = verb }
			tree[#tree + 1] = g
			local at = #tree .. ","
			for _, it in ipairs(items) do leaf(g, at, it[1] == "all" and "All" or it[1], it[2]) end
		end
	end
	group("Raise", raise)
	leaf(tree, "", string.format("Raging Spirits (%d %% mana)", setting("spirit_mana_pct")), { "spirits", {} })
	leaf(tree, "", account and minions.aside:by_command(account) and "Come back" or "Gather", { "gather", {} })
	leaf(tree, "", "Attack", { "attack", {} })
	group("Dismiss", dismiss)
	return tree, does
end

local function publish(world)
	if rings() then
		local tree, does = wheel_tree(world)
		tree_does = does
		local t = now(world)
		local seen = {}
		for _, d in pairs(does) do
			recent[d.label] = { entry = d.entry, at = t, twice = seen[d.label] }  -- twice: the label alone does not say which
			seen[d.label] = true
		end
		for l, r in pairs(recent) do
			if t - r.at > 120 or t < r.at then recent[l] = nil end
		end
		emf.wheel_section(GROUP, "Undead", setting("shared_wheel") and tree or nil, picked)
		return tree
	end
	tree_does = {}
	local labels, entries = wheel_items(world)
	wheel_entries = entries
	local t = now(world)
	for i, l in ipairs(labels) do recent[l] = { entry = entries[i], at = t } end
	for l, r in pairs(recent) do
		if t - r.at > 120 or t < r.at then recent[l] = nil end  -- old, or the clock restarted
	end
	if setting("shared_wheel") then
		emf.wheel_section(GROUP, "Undead", labels, picked)
	else
		emf.wheel_section(GROUP, "Undead", nil)
	end
	return labels
end

emf.on_key("wheel_key", function(world)
	if not world:is_server() then
		emf.notify("The summoning wheel works in a world you host; in someone else's game type /necromancer in the chat.")
		return
	end
	local labels = publish(world)
	if setting("shared_wheel") then
		emf.wheel_group(GROUP, "Summons", emf.setting("wheel_key"))
	else
		own_entries, own_does = wheel_entries, tree_does
		emf.wheel("Undead", labels, emf.setting("wheel_key"), picked_own)
	end
end)

-- The host's own undead on screen: "Undead: Skeletons 2/3, Liches 1/1, Spirits 2"; the wheel section kept current.
local next_hud = 0
local function update_hud(world)
	local t = now(world)
	if t < next_hud and next_hud - t <= 1 then return end  -- once a second (a clock that restarted updates at once)
	next_hud = t + 1
	local account = world:account(emf.local_player())
	local parts = {}
	if account then
		local had = minions:summary(account, true)
		if had ~= "" then parts[#parts + 1] = had end
		local sp = spirits:count(account)
		if sp > 0 then parts[#parts + 1] = string.format("Spirits %d", sp) end
	end
	local title = account and minions.aside:is_aside(account) and "Undead (aside): " or "Undead: "
	local text = #parts > 0 and (title .. table.concat(parts, ", ")) or ""
	emf.hud("out", text, "bottom_left")
	publish(world)
end

emf.on_event("HitEvent", function(world, e)
	minions:on_hit(world, e.rootSourceId, e.targetId)
	local caster = spirits:account_of(e.rootSourceId)
	if caster then minions:credit(world, caster, e.targetId) end
	if e.rootSourceId ~= 0 and e.rootSourceId ~= e.targetId and world:get("PlayerState", e.targetId) then
		last_hit[e.targetId] = { id = e.rootSourceId, at = now(world) }
	end
end)

emf.on_event("EntityDiedEvent", function(world, e)
	minions:on_died(e.deadEntityId)
	spirits:on_died(e.deadEntityId)
end)

emf.on_tick(function(world)
	if not world:is_server() then return end
	minions:step(world)
	spirits:step(world)
	if pending then
		local action, args = pending[1], pending[2]
		pending = nil
		if action == "menu" then
			open_menu(world, args[1])
		else
			local player = emf.local_player()
			emf.notify(actions[action](world, player, world:account(player), args))
		end
	end
	update_hud(world)
end)
