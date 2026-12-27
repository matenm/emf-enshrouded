-- Texts shown to players.
local M = {}

-- `text` in at most `n` bytes, ".." at its end when it was longer; never cut inside a character (names can be in any script).
function M.cut(text, n)
	if #text <= n then return text end
	local at = n - 2
	while at > 0 and (text:byte(at + 1) & 0xC0) == 0x80 do at = at - 1 end
	return text:sub(1, at) .. ".."
end

-- What the loader's windows take, in bytes and rows: with one text over it the whole window does not open, and one that is
-- open goes (EMF: src/core/window_request.h, checked in core/overlay/window_model.cpp; Kiln:
-- native/plugins/emf/src/v26_model.h, checked in v26_model.cpp).
M.TOOLTIP = 512
local TITLE, KEY, ROWS, ACTIONS = 64, 48, 256, 16
local ROW = { text = 256, heading = 256, bar = 256, subtitle = 256, trailing = 256, tooltip = M.TOOLTIP, badge = 48, hint = 64 }
local KEYS = { "button", "row", "slot", "input", "key" }

local function copy(t)
	local out = {}
	for k, v in pairs(t) do out[k] = v end
	return out
end

local function fit_row(r)
	for _, k in ipairs(KEYS) do
		if type(r[k]) == "string" and #r[k] > KEY then  -- a key cannot be cut: the row takes no clicks
			r = { text = r.text or "", tooltip = r.tooltip, same_line = r.same_line }
			break
		end
	end
	local out = r
	for k, most in pairs(ROW) do
		if type(r[k]) == "string" and #r[k] > most then
			if out == r then out = copy(r) end
			out[k] = M.cut(r[k], most)
		end
	end
	return out
end

local function fit_rows(rows, most, more)
	local out = {}
	for i = 1, math.min(#rows, most) do out[i] = fit_row(rows[i]) end
	if more and #rows > most then out[most] = { text = ".." } end
	return out
end

-- Window definition `def` (emf.window's) with every text cut to what the loader takes; `def` stays as it is.
function M.window(def)
	local out = copy(def)
	for _, k in ipairs({ "title", "counter" }) do
		if type(out[k]) == "string" then out[k] = M.cut(out[k], TITLE) end
	end
	if out.rows then out.rows = fit_rows(out.rows, ROWS, true) end
	if out.detail then out.detail = fit_rows(out.detail, ROWS, true) end
	if out.actions then out.actions = fit_rows(out.actions, ACTIONS) end
	return out
end

-- The same for a window's model (beasts_window's W:model), which another mod or an older game lays out.
local MODEL = { tip = M.TOOLTIP, badge = ROW.badge, counter = TITLE }
local function fit_model(v)
	local out = {}
	for k, x in pairs(v) do
		if type(x) == "table" then
			out[k] = fit_model(x)
		elseif type(x) == "string" and k ~= "key" and k ~= "pic" then
			out[k] = M.cut(x, MODEL[k] or ROW.text)
		else
			out[k] = x
		end
	end
	return out
end
function M.model(m)
	local out = fit_model(m)
	if type(out.title) == "string" then out.title = M.cut(out.title, TITLE) end
	return out
end

return M
