-- Texts shown to players.
local M = {}

-- `text` in at most `n` bytes, ".." at its end when it was longer; never cut inside a character (names can be in any script).
function M.cut(text, n)
	if #text <= n then return text end
	local at = n - 2
	while at > 0 and (text:byte(at + 1) & 0xC0) == 0x80 do at = at - 1 end
	return text:sub(1, at) .. ".."
end

return M
