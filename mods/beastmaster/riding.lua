-- Riding your own beasts, and those a friend shares: who may ride which, and what the rest of the mod leaves alone meanwhile.
-- OFF since 1.37.3 (M.ON): nobody rides, and no choice, key, command or text of the mod speaks of it. A Kiln mod, the
-- Beastmaster Rides that came with 1.31 to 1.37.2, holds the rider and steers the beast (emf.libraries is Kiln's bridge to C# mods); without it, or
-- on a core without the bridge, nobody rides.
--   "beastmaster-rides:ride.begin" v1 {entity, rider, height, forward, strike} and "ride.end" v1 {entity} answer
--   {ok, error}; `strike` is the attack the beast makes when its rider presses Jump (a game sequence's GUID);
--   "beastmaster-rides:ride.changed" v1 tells {entity, rider, state = "riding" | "ended", reason}.
-- M.new(env) where env has: api (emf.libraries or nil), now(world), tell(world, player, text), level(beast) (its loyalty),
-- and began(world, id, ride), ended(world, id, ride): a friend sat down on a shared beast, or got off (sharing.lua)
local species = require("species")
local words = require("words")
local mark = words.mark

local M = {}
local R = {}
R.__index = R

M.ON = false
M.MOD = "beastmaster-rides"
M.FROM_LOYALTY = 3
M.REACH_M = 6    -- the rider stands this close (the C# mod's own limit too)
local ASKED_S = 10  -- a seat asked for that nothing was heard of since is forgotten

-- Where the rider sits: metres over the beast's feet and ahead of them, at its model's own size (the game scales both, and
-- the rider, with the beast), by the kind; a colour version sits like its animal. A kind that is not here is too small.
local SADDLE = {
	wolf = { 0.6, 0 }, hound = { 0.62, 0 }, boar = { 0.72, 0 }, sabretooth = { 1.15, 0 }, aurochs = { 0.7, 0 },
	bear = { 1.2, -0.3 }, brown_bear = { 0.95, -0.2 }, wilds_panther = { 0.85, 0 }, lion = { 0.85, 0 }, lioness = { 0.85, 0 },
	packcamel = { 0.8, 0 }, packmule = { 0.55, 0 }, packllama = { 0.45, 0 },
}

-- What a ridden beast does when its rider presses Jump: its own lunge, by the animation graph it runs. The hit is the
-- beast's, as in any fight (its loyalty, talents and ability count). Pack beasts have none.
local STRIKE = {
	["3180813f-a50d-47fc-be92-29a2383bd47d"] = "8c0f4ec7-f7db-4bce-9f71-5e4fb5fda344",  -- wolf, hound
	["aed0ecec-8a98-4fd3-a450-ab4c508b0ad4"] = "c4aa690e-1ce3-4c45-802e-0c5437eceffd",  -- boar, aurochs
	["9c1b120e-4901-495c-9cc0-5de134fbe140"] = "e22bf248-6bee-414e-8fc3-b95f920498ec",  -- sabretooth, bears, big cats
}

function M.strike(id)
	local sp = species.by_id(id)
	return sp and not species.is_carrier(id) and STRIKE[sp.graph] or nil
end

-- The saddle of a kind (a species id): its height and how far ahead; or nil.
function M.saddle(id)
	local sp = species.by_id(id)
	local at = sp and (SADDLE[sp.id] or SADDLE[sp.colour_of or sp.rare_of])
	if at then return at[1], at[2] end
end

local WHY = {  -- Kiln's reasons a ride did not begin, in the player's words
	OutOfRange = mark("you were too far away"), SeatBusy = mark("somebody rides it"), RiderBusy = mark("you ride already"),
	Ineligible = mark("your game needs the Beastmaster Rides mod too"), TimedOut = mark("it did not hold still"),
}

function M.new(env)
	local r = setmetatable({ env = env, rides = {} }, R)
	if M.ON and env.api then
		r.token = env.api.subscribe(M.MOD .. ":ride.changed", 1, function(world, ev, err)
			if not err and type(ev) == "table" then r:changed(world, ev) end
		end, "server")
	end
	return r
end

-- A new world (or a reload): nobody rides.
function R:reset() self.rides, self.absent = {}, nil end

function R:available() return self.token ~= nil and not self.absent end

-- Whether the core takes C# mods and the Rides mod is not among them: asked with a ride to end that is none.
function R:missing(world)
	if not self.token then return false end
	local asked, no = self.env.api.call(world, M.MOD .. ":ride.end", 1, { entity = 0 }, function() end)
	if not asked and no == "unavailable" then self.absent = true end
	return self.absent == true
end

-- Whether beast entity `id` is ridden, or about to be.
function R:has(id) return self.rides[id] ~= nil end

-- The player entity on beast entity `id`, or nil.
function R:rider(id) return self.rides[id] and self.rides[id].rider end

-- The ride of player entity `p`: its beast's entity and the ride {rider, beast, riding, at, lent}, or nil. `lent`: the
-- rider's account, on a friend's beast.
function R:of(p)
	for id, ride in pairs(self.rides) do
		if ride.rider == p then return id, ride end
	end
end

-- Why player `p` cannot ride beast `b` (theirs, or shared with them) now, or nil. Second: true when only the distance is in the way.
function R:refusal(world, p, b)
	local say, t = words.of(p, world:account(p)), { name = b.name }
	if not M.saddle(b.species) then return say("{name} is too small to ride.", t) end
	if b.young then return say("{name} is too young to ride: wait until it is grown.", t) end
	if not b.out or not b.entity or not world:position(b.entity) then return say("{name} is not out: call it first.", t) end
	if self.rides[b.entity] and self.rides[b.entity].rider ~= p then return say("Somebody rides {name} now.", t) end
	if self.env.level(b) < M.FROM_LOYALTY and not species.is_carrier(b.species) then  -- a pack beast earns no loyalty
		return say("{name} does not carry you yet: it needs loyalty {n}. Fight together, or train it.",
			{ name = b.name, n = M.FROM_LOYALTY })
	end
	if not self:available() then
		return say("Riding needs the Beastmaster Rides mod (it comes with Beastmaster, for Kiln).")
	end
	local x, y, z = world:position(p)
	local bx, by, bz = world:position(b.entity)
	if not x then return say("You are not in the world.") end
	local d = math.sqrt((x - bx) ^ 2 + (y - by) ^ 2 + (z - bz) ^ 2)
	if d > M.REACH_M then return say("Go to {name} first: it is {n} m away.", { name = b.name, n = string.format("%.0f", d) }), true end
end

-- Asks for the seat. `before()` runs once it is sure that it is asked. Returns what to tell the player, and whether.
function R:begin(world, p, b, before, lent)
	local why = self:refusal(world, p, b)
	if why then return why, false end
	local say = words.of(p, world:account(p))
	local id = b.entity
	local height, forward = M.saddle(b.species)
	local strike = M.strike(b.species)
	local ride = { rider = p, beast = b, at = self.env.now(world), lent = lent }
	local asked, no = self.env.api.call(world, M.MOD .. ":ride.begin", 1,
		{ entity = id, rider = p, height = height, forward = forward, strike = strike }, function(w, reply, err)
			if self.rides[id] ~= ride or not err and type(reply) == "table" and reply.ok then return end
			self.rides[id] = nil
			self.env.tell(w, p, say("You cannot ride {name} now: {why}.",
				{ name = b.name, why = tostring(err or reply and reply.error) }))
		end)
	if not asked then
		self.absent = no == "unavailable" or nil
		return self:refusal(world, p, b) or say("You cannot ride {name} now: try again in a moment.", { name = b.name }), false
	end
	before()
	self.rides[id] = ride
	return strike and say("You climb on {name}. Jump: it attacks. Hold Sneak to get off.", { name = b.name })
		or say("You climb on {name}. Hold Sneak to get off.", { name = b.name }), true
end

-- The player gets off. Returns what to tell them, or nil when they do not ride.
function R:finish(world, p)
	local id, ride = self:of(p)
	if not id then return nil end
	local asked = self.env.api.call(world, M.MOD .. ":ride.end", 1, { entity = id }, function(_, reply, err)
		if (err or type(reply) == "table" and reply.ok == false) and self.rides[id] == ride then self.rides[id] = nil end
	end)
	-- the Rides mod is gone, or forgot the ride (it was reloaded): nothing says it ended
	if asked then ride.leaving = ride.leaving or self.env.now(world) else self.rides[id] = nil end
	return words.of(p, world:account(p))("You get off {name}.", { name = ride.beast.name })
end

function R:changed(world, ev)
	local ride = self.rides[ev.entity]
	if not ride or ride.rider ~= ev.rider then return end
	if ev.state == "riding" then
		if ride.lent and not ride.riding then self.env.began(world, ev.entity, ride) end
		ride.riding = true
	elseif ev.state == "ended" then
		self.rides[ev.entity] = nil
		if ride.lent and ride.riding then self.env.ended(world, ev.entity, ride) end
		if not ride.riding and ev.reason ~= "Voluntary" then
			local say = words.of(ride.rider, world:account(ride.rider))
			self.env.tell(world, ride.rider, say("You cannot ride {name} now: {why}.", { name = ride.beast.name,
				why = WHY[ev.reason] and say.known(WHY[ev.reason])
					or say("the game did not let you on; try again ({reason})", { reason = tostring(ev.reason) }) }))
		end
	end
end

function R:step(world)
	for id, ride in pairs(self.rides) do
		if not world:position(id) or ride.beast.entity ~= id
			or not ride.riding and self.env.now(world) - ride.at > ASKED_S
			or ride.leaving and self.env.now(world) - ride.leaving > ASKED_S then
			self.rides[id] = nil
		end
	end
end

return M
