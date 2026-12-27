"""Beastmaster's texts in other languages: words.lua against words_spec.lua, and tools/beastmaster_texts.py."""
import pathlib
import re
import shutil
import subprocess
import sys

import pytest

REPO = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools"))
import beastmaster_texts as bt  # noqa: E402

WORDS = REPO / "mods" / "beastmaster" / "words.lua"

LUA = '''
-- say("in a comment")
local function go(say, n)
	say("Hello.")
	say("Two " .. "pieces, {a}", { a = f(1, "x") })
	other.say("not ours") x:say("nor this")
	if n then return say(name) end
	local t = { name = mark("Strength"), text = words.mark("not found") }
	say.known(t.name) say.list(names) words.of(p, a)("Direct.") words.of(p)(name)
	return say.n(count(a, b), "{n} beast", "{n} beasts\\nhere", { n = 1 })
end
'''


@pytest.mark.skipif(not shutil.which("lua"), reason="needs lua 5.4 on PATH")
def test_words(tmp_path):
    (tmp_path / "languages").mkdir()
    out = subprocess.run(["lua", str(REPO / "tests" / "tools" / "words_spec.lua"), str(WORDS), tmp_path.as_posix()],
                         capture_output=True, text=True, timeout=60, stdin=subprocess.DEVNULL)
    assert out.returncode == 0, out.stdout + out.stderr


def test_the_texts_in_a_source():
    found, unclear = bt.texts_in(LUA)
    assert [(one, text) for one, text, _ in found] == [
        (None, "Hello."), (None, "Two pieces, {a}"), (None, "Strength"), (None, "Direct."), ("{n} beast", "{n} beasts\nhere")]
    assert unclear == [7]


def test_add_fills_a_file_and_keeps_what_is_there(tmp_path, capsys):
    (tmp_path / "a.lua").write_text(LUA, encoding="utf-8")
    assert bt.main(["pl", "--add"], tmp_path) == 0
    path = tmp_path / "languages" / "pl.txt"
    text = path.read_text(encoding="utf-8")
    assert "# a.lua:10\nen: {n} beast\nen: {n} beasts\\nhere\none:\nfew:\nmany:\n" in text
    path.write_text(text.replace("en: Hello.\nto:", "en: Hello.\nto: Cześć.") + "\nen: Gone\nto: Nie ma\n", encoding="utf-8")
    capsys.readouterr()
    assert bt.main(["pl"], tmp_path) == 0
    out = capsys.readouterr().out
    assert "4 missing, 1 no longer in the mod, 0 mistakes" in out and "Hello." not in out
    assert bt.main(["pl", "--add"], tmp_path) == 0
    assert "to: Cześć." in path.read_text(encoding="utf-8")


def test_mistakes_are_told(tmp_path, capsys):
    (tmp_path / "languages").mkdir()
    (tmp_path / "languages" / "de.txt").write_bytes(b"to: x\nen: {a}\nto: {b}\nhm\nen: c\nto: \xff\n"
                                                      b"en: {n} of {a}\nto: {a}\none: {a}\nmany: {n}\n")
    assert bt.main([], tmp_path) == 1
    out = capsys.readouterr().out
    for line in ("line 1: no English", "line 3: {b} is not", "line 4: starts with none", "line 6: not UTF-8",
                 "line 8: {n} is missing", "line 10: {a} is missing", "6 mistakes"):
        assert line in out


def test_the_template(tmp_path):
    (tmp_path / "care.lua").write_text(LUA, encoding="utf-8")
    (tmp_path / "x.lua").write_text('say("One")\n-- texts: a button\nsay("Two") say("Hello.")\n', encoding="utf-8")
    assert bt.main(["--template"], tmp_path) == 0
    text = (tmp_path / "languages" / "template.txt").read_text(encoding="utf-8")
    assert f"# ---- {bt.SHOWN['care']} ----\n\nen: Hello.\nto:\n" in text
    assert "en: {n} beast\nen: {n} beasts\\nhere\none:\nmany:\n" in text
    assert text.endswith("en: One\nto:\n\n# ---- a button ----\n\nen: Two\nto:\n")
    assert bt.read_language(tmp_path / "languages" / "template.txt") == ({}, [])
    assert bt.language_files(tmp_path) == []  # it is no language


def test_the_mods_template_has_its_texts_of_now():
    now = (bt.MOD / "languages" / "template.txt").read_bytes().replace(b"\r\n", b"\n").decode("utf-8")
    texts, _ = bt.mod_texts()
    assert now == bt.template(texts), "run: python tools/beastmaster_texts.py --template"
    assert [w for _, w, note in texts.values() if not note] == [], "say in SHOWN where the file's texts are shown"


def test_countdowns_are_texts_of_the_mod():
    source = (bt.MOD / "countdown.lua").read_text(encoding="utf-8")
    listed = re.findall(r'"([^"^]*\{time\}[^"]*)"', source)
    texts, _ = bt.mod_texts()
    assert len(listed) == 7 and [t for t in listed if t not in texts] == []


def test_the_mod():
    texts, unclear = bt.mod_texts()
    assert "Your place is not known yet." in texts and not unclear
    for path in bt.language_files():
        assert not bt.read_language(path)[1], path.name


def test_the_forms_are_those_of_words_lua():
    form = re.search(r"local FORM = \{(.*?)\n\}", WORDS.read_text(encoding="utf-8"), re.S).group(1)
    assert set(re.findall(r"\b([a-z]{2}) = always", form)) == bt.NO_ONE
    assert set(re.findall(r"\b([a-z]{2}) = (?!always)", form)) - {"fr"} == bt.FEW
