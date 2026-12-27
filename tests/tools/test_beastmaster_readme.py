"""Beastmaster's texts for players: MANUAL.md has every command and every setting once, as a table row, with the words a
command takes and the default and range mod.json gives; README.md stays short; the links between the pages work."""
import json
import re
from pathlib import Path

MOD = Path(__file__).resolve().parents[2] / "mods" / "beastmaster"
DOCS = ("README.md", "MANUAL.md", "MODDING.md")
README_WORDS = 1800  # a player reads it in five minutes


def text(name):
    return (MOD / name).read_text(encoding="utf-8")


def rows():
    """The first cells of the command tables."""
    return re.findall(r"^\| `([^`]*)` \|", text("MANUAL.md"), re.M)


def commands():
    """/beastmaster's commands with their help: command(), and the two helpers for those with a beast's name."""
    main = text("main.lua")
    found = dict(re.findall(r'^\s*command\("(\w+)",\s*"([^"]*)"', main, re.M))
    found.update(re.findall(r'^\s*(?:stable|care)_command\("(\w+)",\s*"([^"]*)"', main, re.M))
    # stay, guard and follow are made in a loop
    loop = re.search(r"for _, w in ipairs\(\{ (.*?) \}\) do\n\s*local help", main)
    found.update({w: "" for w in re.findall(r'"(\w+)"', loop.group(1))})
    found.pop("ride", None)  # off (riding.lua, M.ON)
    return found


def console():
    return set(re.findall(r'emf\.command\("(\w+)"', text("main.lua"))) - {"beastmaster"}


def settings():
    return {s["key"]: s for s in json.loads(text("mod.json"))["settings"]}


def setting_rows():
    """key -> the cells of each row that has it in its first cell."""
    found = {}
    for line in text("MANUAL.md").splitlines():
        m = re.match(r"^\| .*? \(`(\w+)`\) \|", line)
        if m:
            found.setdefault(m.group(1), []).append([c.strip() for c in line.strip("|").split("|")])
    return found


def test_every_command_has_one_row():
    names = [m.group(1) for r in rows() if (m := re.match(r"/beastmaster (\w+)", r))]
    assert len(commands()) > 35
    assert {"stay", "guard", "follow", "active", "treat"} <= set(commands())
    assert sorted(names) == sorted(commands())


def test_every_console_command_has_one_row():
    names = [m.group(1) for r in rows() if (m := re.match(r"beastmaster\.(\w+)", r))]
    assert len(console()) > 8
    assert sorted(names) == sorted(console())


def test_a_row_names_the_words_its_command_takes():
    table = rows()
    for name, help_text in commands().items():
        args = help_text.split(":")[0]
        for choice in re.findall(r"\b(?:passive|assist|defending|aggressive|reset)\b", args):
            shown = "\n".join(r for r in table if re.search(rf"/beastmaster {name}\b", r))
            assert re.search(rf"\b{choice}\b", shown), f"{name}: {choice}"


def test_every_setting_has_one_row_with_its_default_and_range():
    table = setting_rows()
    assert len(settings()) > 80
    assert sorted(table) == sorted(settings())
    for key, s in settings().items():
        assert len(table[key]) == 1, key
        cells = table[key][0]
        assert cells[0] == f"{s['label']} (`{key}`)"
        default = s["default"]
        shown = {True: "on", False: "off"}[default] if isinstance(default, bool) else str(default)
        assert cells[1].strip("`") == shown, key
        if s["type"] == "slider":
            assert cells[2] == f"{s['min']} to {s['max']}", key


def test_the_controller_mod_runs_words_that_exist():
    pack = MOD.parents[1] / "kiln" / "beastmaster-controller"
    keys = json.loads((pack / "blocks" / "keys.json").read_text(encoding="utf-8"))["keyBindings"]
    assert keys["orders"]["additionalKeys"]["controller"] == "Pad:LB+Back"  # as the manual says
    for key in keys.values():
        word = key["does"]["command"].split()
        assert word[0] == "beastmaster" and word[1] in commands()
        assert key["does"]["commandTarget"] == "server"


def test_the_readme_stays_short_and_names_the_keys():
    readme = text("README.md")
    assert len(readme.split()) <= README_WORDS
    defaults = settings()
    for key in ("wheel_key", "whistle_key"):
        assert re.search(rf"\b{defaults[key]['default']}\b", readme), key


def test_no_page_offers_riding():
    for path in (MOD / "README.md", MOD / "MANUAL.md", MOD / "mod.json",
                 *(MOD.parents[1] / "kiln" / "beastmaster-controller").rglob("*.*")):
        left = path.read_text(encoding="utf-8").replace("Beastmaster Rides", "").replace("beastmaster-rides", "")
        assert not re.search(r"\b(?:rid(?:e|es|den|ing|ers?)|get off|climb(?:s|ed)?|carr(?:y|ies) you)\b", left, re.I), path.name


def anchors(name):
    heads = re.findall(r"^#+ (.+)$", re.sub(r"```.*?```", "", text(name), flags=re.S), re.M)
    return {re.sub(r"[^\w\- ]", "", h.lower()).replace(" ", "-") for h in heads}


def test_the_links_between_the_pages_work():
    for name in DOCS:
        links = re.findall(r"\]\(([\w.]*)(?:#([\w-]+))?\)", text(name))
        assert links, name
        for page, anchor in links:
            assert (MOD / (page or name)).is_file(), f"{name}: {page}"
            assert not anchor or anchor in anchors(page or name), f"{name}: {page}#{anchor}"


def test_no_em_dashes():
    for name in DOCS:
        assert not re.search("[\u2013\u2014]", text(name)), name
