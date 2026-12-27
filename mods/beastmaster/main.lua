-- Beastmaster: tame wild beasts, keep them in a collection, call them to fight beside you.
-- Tests: tests/test_beastmaster.cpp.
local species = require("species")
local roster = require("roster")
local modes = require("modes")
local tame_mod = require("tame")
local pack_mod = require("pack")
local aim = require("aim")
local health_mod = require("health")
local wild_mod = require("wild")
local replace_mod = require("replace")
local rare_mod = require("rare")
local loyalty = require("loyalty")
local slots = require("slots")
local stable_mod = require("stable")
local home_mod = require("home")
local finds_mod = require("finds")
local live_mod = require("live")
local tips_mod = require("tips")
local welcome_mod = require("welcome")
local notes_mod = require("notes")
local effects_mod = require("effects")
local training_mod = require("training")
local grounds_mod = require("grounds")
local breeding_mod = require("breeding")
local forecast = require("forecast")
local journal = require("journal")
local milestones_mod = require("milestones")
local window_mod = require("beasts_window")
local nature = require("nature")
local care = require("care")
local abilities = require("abilities")
local talents = require("talents")
local wire = require("wire")
local remote_mod = require("remote")
local client_mod = require("client")
local beast_line = require("beast_line")
local markers_mod = require("markers")
local track_mod = require("track")
local riding_mod = require("riding")
local sharing_mod = require("sharing")
local perf = require("perf")
local census_mod = require("census")
local orders_mod = require("orders")

emf.emits({ "StartGuardingEvent" })

local beasts = roster.new()  -- every player's collection, kept with the world
local loaded = false          -- the world's data has arrived (saving before that could overwrite it)
local last_hit = {}           -- player entity -> {id, at}: what hit them last (attack's choice without a crosshair target)
local looks_after             -- treats and armour (care.lua, made below)
local taming                  -- the taming channels (made below; reset with each world)
local window                  -- the Beasts window (made below)
local on_first_stable         -- the world's first stable was found or marked (made below)
local on_stables_changed      -- the reported stables changed (made below: saved)
local at_stable_open          -- a player pressed E at a stable's prompt (made below)
local offered = {}             -- account -> {from, beast, at, giver}: a beast offered to them (reset with each world)
local release_asked = {}      -- account -> {name, at}: a release by chat asked once (reset with each world)
local next_hud = 0            -- when the HUD line is written next (reset with each world: the clock may restart)
local remote                  -- the screens of players who joined, sent to their games (made below)
local client                  -- on a joined player's game: what the server's Beastmaster sends (made below)

local function setting(key)
	return emf.setting(key)
end

-- the messages for the player at this game (as `text`; only their own game's)
local notes = notes_mod.new({ setting = setting, hud = function(...) emf.hud(...) end, notify = function(t) emf.notify(t) end })

-- A note for a player: on screen for the host and for a player who joined with Beastmaster on their game (a message),
-- else a chat line. `news`: it can wait until the message before it was read (notes.lua).
local function tell(world, player, text, news)
	if player == emf.local_player() then
		notes:add(text, news)
	elseif not (remote and remote:note(world, player, text, news)) then
		emf.tell(world, player, text)
	end
end

local saving = {}  -- step: a world step is under way; due: something in it is to be saved (a save writes a file: once a step);
                   -- now: the time in it (asked once)
local function now(world)
	return saving.now or world:tick() / 60
end

-- `text`, a message about the new beast `b`, and the journal's news when it is the first of its kind its owner has.
local function news(text, account, b, player)
	return journal.news(require("words").of(player, account), text, beasts:kinds(account), b.first)
end

-- the players and creatures of the server world, found a slice of entities per step (census.lua)
local census = census_mod.new({ now = now })
local function players_now(world) return census:players(world) end
local creatures = {  -- the creatures near a place, near some places, near `player` (all of them while their place is not known)
	near = function(world, x, z, range) return census:creatures(world, x, z, range) end,
	by = function(world, points, range) return census:creatures_by(world, points, range) end,
	at = function(world, player, range)
		local x, _, z = world:position(player or 0)
		return census:creatures(world, x, z, x and range)
	end,
}

-- the stables in the world (built ones and the host's marks; the marks are kept with the world)
local stables = stable_mod.new({ now = now, log = emf.log, on_found = function(world) on_first_stable(world) end,
	ruled = function() return beasts:stabled() end,
	on_open = function(world, player, entity) at_stable_open(world, player, entity) end,
	on_change = function(world) on_stables_changed(world) end,
	entities = function(...) return census:search(...) end })

-- The level of a player's character.
local function level_of(world, player)
	local l = player and world:get("Level", player)
	return l and l.dataStorage and l.dataStorage[1] or 0
end

-- How many beasts `player` may have out at once: their active slots; nil while their level cannot be read (0: a
-- player who just joined or loaded).
local function open_slots(world, player)
	local level = level_of(world, player)
	if level <= 0 then return nil end
	return slots.unlocked(level, setting)
end

local newcomer = {}  -- a new player's first hour: first (first_tame.lua), parts (missing.lua), rules_news (made below)

-- Why one more beast cannot stay: "you can have 1 beast out, 2 from level 10". `active`: how many active ones.
function newcomer.room(say, world, player, active)
	local level = level_of(world, player)
	local n, _, more = slots.unlocked(level, setting), slots.next(level, setting)
	local room = active and say.n(n, "you can have {n} active beast", "you can have {n} active beasts")
		or say.n(n, "you can have {n} beast out", "you can have {n} beasts out")
	return more and say("{room}, {n} from level {level}", { room = room, n = n + 1, level = more }) or room
end

local training  -- the beasts in training at a Training Grounds (made below; save() writes its lines)
local breeding  -- the pairs and the young ones at a Breeding Den (made below; save() writes its lines)
local milestones  -- the collectors' goals (made below; save() writes its lines)
local bag  -- the pack llama's bag (bag.lua, made below)
function newcomer.tell(world, player, text) tell(world, player, text, true) end  -- news: what can wait
local function save()
	if not loaded then return end
	if saving.step then
		saving.due = true
		return
	end
	local text = beasts:serialize()
	for _, more in ipairs({ stables:serialize(), training and training:serialize() or "",
		training and training.trials and training.trials:serialize() or "", breeding and breeding:serialize() or "",
		bag and bag:serialize() or "", milestones and milestones:serialize() or "", newcomer.parts and newcomer.parts:serialize() or "",
		saving.left and saving.left:serialize() or "" }) do
		if more ~= "" then text = text ~= "" and (text .. "\n" .. more) or more end
	end
	emf.save_world_data(text)
end
on_stables_changed = function() save() end

-- tougher beasts, watched from their spawn: a wild one by its species' health_mul (the wild bear: 2.5x health), a
-- tamed one by its role and loyalty (`mul`)
local health = health_mod.new()
local function spawned(world, id, sp, mul)
	health:watch(world, id, sp, mul)
end

-- the markers over the players' beasts and on the world's stables (1.16)
local markers = markers_mod.new({ setting = setting, now = now })

-- the beasts out in the world
local stable_do = {}  -- the stable's actions (filled below); each returns what it did
local home  -- the beasts at home in a Large Stable (made below)
local trainees  -- the beasts in training shown at their Training Grounds (made below)
local denned  -- the pairs and the young ones shown at their Breeding Den (made below)
-- the pack llama's bag (bag.lua): kept with the world, put back when it comes
bag = require("bag").new({
	now = now,
	players = players_now,
	tell = tell,
	save = function() save() end,
})
local riding = nil  -- the beasts being ridden (made below)
-- the game's own effects at a creature: blood, poison, a gain
local effects = effects_mod.new({ setting = setting, log = function(text) emf.log(text) end })
local function show(world, what, id) effects:show(world, what, id) end

stable_do.deeds = require("deeds")
function stable_do.day() return training.trials.day.day end
-- `b` of `account` did `what` (deeds.lua); its owner hears of a title. The caller saves.
function stable_do.deed(world, account, b, what)
	local new = stable_do.deeds.add(b, what)
	if #new == 0 then return end
	local owner = players_now(world)[account]
	if owner then newcomer.tell(world, owner, stable_do.deeds.news(require("words").of(owner, account), b, new)) end
	if b.entity then show(world, "joy", b.entity) end
end

local pack = pack_mod.new({
	show = show,
	deed = stable_do.deed,
	ridden = function(id) return riding:has(id) end,
	taming = function(id) return taming:has(id) end,
	riding = function(player) return riding:of(player) ~= nil end,
	absorb = function(world, id, e, change) looks_after:absorb(world, id, e, change) end,
	bag = bag,
	animal = function(world, id) return tame_mod.species_of(world, id) ~= nil end,  -- a wild animal (Hunter)
	census = census,
	searching = function() return stables.walk ~= nil end,
	setting = setting,
	now = now,
	tell = tell,
	beasts = function() return beasts end,
	save = save,
	on_spawn = spawned,
	mode = function(account, beast) return beasts:mode(account, beast) end,
	slots = open_slots,
	busy = function(b) return breeding:busy_text(b) ~= nil end,
	trial = function(account) return training.trials:of(account) ~= nil end,
	stabled = function() return beasts:stabled() end,
	leave_home = function(world, b)
		home:leave(world, b)
		trainees:leave(world, b)
		denned:leave(world, b)
		training:back(b)  -- called: its training ends
	end,
	at_home = function(id) return home:has(id) or trainees:has(id) or denned:has(id) end,
	apart = function(id) return training.trials:has(id) end,
})
local sharing  -- the beasts lent to friends (made below)
riding = riding_mod.new({
	began = function(world, id, ride) sharing:began(world, id, ride) end,
	ended = function(world, id, ride) sharing:ended(world, id, ride) end,
	api = emf.libraries,
	now = now,
	tell = tell,
	level = function(b) return loyalty.level(b.points or 0, setting("loyalty_pace")) end,
})
sharing = sharing_mod.new({
	ids = function() return pack.ids end,
	pack = function() return pack end,
	riding = function() return riding end,
	setting = setting,
	now = now,
	tell = tell,
	creatures = creatures.near,
	save = save,
})
-- the bag follows only the account's pack llama out in the world (a fallen one, or an id taken by something else, not)
bag.env.owns = function(id, account)
	local e = pack.ids[id]
	return e ~= nil and e.account == account and e.beast ~= nil and species.is_carrier(e.beast.species)
end

-- what the beasts at home bring
local finds = finds_mod.new({ setting = setting, tell = newcomer.tell, save = function() save() end,
	beasts = function() return beasts end,
	homes = function() return stables:homes() end,
	present = function() return pack.present end,
	at_home = function(b)
		return not (b.out or b.young or b.training or b.rest > 0 or breeding:den_of(b))
	end,
	shown = function(account)
		for _, e in pairs(home.at) do
			if e.account == account and not e.key.own then return true end  -- (one at its own place may be out of reach)
		end
		return false
	end,
	bait = function(sp) return taming:bait(sp) end })

-- what a new player is told, once each
local tips = tips_mod.new({ setting = setting, tell = newcomer.tell, save = function() save() end,
	beasts = function() return beasts end,
	present = function() return pack.present end,
	near = function(world, player)
		local x, y, z = world:position(player)
		if not x then return nil end
		for _, id in ipairs(creatures.near(world, x, z, tips_mod.NEAR_M)) do
			local ex, ey, ez = world:position(id)
			if ex and (ex - x) ^ 2 + (ey - y) ^ 2 + (ez - z) ^ 2 <= tips_mod.NEAR_M ^ 2 then
				local sp = tame_mod.species_of(world, id)
				if sp and not sp.small and not sp.legend and (emf.health(world, id) or 0) > 0 then return sp end  -- rats are everywhere
			end
		end
	end,
	bait = function(sp, say)
		local item = taming:bait(sp)
		return item and care.food_word(item, say)
	end,
	carries = function(world, player, b) return riding:refusal(world, player, b) == nil end,
	host = function(player) return player == emf.local_player() end,
})

-- what a player hears when they come: what they missed, and how things stand at home
local welcome = welcome_mod.new({ setting = setting, tell = newcomer.tell, save = function() save() end,
	beasts = function() return beasts end,
	present = function() return pack.present end,
	ready = function(world, player) return level_of(world, player) > 0 end,
	pairs = function() return breeding.pairs end,
	finds = function(account, all) return finds:count(account, all) end,
})
-- the collectors' goals and their small rewards
milestones = milestones_mod.new({ setting = setting, now = now, tell = newcomer.tell, save = function() save() end,
	beasts = function() return beasts end,
	present = function() return pack.present end,
	ready = function(world, player) return level_of(world, player) > 0 end,
	trials = function(account) return training.trials:won(account) end,
})
local function missed(account, text) welcome:missed(account, text) end

-- the beasts with a place of their own in the base
stable_do.live = live_mod.new({ setting = setting, now = now, tell = tell, missed = missed, save = function() save() end,
	beasts = function() return beasts end,
	altars = function() return stables.altars end,
	present = function() return pack.present end,
	narrow = function(world, player) return pack.sidestep:narrow(world, player, player) end,
	on_ground = function(world, player) return not pack.aside:in_air(player, now(world)) end,
	away = function(b)
		local mark = require("words").mark
		return breeding:den_of(b) and mark("the Breeding Den") or b.training and mark("the Training Grounds") or nil
	end,
})

home = home_mod.new({
	live = stable_do.live,
	narrow = function(world, id, player) return pack.sidestep:narrow(world, id, player) end,
	show = show,
	dawn = function() finds:dawn() end,
	collect = function(world, player, account) return finds:collect(world, player, account) end,
	now = now,
	setting = setting,
	beasts = function() return beasts end,
	homes = function() return stables:homes() end,
	present = function() return pack.present end,
	log = emf.log,
	on_spawn = spawned,
	tell = tell,
	gain = function(world, account, b) pack:gain(world, { account = account, beast = b }) end,
	others = function(id) return pack.ids[id] ~= nil or trainees:has(id) or denned:has(id) end,
	elsewhere = function(b) return breeding:den_of(b) ~= nil end,
	apart = function(id) return training.trials:has(id) end,
	grown = function(b) return breeding_mod.size(b, setting("growing_hours")) end,
	creatures_by = creatures.by,
	creatures_ready = function() return census:ready() end,
	kept = function() save() end,
})

-- the scenes among them
home.together = require("together").new({ setting = setting, show = show,
	present = function() return pack.present end,
	narrow = function(world, id, player) return pack.sidestep:narrow(world, id, player) end,
	young = function() return denned.at end,
	den = function(key) return denned.by_key[key] end,
}, home)

-- the beasts in training at a Training Grounds (1.21, the beasts pack's)
training = training_mod.new({
	now = now,
	setting = setting,
	beasts = function() return beasts end,
	grounds = function() return stables:grounds() end,
	sure = function(since) return stables:sure(since) end,
	present = function() return pack.present end,
	gain = function(world, account, b) pack:gain(world, { account = account, beast = b }) end,
	tell = tell,
	missed = missed,
	save = save,
	log = emf.log,
})

-- the beasts in training shown on their Training Grounds (1.21): the place module home.lua with the grounds' scenes
trainees = home_mod.new({
	now = now,
	setting = setting,
	beasts = function() return beasts end,
	homes = function() return {} end,
	present = function() return pack.present end,
	log = emf.log,
	on_spawn = spawned,
	tell = tell,
	gain = function(world, account, b) pack:gain(world, { account = account, beast = b }) end,
	others = function(id) return pack.ids[id] ~= nil or home:has(id) or denned:has(id) end,
	creatures_by = creatures.by,
	creatures_ready = function() return census:ready() end,
	kept = function() save() end,
}, grounds_mod.place(function() return training.trials:quiet(stables:grounds()) end, function() return training:room() end,
	function(h) return training:key_of(h) end))

-- the trials at a Training Grounds (kept in `training`: this file is near Lua's limit of locals)
training.trials = require("trials").new({
	now = now,
	setting = setting,
	tell = tell,
	save = function() save() end,
	log = emf.log,
	beasts = function() return beasts end,
	present = function() return pack.present end,
	grounds = function() return training.known end,
	altars = function() return stables.altars end,
	ids = function() return pack.ids end,
	posted = function(b) return pack.posts[b] end,
	level = level_of,
	send = function(world, account, target)
		if now(world) >= (pack.heel[account] or 0) then pack:attack(world, account, target, "trial") end
	end,
	gain = function(world, account, b) pack:gain(world, { account = account, beast = b }) end,
	deed = stable_do.deed,
	spawned = function(world, id, mul) spawned(world, id, nil, mul) end,
	show = show,
})

-- the pairs and the young ones at a Breeding Den (the beasts pack's), and them shown there
breeding = breeding_mod.new({
	now = now,
	setting = setting,
	beasts = function() return beasts end,
	dens = function() return stables:dens() end,
	sure = function(since) return stables:sure(since) end,
	news = news,
	present = function() return pack.present end,
	place_free = function(world, account, player) return stable_do.place_free(world, account, player) end,
	pay = function(world, player, account, b, count, done, failed)
		local food = stable_do.treat_food(b)
		return looks_after:pay(world, player, account, b, food, care.food_word(food, require("words").of(player, account)), count, done, failed)
	end,
	born = function(world, account, a, b, young)
		stable_do.deeds.came(young, stable_do.day())
		stable_do.deed(world, account, a, { young = 1 })
		stable_do.deed(world, account, b, { young = 1 })
	end,
	rest_less = function(account) return milestones:sum(account, "rest") end,
	refund = function(world, player, b, count)
		local ok, drop = pcall(emf.give, world, player, stable_do.treat_food(b), count)
		return ok and drop ~= 0
	end,
	ready = function(world, player) return level_of(world, player) > 0 end,
	tell = tell,
	missed = missed,
	save = function() save() end,
	log = emf.log,
	changed = function(world, b)
		home:leave(world, b)
		denned:leave(world, b)
	end,
})
denned = home_mod.new({
	now = now,
	setting = setting,
	beasts = function() return beasts end,
	homes = function() return {} end,
	present = function() return pack.present end,
	log = emf.log,
	on_spawn = spawned,
	tell = tell,
	gain = function(world, account, b) pack:gain(world, { account = account, beast = b }) end,
	others = function(id) return pack.ids[id] ~= nil or home:has(id) or trainees:has(id) end,
	grown = function(b) return breeding_mod.size(b, setting("growing_hours")) end,
	creatures_by = creatures.by,
	creatures_ready = function() return census:ready() end,
	kept = function() save() end,
	apart = function(id) return training.trials:has(id) end,
}, breeding:place())

-- what a reload of this script would leave in the world
saving.left = require("left").new({ log = emf.log,
	homes = function() return { home, trainees, denned } end,
	out = function() return pack.ids end,
	tamings = function() return taming:tamings() end,
	let_go = function(world, gone) pack:let_go(world, gone) end,
	marks = function()
		local out = {}
		local function mark(id, p) out[#out + 1] = { id = id, x = p.x, y = p.y, z = p.z } end
		for p, id in pairs(stable_do.live.marks) do mark(id, p) end
		for _, post in pairs(pack.posts) do
			if post.mark then mark(post.mark, post) end
		end
		for _, t in pairs(trainees.place_state.targets or {}) do mark(t.id, t) end
		return out
	end,
})

-- rare wild bears, aurochs and snakes (with their content packs)
local wild = wild_mod.new({ setting = setting, now = now, on_spawn = spawned, players = players_now,
	altars = function() return stables.altars end })

-- our animals now and then in place of the game's wolves, sabretooths and goats (the wilds pack); taming asks it first
-- (the server cannot tell its fox from a wolf by anything else)
local replace = replace_mod.new({ setting = setting, now = now, on_spawn = spawned, players = players_now,
	creatures_since = function(world, since) return census:creatures_since(world, since) end,
	altars = function() return stables.altars end,
	alpha_near = function(world, player, sp, x, z)
		local px, _, pz = world:position(player)
		if not px then return end
		local say = require("words").of(player, world:account(player))
		local it = { n = math.floor(math.sqrt((x - px) ^ 2 + (z - pz) ^ 2) + 0.5), way = say.known(track_mod.way(px, pz, x, z)),
			kind = species.word(sp, say) }
		if sp.legend then
			it.name, it.kind, it.item = species.name(sp, say), species.a(sp, say), care.food_word(taming:bait(sp), say)
			tell(world, player, say("{name} is near, {n} m to the {way}: {kind}. Only food wins it over ({item}).", it))
			return
		end
		tell(world, player, say("An alpha {kind} is near, {n} m to the {way}: bigger and tougher than its kind. Tamed, it stays " ..
			"big and has a good quirk.", it))
	end })
tame_mod.known = function(world, id)
	if training.trials:has(id) then return false end  -- a trial's foe: no beast to tame, track or feed
	return replace:species_of(world, id)
end

-- the scent a beast has of a wild animal
local tracking = track_mod.new({ setting = setting, now = now, tell = tell,
	level = function(b) return loyalty.level(b.points or 0, setting("loyalty_pace")) end,
	species_of = function(world, id) return tame_mod.species_of(world, id) end,
	ridden = function(id) return riding:has(id) end,
	creatures = creatures.near })

-- the slayer's bonus for a wild rare snake
local rare = rare_mod.new({ players = players_now })

-- The beasts without a nature (a save from before 1.27.0, or tamed while the setting was off) get theirs; their owners
-- hear it once, when they are in the world.
local natured = {}  -- account -> how many of its beasts just got a nature (until its player is told)
local natured_new = false  -- not saved yet
local function give_natures()
	nature.on = setting("natures") ~= false
	if not nature.on then return end
	for _, account in ipairs(beasts:accounts()) do
		for _, b in ipairs(beasts:list(account)) do
			if nature.roll(b) then natured[account] = (natured[account] or 0) + 1; natured_new = true end
		end
	end
end
local function tell_natures(world)
	if natured_new then
		natured_new = false
		save()
	end
	if not next(natured) then return end
	for account, player in pairs(players_now(world)) do
		local n = natured[account]
		if n and welcome:greeted(account) then
			natured[account] = nil
			newcomer.tell(world, player, require("words").of(player, account).n(n, "Your beast has a nature now: see it on its card at a stable.",
				"Your {n} beasts have a nature now: see it on its card at a stable."))
		end
	end
end

emf.on_world_data(function(world, text)
	natured, natured_new = {}, false
	saving.step, saving.due = false, false
	beasts = roster.parse(text)
	require("words").recall(beasts.langs)
	stables:load(text)
	training:load(text)
	training.trials:load(text)
	stable_do.deeds.follow(beasts, stable_do.day())
	saving.left:load(text)
	breeding:load(text)
	bag:load(text)
	milestones:load(text)
	newcomer.parts:load(text)
	newcomer.first:reset()
	newcomer.rules_news = nil
	give_natures()
	care.follow(setting)
	abilities.follow(setting)
	looks_after:reset()
	window:reset()
	if remote then
		remote:reset()
		remote.env.orders_page:reset()  -- the host's own
	end
	release_asked = {}
	offered = {}
	census:reset()
	pack:reset()
	riding:reset()
	sharing:reset()
	markers:reset()
	tracking:reset()
	home:reset()
	stable_do.live:reset()
	finds:reset()
	tips:reset()
	welcome:reset()
	notes:clear()
	effects:reset()
	trainees:reset()
	denned:reset()
	health:reset()
	wild:reset()
	replace:reset()
	rare:reset()
	taming:reset()
	last_hit = {}
	next_hud = 0
	loaded = true
end)

-- A player who joins counts at once (the census finds them at its next pass too). Both are false on an older core.
if emf.on_player_joined then emf.on_player_joined(function(world, p) census:on_joined(p.account, p.player) end) end
if emf.on_player_left then emf.on_player_left(function(world, p) census:on_left(p.account) end) end

local as_player = nil  -- beastmaster.as: the player a word runs as (who answers them while it runs)

-- Who a command is for: the player beastmaster.as names, the player who typed it in the chat, else the host. Returns
-- entity, account text, and the say (words.lua) for them.
local function who(world)
	local s, player, account = emf.sender(), nil, nil
	if as_player then
		player, account = as_player, world:account(as_player)
	elseif s and s.chat then
		player, account = s.entity, s.account
	else
		player = emf.local_player()
		account = player and world:account(player) or nil
	end
	return player, account, require("words").of(player, account)
end

-- The players' commands are also words of the bare /beastmaster (players who joined type "/beastmaster call Wolf").
local words, word_list = {}, {}
local function command(word, help, fn)
	emf.command(word, help, fn, { players = true })
	words[word] = fn
	word_list[#word_list + 1] = word
end

local function loyalty_of(b)
	return loyalty.level(b.points, setting("loyalty_pace"))
end

local function state_text(b, aside, say)
	local rest = b.rest > 0 and { time = string.format("%d:%02d", math.floor(b.rest / 60), math.floor(b.rest % 60)) }
	if b.out and rest then return say("rests {time}, then comes back", rest) end  -- it fell and comes back by itself (back_after_rest)
	if b.out and aside then return say("aside") end
	if b.out then
		if b.entity and riding:has(b.entity) then return say("out, ridden") end
		local post = pack:posted(b)
		return post == "stay" and say("out, stays") or post == "guard" and say("out, guards") or say("out")
	end
	local bred = breeding:state(b, say)
	if bred then return bred end
	if b.training then return rest and say("rests {time}, training", rest) or say("training") end
	return rest and say("rests {time}", rest) or say("at home")
end

-- The pack beasts (species carrier) an account has: outside the collection's count, a slot of their own.
local function carrier_count(account)
	local n = 0
	for _, x in ipairs(beasts:list(account)) do
		if species.is_carrier(x.species) then n = n + 1 end
	end
	return n
end

local function active_count(account)
	local n = 0
	for _, x in ipairs(beasts:list(account)) do
		if x.active then n = n + 1 end
	end
	return n
end

-- The beasts in the stable: all but the active ones once the world has a stable (it holds milestones:places of them, collection_max and more);
-- before that the whole collection.
local function stored_count(account)
	return #beasts:list(account) - carrier_count(account) - (beasts:stabled() and active_count(account) or 0)
end

-- How many beasts `player` may have in all: milestones:places in the stable besides the active ones (before a stable,
-- the same number). `joins_active`: a new beast takes a free active slot when there is one (a tame).
local function collection_cap(world, player, account, joins_active)
	local max = milestones:places(account) + carrier_count(account)  -- a pack beast is not counted
	if not beasts:stabled() then return max end
	local active = active_count(account)
	local free = (joins_active and active < (open_slots(world, player) or math.huge)) and 1 or 0
	return max + active + free
end

-- ---- the stable's actions (the Beasts window, and the chat for players who joined); each returns what it did ----

-- Whether the stable has a place for one more beast (a young one).
function stable_do.place_free(world, account, player)
	return #beasts:list(account) < collection_cap(world, player, account, false)
end

-- The say (words.lua) for an account's player.
function stable_do.say(world, account) return require("words").of(pack:owner(world, account), account) end

-- No room for one more beast: what to do about it.
function stable_do.full(say, account)
	local max = milestones:places(account)
	if beasts:stabled() then return say("Your stable is full ({n} beasts): release one at a stable first.", { n = max }) end
	return say("You have {n} beasts, the most without a stable: build one for more room.", { n = max })
end

function stable_do.make_active(world, account, player, b)
	local say, it = require("words").of(player, account), { name = b.name }
	if species.is_carrier(b.species) then return say("{name} has a slot of its own: call it any time.", it) end
	if b.active then return say("{name} is active already.", it) end
	local busy = breeding:busy_text(b, say)
	if busy then return busy end
	if active_count(account) >= (open_slots(world, player) or 1) then return say("No free active slot: store a beast first.") end
	b.active = true
	save()
	local hint = pack.tactics:hint(say, account, b)
	return say("{name} is active.", it) .. (hint and " " .. say("Out together: {tactics}.", { tactics = hint }) or "")
end

function stable_do.store(world, account, b)
	local say, it = stable_do.say(world, account), { name = b.name }
	if not b.active then return say("{name} is in the stable already.", it) end
	local max = milestones:places(account)
	if stored_count(account) >= max then
		return say("Your stable is full ({n} beasts): release one first.", { n = max })
	end
	b.active = false
	if b.out then pack:dismiss(world, account, b) end
	save()
	return say("{name} goes to the stable.", it)
end

function stable_do.release(world, account, b, player)
	breeding:part(world, b)
	denned:leave(world, b)
	pack:release(world, account, b)
	if species.is_carrier(b.species) then bag:release(world, account, player) end  -- what it carried goes to its owner
	return stable_do.say(world, account)("{name} is gone: you let it go.", { name = b.name })
end

-- A talent point spent on `b` (talent `t`).
function stable_do.spend(say, world, account, b, t)
	local ok, said = talents.spend(say, b, t, setting("loyalty_pace"))
	if ok then
		pack:retalent(world, b)
		save()
	end
	return said
end

-- Every talent point of `b` back, free.
function stable_do.reset_talents(world, account, b)
	local say = stable_do.say(world, account)
	if talents.spent(b) == 0 then return say("{name} has no talent points spent.", { name = b.name }) end
	talents.reset(b)
	pack:retalent(world, b)
	save()
	return say.n(talents.points(b, setting("loyalty_pace")), "{name}'s talents are reset: {n} point to spend.",
		"{name}'s talents are reset: {n} points to spend.", { name = b.name })
end

-- Treats and armour (care.lua); `key`: "treat", "repair" or "armour.<tier>". Nil: the answer comes as a message.
looks_after = care.new({
	show = show,
	setting = setting,
	now = now,
	tell = tell,
	owner = function(world, account) return pack:owner(world, account) end,
	accounts = function() return beasts:accounts() end,
	list = function(account) return beasts:list(account) end,
	has = function(account, b)
		for _, x in ipairs(beasts:list(account)) do
			if x == b then return true end
		end
		return false
	end,
	save = function() save() end,
	changed = function(world, b) pack:retalent(world, b) end,
	bait = function(sp) return sp and taming:bait(sp) end,
	happy_more = function(account) return milestones:sum(account, "treats") * 60 end,
})
function stable_do.treat_food(b)
	local sp = species.by_id(b.species)
	return sp and taming:bait(sp) or care.TREAT
end
function stable_do.care(world, player, account, b, key)
	if key == "treat" then return looks_after:treat(world, player, account, b) end
	if key == "repair" then return looks_after:repair(world, player, account, b) end
	return looks_after:wear(world, player, account, b, tonumber(key:match("%d+")))
end

-- Ends the pair `b` is in.
function stable_do.part(world, account, b)
	local other, say = breeding:part(world, b), stable_do.say(world, account)
	return other and say("{name} and {other} are not paired any more.", { name = b.name, other = other.name })
		or say("{name} is not paired.", { name = b.name })
end

-- Why `b` cannot be retrained now, or nil.
function stable_do.retrain_refused(say, b)
	if not nature.text(say, b) then return say("{name} has no nature.", { name = b.name }) end
	if loyalty.level(b.points, setting("loyalty_pace")) <= 1 then
		return say("{name} needs loyalty 2 or more: retraining costs one.", { name = b.name })
	end
	local wait = nature.retrain_wait(b, os.time())
	if wait > 0 then return say("{name} was retrained lately: again in {n} h.", { name = b.name, n = math.ceil(wait / 3600) }) end
	return nil
end

-- A new nature for `b`, for one loyalty.
function stable_do.retrain(say, world, account, b)
	local why = stable_do.retrain_refused(say, b)
	if why then return why end
	local pace = setting("loyalty_pace")
	b.points = loyalty.points_for(loyalty.level(b.points, pace) - 1, pace)
	nature.reroll(b, os.time())
	pack:retalent(world, b)
	save()
	return say("{name} is at loyalty {n} now.", { name = b.name, n = loyalty.level(b.points, pace) }) .. " " .. nature.text(say, b) .. "."
end

-- the Beasts window (the host, at a stable)
local STABLE_REACH_M = 4  -- E opens the window with a stable under the crosshair this close
local actions = {}  -- each returns the text to show (a command's reply, a note after a wheel pick or a window click)
local window_env = {
	setting = setting,
	now = now,
	milestones = milestones,
	host = function(player) return player == emf.local_player() end,
	beasts = function() return beasts end,
	level = level_of,
	state = function(b, account, say) return state_text(b, pack:is_aside(account), say) end,
	mode = function(account, beast) return beasts:mode(account, beast) end,
	teams = function(say, world, account, b) return pack.tactics:lines(say, world, account, b) end,
	team_hint = function(say, account, b) return pack.tactics:hint(say, account, b) end,
	wind_left = function(world, b) return pack.fight:wind_left(world, b) end,
	make_active = stable_do.make_active,
	store = stable_do.store,
	release = stable_do.release,
	spend = stable_do.spend,
	reset_talents = stable_do.reset_talents,
	retrain = stable_do.retrain,
	retrain_refused = stable_do.retrain_refused,
	care = function(world, account, player, b, key) return stable_do.care(world, player, account, b, key) end,
	treat_food = function(b) return stable_do.treat_food(b) end,
	job_button = function(say, b) return finds:button(say, b) end,
	day = stable_do.day,
	title = function(b, say)
		local said = stable_do.deeds.step(say, b)
		save()
		return said
	end,
	next_job = function(say, b) return finds:send(say, b) end,
	mode_button = function(say, account, b) return modes.button(say, b, beasts:mode(account)) end,
	next_mode = function(world, account, b) return actions.own_mode(world, account, b, modes.next(b.mode)) end,
	share_button = sharing_mod.button,
	live_button = live_mod.button,
	live_back = function(say, b) return stable_do.live:back(say, b) end,
	share = function(world, account, b, on) return sharing:set(world, account, b, on) end,
	can_breed = function() return setting("breeding") ~= false and #breeding:dens() > 0 end,
	busy = function(b, say) return breeding:busy_text(b, say) end,
	den_of = function(b) return breeding:den_of(b) end,
	pair_refused = function(b, say) return breeding:refused(b, say) end,
	partners = function(account, b) return breeding:partners(account, b) end,
	-- a pair begun is told as a message: a line on the card would still stand there after it
	pair = function(world, player, account, a, b) return breeding:pair(world, player, account, a, b) end,
	part = function(world, account, b) return stable_do.part(world, account, b) end,
	can_train = function() return #training:grounds() > 0 end,
	pack = function(world, player, account) return actions.pack(world, player, account) end,
	harness = function(world, player) return bag:harness(world, player) end,
	train = function(world, account, player, b) return actions.train(world, player, account, b.name) end,
	untrain = function(world, account, b) return actions.untrain(world, pack:owner(world, account), account, b.name) end,
	rename = function(world, account, b, name)
		local old, say = b.name, stable_do.say(world, account)
		local ok, why = beasts:rename(account, b, name, say)
		if not ok then return why end
		save()
		return say("{old} is now called {name}.", { old = old, name = b.name })
	end,
}
window = window_mod.new(window_env)

-- E at a stable's prompt (on `entity`): the host gets the Beasts window, and so does a player who joined with
-- Beastmaster on their own game (drawn there); anyone else, the stable's chat commands. An entity that is no stable's
-- now (its id given out again) does nothing.
at_stable_open = function(world, player, entity)
	if not world:is_server() or not loaded or not player or player == 0 then return end
	if not stables:stable_of(world, entity) then return end
	local host = emf.local_player()
	if host and host ~= 0 and player == host then
		if not window:show(world, player) then return end
	elseif not (remote:is_remote(world, player) and remote:open_window(world, player)) then
		-- what a player who joined (no window) can do at a stable, by chat
		emf.tell(world, player, require("words").of(player, world:account(player))("At a stable: /beastmaster active <name or number> " ..
			"(it can be called), /beastmaster store <name or number>, /beastmaster release <name or number> (twice), " ..
			"/beastmaster talents <name or number> [reset], /beastmaster talent <name or number> <talent>. " ..
			"/beastmaster list shows your beasts."))
	end
	on_first_stable(world)  -- an animal bed is a stable from here on
end

-- The E key (stable_key): the Beasts window at a stable under the host's crosshair that has no prompt (the game refused
-- it there, or it has no entity for one); at a stable with the prompt the prompt opens it.
-- E on someone else's game: the game's own prompt at a stable may open the Beasts window there (client.lua shows a
-- window the server opens only after a press of E or the stable key).
emf.on_key("E", function(world)
	if not world:is_server() then client:on_open_key(world) end
end)

emf.on_key("stable_key", function(world)
	if not world:is_server() then  -- someone else's game: the server is asked
		client:on_stable_key(world)
		return
	end
	if not loaded then return end
	local player = emf.local_player()
	if not player or player == 0 then return end
	local b = stables:under_crosshair(world, player, STABLE_REACH_M)
	if not b or stables:prompted(world, b) then return end
	if window:show(world, player) then on_first_stable(world) end
end)

-- Answers with `lines`, each a reply of its own (one reply is cut at 511 bytes). A chat gets at most CHAT_LINES of them: for a player who joined, several go on one line then.
local CHAT_LINES = 10
local function reply_lines(lines)
	local sender = emf.sender()
	if not (sender and sender.chat) or #lines <= CHAT_LINES then
		for _, l in ipairs(lines) do emf.reply(l) end
		return
	end
	local each, out = math.ceil((#lines - 1) / (CHAT_LINES - 1)), { lines[1] }
	for i = 2, #lines, each do out[#out + 1] = table.concat(lines, "; ", i, math.min(#lines, i + each - 1)) end
	for _, l in ipairs(out) do emf.reply(l) end
end

local function reply_text(text)
	local lines = {}
	for l in text:gmatch("[^\n]+") do lines[#lines + 1] = l end
	reply_lines(lines)
end

command("list", ": your beasts", function(world, args)
	local player, account, say = who(world)
	local list = account and beasts:list(account) or {}
	if #list == 0 then
		emf.reply(say("You have no beasts yet. Tame one: beat a wild wolf, boar, sabretooth, hound, rat, bear, aurochs or snake down, or feed it its bait."))
		return
	end
	local head = say("Your beasts ({n}/{max}):", { n = #list, max = milestones:places(account) })
	if beasts:stabled() then
		head = say("Your beasts ({active} active, {n}/{max} in the stable):",
			{ active = active_count(account), n = stored_count(account), max = milestones:places(account) })
	end
	local lines = { head }
	local aside = pack:is_aside(account)
	for i, b in ipairs(list) do
		local off = pack:off_post(world, b)  -- on Stay or Guard: how far from its spot it is now
		lines[#lines + 1] = i .. ". " .. say("{name} - {kind}, loyalty {n}, {state}", { name = stable_do.deeds.name(say, b),
				kind = species.word(b.species, say), n = loyalty_of(b), state = state_text(b, aside, say) })
			.. (off and " " .. say("({n} m from its spot)", { n = math.floor(off + 0.5) }) or "")
			.. ((beasts:stabled() and b.active) and ", " .. say("active") or "") .. (b.mode and ", " .. modes.name(say, b.mode) or "")
			.. (b.shared and ", " .. say("shared") or "")
	end
	for _, l in ipairs(pack.tactics:working(say, world, account)) do lines[#lines + 1] = l end
	if pack:aside_by_command(account) then
		lines[#lines + 1] = say("They stepped aside: Come back on the wheel or /beastmaster aside brings them back.")
	end
	reply_lines(lines)
end)

command("guide", "[topic]: how it works, in short", function(world, args)
	local player, account, say = who(world)
	reply_text(require("guide").text(say, require("guide").topics(say, setting, player == emf.local_player()), args[1]))
end)

command("journal", "[kind or milestones]: the kinds of beast you have had; with a kind (journal wolf), all its coats", function(world, args)
	local player, account, say = who(world)
	if not account then emf.reply(say("Your account is not known yet.")) return end
	local had, word = beasts:kinds(account), table.concat(args, " ")
	reply_text(word == "" and journal.text(say, had, milestones:text(say, account))
		or word:lower() == "milestones" and milestones:page(say, account) or journal.page(say, had, word))
end)

emf.command("species", "<animation graph guid> <faction number> [scale]: which beast a creature is (for modders)",
	function(world, args)
		local s = species.of(args[1], tonumber(args[2] or ""), tonumber(args[3] or ""))
		emf.reply(s and s.id or "unknown")
	end)

-- ---- taming ----
taming = tame_mod.new({
	setting = setting,
	kept = function() save() end,
	calm = function(world, id, only)
		pack.threat:let_go(world, id)  -- before its pick is cleared: nothing points it at a beast again
		return pack_mod.calm(world, id, only)
	end,
	creatures = creatures.near,
	now = now,
	tell = tell,
	window = function(world, player) return newcomer.first:window(world, player) end,
	let_go = function(world, id) newcomer.first:let_go(world, id) end,
	held = function(id) return newcomer.first.held[id] ~= nil end,
	on_tamed = function(world, player, id, sp)
		local alpha = replace:is_alpha(world, id)
		replace:tamed(world, id)  -- a wild colour version's damage bonus comes off before the pack gives it its role
		local account = world:account(player)
		local say = require("words").of(player, account)
		local b = account and beasts:add(account, sp.id, sp.name, collection_cap(world, player, account, true))
		if not b then
			tell(world, player, (account and stable_do.full(say, account) .. " " or "") ..
				say("The {kind} follows you until it falls.", { kind = species.word(sp, say) }))
			return
		end
		b.alpha = alpha or nil
		b.origin = { how = "t", by = account }
		stable_do.deeds.came(b, stable_do.day())
		local character = nature.on and nature.roll(b) and nature.words(say, b)
		pack:adopt(account, b, id, world)
		show(world, "joy", id)
		-- it takes a free slot; with none free it leaves (to the stable once the world has had one, else home)
		local said = sp.legend and say("You won over {name}, {kind}", { name = b.name, kind = species.a(sp, say) })
			or say("You tamed {kind}: {name}", { name = b.name,
				kind = alpha and say("an alpha {kind}", { kind = species.word(sp, say) }) or species.a(sp, say) })
		local open = open_slots(world, player) or math.huge  -- a level not read yet: it stays
		if beasts:stabled() then
			if active_count(account) < open then
				b.active = true
			else
				pack:dismiss(world, account, b)
				said = said .. ". " .. say("It goes to your stable: {why}.", { why = newcomer.room(say, world, player, true) })
			end
		elseif pack:out_count(account) > open then
			pack:dismiss(world, account, b)
			said = said .. ". " .. say("It goes home: {why}.", { why = newcomer.room(say, world, player) })
		end
		local full = b.out and pack.limits:refused(say, account, b)
		if full then
			pack:dismiss(world, account, b)
			said = said .. ". " .. say("It goes home: {why}.", { why = full })
		end
		if character then said = said:gsub("%.$", "") .. ". " .. say("It is {nature}.", { nature = character }) end
		save()
		tell(world, player, news(said, account, b, player))
	end,
})

newcomer.first = require("first_tame").new({
	setting = setting,
	now = now,
	tell = tell,
	players = players_now,
	creatures = creatures.near,
	kinds = function(account) return beasts:kinds(account) end,
	species_of = function(world, id) return tame_mod.species_of(world, id) end,
	boss = function(world, id) return pack_mod.boss(world, id) end,
	calm = function(world, id) pack_mod.calm(world, id, true) end,
	taming = function(id) return taming:has(id) end,
	host = function(player) return player == emf.local_player() end,
})
newcomer.parts = require("missing").new({
	setting = setting,
	tell = newcomer.tell,
	save = function() save() end,
	present = function() return pack.present end,
	ready = function(world, player) return level_of(world, player) > 0 end,
	stable = function() return stable_mod.craftable() end,
	no_rides = function(world) return riding:missing(world) end,
})

-- The stable's rules began: every player there hears it once.
function newcomer.tell_rules(world)
	if not newcomer.rules_news then return end
	for _, player in pairs(players_now(world)) do
		newcomer.rules_news = nil
		tell(world, player, require("words").of(player, world:account(player))("Your world has a stable now: only active beasts " ..
			"can be called, as many as you have slots. Press E at the stable to choose them."))
	end
end

-- Nil, or what to say: no room for one more beast (a free active slot or room in the stable; before a stable, in the
-- collection).
local function collection_full(world, player)
	local account = world:account(player)
	if not account or #beasts:list(account) < collection_cap(world, player, account, true) then return nil end
	return stable_do.full(require("words").of(player, account), account)
end

-- ---- actions (the table is made above the window's env): each returns the text to show ----

function actions.tame(world, player)
	local full = collection_full(world, player)
	if full then return full end
	return taming:tame(world, player)
end

function actions.feed(world, player)
	-- your own beast under the crosshair gets a treat
	local account = world:account(player)
	local own = account and care.happiness and not taming.channels[player] and aim.pick(world, player, setting("tame_range_m"),
		function(id) return pack.ids[id] ~= nil and pack.ids[id].account == account end, nil,
		creatures.at(world, player, setting("tame_range_m")))
	if own then return looks_after:treat(world, player, account, pack.ids[own].beast) or require("words").of(player, account)("You look for a treat.") end
	local full = collection_full(world, player)
	if full then return full end
	return taming:feed(world, player)
end

function actions.call(world, player, account, key)
	if account and tostring(key):lower() == "all" then return pack:call_all(world, player, account) end
	local b, say = account and beasts:find(account, key), require("words").of(player, account)
	if not b then return say("No such beast (/beastmaster list shows yours).") end
	local busy = breeding:busy_text(b, say)
	if busy then return busy end
	return pack:call(world, player, account, b)
end

-- The pack beast (species carrier): called when it is home, sent home when it is with its owner.
-- No pack beast yet: a harness (llama, mule) or a saddle (camel) from the player's bag makes one, tried in species.lua's
-- order.
-- Returns called, queued: called false when the game knows no such item (the wilds pack is not installed), queued false
-- when the core refused the take (no answer comes); else its answer comes later, as a line.
local NO_PACK_BEAST = require("words").mark("You have no pack beast: craft a Llama Harness, a Camel Saddle or a Mule Harness at the " ..
	"Workbench (the wilds pack (\"Beastmaster: wilds\" in the launcher)), then call it in the Beasts window or with /beastmaster pack.")
local BAG_BUSY = require("words").mark("Your bag could not be checked just now; try again.")
local function harness_try(world, player, account, i)
	local say = require("words").of(player, account)
	local carriers = {}
	for _, sp in ipairs(species.list) do
		if sp.carrier and sp.harness then carriers[#carriers + 1] = sp end
	end
	local sp = carriers[i]
	if not sp then
		tell(world, player, say.known(NO_PACK_BEAST))
		return true, true
	end
	-- emf.take raises an error for an item name the game does not know: the pack's items are not there
	local called, queued = pcall(emf.take, world, player, sp.harness, 1, function(w, taken)
		if (taken or 0) < 1 then
			if carrier_count(account) > 0 then return end  -- a second press: the first one made a pack beast meanwhile
			local c2, q2 = harness_try(w, player, account, i + 1)
			if not c2 then
				tell(w, player, say.known(NO_PACK_BEAST))
			elseif not q2 then
				tell(w, player, say.known(BAG_BUSY))
			end
			return
		end
		if carrier_count(account) > 0 then  -- one came meanwhile (a second press): the item goes back
			pcall(emf.give, w, player, sp.harness, 1)
			return
		end
		local b, why = beasts:add(account, sp.id, sp.name, collection_cap(w, nil, account, false) + 1, say)
		if not b then
			pcall(emf.give, w, player, sp.harness, 1)
			tell(w, player, why or say("No room for a pack beast."))
			return
		end
		save()
		local said = pack:call(w, player, account, b)
		tell(w, player, say("You put the {item} on {kind}.", { item = say.known(sp.harness_word), kind = species.a(sp, say) }) .. " " .. said ..
			(b.out and "" or " " .. say("Call it in the Beasts window or with /beastmaster pack.")))
	end)
	return called, called and queued
end

function actions.pack(world, player, account)
	local say = require("words").of(player, account)
	if not account then return say("Your account is not known yet.") end
	for _, b in ipairs(beasts:list(account)) do
		if species.is_carrier(b.species) then
			if b.out then return pack:dismiss(world, account, b) end
			return pack:call(world, player, account, b)
		end
	end
	local called, queued = harness_try(world, player, account, 1)
	if not called then
		return say("Pack beasts come with the wilds pack (\"Beastmaster: wilds\" in the launcher): install it, then craft a Llama " ..
			"Harness, a Camel Saddle or a Mule Harness at the Workbench.")
	end
	if not queued then return say.known(BAG_BUSY) end
	return say("You look in your bag for a harness or a saddle."), true  -- true: the answer comes later, as a message
end

function actions.dismiss(world, player, account, key)
	local say = require("words").of(player, account)
	if not account then return say("Your account is not known yet.") end
	if key == "all" or key == "" then
		local said = {}
		for _, b in ipairs(beasts:list(account)) do
			if b.out then said[#said + 1] = pack:dismiss(world, account, b) end
		end
		return #said > 0 and table.concat(said, "\n") or say("No beast of yours is out.")
	end
	local b = beasts:find(account, key)
	if not b then return say("No such beast (/beastmaster list shows yours).") end
	return pack:dismiss(world, account, b)
end

-- A beast goes to train at the nearest Training Grounds with room (from the player; 1.21).
function actions.train(world, player, account, key)
	local say = require("words").of(player, account)
	if not account then return say("Your account is not known yet.") end
	local b = beasts:find(account, key)
	if not b then return say("No such beast (/beastmaster list shows yours).") end
	if species.is_carrier(b.species) then return say("{name} carries your things: it does not train.", { name = b.name }) end
	local busy = breeding:busy_text(b, say)
	if busy then return busy end
	if b.training then return say("{name} is training already (/beastmaster untrain ends that).", { name = b.name }) end
	if b.out then return say("{name} is out: dismiss it first.", { name = b.name }) end
	if #training:grounds() == 0 then
		return say("No Training Grounds in this world yet: build one in your base (the beasts pack's, crafted at the Workbench).")
	end
	local x, y, z = world:position(player)
	if not x then return say("Your place is not known yet.") end
	local free, nearest = training:nearest(x, y, z, training_mod.SEND_M)
	if not nearest then
		return say("No Training Grounds within {n} m of you: send it from one (or from a stable near one).",
			{ n = training_mod.SEND_M })
	end
	if not free then
		return say("The Training Grounds at {place} is full ({n} of {max}): end the training of one there first, or build another.",
			{ place = training:where(nearest), n = training:count(nearest), max = training:room() })
	end
	local ok, why = training:send(b, free)
	if not ok then return say("{name} cannot train now ({why}).", { name = b.name, why = tostring(why) }) end
	home:leave(world, b)
	return say("{name} goes to the Training Grounds at {place}: it trains there and earns loyalty by the game's clock "
		.. "while you are in the world.", { name = b.name, place = training:where(free) })
end

-- A beast in training comes back to the stable (1.21).
function actions.untrain(world, player, account, key)
	local say = require("words").of(player, account)
	if not account then return say("Your account is not known yet.") end
	local b = beasts:find(account, key)
	if not b then return say("No such beast (/beastmaster list shows yours).") end
	if not training:back(b) then return say("{name} is not training.", { name = b.name }) end
	trainees:leave(world, b)
	return say("{name} is back in the stable.", { name = b.name })
end

local ATTACK_RANGE_M, HIT_MEMORY_S = 40, 10
local ATTACK_CONE_DEG = 30  -- Attack with nothing under the crosshair: a monster at most this far off where you look

function actions.come_back(world, player, account)
	local say = require("words").of(player, account)
	if not account then return say("Your account is not known yet.") end
	return pack:come_back(world, account, player)
end

-- The wheel's stable item (while the world has no stable): what to build.
function actions.stable_hint(world, player, account)
	local say = require("words").of(player, account)
	local what = { what = stable_mod.what_to_build(say) }
	if beasts:stabled() then
		return say("Your world's stables are gone: build {what} in your base, and press E at it to choose your active beasts.", what)
	end
	if stables:count() > 0 and not stable_mod.craftable() then
		local name = stables.stables[1].name
		return say("Press E at your {place} to use it as a stable: you choose your active beasts there, and from then on only " ..
			"those can be called.", { place = say.known(name) ~= name and say.known(name) or name:lower() })
	end
	return say("Build {what} in your base: press E at it to choose your active beasts. Until your world has one, " ..
		"you can call any beast, as many at once as your active slots.", what)
end

function actions.attack(world, player, account)
	local say = require("words").of(player, account)
	if not account then return say("Your account is not known yet.") end
	local function foe(id) return pack_mod.fightable(world, id) end
	-- the creature under the crosshair (an animal too); else the nearest monster where you look; else what hit you
	local ids = creatures.at(world, player, ATTACK_RANGE_M)
	local target = aim.pick(world, player, ATTACK_RANGE_M, foe, nil, ids)
	if not target then
		target = aim.cone(world, player, ATTACK_RANGE_M, ATTACK_CONE_DEG, function(id) return pack_mod.hostile(world, id) end,
			ids)
	end
	local h = last_hit[player]
	if not target and h and now(world) - h.at <= HIT_MEMORY_S and foe(h.id) then
		local px, py, pz = world:position(player)
		local x, y, z = world:position(h.id)
		if px and x and math.sqrt((x - px) ^ 2 + (y - py) ^ 2 + (z - pz) ^ 2) <= ATTACK_RANGE_M then target = h.id end
	end
	if not target then return say("No monster where you look (within 40 m): look at the creature to attack.") end
	local n = pack:attack(world, account, target)
	if n > 0 then return say("Your beasts attack ({n}).", { n = n }) end
	for _, b in ipairs(beasts:list(account)) do
		if b.out and pack:posted(b) then return say("Your beasts keep their spots (Stay or Guard here): tell them to Follow first.") end
	end
	return say("No beast of yours is out: call one first.")
end

-- ---- orders (1.25): Stay, Guard here and Follow, for the beast you look at or for every beast out ----
local ORDER_RANGE_M = 40
local GO_RANGE_M = 30  -- how far they can be sent
local ORDER_WORDS = { stay = "stay", guard = "guard", follow = "follow" }

-- The player's own beast under their crosshair (out, within ORDER_RANGE_M), or nil.
local function own_beast_aimed(world, player, account)
	local id = aim.pick(world, player, ORDER_RANGE_M, function(e)
		local own = pack.ids[e]
		return own ~= nil and own.account == account
	end, nil, creatures.at(world, player, ORDER_RANGE_M))
	return id and pack.ids[id].beast or nil
end

-- The nearest shared beast beside a player who has none of their own out, or nil: their orders are for it.
local function beside_shared(world, player, account)
	for _, b in ipairs(beasts:list(account)) do
		if b.out then return nil end
	end
	return sharing:near(world, player, account, sharing_mod.ORDER_M)[1]
end

-- `key`: "stay", "guard" or "follow", then optionally a beast's name or number ("stay Wolf"). With no name: the beast
-- the player looks at, else every beast of theirs that is out.
-- `spot` (optional, for guard): they go there and guard it.
function actions.order(world, player, account, key, spot)
	local say = require("words").of(player, account)
	if not account then return say("Your account is not known yet.") end
	local word, name = tostring(key or ""):match("^(%S*)%s*(.-)%s*$")
	word = ORDER_WORDS[word:lower()]
	if not word then return say("An order is stay, guard or follow.") end
	local list = {}
	local one = nil
	local friends = word ~= "guard"  -- a beast shared with them stays or follows too (sharing.lua)
	if name ~= "" then
		one = beasts:find(account, name)
		local lent = not one and friends and sharing:named(world, player, account, name)
		if lent then return sharing:order(world, account, lent, word) end
		if not one then return say("No such beast (/beastmaster list shows yours).") end
	else
		one = own_beast_aimed(world, player, account)
		local lent = not one and friends and (sharing:aimed(world, player, account)
			or beside_shared(world, player, account))
		if lent then return sharing:order(world, account, lent, word) end
	end
	if one then
		list[1] = one
	else
		for _, b in ipairs(beasts:list(account)) do
			if b.out then list[#list + 1] = b end
		end
	end
	if #list == 0 then return say("No beast of yours is out: call one first.") end
	if word ~= "follow" and pack:is_aside(account) then return say("Your beasts stepped aside: give the order when they are back.") end
	for i = #list, 1, -1 do  -- the one being ridden goes where its rider steers it
		if word ~= "follow" and list[i].entity and riding:has(list[i].entity) then
			if #list == 1 then
				return riding:rider(list[i].entity) ~= player and say("Somebody rides {name} now.", { name = list[i].name })
					or say("You are riding {name}: get off first.", { name = list[i].name })
			end
			table.remove(list, i)
		end
	end
	local done, why, got = {}, nil, word
	for _, b in ipairs(list) do
		if word == "follow" then
			if pack:follow(world, player, b) then done[#done + 1] = b end
		else
			local ok, what = pack:post(world, account, b, word, spot)
			if ok then
				done[#done + 1] = b
				if #list == 1 then got = what end  -- a pack beast told to guard stays
			else
				why = why or what
			end
		end
	end
	if #done == 0 then
		if word == "follow" then return one and say("{name} follows you already.", { name = one.name }) or say("Your beasts follow you already.") end
		return say("That did not work: {why}.", { why = tostring(why) })
	end
	if #done == 1 then
		local it = { name = done[1].name, n = setting("guard_m") or 15 }
		if word == "follow" then return say("{name} follows you again.", it) end
		if spot then
			return got == "stay" and say("{name} goes there and stays.", it) or say("{name} goes there and guards the spot.", it)
		end
		if got == "stay" then return say("{name} stays here. Follow on the wheel (or /beastmaster follow) brings it along again.", it) end
		return say("{name} guards this spot: it goes at monsters within {n} m of it.", it)
	end
	local it = { n = #done }
	if word == "follow" then return say("Your beasts follow you again ({n}).", it) end
	if word == "stay" then return say("Your beasts stay where they are ({n}).", it) end
	if spot then return say("Your beasts go there and guard the spot ({n}).", it) end
	return say("Your beasts guard where they stand ({n}).", it)
end

-- Go there: every beast out (or the one named) walks to the ground under the crosshair and guards it. The ground's height
-- is asked for, and once more where the crosshair meets that height (a slope); the answer comes a moment later.
function actions.go(world, player, account, name)
	local say = require("words").of(player, account)
	if not account then return say("Your account is not known yet.") end
	local out = false
	for _, b in ipairs(beasts:list(account)) do out = out or b.out end
	if not out then return say("No beast of yours is out: call one first.") end
	if not emf.ground_at then return say("Go there needs a newer mod loader.") end
	local _, py = world:position(player)
	local ray = aim.ray(world, player)
	local x, z = aim.level(world, player, py or 0, GO_RANGE_M, ray)
	if not x then return say("Look at the ground where they should go (within {n} m).", { n = GO_RANGE_M }) end
	local function ask(w, ax, az, last)
		return emf.ground_at(w, ax, az, function(w2, ok, gx, gy, gz)
			if not loaded or w2:account(player) ~= account then return end  -- they left meanwhile
			local text
			if ok and not last then
				local nx, nz = aim.level(w2, player, gy, GO_RANGE_M, ray)
				if nx and ask(w2, nx, nz, true) then return end
			end
			if ok then text = actions.order(w2, player, account, "guard " .. (name or ""), { x = gx, y = gy, z = gz }) end
			tell(w2, player, text or say("They cannot go there."))
		end)
	end
	if not ask(world, x, z) then return say("They cannot go there.") end
end
command("go", "[name or number]: your beasts out (or the one named) go to the ground you look at and guard it", function(world, args)
	local player, account, say = who(world)
	emf.reply(actions.go(world, player, account, table.concat(args, " ")) or say("Go!"))
end)

for _, w in ipairs({ "stay", "guard", "follow" }) do
	local help = w == "stay" and "[name or number]: the beast you look at (or the one named, else every beast out) stays where it is"
		or w == "guard" and "[name or number]: it stays and goes at monsters that come near its spot"
		or "[name or number]: it follows you again"
	command(w, help, function(world, args)
		local player, account = who(world)
		emf.reply(actions.order(world, player, account, w .. " " .. table.concat(args, " ")))
	end)
end

-- ---- riding (1.31) ----
-- texts: a choice on the beast wheel, or a heading of its rings: keep it short
-- "Get off" (and true), "Ride" (with a beast out that can carry its owner, or a shared one beside them), or nil: the wheel's entry.
function actions.ride_label(world, player, account)
	if not player or not riding:available() then return nil end
	local say = require("words").of(player, account)
	if riding:of(player) then return say("Get off"), true end
	for _, b in ipairs(account and beasts:list(account) or {}) do
		if b.out and not b.young and riding_mod.saddle(b.species) then return say("Ride") end
	end
	return sharing:mount(world, player, account) and say("Ride") or nil
end

-- texts: a message, or the answer to a command
-- Gets off, or climbs on the beast named, the one looked at, or the nearest one that can carry its owner; their own
-- before one a friend shares.
function actions.ride(world, player, account, name)
	if not riding_mod.ON then return nil end
	local say = require("words").of(player, account)
	if not account then return say("Your account is not known yet.") end
	local off = riding:finish(world, player)
	if off then return off end
	local b, lent
	if name and name ~= "" then
		b = beasts:find(account, name)
		lent = not b and sharing:named(world, player, account, name)
		b = b or lent and lent.beast
		if not b then return say("No such beast (/beastmaster list shows yours).") end
	else
		b = own_beast_aimed(world, player, account)
		lent = not b and sharing:aimed(world, player, account)
		b = b or lent and lent.beast
		for _, o in ipairs(b and {} or beasts:list(account)) do
			if not b and not riding:refusal(world, player, o) then b = o end
		end
		if not b then
			lent = sharing:mount(world, player, account)
			b = lent and lent.beast
		end
		if not b then
			return riding:available() and say("No beast of yours that can carry you is near.")
				or say("Riding needs the Beastmaster Rides mod (it comes with Beastmaster, for Kiln).")
		end
	end
	local of = lent and lent.account or account
	return (riding:begin(world, player, b, function()
		pack.idle:stop(world, of)
		pack:follow(world, pack:owner(world, of) or player, b)
		pack:end_order(world, b.entity)
	end, lent and account or nil))
end
if riding_mod.ON then
	command("ride", "[name or number]: ride the beast you stand beside (the one you look at, or named); again: get off",
		function(world, args)
			local player, account = who(world)
			emf.reply(actions.ride(world, player, account, table.concat(args, " ")))
		end)
end

command("share", "<name or number> [on|off]: other players may tell that beast to stay or follow; off: only you",
	function(world, args)
		local _, account, say = who(world)
		local b, on = account and beasts:find(account, table.concat(args, " ")), true  -- a name may end in "off"
		local word = args[#args] and args[#args]:lower()
		if not b and account and #args > 1 and (word == "on" or word == "off") then
			b, on = beasts:find(account, table.concat(args, " ", 1, #args - 1)), word == "on"
		end
		emf.reply(b and sharing:set(world, account, b, on)
			or account and say("No such beast (/beastmaster list shows yours).") or say("Your account is not known yet."))
	end)
-- ---- the whistle (1.34.0) ----
-- Nil: they whistled a moment ago.
function actions.whistle(world, player, account)
	local say = require("words").of(player, account)
	if not account then return say("Your account is not known yet.") end
	return pack:whistle(world, player, account)
end
command("whistle", ": your beasts out come to your side at once and stop fighting; those on Stay or Guard keep their spots",
	function(world, args)
		local player, account, say = who(world)
		emf.reply(actions.whistle(world, player, account) or say("You whistled a moment ago."))
	end)
-- Its key (a tap of the wheel key opens the wheel for a click: Kiln's and EMF's rule, so the whistle has its own).
emf.on_key("whistle_key", function(world)
	if not world:is_server() then
		if wire.server_peer() then wire.send({ t = "whistle" }) end
		return
	end
	local player = emf.local_player()
	if not loaded or not player or player == 0 then return end
	local text = actions.whistle(world, player, world:account(player))
	if text then tell(world, player, text) end
end)

-- ---- track (1.30): the wild animal your beast smells ----
-- The nearest beast out smells out a wild animal to tame (track.lua); `kind` (optional): the kind to look for.
function actions.track(world, player, account, kind)
	local say = require("words").of(player, account)
	if not account then return say("Your account is not known yet.") end
	local out = {}
	for id, o in pairs(pack.ids) do
		if o.account == account and o.beast and not species.is_carrier(o.beast.species) then
			out[#out + 1] = { id = id, beast = o.beast }
		end
	end
	if not species.fighter_in(beasts:list(account)) then return say("Tame a beast first: it does the tracking.") end
	return tracking:start(world, player, account, out, kind)
end

command("track", " [kind]: your beast smells out a wild animal you could tame, the rarest near you (or of the kind you name)",
	function(world, args)
		local player, account = who(world)
		emf.reply(actions.track(world, player, account, table.concat(args, " ")))
	end)

-- ---- inspect (1.25): what the creature you look at is ----
local INSPECT_RANGE_M = 40

function actions.inspect(world, player, account)
	local id = aim.pick(world, player, INSPECT_RANGE_M, function(e)
		if e == player or world:get("PlayerState", e) then return false end
		local cur = emf.health(world, e)
		return cur ~= nil and cur > 0
	end, nil, creatures.at(world, player, INSPECT_RANGE_M))
	local say = require("words").of(player, account)
	if not id then return say("Look at a creature (within 40 m) to inspect it.") end
	local cur, max = emf.health(world, id)
	local health = (cur and max and max > 0) and " " .. say("Health {n} %.", { n = math.max(1, math.floor(cur * 100 / max + 0.5)) }) or ""
	local own = pack.ids[id]
	if own then
		local b = own.beast
		local it = { name = stable_do.deeds.name(say, b), kind = species.word(b.species, say), n = loyalty_of(b) }
		if own.account ~= account then
			local text = stable_do.deeds.title(b) and say("{name}: another player's {kind}.", it) or say("Another player's {kind}.", it)
			if b.shared then
				text = text .. " " .. (riding_mod.ON and riding_mod.saddle(b.species) and not b.young and say("It is shared: you may ride it and tell it to stay.")
					or say("It is shared: you may tell it to stay."))
			end
			return text .. health
		end
		local post = pack:posted(b)
		it.does = post == "stay" and say("stays here") or post == "guard" and say("guards this spot") or say("follows you")
		return say("{name}: your {kind}, loyalty {n}, {does}.", it) .. health
	end
	local f = world:get("Faction", id)
	if f and f.faction == 11 then return say("A tamed creature (not one of Beastmaster's beasts out).") .. health end
	local sp = tame_mod.species_of(world, id)
	if not sp then return say("This creature cannot be tamed.") .. health end
	local bait = taming:bait(sp)
	local it = { kind = species.a(sp, say), item = bait and care.food_word(bait, say), pct = setting("tame_health_pct") }
	if sp.legend then
		it.name, it.n = species.name(sp, say), taming:feeds(sp)
		return say("{name}: {kind}. Only food wins it over: Feed it {item} ({n} times).", it) .. health
	end
	it.name, it.n = species.name(sp, say):gsub("^%l", string.upper), setting("feed_count")
	if replace:is_alpha(world, id) then it.name = say("Alpha {kind}", { kind = species.word(sp, say) }) end
	return (bait and say("{name}: can be tamed. Beat it below {pct} % health and Tame it, or Feed it {item} ({n} times).", it)
		or say("{name}: can be tamed. Beat it below {pct} % health and Tame it (it takes no bait).", it)) .. health
end

command("inspect", ": what the creature you look at is, whether it can be tamed and with what bait", function(world, args)
	local player, account = who(world)
	emf.reply(actions.inspect(world, player, account))
end)

-- The inspect key: the host's own game (a player who joined types /beastmaster inspect).
emf.on_key("inspect_key", function(world)
	if not world:is_server() or not loaded then return end
	local player = emf.local_player()
	if not player or player == 0 then return end
	tell(world, player, actions.inspect(world, player, world:account(player)))
end)

command("tame", ": tame the beast you look at (beat it down first)", function(world, args)
	emf.reply(actions.tame(world, who(world)))
end)

command("feed", ": feed the beast you look at its bait; fed enough, it is yours", function(world, args)
	emf.reply(actions.feed(world, who(world)))
end)

command("train", "<name or number>: send a beast to train at the nearest Training Grounds (it earns loyalty by the "
	.. "game's clock); nothing: where your beasts train", function(world, args)
	local player, account, say = who(world)
	if #args == 0 then
		emf.reply(account and training:text(require("words").of(player, account), account) or say("Your account is not known yet."))
		return
	end
	emf.reply(actions.train(world, player, account, table.concat(args, " ")))
end)

-- Trials (trials.lua). `key`: a level, "day", "stop", or nothing: how they stand.
function actions.trial(world, player, account, key)
	local say = require("words").of(player, account)
	if not account then return say("Your account is not known yet.") end
	if not key or key == "" then return training.trials:text(require("words").of(player, account), account) end
	if tostring(key):lower() == "stop" then return training.trials:stop(world, account) end
	return training.trials:start(world, player, account, key)
end
command("trial", "[1, 2, 3, day or stop]: a fight for your beasts out against waves of wild animals, at a Training Grounds; stop ends "
	.. "it; day: today's; nothing: the trials and your best times", function(world, args)
	local player, account = who(world)
	reply_text(actions.trial(world, player, account, args[1]))
end)

command("untrain", "<name or number>: bring a beast in training back to the stable", function(world, args)
	local player, account = who(world)
	emf.reply(actions.untrain(world, player, account, table.concat(args, " ")))
end)

command("pair", "<name or number> with <name or number>: pair two beasts of one family at a Breeding Den (3 treats each); "
	.. "odds at its end: only tells what their young one can be; nothing: your pairs and young ones", function(world, args)
	local player, account, say = who(world)
	if not account then
		emf.reply(say("Your account is not known yet."))
		return
	end
	if #args == 0 then
		emf.reply(breeding:text(require("words").of(player, account), account))
		return
	end
	local a, b, odds = forecast.asked(table.concat(args, " "), function(name) return beasts:find(account, name) end)
	if not (a and b) then
		emf.reply(say("Say which two: /beastmaster pair Rex with Luna (/beastmaster list shows yours)."))
		return
	end
	if odds then
		reply_text(forecast.text(say, a, b, function(x) return breeding:refused(x, say) end))
		return
	end
	emf.reply(breeding:pair(world, player, account, a, b) or say("You look for treats in your bag."))
end)

command("part", "<name or number>: end the pair a beast is in (its treats are gone)", function(world, args)
	local _, account, say = who(world)
	local b = account and beasts:find(account, table.concat(args, " "))
	emf.reply(b and stable_do.part(world, account, b) or say("No such beast (/beastmaster list shows yours)."))
end)

command("call", "<name, number or all>: call a beast of your collection to your side; all: as many as you have free slots", function(world, args)
	local player, account = who(world)
	emf.reply(actions.call(world, player, account, table.concat(args, " ")))
end)

command("pack", ": call your pack beast (llama, camel or mule), or dismiss it when it is with you; with none, a "
	.. "Llama Harness, Camel Saddle or Mule Harness from your bag makes one", function(world, args)
	local player, account = who(world)
	emf.reply((actions.pack(world, player, account)))
end)

command("dismiss", "[name, number or all]: send a beast home; nothing or all: every beast that is out", function(world, args)
	local player, account = who(world)
	emf.reply(actions.dismiss(world, player, account, table.concat(args, " ")))
end)

command("attack", ": your beasts out attack the creature you look at", function(world, args)
	local player, account = who(world)
	emf.reply(actions.attack(world, player, account))
end)

-- ---- modes: how all of a player's beasts fight ----
local NEXT_MODE = { defending = "aggressive", aggressive = "passive", passive = "assist", assist = "defending" }

-- `word`: the mode to set (the wheel's Mode ring); nothing: the next one in turn.
function actions.mode(world, player, account, word)
	local say = require("words").of(player, account)
	if not account then return say("Your account is not known yet.") end
	local m = modes.IS[word] and word or NEXT_MODE[beasts:mode(account)]
	beasts:set_mode(account, m)
	pack:end_orders(world, account)
	save()
	return modes.all_text(require("words").of(player, account), m, beasts:list(account))
end

-- One beast's own way of fighting (`mode`; nil: as the others again).
function actions.own_mode(world, account, b, mode)
	if not species.is_carrier(b.species) then
		b.mode = mode
		if b.entity then pack:end_order(world, b.entity) end
		save()
	end
	return modes.text(require("words").of(pack:owner(world, account), account), b, beasts:mode(account))
end

-- The wheel's entry for the beast looked at: `key` = "<mode or pack> <its name>".
function actions.beast_mode(world, player, account, key)
	local say = require("words").of(player, account)
	local word, name = key:match("^(%S+) (.+)$")
	local b = account and beasts:find(account, name)
	return b and actions.own_mode(world, account, b, modes.IS[word] and word or nil) or say("No such beast (/beastmaster list shows yours).")
end

command("mode", "[name or number] [passive, assist, defending or aggressive]: how your beasts fight, or the one named "
	.. "(pack: as the others again); no mode: the mode now", function(world, args)
	local player, account, say = who(world)
	local all, word = table.concat(args, " "), #args > 0 and args[#args]:lower() or nil
	if not account then
		emf.reply(say("Your account is not known yet."))
	elseif not word then
		emf.reply(modes.all_text(require("words").of(player, account), beasts:mode(account), beasts:list(account)))
	elseif #args == 1 and modes.IS[word] then
		emf.reply(actions.mode(world, player, account, word))
	else
		local b = beasts:find(account, all)  -- a name may end in a mode
		if b then
			emf.reply(modes.text(require("words").of(player, account), b, beasts:mode(account)) .. (b.mode and "" or " " .. say("Its own mode: {modes}.", { modes = modes.WORDS })))
			return
		end
		b = (modes.IS[word] or word == "pack") and #args > 1 and beasts:find(account, table.concat(args, " ", 1, #args - 1))
		emf.reply(b and actions.own_mode(world, account, b, modes.IS[word] and word or nil)
			or say("A mode is {modes}; for one beast: its name first (then pack: as the others again).", { modes = modes.WORDS }))
	end
end)

command("markers", " on|off: a marker over each of your beasts out, for you (the world's setting otherwise)",
	function(world, args)
		local player, account, say = who(world)
		emf.reply(account and markers:choose(require("words").of(player, account), account, "markers", args[1] and args[1]:lower()) or say("Your account is not known yet."))
	end)

command("stable_markers", " on|off: the stables on your map and nearby, for you (the world's setting otherwise)",
	function(world, args)
		local player, account, say = who(world)
		emf.reply(account and markers:choose(require("words").of(player, account), account, "stable_markers", args[1] and args[1]:lower()) or
			say("Your account is not known yet."))
	end)

command("aside", ": your beasts out step aside (leave for now) or come back; while you build they do it on their own",
	function(world, args)
		local player, account, say = who(world)
		emf.reply(account and pack:toggle_aside(world, account, player) or say("Your account is not known yet."))
	end)

command("slots", ": your active slots (how many beasts can be out) and when the next one opens", function(world, args)
	local player, account, say = who(world)
	local lvl = level_of(world, player)
	local n = slots.unlocked(lvl, setting)
	local next_slot, next_level = slots.next(lvl, setting)
	if next_slot then
		emf.reply(say("Active slots: {n} (slot {next} at level {level})", { n = n, next = next_slot, level = next_level })
			.. pack.limits:text(say))
	else
		emf.reply(say("Active slots: {n}", { n = n }) .. pack.limits:text(say))
	end
end)

-- The beast named at the start of `args` (the longest run of words that is one, with a word left after it), and the
-- place of the first word after its name.
local function named_first(account, args)
	for n = #args - 1, 1, -1 do
		local b = account and beasts:find(account, table.concat(args, " ", 1, n))
		if b then return b, n + 1 end
	end
	return account and beasts:find(account, args[1]) or nil, 2
end

command("rename", "<name or number> <new name>: rename one of your beasts (1-20 characters)", function(world, args)
	local _, account, say = who(world)
	local b, rest = named_first(account, args)
	if not b then
		emf.reply(say("No such beast (/beastmaster list shows yours)."))
		return
	end
	local old = b.name
	local ok, why = beasts:rename(account, b, table.concat(args, " ", rest), say)
	if not ok then
		emf.reply(why)
		return
	end
	save()
	emf.reply(say("{old} is now called {name}.", { old = old, name = b.name }))
end)

-- At a stable, by chat (players who joined have no window): active, store, release (asked twice).
local CHAT_STABLE_M = 10    -- within this of a stable
local CHAT_CONFIRM_S = 10   -- release: the same command again within this

-- Why `player` cannot act at a stable now (none within CHAT_STABLE_M), or nil; `bed`: the text says what a stable is.
local function away_from_stable(say, world, player, bed)
	if player and stables:near(world, player, CHAT_STABLE_M) then return nil end
	local it = { n = CHAT_STABLE_M, what = bed and stable_mod.what_it_is(say) }
	return bed and say("Go to a stable {what} within {n} m to do that.", it) or say("Go to a stable (within {n} m) to do that.", it)
end

local function stable_command(word, help, fn)
	command(word, help, function(world, args)
		local player, account, say = who(world)
		if not account then
			emf.reply(say("Your account is not known yet."))
			return
		end
		local b = beasts:find(account, table.concat(args, " "))
		if not b then
			emf.reply(say("No such beast (/beastmaster list shows yours)."))
			return
		end
		local away = away_from_stable(say, world, player)
		if away then
			emf.reply(away)
			return
		end
		emf.reply(fn(world, player, account, b))
	end)
end

stable_command("active", "<name or number>: make a beast active (at a stable): it can be called",
	function(world, player, account, b)
		on_first_stable(world)
		return stable_do.make_active(world, account, player, b)
	end)

stable_command("store", "<name or number>: put a beast into the stable (at a stable)",
	function(world, player, account, b)
		on_first_stable(world)
		return stable_do.store(world, account, b)
	end)

stable_command("release", "<name or number>: let a beast go for good (at a stable; type it twice)",
	function(world, player, account, b)
		local t = now(world)
		local asked = release_asked[account]
		if asked and not asked.retrain and asked.name == b.name and t - asked.at <= CHAT_CONFIRM_S then
			release_asked[account] = nil
			return stable_do.release(world, account, b, player)
		end
		release_asked[account] = { name = b.name, at = t }
		return require("words").of(player, account)("Type the same command again within {n} s to let {name} go for good.",
			{ n = CHAT_CONFIRM_S, name = b.name })
	end)

-- ---- a beast given to another player ----
local GIVE_M = 8       -- the two players this near each other
local OFFER_S = 60     -- an offer holds this long

local function apart(world, a, b)
	local x, y, z = world:position(a)
	local u, v, w = world:position(b)
	return x and u and math.sqrt((x - u) ^ 2 + (y - v) ^ 2 + (z - w) ^ 2) or math.huge
end

-- Why `b` cannot be given away now, or nil.
local function kept(say, b)
	local it = { name = b.name }
	if species.is_carrier(b.species) then return say("{name} carries your things: a pack beast cannot be given away.", it) end
	if b.rest > 0 then return say("{name} rests: give it away when it is well again.", it) end
	if b.training then return say("{name} is training: end its training first.", it) end
	if breeding:den_of(b) then return say("{name} is at a Breeding Den: end the pair first, or wait until it has grown up.", it) end
	return nil
end

function actions.give(world, player, account, key)
	local say = require("words").of(player, account)
	if not account then return say("Your account is not known yet.") end
	local b = beasts:find(account, key)
	if not b then return say("No such beast (/beastmaster list shows yours).") end
	local why = kept(say, b)
	if why then return why end
	local to, near_m, to_account
	for acc, p in pairs(players_now(world)) do
		local d = acc ~= account and apart(world, player, p) or math.huge
		if d <= GIVE_M and (not near_m or d < near_m) then to, near_m, to_account = p, d, acc end
	end
	if not to then return say("Stand within {n} m of the player who should get {name}.", { n = GIVE_M, name = b.name }) end
	offered[to_account] = { from = account, beast = b, at = now(world), giver = player }
	local theirs = require("words").of(to, to_account)
	tell(world, to, require("words").of(to, to_account)("The player beside you offers you {name} ({kind}, loyalty {level}): type /beastmaster accept within {n} s to take it.",
		{ name = b.name, kind = species.word(b.species, theirs), level = loyalty_of(b), n = OFFER_S }))
	return say("You offer {name} to the player beside you: it is theirs when they accept.", { name = b.name })
end

function actions.accept(world, player, account)
	local say = require("words").of(player, account)
	if not account then return say("Your account is not known yet.") end
	local o = offered[account]
	offered[account] = nil
	if not o or now(world) - o.at > OFFER_S then return say("Nobody offers you a beast now.") end
	local b, mine = o.beast, false
	for _, x in ipairs(beasts:list(o.from)) do mine = mine or x == b end
	if not mine or kept(say, b) then return say("That beast is not to be had any more.") end
	if world:account(o.giver) ~= o.from or apart(world, player, o.giver) > GIVE_M then
		return say("Stand within {n} m of the player who offers it.", { n = GIVE_M })
	end
	if #beasts:list(account) >= collection_cap(world, player, account, false) then
		return stable_do.full(say, account)
	end
	local was = b.name
	if b.out then pack:dismiss(world, o.from, b) end
	home:leave(world, b)
	beasts:hand_over(o.from, account, b)
	stable_do.deeds.came(b, stable_do.day())
	save()
	tell(world, o.giver, require("words").of(o.giver, o.from)("{name} has a new owner: they accepted.", { name = was }))
	return news(beasts:stabled() and say("{name} is yours now and waits in your stable.", { name = b.name })
		or say("{name} is yours now: call it.", { name = b.name }), account, b, player)
end

command("gift", "<name or number>: offer a beast to the player beside you (they type /beastmaster accept)", function(world, args)
	local player, account = who(world)
	emf.reply(actions.give(world, player, account, table.concat(args, " ")))
end)

-- ---- live here (1.35.0) ----
function actions.live(world, player, account, words)
	return stable_do.live:order(world, player, account, words)
end
command("live", "[name or number] [stable]: that beast has its home where you stand in your base; stable: it lives in the "
	.. "stable again; no name: which of yours have a place of their own", function(world, args)
	local player, account, say = who(world)
	emf.reply(actions.live(world, player, account, table.concat(args, " ")) or say("You look whether there is room."))
end)

command("title", "<name or number> [title or none]: what that beast did, and the titles it earned and can earn; with a title it wears it",
	function(world, args)
		local player, account, say = who(world)
		local b, title = account and beasts:find(account, table.concat(args, " ")), nil
		for i = #args - 1, 1, -1 do
			if b or not account then break end
			title = stable_do.deeds.find(say, table.concat(args, " ", i + 1))
			b = title and beasts:find(account, table.concat(args, " ", 1, i))
		end
		if not b then
			emf.reply(account and say("Say which beast (/beastmaster list shows yours), and a title it earned if you like.") or say("Your account is not known yet."))
		elseif title then
			emf.reply(stable_do.deeds.wear(say, b, title))
			save()
		else
			reply_text(stable_do.deeds.name(say, b) .. "\n" .. table.concat(stable_do.deeds.lines(say, b, stable_do.day()), "\n"))
		end
	end)

command("finds", ": take what your beasts at home found (at a Large Stable)", function(world, args)
	local player, account, say = who(world)
	emf.reply(account and finds:ask(world, player, account) or say("Your account is not known yet."))
end)

command("job", "<name or number> [hunt, forage or gather]: what your beast brings when it is at home", function(world, args)
	local player, account, say = who(world)
	local b, job = account and beasts:find(account, table.concat(args, " ")), nil  -- a name may end in "Hunt"
	if not b and account and #args > 1 then
		job = finds_mod.job(args[#args]:lower())
		b = job and beasts:find(account, table.concat(args, " ", 1, #args - 1))
	end
	if not b and account and #args > 1 and not job and beasts:find(account, table.concat(args, " ", 1, #args - 1)) then
		emf.reply(say("A beast can hunt, forage or gather: {word} is none of them.", { word = args[#args] }))
		return
	end
	emf.reply(not account and say("Your account is not known yet.") or not b and say("No such beast (/beastmaster list shows yours).")
		or job and finds:send(say, b, job.id) or finds:job_text(say, b))
end)

command("news", ": how things stand at home: finds, young ones, training", function(world, args)
	local player, account, say = who(world)
	emf.reply(account and welcome:news(require("words").of(player, account), account) or say("Your account is not known yet."))
end)

command("accept", ": take the beast a player beside you offers", function(world, args)
	local player, account = who(world)
	emf.reply(actions.accept(world, player, account))
end)

-- Treats and armour by chat, anywhere (the card has them at a stable).
local function care_command(word, help, key_of)
	command(word, help, function(world, args)
		local player, account, say = who(world)
		local key, first = key_of(args)
		local b = account and beasts:find(account, table.concat(args, " ", first))
		if not b then
			emf.reply(account and say("No such beast (/beastmaster list shows yours).") or say("Your account is not known yet."))
			return
		end
		emf.reply(stable_do.care(world, player, account, b, key) or say("You look in your bag."))
	end)
end
care_command("treat", "<name or number>: give your beast a treat (its kind's bait): it heals and is happy for a while",
	function() return "treat", 1 end)
care_command("repair", "<name or number>: repair your beast's armour", function() return "repair", 1 end)
care_command("armour", "<hide|bone|metal> <name or number>: armour for your beast, for materials from your bag", function(args)
	for i, t in ipairs(care.TIERS) do
		if t.name:lower() == tostring(args[1]):lower() then return "armour." .. i, 2 end
	end
	return "armour.0", 2
end)

stable_command("retrain", "<name or number>: a new nature for one loyalty, once a day (at a stable; type it twice)",
	function(world, player, account, b)
		local say = require("words").of(player, account)
		local why = stable_do.retrain_refused(say, b)
		if why then return why end
		local t = now(world)
		local asked = release_asked[account]
		if asked and asked.retrain and asked.name == b.name and t - asked.at <= CHAT_CONFIRM_S then
			release_asked[account] = nil
			return stable_do.retrain(say, world, account, b)
		end
		release_asked[account] = { name = b.name, at = t, retrain = true }
		return say("Type the same command again within {n} s: {name} gets a new nature and goes back to loyalty {level}.",
			{ n = CHAT_CONFIRM_S, name = b.name, level = loyalty_of(b) - 1 })
	end)

-- Talents: listed anywhere; spent and reset at a stable (the Beasts window's beast tab does the same for the host).
-- The list is one reply a line (a reply holds at most 1023 bytes).
local function reply_talents(world, player, account, b)
	local say = require("words").of(player, account)
	local lines = { say("{name}'s talents: {talents}", { name = b.name, talents = talents.summary(say, b, setting("loyalty_pace")) }) }
	for _, t in ipairs(talents.LIST) do lines[#lines + 1] = talents.row_text(say, b, t) end
	lines[#lines + 1] = nature.text(say, b)
	for _, q in ipairs(nature.quirk_texts(say, b)) do lines[#lines + 1] = q end
	lines[#lines + 1] = care.mood_text(say, b)
	local armour = care.armour_text(say, b)
	if armour then lines[#lines + 1] = say("Armour: {armour}", { armour = armour }) end
	for _, l in ipairs(pack.tactics:lines(say, world, account, b)) do lines[#lines + 1] = l.text end
	reply_lines(lines)
end

command("talents", "<name or number> [reset]: a beast's talents; reset (at a stable): every point back, free",
	function(world, args)
		local player, account, say = who(world)
		if not account then
			emf.reply(say("Your account is not known yet."))
			return
		end
		local reset = #args > 1 and args[#args]:lower() == "reset"
		local key = table.concat(args, " ", 1, reset and #args - 1 or #args)
		if key == "" then
			emf.reply("/beastmaster talents <name or number> [reset]")
			return
		end
		local b = beasts:find(account, key)
		if not b then
			emf.reply(say("No such beast (/beastmaster list shows yours)."))
			return
		end
		if not reset then
			reply_talents(world, player, account, b)
			return
		end
		emf.reply(away_from_stable(say, world, player, true) or stable_do.reset_talents(world, account, b))
	end)

local TALENT_NAMES = {}
for _, t in ipairs(talents.LIST) do TALENT_NAMES[#TALENT_NAMES + 1] = t.name end

command("talent", "<name or number> <talent>: spend a talent point (at a stable): " .. table.concat(TALENT_NAMES, ", "):lower(),
	function(world, args)
		local player, account, say = who(world)
		if not account then
			emf.reply(say("Your account is not known yet."))
			return
		end
		local key, t = talents.split(say, table.concat(args, " "))
		if not t then
			local names = {}
			for i, x in ipairs(talents.LIST) do names[i] = say.known(x.name) end
			emf.reply(say("A talent is {talents} or {last}: /beastmaster talent <name or number> <talent>",
				{ talents = table.concat(names, ", ", 1, #names - 1), last = names[#names] }))
			return
		end
		local b = beasts:find(account, key)
		if not b then
			emf.reply(say("No such beast (/beastmaster list shows yours)."))
			return
		end
		emf.reply(away_from_stable(say, world, player, true) or stable_do.spend(say, world, account, b, t))
	end)

local WORDS_HELP = " (call takes a name or number; dismiss a name, a number, or nothing for all)"
emf.command(emf.id, "<word>: " .. table.concat(word_list, ", ") .. WORDS_HELP,
	function(world, args)
		local word = args[1] and args[1]:lower()
		local fn = word and words[word]
		if not fn then
			emf.reply("/beastmaster " .. table.concat(word_list, " | ") .. WORDS_HELP)
			return
		end
		fn(world, { table.unpack(args, 2) })
	end, { players = true })

-- ---- the wheel (the host; players who join use the chat commands) ----
local WHEEL_CALLS = 6
local WHEEL_LIVES = 6
local wheel_entries = {}  -- what each wheel item does: {action, key}
local pending = nil       -- the host's pick, run on the server world's next step

local recent = {}       -- label -> {entry, at}: what each label published in the last 2 minutes meant
local own_entries = {}  -- the own wheel's entries as they were when it opened

local tree_does = {}    -- with rings: what each entry without sub-entries does, by its path ("5,2"): {entry, label}
local own_does = {}     -- the own wheel's, as they were when it opened

-- A wheel with rings (Lua 1.44 on Kiln 1.0): entries can have sub-entries, shown as a ring outside them.
local rings = require("rings").here

-- A pick on the shared wheel: by the label that was shown (the list may have moved since the wheel opened). With
-- rings `path` says where the pick was: it counts when the entry there still has that label.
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

-- A pick on Beastmaster's own wheel: by its place in the list as it was when the wheel opened.
local function picked_own(world, choice, path)
	if path and next(own_does) then
		local d = own_does[table.concat(path, ",")]
		pending = d and d.entry or nil
		return
	end
	pending = choice and own_entries[choice] or nil
end

-- texts: a choice on the beast wheel, or a heading of its rings: keep it short
-- Labels: " (rests 1:20)" or ""; a beast's name with what the player wants to know of it (its rest, or its species when
-- the name does not say it); a mode's name on its own.
function actions.rests(say, b)
	return b.rest > 0 and " " .. say("(rests {time})", { time = string.format("%d:%02d", math.floor(b.rest / 60), math.floor(b.rest % 60)) }) or ""
end
function actions.named(say, b)
	local kind = species.word(b.species, say)
	if b.rest > 0 then return b.name .. actions.rests(say, b) end
	return b.name:lower():find(kind:lower(), 1, true) == 1 and b.name or string.format("%s (%s)", b.name, kind)
end
function actions.mode_label(say, mode) return (modes.name(say, mode):gsub("^%l", string.upper)) end

-- The wheel's items for `player`'s account (the host's, or a joined player's on their own game): labels and what each
-- does.
local function wheel_items(world, player)
	local account = player and world:account(player)
	local say = require("words").of(player, account)
	local labels, entries = {}, {}
	local list = account and beasts:list(account) or {}
	local fights = species.fighter_in(list)  -- without a beast that does, Attack and Mode are not there
	local function add(label, entry)
		labels[#labels + 1] = label
		entries[#entries + 1] = entry
	end
	-- short labels: a name of at most 20 characters, a detail in brackets of at most 13 (the wheel's slices are narrow)
	add(say("Tame (weakened)"), { action = "tame" })
	add(say("Feed (bait)"), { action = "feed" })
	if fights then add(say("Attack"), { action = "attack" }) end
	-- on the first page (8 items)
	local ride = actions.ride_label(world, player, account)
	if ride then add(ride, { action = "ride" }) end
	add(say("Inspect"), { action = "inspect" })
	add(say("Track"), { action = "track" })
	if fights then add(say("Mode: {mode}", { mode = actions.mode_label(say, beasts:mode(account)) }), { action = "mode" }) end
	if stables:count() == 0 or not beasts:stabled() then
		add(stable_mod.craftable(now(world)) and say("Stable: Workbench") or say("Stable: animal bed"), { action = "stable_hint" })
	end
	if account and pack:aside_by_command(account) then add(say("Come back"), { action = "come_back" }) end
	-- one entry for the orders: the next of Stay, Guard here and Follow, by what the first beast out does now
	for _, b in ipairs(list) do
		if b.out and not pack:is_aside(account) then
			local post = pack:posted(b)
			if post == "stay" and species.fighter_in(list, true) then  -- a pack beast does not guard
				add(say("Guard here"), { action = "order", key = "guard" })
			elseif post then
				add(say("Follow"), { action = "order", key = "follow" })
			else
				add(say("Stay"), { action = "order", key = "stay" })
			end
			add(say("Whistle"), { action = "whistle" })
			break
		end
	end
	local trials = training.trials:choices(world, player, account)
	if trials == "end" then
		add(say("End the trial"), { action = "trial", key = "stop" })
	elseif trials then
		for _, l in ipairs(trials) do add(say("Trial: {name}", { name = l.name }), { action = "trial", key = tostring(l.i) }) end
	end
	local lent = account and beside_shared(world, player, account)
	if lent then  -- a friend's beast beside them
		local posted = pack:posted(lent.beast)
		add(posted and say("Follow") or say("Stay"), { action = "order", key = posted and "follow" or "stay" })
	end
	local out = 0
	for _, b in ipairs(list) do
		if b.out then
			out = out + 1
			-- one that rests fell and comes back after its rest (back_after_rest): dismissing leaves it home
			add(say("Dismiss {name}", { name = b.name .. actions.rests(say, b) }), { action = "dismiss", key = b.name })
		end
	end
	if out > 1 then add(say("Dismiss all"), { action = "dismiss", key = "all" }) end
	if #pack:ready(world, player, account) > 1 then add(say("Call all"), { action = "call", key = "all" }) end
	local shown = 0
	local stabled = beasts:stabled()
	for _, b in ipairs(list) do
		if not b.out and shown < WHEEL_CALLS and (b.active or not stabled or species.is_carrier(b.species))
			and not breeding:busy_text(b) then
			shown = shown + 1
			add(say("Call {name}", { name = actions.named(say, b) }), { action = "call", key = b.name })
		end
	end
	for i, b in ipairs(stable_do.live:choices(world, player, account)) do  -- in their base, on the last page
		if i <= WHEEL_LIVES then add(say("{name} lives here", { name = b.name }), { action = "live", key = b.name }) end
	end
	return labels, entries
end

-- The same for a wheel with rings: the modes, the beasts to call and the beasts to dismiss are each one entry with a
-- ring of its own, so every beast fits (no six-call limit) and the first ring stays short. Returns the entries for
-- emf.wheel and emf.wheel_section (texts, and tables with a label and sub-entries) and what each pick does by its path.
local MODES = roster.MODES
-- `whole`: for a list, which has room for every entry.
local function wheel_tree(world, player, whole)
	local account = player and world:account(player)
	local say = require("words").of(player, account)
	local tree, does = {}, {}
	local list = account and beasts:list(account) or {}
	local fights = species.fighter_in(list)  -- without a beast that does, Attack and Mode are not there
	local function leaf(list, at, label, entry)
		list[#list + 1] = label
		does[at .. #list] = { entry = entry, label = label }
	end
	local function group(label)
		local g = { label = label }
		tree[#tree + 1] = g
		return g, #tree .. ","
	end
	do  -- what you do to a wild creature is one entry, so the first ring stays at eight or fewer (one page)
		local g, at = group(say("Tame"))
		leaf(g, at, say("Tame (weakened)"), { action = "tame" })
		leaf(g, at, say("Feed (bait)"), { action = "feed" })
		leaf(g, at, say("Inspect"), { action = "inspect" })
		leaf(g, at, say("Track"), { action = "track" })
	end
	if fights then
		leaf(tree, "", say("Attack"), { action = "attack" })
		local mode, one = beasts:mode(account), own_beast_aimed(world, player, account)
		if one and species.is_carrier(one.species) then one = nil end
		-- looking at a beast of yours: its own mode; else the mode of all
		local g, at = group(one and say("{name}'s mode ({mode})", { name = one.name, mode = one.mode and modes.name(say, one.mode) or say("as the others") })
			or say("Mode ({mode})", { mode = modes.name(say, mode) }))
		local now_in = mode
		if one then
			now_in = one.mode
			-- its name on each: the crosshair may leave it while the wheel is open, and then the label tells what was picked
			local label = say("As the others: {name}", { name = one.name })
			leaf(g, at, one.mode and label or say("{choice} (now)", { choice = label }), { action = "beast_mode", key = "pack " .. one.name })
		end
		for _, m in ipairs(MODES) do
			local label = actions.mode_label(say, m) .. (one and ": " .. one.name or "")
			leaf(g, at, m == now_in and say("{choice} (now)", { choice = label }) or label,
				one and { action = "beast_mode", key = m .. " " .. one.name } or { action = "mode", key = m })
		end
	end
	if stables:count() == 0 or not beasts:stabled() then
		leaf(tree, "", stable_mod.craftable(now(world)) and say("Stable: Workbench") or say("Stable: animal bed"), { action = "stable_hint" })
	end
	if account and pack:aside_by_command(account) then leaf(tree, "", say("Come back"), { action = "come_back" }) end
	local stabled = beasts:stabled()
	local out, home = {}, {}
	for _, b in ipairs(list) do
		if b.out then
			out[#out + 1] = b
		elseif (b.active or not stabled or species.is_carrier(b.species)) and not breeding:busy_text(b) then
			home[#home + 1] = b
		end
	end
	local ride, off = actions.ride_label(world, player, account)
	if ride and (off or not pack:is_aside(account)) then leaf(tree, "", ride, { action = "ride" }) end
	if #out > 0 and not pack:is_aside(account) then
		local g, at = group(say("Orders"))
		leaf(g, at, say("Stay"), { action = "order", key = "stay" })
		if species.fighter_in(out) then leaf(g, at, say("Guard here"), { action = "order", key = "guard" }) end
		leaf(g, at, say("Go there"), { action = "go" })
		leaf(g, at, say("Follow"), { action = "order", key = "follow" })
		leaf(g, at, say("Whistle"), { action = "whistle" })
	elseif account and beside_shared(world, player, account) then
		local g, at = group(say("Orders"))  -- a friend's beast beside them
		leaf(g, at, say("Stay"), { action = "order", key = "stay" })
		leaf(g, at, say("Follow"), { action = "order", key = "follow" })
	end
	local trials = training.trials:choices(world, player, account)
	if trials == "end" then
		leaf(tree, "", say("End the trial"), { action = "trial", key = "stop" })
	elseif trials then
		local g, at = group(say("Trial"))
		for _, l in ipairs(trials) do leaf(g, at, l.name, { action = "trial", key = tostring(l.i) }) end
	end
	if #home == 1 then
		leaf(tree, "", say("Call {name}", { name = actions.named(say, home[1]) }), { action = "call", key = home[1].name })
	elseif #home > 1 then
		local g, at = group(say("Call ({n} at home)", { n = #home }))
		for _, b in ipairs(home) do leaf(g, at, actions.named(say, b), { action = "call", key = b.name }) end
		if #pack:ready(world, player, account) > 1 then leaf(g, at, say("All"), { action = "call", key = "all" }) end
	end
	local settle = (whole or #tree < 7) and stable_do.live:choices(world, player, account) or {}  -- (Dismiss is the eighth)
	if #settle > 0 then
		local g, at = group(say("Live here"))
		for _, b in ipairs(settle) do leaf(g, at, say("{name} lives here", { name = b.name }), { action = "live", key = b.name }) end
	end
	if #out == 1 then
		leaf(tree, "", say("Dismiss {name}", { name = out[1].name .. actions.rests(say, out[1]) }), { action = "dismiss", key = out[1].name })
	elseif #out > 1 then
		local g, at = group(say("Dismiss ({n} out)", { n = #out }))
		for _, b in ipairs(out) do leaf(g, at, b.name .. actions.rests(say, b), { action = "dismiss", key = b.name }) end
		leaf(g, at, say("All"), { action = "dismiss", key = "all" })
	end
	return tree, does
end

-- The "summons" wheel group (lua 1.9): with shared_wheel on, Beastmaster's section is on the one wheel that every class
-- mod's key opens (Necromancer's too); off, it keeps its own wheel and is not on the shared one.
local GROUP = "summons"
local function publish(world)
	if rings() then
		local tree, does = wheel_tree(world, emf.local_player())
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
		emf.wheel_section(GROUP, require("words").of(emf.local_player())("Beasts"), setting("shared_wheel") and tree or nil, picked)
		return tree
	end
	tree_does = {}
	local labels, entries = wheel_items(world, emf.local_player())
	wheel_entries = entries
	local t = now(world)
	for i, l in ipairs(labels) do recent[l] = { entry = entries[i], at = t } end
	for l, r in pairs(recent) do
		if t - r.at > 120 or t < r.at then recent[l] = nil end  -- old, or the clock restarted
	end
	if setting("shared_wheel") then
		emf.wheel_section(GROUP, require("words").of(emf.local_player())("Beasts"), labels, picked)
	else
		emf.wheel_section(GROUP, require("words").of(emf.local_player())("Beasts"), nil)
	end
	return labels
end

-- The ride key: on the beast beside you, or off it. Without the Rides mod it does nothing.
if riding_mod.ON then
	emf.on_key("ride_key", function(world)
		if not world:is_server() then
			if wire.server_peer() then wire.send({ t = "ride" }) end
			return
		end
		local player = emf.local_player()
		if not loaded or not player or player == 0 or not riding:available() then return end
		local text = actions.ride(world, player, world:account(player))
		if text then tell(world, player, text) end
	end)
end

emf.on_key("wheel_key", function(world)
	if not world:is_server() then  -- someone else's game: the server sends the items
		client:on_wheel_key(world)
		return
	end
	local labels = publish(world)
	if setting("shared_wheel") then
		emf.wheel_group(GROUP, require("words").of(emf.local_player())("Summons"), emf.setting("wheel_key"))
	else
		own_entries, own_does = wheel_entries, tree_does
		emf.wheel(require("words").of(emf.local_player())("Beasts"), labels, emf.setting("wheel_key"), picked_own)
	end
end)

-- texts: a message, or the answer to a command
-- ---- players who joined: Beastmaster's screens on their own game (mod messages, Lua 1.19) ----
remote = remote_mod.new({
	now = now,
	log = emf.log,
	present = function() return pack.present end,
	loaded = function() return loaded end,
	save = save,
	make_window = function(screen) return window_mod.new(window_env, screen) end,
	stable_key = function(world, player)
		if not loaded then return false end
		local b = stables:under_crosshair(world, player, STABLE_REACH_M)
		return b ~= nil and not stables:prompted(world, b)
	end,
	at_stable = function(world) on_first_stable(world) end,
	wheel_items = wheel_items,
	wheel_tree = wheel_tree,
	line = function(world, account)
		return beast_line.head(beasts:mode(account), require("words").of(pack:owner(world, account), account)), beast_line.parts(beasts:list(account), pack:aside_why(account), function(b) return pack:line_state(b, account) end)
	end,
	run = function(world, player, account, entry) return actions[entry.action](world, player, account, entry.key) end,
	tell = function(world, player, text) tell(world, player, text) end,
	report = function(world, player, list)
		local x, y, z = world:position(player)
		if not x then return end
		local changed, seen, added, gone = stables:report(world, x, y, z, list)
		if changed then
			emf.log(string.format("stables reported by %s: %d seen, %d added, %d gone", world:account(player) or "?", seen,
				added, gone))
		end
	end,
})
do  -- ---- the Orders page (orders.lua): the wheel's entries as a list, for a controller too ----
	local page_env = {
		tree = wheel_tree,
		run = remote.env.run,
		tell = tell,
		ready = function() return loaded end,
		setting = setting,
		creatures = creatures.at,
		own = function(id) return pack.ids[id] end,
		riding = function(player) return riding:of(player) ~= nil end,
	}
	remote.env.make_orders = function(screen) return orders_mod.new(page_env, screen) end
	local page = orders_mod.new(page_env)
	local NOT_NOW = require("words").mark("The Orders page did not open: close the other window, or try again in a moment.")
	remote.env.orders_page = page
	command("orders", ": the beast wheel's choices as a list, for a controller, the arrow keys or the mouse", function(world)
		local player, _, say = who(world)
		if player and player ~= 0 and player == emf.local_player() then
			if not page:show(world, player) then emf.reply(say.known(NOT_NOW)) end
		elseif player and remote:has_orders(world, player) then
			if not remote:open_orders(world, player) then emf.reply(say.known(NOT_NOW)) end
		else
			emf.reply(say("Your own game needs Beastmaster 1.35 or newer for the Orders page (just joined: try again in half a " ..
				"minute). Every order works in the chat too: /beastmaster shows them."))
		end
	end)
	emf.on_key("orders_key", function(world)
		if world:is_server() then
			page:press(world, emf.local_player())
		else
			client:on_orders_key(world)
		end
	end)
end
client = client_mod.new({ now = now, log = emf.log, note = function(text, news) notes:add(text, news) end })
if emf.net and emf.net.channel then
	emf.net.channel(wire.CHANNEL, {
		version = wire.VERSION,
		to = "both",
		max = wire.MAX,
		on_server = function(world, from, data) remote:on_message(world, from, data) end,
		on_player = function(world, from, data) client:on_message(world, from, data) end,
	})
end

-- The host's own beasts on screen: "Beasts: Wolf (out), Boar (rests 1:20)".
local function update_hud(world)
	local now_s = now(world)
	if now_s < next_hud then return end
	next_hud = now_s + 1
	tell_natures(world)
	newcomer.tell_rules(world)
	local account = world:account(emf.local_player())
	local parts = account and beast_line.parts(beasts:list(account), pack:aside_why(account), function(b) return pack:line_state(b, account) end) or {}
	local say = require("words").of(emf.local_player())
	local line = beast_line.text(beast_line.head(account and beasts:mode(account), say), parts, 0, say)
	emf.hud("out", line, "bottom_left")
	client.drawn = line  -- in someone else's game this line goes (client.lua)
	window:refresh(world)
	remote:step(world)
	publish(world)  -- the shared wheel shows what the other class mod's key opens with
end

-- beast_health and beast_damage are live: the beasts out and at home follow at the next step
emf.on_setting_changed(function(key)
	if key == "abilities" then abilities.follow(setting) end
	if key == "armour" then care.follow(setting) end
	if key == "happiness" then
		care.follow(setting)
		pack:strength_changed()
	end
	if key == "natures" then
		give_natures()
		pack:strength_changed()
		home:strength_changed()
		trainees:strength_changed()
		denned:strength_changed()
	end
	if key == "beast_health" or key == "beast_damage" then
		pack:strength_changed()
		home:strength_changed()
		trainees:strength_changed()
		denned:strength_changed()
	end
end)

local function on_hit_event(world, e)
	pack:on_hit(world, e.rootSourceId, e.targetId, e.healthChange)
	home:on_hit(world, e.rootSourceId, e.targetId)
	trainees:on_hit(world, e.rootSourceId, e.targetId)
	denned:on_hit(world, e.rootSourceId, e.targetId)
	rare:on_hit(world, e.rootSourceId, e.targetId)
	training.trials:on_hit(world, e.rootSourceId, e.targetId)
	newcomer.first:on_hit(world, e.rootSourceId, e.targetId)
	if e.rootSourceId ~= 0 and e.rootSourceId ~= e.targetId and world:get("PlayerState", e.targetId) then
		last_hit[e.targetId] = { id = e.rootSourceId, at = now(world) }
	end
end
emf.on_event("HitEvent", function(world, e)
	saving.now = now(world)
	perf.run("hit event", on_hit_event, world, e)
	saving.now = nil
end)

local function on_died_event(world, e)
	taming:on_died(e.deadEntityId)
	health:forget(e.deadEntityId)
	local fell = pack:on_died(e.deadEntityId, world)
	for player, h in pairs(last_hit) do
		if h.id == e.deadEntityId then last_hit[player] = nil end
	end
	home:on_died(world, e.deadEntityId)
	trainees:on_died(world, e.deadEntityId)
	denned:on_died(world, e.deadEntityId)
	rare:on_died(world, e.deadEntityId)
	training.trials:on_died(e.deadEntityId, fell)
	replace:on_died(e.deadEntityId)
end
emf.on_event("EntityDiedEvent", function(world, e) perf.run("died event", on_died_event, world, e) end)

local client_steps = 0  -- client world steps since the server world's last (more than stable_mod.CLIENT_STEPS: joined)
emf.on_tick(function(world)
	if not world:is_server() then
		if world:is_client() then
			client_steps = client_steps + 1
			if client_steps > stable_mod.CLIENT_STEPS then
				client:step(world)  -- someone else's game
				notes:step(now(world))
			else
				stables:client_step(world)
				replace:client_step(world)
			end
		end
		return
	end
	client_steps = 0
	saving.now = nil  -- (left over when a hit's handler failed)
	saving.step, saving.now = true, now(world)
	local ok, err = pcall(saving.world_step, world)
	saving.step, saving.now = false, nil
	if saving.due then
		saving.due = false
		perf.run("save", save)
	end
	if not ok then error(err, 0) end
end)

-- One step of the server's world; what it wants saved is written once, after it (also when a part of it failed).
function saving.world_step(world)
	local t0 = perf.on and os.clock()
	local run = perf.run
	run("left", saving.left.step, saving.left, world)
	run("census", census.step, census, world)
	run("stables", stables.step, stables, world)
	run("taming", taming.step, taming, world)
	run("first beast", newcomer.first.step, newcomer.first, world)
	run("riding", riding.step, riding, world)
	run("pack", pack.step, pack, world)
	run("bag", bag.step, bag, world)
	run("tracking", tracking.step, tracking, world, pack.present)
	run("markers", markers.step, markers, world, pack.present, pack.ids, stables.stables, tracking.scents)
	run("care", looks_after.step, looks_after, world)
	run("live", stable_do.live.step, stable_do.live, world, now(world))
	run("home", home.step, home, world)
	run("finds", finds.step, finds, world, now(world))
	run("tips", tips.step, tips, world, now(world))
	run("welcome", welcome.step, welcome, world, now(world))
	run("milestones", milestones.step, milestones, world, now(world))
	run("missing parts", newcomer.parts.step, newcomer.parts, world, now(world))
	run("trainees", trainees.step, trainees, world)
	run("training", training.step, training, world)
	run("trials", training.trials.step, training.trials, world, now(world))
	run("breeding", breeding.step, breeding, world)
	run("denned", denned.step, denned, world)
	run("wild", wild.step, wild, world)
	run("replace", replace.step, replace, world)
	run("health", health.step, health, world)
	if pending then
		local p = pending
		pending = nil
		local player = emf.local_player()
		local account = world:account(player)
		notes:add(actions[p.action](world, player, account, p.key))
	end
	run("hud", update_hud, world)
	run("notes", notes.step, notes, now(world))
	if t0 then perf.add("whole step", (os.clock() - t0) * 1000) end
end

-- Beastmaster's own timings (for a report: the host pauses a mod whose call runs longer than 250 ms).
emf.command("perf", " [on|off]: time each part of Beastmaster's world step; nothing: the timings so far",
	function(world, args)
		local a = args[1]
		if a == "on" then
			perf.start()
			emf.reply("Beastmaster's timings are on: beastmaster.perf shows them, beastmaster.perf off ends them.")
		elseif a == "off" then
			perf.stop()
			emf.reply(perf.text())
		else
			emf.reply(perf.text())
		end
	end)

-- The world's first stable (the beasts pack's, a marked prop, or an animal bed a player opened; kept with the world): from
-- now on only active beasts are called. Each
-- player's active slots fill with the beasts out, then the first in list order (a player not in the world: one slot).
on_first_stable = function(world)
	if beasts:stabled() then return end
	beasts:set_stabled()
	for _, account in ipairs(beasts:accounts()) do
		local open = open_slots(world, pack:owner(world, account)) or 1
		local n = 0
		for _, b in ipairs(beasts:list(account)) do  -- a pack beast has a slot of its own, never an active one
			if b.out and n < open and not species.is_carrier(b.species) then
				b.active, n = true, n + 1
			end
		end
		for _, b in ipairs(beasts:list(account)) do
			if not b.active and n < open and not species.is_carrier(b.species) and not b.young then
				b.active, n = true, n + 1
			end
		end
	end
	newcomer.rules_news = true
	save()
	emf.log("this world has its first stable: from now on only active beasts are called")
end

-- Host and admins: the stables (a prop marked as one, the mark taken off, the list).
emf.command("stable", "mark | unmark | list: the prop you look at is a stable; the marked prop nearest you is not; " ..
	"this world's stables (host and admins)", function(world, args)
	local word = args[1] and args[1]:lower() or "list"
	local player, account, say = who(world)
	if word == "mark" or word == "unmark" then
		if not loaded then
			emf.reply(say("This world's data is not loaded yet; try again in a moment."))
			return
		end
		local count = #stables.marks
		emf.reply(word == "mark" and stables:mark(require("words").of(player, account), world, player)
			or stables:unmark(require("words").of(player, account), world, player))
		if #stables.marks ~= count then save() end
	elseif word == "list" then
		emf.reply(stables:list_text(require("words").of(player, account), world, player, beasts:stabled()))
	else
		emf.reply("beastmaster.stable mark | unmark | list")
	end
end)

-- For live checks: a wild wolf, sabretooth or goat swapped for one of our animals now.
emf.command("wild_swap", "<entity> [roll 0-1]: a wild creature of a kind in species_wilds.lua becomes one of our " ..
	"animals now (a roll under wild_coat_pct: a colour version; for live checks)", function(world, args)
	local id = tonumber(args[1] or "")
	if not id then
		emf.reply("beastmaster.wild_swap <entity> [roll 0-1]")
		return
	end
	emf.reply(replace:roll_now(world, id, tonumber(args[2] or "") or 0.5))
end)

-- The monsters Beastmaster holds on you or your beasts now (for live checks).
emf.command("threat", ": the monsters held on you or your beasts now, and for how long", function(world, args)
	local _, account = who(world)
	emf.reply(account and pack.threat:held_text(world, account) or "Your account is not known yet.")
end)

-- Where your beasts at home are and what they do (for live checks).
emf.command("home", ": where your beasts at home are (in a Large Stable) and what they do", function(world, args)
	local _, account = who(world)
	emf.reply(account and home:text(world, account) or "Your account is not known yet.")
end)

-- What your beasts do while you stand still now (for live checks).
emf.command("idle", ": what your beasts do while you stand still now", function(world, args)
	local _, account = who(world)
	emf.reply(account and pack.idle:text(world, account) or "Your account is not known yet.")
end)

-- Each player's movement as this world sees it, and whether their beasts count them in the air (for live checks: on a
-- dedicated server, whether a joined player's glide reaches the server).
emf.command("air", ": each player's movement state as this world sees it, and whether they count as in the air",
	function(world, args)
		local lines = {}
		for _, id in ipairs(world:entities()) do
			if world:get("PlayerState", id) then
				local ok, loc = pcall(function() return world:get("DynamicLocomotion", id) end)
				local x, y = world:position(id)
				lines[#lines + 1] = string.format("player %d: movement state %s, near the ground %s, height %s, in the air %s",
					id, tostring(ok and loc and loc.state), tostring(ok and loc and loc.isNearGround),
					y and string.format("%.1f", y) or "?", tostring(pack.aside:in_air(id, now(world))))
			end
		end
		emf.reply(#lines > 0 and table.concat(lines, "\n") or "No player in the world.")
	end)

-- Admin: set a beast's loyalty (console only, not from the chat; for tests and live checks).
local function loyalty_command(world, args)
	local sender = emf.sender()
	if sender and sender.chat then
		emf.reply("beastmaster.loyalty is for the host's console")
		return
	end
	local _, account = who(world)
	local b, at = named_first(account, args)
	if not b then
		emf.reply("No such beast (/beastmaster list shows yours).")
		return
	end
	local n = tonumber(args[at] or "")
	if not n or n < 1 or n > loyalty.MAX or n ~= math.floor(n) then
		emf.reply("Loyalty is 1-10.")
		return
	end
	b.points = loyalty.points_for(n, setting("loyalty_pace"))
	save()
	emf.reply(string.format("%s's loyalty is now %d. Talents: %s.", b.name, n, talents.summary(require("words").of(who(world)), b, setting("loyalty_pace"))))
end
emf.command("loyalty", "<name or number> <1-10>: set a beast's loyalty (admin)", loyalty_command)

-- Admin: a beast's nature and quirks (tests).
local function nature_command(world, args)
	local sender = emf.sender()
	if sender and sender.chat then
		emf.reply("beastmaster.nature is for the host's console")
		return
	end
	local _, account = who(world)
	local b, at = named_first(account, args)
	local n = args[at] and nature.find(args[at])
	if b and not n and beasts:find(account, args[1]) then  -- the name took a word too many
		b, at = beasts:find(account, args[1]), 2
		n = args[2] and nature.find(args[2])
	end
	if not (b and n) then
		emf.reply(b and "No such nature." or "No such beast (/beastmaster list shows yours).")
		return
	end
	local quirks = {}
	for i = at + 1, math.min(#args, at + 2) do
		local q = nature.find_quirk(args[i])
		if not q then
			emf.reply("No such quirk: " .. args[i])
			return
		end
		quirks[#quirks + 1] = q.id
	end
	b.nature, b.quirks, b.retrained = n.id, quirks, nil
	pack:retalent(world, b)
	save()
	emf.reply(string.format("%s is %s.", b.name, nature.words(require("words").of(who(world)), b) or n.name))
end
emf.command("nature", "<name or number> <nature> [quirk] [quirk]: set a beast's nature (admin)", nature_command)

-- Admin: add a beast to your collection without taming it (console only, not from the chat).
local function give_command(world, args)
	local sender = emf.sender()
	if sender and sender.chat then
		emf.reply("beastmaster.give is for the host's console")
		return
	end
	local s = species.by_id(args[1])
	if not s then
		local ids = {}
		for _, sp in ipairs(species.list) do ids[#ids + 1] = sp.id end
		emf.reply("no species " .. tostring(args[1]) .. " (" .. table.concat(ids, ", ") .. ")")
		return
	end
	local _, account = who(world)
	if not account then emf.reply("your account is not known yet") return end
	if s.carrier and carrier_count(account) > 0 then  -- one pack beast per player, whichever kind
		local has = ""
		for _, x in ipairs(beasts:list(account)) do
			if species.is_carrier(x.species) then has = x.name end
		end
		emf.reply("you have a pack beast already (" .. has .. ")")
		return
	end
	local b, why = beasts:add(account, s.id, s.name,
		collection_cap(world, nil, account, false) + (s.carrier and 1 or 0))
	if not b then
		emf.reply(beasts:stabled() and string.format("your stable is full (%d beasts)", milestones:places(account)) or why)
		return
	end
	if nature.on then nature.roll(b) end
	save()
	emf.reply(string.format("added %s (%s) to your collection", b.name, species.word(s)))
end
emf.command("give", "<species>: add a beast to your collection (admin)", give_command)

-- Admin: a wild beast of a species 5 m in front of you, to try taming (console only, not from the chat).
emf.command("spawn", "<species>: a wild beast 5 m in front of you, to try taming (admin)", function(world, args)
	local sender = emf.sender()
	if sender and sender.chat then
		emf.reply("beastmaster.spawn is for the host's console")
		return
	end
	local s = species.by_id(args[1])
	if not s then
		local ids = {}
		for _, sp in ipairs(species.list) do ids[#ids + 1] = sp.id end
		emf.reply("no species " .. tostring(args[1]) .. " (" .. table.concat(ids, ", ") .. ")")
		return
	end
	if s.carrier then
		emf.reply("the " .. s.name:lower() .. " is never wild (beastmaster.give " .. s.id .. " adds one)")
		return
	end
	local me = emf.local_player()
	local x, y, z = world:position(me or 0)
	if not x then emf.reply("your position is not known yet") return end
	local v = emf.player_view and emf.player_view()
	local yaw = math.rad((v and (v.camera_yaw or v.heading)) or 0)
	local id = emf.spawn(world, s.template, x + math.sin(yaw) * 5, y, z + math.cos(yaw) * 5)
	if not id or id == 0 then
		emf.reply("not spawned" .. (s.pack and (" (it needs " .. s.pack .. ")") or " (see the log)"))
		return
	end
	if s.wilds then replace:adopt(id, s) end  -- known only by the list of the animals put into the world
	if s.legend then
		emf.reply(string.format("%s (entity %d) in front of you: only food wins it over (beastmaster.feed, %d times)", s.name, id,
			taming:feeds(s)))
		return
	end
	emf.reply(string.format("a wild %s (entity %d) in front of you: beat it below %d %% health, then Tame (hold %s)",
		s.name, id, setting("tame_health_pct"), setting("wheel_key")))
end)

-- ---- beastmaster.as: a player's word run as that player from the host's or the server's console (tests on a
-- dedicated server, where the console has no player of its own) ----

-- The players in the world, lowest entity id first (#k).
local function players_by_id(world)
	local ids = {}
	for _, id in ipairs(world:entities()) do
		if world:get("PlayerState", id) and world:account(id) then ids[#ids + 1] = id end
	end
	table.sort(ids)
	return ids
end

-- The Beasts window for `player` as at a stable (on beast `name`'s tab when given): the host's own, or drawn on a
-- joined player's game. The reply.
local function open_as(world, player, name)
	local host = emf.local_player()
	if host and host ~= 0 and player == host then
		if not window:show(world, player, name) then return "The Beasts window did not open (another window is open)." end
		return "Opened the Beasts window."
	end
	if remote:is_remote(world, player) then
		if remote:open_window(world, player, name) then return "Opened the Beasts window on that player's game." end
		return "The Beasts window could not be sent to that player's game."
	end
	return "That player's game has no Beastmaster window (it needs Beastmaster 1.15 or newer switched on)."
end

local AS_WORDS = { give = give_command, loyalty = loyalty_command }
local AS_USAGE = "beastmaster.as <#k or player entity> <word> [...]: give, loyalty, open [name], or a /beastmaster word"

emf.command("as", "<#k or player entity> <word> [...]: run a player's word as that player: give, loyalty, open " ..
	"[name], or any /beastmaster word (console only; for tests on a dedicated server)", function(world, args)
	local sender = emf.sender()
	if sender and sender.chat then
		emf.reply("beastmaster.as is for the host's or the server's console")
		return
	end
	local target = args[1] or ""
	local player
	local k = target:match("^#(%d+)$")
	if k then
		player = players_by_id(world)[tonumber(k)]
		if not player then
			emf.reply(string.format("No player #%s in the world.", k))
			return
		end
	else
		local id = tonumber(target)
		if not (id and world:get("PlayerState", id) and world:account(id)) then
			emf.reply(target == "" and AS_USAGE or string.format("No player with entity %s.", target))
			return
		end
		player = id
	end
	local word = args[2] and args[2]:lower()
	local rest = { table.unpack(args, 3) }
	if word == "open" then
		local name = table.concat(rest, " ")
		emf.reply(open_as(world, player, name ~= "" and name or nil))
		return
	end
	local fn = word and (AS_WORDS[word] or words[word])
	if not fn then
		emf.reply(AS_USAGE)
		return
	end
	as_player = player
	local ok, err = pcall(fn, world, rest)
	as_player = nil
	if not ok then error(err, 0) end
end)
