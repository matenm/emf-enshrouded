-- The whistle (1.34.0; its key, the wheel, /beastmaster whistle): the beasts out that follow their owner come to their
-- side at once. An Attack order or a hunt ends, one on a chase turns back, and for HEEL_S they fight nothing and go
-- after nothing by themselves (Attack ends that). One farther than FAR_M is put behind its owner, as the leash does.
-- A beast on Stay or Guard keeps its post; beasts that stepped aside by the command come back.
local M = {}

M.HEEL_S = 5
local FAR_M = 30
local EVERY_S = 2  -- one whistle per player in this time (a joined player's come as messages)

local function names(list) return table.concat(list, ", ") end

-- `pack`: pack.lua's object; `calm`: its calm. Returns what to say, or nil when they whistled a moment ago.
function M.blow(pack, calm, world, owner, account)
	local env, now = pack.env, pack.env.now(world)
	local last = pack.whistled[account]
	if last and now >= last and now - last < EVERY_S then return nil end
	pack.whistled[account] = now
	local come, keep, ridden, out = {}, {}, nil, false
	for _, b in ipairs(env.beasts():list(account)) do out = out or b.out end
	if not out then return "No beast of yours is out: call one first." end
	if pack:is_aside(account) then return pack:back_from_aside(world, account, owner) end
	local ox, oy, oz = world:position(owner)
	if not ox then return "Your place is not known yet." end
	for _, b in ipairs(env.beasts():list(account)) do
		local id = b.out and b.entity
		local x, y, z
		if id and pack.ids[id] then x, y, z = world:position(id) end
		if not x then  -- luacheck: ignore (at home, or it rests)
		elseif pack:ridden(id) then
			ridden = b.name
		elseif pack:posted(b) then
			keep[#keep + 1] = b.name
		else
			if #come == 0 then pack.idle:stop(world, account) end  -- they get up
			come[#come + 1] = b.name
			pack:end_order(world, id)
			pack.recall[id] = now + M.HEEL_S
			calm(world, id)
			if (x - ox) ^ 2 + (y - oy) ^ 2 + (z - oz) ^ 2 > FAR_M * FAR_M and emf.teleport then
				local tx, ty, tz = pack.beside:spot(world, owner, pack:number(account, b))
				if emf.teleport(world, id, tx, ty + 0.5, tz, { ground = true }) then pack.moved[id] = now end
			end
			emf.emit("server", "StartGuardingEvent", { guardingEntityId = id, guardedEntityId = owner })
		end
	end
	if #come > 0 then
		pack.heel[account] = now + M.HEEL_S
		pack.assists[account] = nil
	end
	local kept = #keep > 0 and names(keep) .. (#keep == 1 and " keeps its spot" or " keep their spots") .. " (Stay or Guard)"
	if #come == 0 then
		if kept then return kept .. ": tell " .. (#keep == 1 and "it" or "them") .. " to Follow first." end
		if not ridden then return "Your beasts out cannot come now: they rest." end
		return env.riding and env.riding(owner) and "You are riding " .. ridden .. "." or "Somebody rides " .. ridden .. " now."
	end
	return "You whistle: " .. names(come) .. (#come == 1 and " comes" or " come") .. " to you." .. (kept and " " .. kept .. "." or "")
end

return M
