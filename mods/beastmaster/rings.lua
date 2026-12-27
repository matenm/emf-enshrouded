-- The beast wheel with rings on a joined player's game: its entries as a message. An entry is a text, or a table
-- {label = text, ...} with a ring of entries of its own (emf.wheel's form); JSON has no such mixed table, so on the way a
-- ring is {l = text, r = {texts}}.
local cut = require("text").cut

local M = {}

local ENTRIES_MAX, RING_MAX, LABEL_MAX = 32, 32, 96

-- Whether this game's wheel has rings.
function M.here()
	return emf.wheel_rings ~= nil and emf.wheel_rings() >= 3
end

-- A label as it goes on the way: a player's game takes no wheel with a longer one, and a translation can be long.
function M.short(label) return cut(label, LABEL_MAX) end

function M.pack(tree)
	local out = {}
	for i, e in ipairs(tree) do
		if type(e) == "table" then
			out[i] = { l = M.short(e.label), r = {} }
			for j, x in ipairs(e) do out[i].r[j] = M.short(x) end
		else
			out[i] = M.short(e)
		end
	end
	return out
end

local function label(v) return type(v) == "string" and #v <= LABEL_MAX and v or nil end

-- The entries for emf.wheel from a message's `v`, and the label at each path ("3" or "3,2"); nil: not such a list.
function M.unpack(v)
	if type(v) ~= "table" or #v == 0 or #v > ENTRIES_MAX then return nil end
	local tree, at = {}, {}
	for i = 1, #v do
		local e = v[i]
		if type(e) == "table" then
			if not label(e.l) or type(e.r) ~= "table" or #e.r == 0 or #e.r > RING_MAX then return nil end
			local ring = { label = e.l }
			for j = 1, #e.r do
				if not label(e.r[j]) then return nil end
				ring[j], at[i .. "," .. j] = e.r[j], e.r[j]
			end
			tree[i] = ring
		else
			if not label(e) then return nil end
			tree[i], at[tostring(i)] = e, e
		end
	end
	return tree, at
end

return M
