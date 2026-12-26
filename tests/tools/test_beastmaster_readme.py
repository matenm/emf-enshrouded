"""The README's command table names every chat command of Beastmaster, with the words it takes."""
import re
from pathlib import Path

MOD = Path(__file__).resolve().parents[2] / "mods" / "beastmaster"


def rows():
    readme = (MOD / "README.md").read_text(encoding="utf-8")
    return re.findall(r"^\| ((?:`[^`]*`[^|`]*)+) \|", readme.replace("\\|", "/"), re.M)


def commands():
    main = (MOD / "main.lua").read_text(encoding="utf-8")
    return dict(re.findall(r'^\s*command\("(\w+)",\s*"([^"]*)"', main, re.M))


def test_every_command_has_a_row():
    table = "\n".join(rows())
    assert len(commands()) > 20
    missing = [name for name in commands() if not re.search(rf"/beastmaster {name}\b", table)]
    assert missing == []


def test_a_row_names_the_words_its_command_takes():
    table = rows()
    for name, text in commands().items():
        args = text.split(":")[0]
        for choice in re.findall(r"\b(?:passive|assist|defending|aggressive|reset)\b", args):
            shown = "\n".join(r for r in table if re.search(rf"/beastmaster {name}\b", r))
            assert re.search(rf"\b{choice}\b", shown), f"{name}: {choice}"
