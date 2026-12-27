-- The Beasts window drawn in the game's look by Beastmaster Window, a small C# mod for Kiln that only draws: it gets the
-- window's model (beasts_window's W:model) through Kiln's bridge to C# mods (emf.libraries) and sends the clicks back.
-- Every rule stays here in Lua. Without that mod, or on a core without the bridge, there is no such screen and the
-- window is drawn the plain way (beasts_window's host screen).
--   M.new(api) -> a screen for beasts_window (open, update, picture, wants_model), or nil without `api` (emf.libraries)
-- The C# mod's side: "beastmaster-window:ui.show" v1 takes {opening = n, model = {...}} (nil model: close it) and
-- answers {ok = true}; "beastmaster-window:ui.action" v1 tells {opening = n, kind = "click" | "rename" | "closed",
-- key = the clicked row's or button's key, text = the new name}.
local text = require("text")

local M = {}
M.MOD = "beastmaster-window"
M.SHOW = M.MOD .. ":ui.show"
M.ACTION = M.MOD .. ":ui.action"

function M.new(api, log)
	if not api then return nil end
	log = log or function() end
	local s = { wants_model = true, failed = false }
	local opening, on_event, on_fail = 0, nil, nil
	local live = false

	local token, why = api.subscribe(M.ACTION, 1, function(world, ev, err)
		if err or type(ev) ~= "table" or not live or ev.opening ~= opening then return end
		if ev.kind == "closed" then
			live = false
			on_event(world, { kind = "closed", reason = "player" })
		elseif ev.kind == "click" or ev.kind == "rename" then
			on_event(world, { kind = ev.kind, key = ev.key, text = ev.text })
		end
	end, "server")
	if not token then
		log("Beastmaster Window is not used: " .. tostring(why))
		return nil
	end

	local function send(world, model, first)
		local n = opening
		return api.call(world, M.SHOW, 1, { opening = n, model = text.model(model) }, function(w, reply, err)
			if n ~= opening or not live then return end
			if err or type(reply) ~= "table" or not reply.ok then
				-- the C# mod is there but cannot show it (no game UI, an error): the plain window from now on
				live = false
				if first then
					s.failed = true
					log("Beastmaster Window could not show the window (" .. tostring(err or reply and reply.error) ..
						"): the plain window is used.")
					if on_fail then on_fail(w) end
				end
			end
		end)
	end

	-- Opens it; false when the C# mod is not there (nothing was asked of it). `failed(world)` runs when it was asked and
	-- could not show the window after all.
	function s.open(world, def, fn, failed)
		if s.failed then return false end
		opening = opening + 1
		on_event, on_fail, live = fn, failed, true
		if not send(world, def.model, true) then
			live = false
			return false
		end
		return true
	end

	-- New contents; false when it is closed.
	function s.update(world, def)
		if not live then return false end
		send(world, def.model, false)
		return true
	end

	function s.close(world)
		if not live then return end
		live = false
		api.call(world, M.SHOW, 1, { opening = opening }, function() end)
	end

	function s.picture() return nil end  -- the C# mod reads the portraits itself, by the model's `pic` key
	return s
end

return M
