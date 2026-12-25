-- The effects of the beasts' breaths (mods/beastmaster/abilities.lua spawns them by their GUIDs): frost, fire and poison
-- from the mouth, seen only: they deal nothing themselves. A content script of the beasts pack and of the wilds pack
-- (make_mod.py "content_scripts"): the pack that comes first adds them, the other finds them there.
--
-- Each is a copy of the game's weapon-gem effect (a template with an effect, a lifetime and its replication) that shows
-- the flamethrower's effect in colours of its own.
--
-- The GUIDs below are FIXED FOREVER: Beastmaster knows the effects by them.
if not loader.features.patch then return end

local BASE = "155a3096-7dbf-429c-b909-4f6096f7e1ec"  -- VFX_WeaponGem_GemOfBleeding_Debuff_Tick
local FLAMES = "5063d426-8e3d-43c1-8dbe-adf80152c1b9"  -- the flamethrower's effect
local REACH_M, BLOWS_S, LIVES_S = 5, 1.2, 2.5

local BREATHS = {  -- the colours: at the mouth, in the middle, at the end (0xAABBGGRR)
	{ guid = "7c1f4b52-93de-4c0a-8f36-2b5a90d1e701", name = "Beastmaster_FrostBreath", colours = { 0xfffffaeb, 0xffffc878, 0xffe65a28 } },
	{ guid = "7c1f4b52-93de-4c0a-8f36-2b5a90d1e702", name = "Beastmaster_FireBreath", colours = { 0xff9ee1ff, 0xff1572ff, 0xff0a28ff } },
	{ guid = "7c1f4b52-93de-4c0a-8f36-2b5a90d1e703", name = "Beastmaster_PoisonBreath", colours = { 0xff8cffdc, 0xff14dc6e, 0xff0a6e1e } },
}

local TEMPLATE = "keen::ecs::TemplateResource"

local function bits(x) return (string.unpack("<I4", string.pack("<f", x))) end

local function there(guid)
	local ok, found = pcall(game.assets.get_resource, guid, TEMPLATE)
	return ok and found or nil
end

local function add(b, base, registry)
	local c = b.colours
	local parameters = { c[1], bits(1), bits(REACH_M), c[3], bits(0.2), c[2], bits(BLOWS_S) }
	local t = game.assets.create_resource(base.data, TEMPLATE, b.guid, 0).data
	t.name = b.name
	for i = #t.components, 1, -1 do
		local part = t.components[i]
		if part.type == "keen::ecs::VfxComponentResource" then
			part.value.vfx = FLAMES
		elseif part.type == "keen::ecs::LifeTime" then
			part.value.lifeTime.value = math.floor(LIVES_S * 1000000000)
		elseif part.type == "keen::ecs::VfxComponent" then
			part.value.slot = "Root"
		elseif part.type == "keen::ecs::VfxParametersTemplateComponent" then
			for k = 1, 16 do part.value.parameters.data[k] = parameters[k] or 0 end
		elseif part.type == "keen::ecs::AudioComponent" then
			table.remove(t.components, i)
		end
	end
	if registry then table.insert(registry, b.guid) end
end

local base = there(BASE)
if not base then
	print("Beastmaster breaths: the game's effect is gone, the breaths are not seen")
	return
end
local listing = game.assets.get_resources_by_type("keen::GuidRegistryResource")[1]
local registry = nil  -- the game's list of templates, when the base is on it
if listing then
	for _, g in ipairs(listing.data.guids) do
		if tostring(g):lower() == BASE then registry = listing.data.guids break end
	end
end
for _, b in ipairs(BREATHS) do
	if not there(b.guid) then
		local ok, err = pcall(add, b, base, registry)
		print("Beastmaster breaths: " .. b.name .. (ok and " added" or " failed: " .. tostring(err)))
	end
end
