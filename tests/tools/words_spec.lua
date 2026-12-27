-- Unit tests for mods/beastmaster/words.lua (the texts in the player's language), run by test_beastmaster_texts.py with
-- a Lua 5.4 interpreter: lua words_spec.lua <words.lua> <a folder with languages/xx.txt, written by the test>.
local path, dir = assert(arg[1]), assert(arg[2])
local failures, ran, logs = 0, 0, {}
local language = "de_de"

local function test(name, fn)
	ran, logs, language = ran + 1, {}, "de_de"
	emf = { dir = dir, log = function(t) logs[#logs + 1] = t end, language = function() return language end,
		local_player = function() return 1 end }
	local ok, err = pcall(fn, dofile(path))
	if not ok then
		failures = failures + 1
		io.stderr:write("FAIL ", name, ": ", tostring(err), "\n")
	end
end
local function eq(a, b)
	if a ~= b then error(string.format("%q ~= %q", tostring(a), tostring(b)), 2) end
end
local function write(name, text)
	local f = assert(io.open(dir .. "/languages/" .. name .. ".txt", "wb"))
	f:write(text)
	f:close()
end
local function comes(say, n) return say.n(n, "{n} beast comes.", "{n} beasts come.") end

test("English: the text itself, one and many; a value with a place's name in it is not filled again", function(words)
	local say = words.speaker("en_us")
	eq(say("Hello."), "Hello.")
	eq(say("{a} and {b}, {c}: 5 %", { a = "{b}", b = "%1" }), "{b} and %1, {c}: 5 %")
	eq(comes(say, 1), "1 beast comes.")
	eq(comes(say, 0), "0 beasts come.")
	eq(#logs, 0)
end)

test("a list of names, a text from a table, a whole number that Lua keeps as a float", function(words)
	local say = words.speaker("en_us")
	eq(say.list({ "Fang" }), "Fang")
	eq(say.list({ "Fang", "Rex" }), "Fang and Rex")
	eq(say.list({ "Fang", "Rex", "Tusk" }), "Fang, Rex and Tusk")
	eq(say.known(words.mark("{n} min"), { n = 6 / 2 }), "3 min")
	eq(say("{n} m", { n = 2.5 }), "2.5 m")
	eq(say("{n}", { n = math.huge }), "inf")
	write("de", "en: {names} and {last}\nto: {names} und {last}\nen: Strength\nto: Kraft\n")
	local de = words.speaker("de_de")
	eq(de.list({ "Fang", "Rex", "Tusk" }), "Fang, Rex und Tusk")
	eq(de.known("Strength"), "Kraft")
end)

test("a translation: the text, the count's form, the places in another order; what is missing is English", function(words)
	write("de", "\xEF\xBB\xBF# German\r\n\r\nen: {a} rides {b}.\r\nto: Auf {b} reitet {a}.\r\n\r\nen: {n} beast comes.\r\n" ..
		"en: {n} beasts come.\r\none: {n} Tier kommt.\r\nmany: {n} Tiere kommen.\r\nen: Empty\r\nto:\r\nen: Two\\nrows\r\nto: Zwei\\nZeilen")
	local say = words.of(1, "a")
	eq(say("{a} rides {b}.", { a = "Ann", b = "Rex" }), "Auf Rex reitet Ann.")
	eq(comes(say, 1), "1 Tier kommt.")
	eq(comes(say, 3), "3 Tiere kommen.")
	eq(say("Empty"), "Empty")
	eq(say("Not there."), "Not there.")
	eq(say("Two\nrows"), "Zwei\nZeilen")
	eq(#logs, 0)
end)

test("Polish has three forms; without the one that is needed, the one for many", function(words)
	write("pl", "en: {n} beasts come.\none: {n} a\nfew: {n} b\nmany: {n} c\nen: {n} x\nmany: {n} y\n")
	local say = words.speaker("pl_pl")
	for n, form in pairs({ [0] = "c", "a", "b", [4] = "b", [5] = "c", [12] = "c", [21] = "c", [22] = "b", [112] = "c" }) do
		eq(comes(say, n), n .. " " .. form)
	end
	eq(say.n(2, "{n} w", "{n} x"), "2 y")
end)

test("a region's file goes before its language's", function(words)
	write("pt", "en: Yes\nto: Sim\nen: Bus\nto: Autocarro\n")
	write("pt_br", "en: Bus\nto: Onibus\n")
	eq(words.speaker("pt_br")("Bus"), "Onibus")
	eq(words.speaker("pt_br")("Yes"), "Sim")
	eq(words.speaker("pt_pt")("Bus"), "Autocarro")
end)

test("a broken file: its bad lines are English and are in the log once; the good ones count", function(words)
	write("fr", "to: nothing before it\nen: {a} rests.\nto: {b} dort.\nen: Bytes\nto: \xFF\xFE\nwhat is this\nen: Good\nto: Bon {\nen: Good\nmany:\n")
	local say = words.speaker("fr_fr")
	eq(say("{a} rests.", { a = "Rex" }), "Rex rests.")
	eq(say("Bytes"), "Bytes")
	eq(say("Good"), "Bon {")
	eq(say("nothing"), "nothing")
	words.speaker("fr_fr")
	eq(#logs, 1)
	eq(logs[1]:find("4 lines not used: line 1: no English text before it; line 3: {b} is not in the English text", 1, true) ~= nil, true)
	write("cs", string.rep("\0\xFF:{}%\n", 1000))
	eq(words.speaker("cs_cz")("Good"), "Good")
end)

test("a place left out or misspelt: that form is English, the others count; the one for 1 may do without its number", function(words)
	write("ro", "en: {a} rests {n} s.\nto: {a} doarme.\nen: {n} beasts come.\none: O fiara vine.\nfew: Cateva fiare vin.\n" ..
		"many: {n} de fiare vin.\nen: {a} and {b}\nto: {b} si {A}\nen: {n} beasts of {a}\none: O fiara\nmany: {a}: {n}\n")
	local say = words.speaker("ro_ro")
	eq(say("{a} rests {n} s.", { a = "Rex", n = 3 }), "Rex rests 3 s.")
	eq(comes(say, 1), "O fiara vine.")
	eq(comes(say, 3), "3 beasts come.")
	eq(comes(say, 30), "30 de fiare vin.")
	eq(say("{a} and {b}", { a = "Rex", b = "Luna" }), "Rex and Luna")
	eq(say.n(1, "{n} beast of {a}", "{n} beasts of {a}", { a = "Ann" }), "1 beast of Ann")
	eq(say.n(30, "{n} beast of {a}", "{n} beasts of {a}", { a = "Ann" }), "Ann: 30")
	eq(logs[1]:find("4 lines not used: line 2: {n} is missing; line 5: {n} is missing; line 8: {A} is not in the English text; " ..
		"line 10: {a} is missing", 1, true) ~= nil, true)
	eq(say("{a} and {b}"), "{a} and {b}")
end)

test("a region's bad line leaves its language's good one", function(words)
	write("pt", "en: Bus {n}\nto: Autocarro {n}\n")
	write("pt_br", "en: Bus {n}\nto: Onibus\n")
	eq(words.speaker("pt_br")("Bus {n}", { n = 4 }), "Autocarro 4")
end)

test("no file, no io, no emf.language: English", function(words)
	eq(words.speaker("sv_se")("Good"), "Good")
	local open = io.open
	io.open = nil
	local ok, said = pcall(function() return words.speaker("it_it")("Good") end)
	io.open = open
	eq(ok, true)
	eq(said, "Good")
	emf.language = nil
	eq(words.of(1, "a")("{a} rides {b}."), "{a} rides {b}.")
end)

test("whose language: this game's for its own player, what their game said for one who joined, else English", function(words)
	eq(words.of(1, "a"), words.speaker("de_de"))
	eq(words.of(2, "b"), words.speaker("en_us"))
	eq(words.of(nil, nil), words.speaker("en_us"))
	words.heard("b", "pl_pl")
	eq(words.of(2, "b"), words.speaker("pl_pl"))
	for _, bad in ipairs({ "../../x", "DE_de", "de", "de_de/..", 7, {}, "de_" .. ("x"):rep(99) }) do
		words.heard("b", bad)
		eq(words.of(2, "b"), words.speaker("en_us"))
	end
	language = nil  -- the dedicated server, or too early
	eq(words.of(1, "a"), words.speaker("en_us"))
end)

print(ran .. " tests, " .. failures .. " failed")
os.exit(failures == 0 and 0 or 1)
