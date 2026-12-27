"""The texts of Beastmaster that have no translation yet.

    python tools/beastmaster_texts.py              every language in mods/beastmaster/languages: how many are missing
    python tools/beastmaster_texts.py de           German: the missing texts, those the mod no longer has, and mistakes
    python tools/beastmaster_texts.py de --add     the missing ones are put at the end of languages/de.txt, to be filled in
    python tools/beastmaster_texts.py --template   writes languages/template.txt: every text with a note where it is shown

A text is found where the mod says it: say("...") and say.n(count, "one", "many") with the words written out there (also right
behind a call that gives the say: words.of(player, account)("...")), and mark("...") for one that stands in a table (mods/beastmaster/words.lua). The exit code is 1 when a language file has a mistake.
The note of a text is SHOWN's for its file, or what the last comment "-- texts: ..." above it in the file says.
"""
import argparse
import pathlib
import re
import sys

MOD = pathlib.Path(__file__).resolve().parents[1] / "mods" / "beastmaster"
FEW = {"pl", "ru", "uk", "cs", "ro"}  # the languages with a form of their own for a few (FORM in words.lua)
NO_ONE = {"ja", "ko", "zh", "th", "vi", "id", "ms"}  # and those with one form for every count
TOKEN = re.compile(r'--\[(=*)\[.*?\]\1\]|--[^\n]*|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|\[(=*)\[.*?\]\2\]|\w+|\.\.\.?|\s+|.', re.S)
CODE = re.compile(r"[a-z]{2}(_[a-z0-9]{2,3})?")  # a language file's name
NOTE = re.compile(r"--\s*texts:\s*(.+?)\s*$", re.M)
# Where the texts of each file are shown, for the translators.
SHOWN = {
    "abilities": "a beast's card: its ability and what it does",
    "bag": "a message at the pack beast's bag",
    "beast_line": "the line of your beasts at the bottom left of the screen",
    "beasts_window": "the Beasts window",
    "breeding": "messages about pairs and young ones, and their state on a card",
    "care": "a card's treats and armour: buttons, their tooltips, and messages",
    "client": "a message on the screen of a player who joined",
    "deeds": "a beast's card and /beastmaster title: what it did and its titles",
    "fight": "a message in a fight",
    "finds": "what beasts at home find: a card's button, and messages",
    "first_tame": "a message at the first wild beast beaten down",
    "forecast": "the chances of a young one: a partner's tooltip, and /beastmaster pair ... odds",
    "game_screen": "the Beasts window in the game's look",
    "guide": "the Guide page and /beastmaster guide",
    "home": "messages about beasts at home",
    "journal": "the Journal page and /beastmaster journal",
    "limits": "messages about the world's limits on beasts out",
    "live": "messages about a beast's own place at home",
    "main": "a message, or the answer to a command",
    "markers": "a marker's name, and the answer to /beastmaster markers",
    "milestones": "the Milestones page, and a message when one is reached",
    "missing": "a message to the host: parts of the mod that are not installed",
    "modes": "how beasts fight: the wheel, a card's button and messages",
    "nature": "a beast's card: its nature and quirks",
    "orders": "the Orders page",
    "pack": "messages about beasts out",
    "riding": "messages about riding",
    "roster": "why a new name is refused, and where a beast comes from (its card)",
    "sharing": "a card's button and messages about beasts shared with other players",
    "species": "the names of the kinds; they also stand inside sentences",
    "species_wilds": "the names of the kinds; they also stand inside sentences",
    "stable": "messages about stables, and what to build",
    "tactics": "a beast's card: the pack tactics",
    "talents": "a beast's card and /beastmaster talents: the talents",
    "tame": "messages while you tame or feed a wild beast",
    "threat": "a message in a fight",
    "tips": "a tip for a new player",
    "track": "the answer to Track",
    "training": "messages about Training Grounds",
    "trial_day": "the daily trial: its name and rule",
    "trials": "the trials: messages, and /beastmaster trial",
    "welcome": "a message some seconds after you came into the world",
    "whistle": "the answer to Whistle",
    "words": "a list of names",
}
ESCAPES = {"n": "\n", "t": "\t"}
# What the loader's screens draw with the fonts they come with (kFontRanges in src/core/overlay/font_plan.cpp)
DRAWN = ((0x20, 0xFF), (0x100, 0x17F), (0x400, 0x52F))


def tokens(source):
    out, line = [], 1
    for m in TOKEN.finditer(source):
        t = m.group(0)
        if not t.isspace() and not t.startswith("--"):
            out.append((t, line))
        line += t.count("\n")
    return out


def arguments(toks, i):
    """The arguments of the call whose "(" is toks[i]: a text for one written out (also in pieces with ..), else None."""
    args, now, depth = [], [], 0
    for t, _ in toks[i:]:
        if t in "([{":
            depth += 1
        elif t in ")]}":
            depth -= 1
        if depth == 0 or (depth == 1 and t == ","):
            args.append(now)
            now = []
            if depth == 0:
                break
        elif not (depth == 1 and t == "(" and not now and not args):
            now.append(t)
    return [literal(a) for a in args]


def literal(toks):
    if not toks or any(t[0] not in "\"'" for t in toks[::2]) or any(t != ".." for t in toks[1::2]) or len(toks) % 2 == 0:
        return None
    return "".join(re.sub(r"\\(.)", lambda m: ESCAPES.get(m.group(1), m.group(1)), t[1:-1]) for t in toks[::2])


def texts_in(source):
    """[(one or None, text, line)] in the order of the source, and the lines of calls whose text is not written out."""
    toks, found, unclear = tokens(source), [], []
    for i, (t, line) in enumerate(toks[:-1]):
        if t == ")" and toks[i + 1][0] == "(" and toks[i + 2][0][0] in "\"'":
            text = arguments(toks, i + 1)[0]
            if text is not None:
                found.append((None, text, line))
            continue
        if t not in ("say", "mark") or (i and toks[i - 1][0] in (".", ":", "function")):
            continue
        if toks[i + 1][0] == "(":
            args = arguments(toks, i + 1)
            one, text = None, args[0]
        elif t == "say" and [x for x, _ in toks[i + 1:i + 4]] == [".", "n", "("]:
            args = arguments(toks, i + 3) + [None, None]
            one, text = args[1], args[2]
            text = text if one is not None else None
        else:
            continue
        if text is None:
            if t == "say":  # another function may be called mark
                unclear.append(line)
        else:
            found.append((one, text, line))
    return found, unclear


def mod_texts(mod=MOD):
    """{text: (one or None, "file:line", note)} and ["file:line"] of the unclear ones."""
    out, unclear = {}, []
    for path in sorted(mod.glob("*.lua")):
        source = path.read_text(encoding="utf-8")
        found, bad = texts_in(source)
        notes = [(source.count("\n", 0, m.start()) + 1, m.group(1)) for m in NOTE.finditer(source)]
        unclear += [f"{path.name}:{line}" for line in bad]
        for one, text, line in found:
            if text not in out or (one and not out[text][0]):
                note = ([n for at, n in notes if at <= line] or [SHOWN.get(path.stem, "")])[-1]
                out[text] = (one, f"{path.name}:{line}", note)
    return out, unclear


def places(text):
    return set(re.findall(r"\{([A-Za-z0-9]+)\}", text))


def read_language(path):
    """{English: {tag: text}} and the mistakes, as words.lua reads the file."""
    out, bad, key = {}, [], None
    for number, raw in enumerate(path.read_bytes().removeprefix(b"\xef\xbb\xbf").split(b"\n"), 1):
        try:
            line = raw.decode("utf-8").strip()
        except UnicodeDecodeError:
            bad.append(f"line {number}: not UTF-8 (save the file as UTF-8)")
            continue
        m = re.match(r"(en|to|one|few|many)\s*:\s*(.*)$", line)
        if not m:
            if line and not line.startswith("#"):
                bad.append(f"line {number}: starts with none of en: to: one: few: many: #")
            continue
        tag, text = m.group(1), m.group(2).replace("\\n", "\n")
        if tag == "en":
            key = text
        elif key is None:
            bad.append(f"line {number}: no English text before it")
        elif text:
            out.setdefault(key, {})[tag] = text
            strange = places(text) - places(key)
            lost = places(key) - places(text) - ({"n"} if tag == "one" else set())
            if strange:
                bad.append(f"line {number}: {{{min(strange)}}} is not in the English text")
            elif lost:
                bad.append(f"line {number}: {{{min(lost)}}} is missing")
            undrawn = {c for c in text if c != "\n" and not any(a <= ord(c) <= b for a, b in DRAWN)}
            if undrawn:
                print(f"note: line {number}: check in the game that its windows draw {' '.join(sorted(undrawn))}")
    return out, bad


def template(texts):
    """languages/template.txt. No line numbers: it stays as it is when only other code of the mod changes."""
    out = [HEAD]
    note = None
    for text, (one, _, now) in texts.items():
        if now != note:
            note = now
            out.append(f"# ---- {note} ----\n")
        lines = ([f"en: {one}"] if one else []) + [f"en: {text}"] + (["one:", "many:"] if one else ["to:"])
        out.append("\n".join(line.replace("\n", "\\n") for line in lines) + "\n")
    return "\n".join(out)


HEAD = """# Every text of Beastmaster, for a translation. Made by tools/beastmaster_texts.py --template: do not edit this file, copy it
# to your language's code (de.txt, pl.txt, pt_br.txt) and write after "to:", or after "one:" and "many:". What you leave
# empty is shown in English. Leave the "en:" lines as they are. MODDING.md ("Translating") says more.
"""


def forms(code, one):
    if one is None:
        return ["to"]
    first = code[:2]
    return (["one"] if first not in NO_ONE else []) + (["few"] if first in FEW else []) + ["many"]


def missing(code, texts, have):
    return {t: v for t, v in texts.items() if any(f not in have.get(t, {}) for f in forms(code, v[0]))}


def entry(code, text, one, where, have):
    lines = [f"# {where}"] + ([f"en: {one}"] if one else []) + [f"en: {text}"]
    lines += [f"{f}: {have.get(f, '')}".rstrip() for f in forms(code, one)]
    return "\n".join(line.replace("\n", "\\n") for line in lines) + "\n"


def language_files(mod=MOD):
    return [p for p in sorted((mod / "languages").glob("*.txt")) if CODE.fullmatch(p.stem)]


def main(argv=None, mod=MOD):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("language", nargs="?", help="a file's name in languages, without .txt: de, pt_br")
    ap.add_argument("--add", action="store_true", help="put the missing texts into the file")
    ap.add_argument("--template", action="store_true", help="write languages/template.txt")
    a = ap.parse_args(argv)
    if a.language and not CODE.fullmatch(a.language) or a.add and not a.language:
        ap.error("say a language: de, or pt_br")
    texts, unclear = mod_texts(mod)
    print(f"{len(texts)} texts" + (f"; not written out in the call: {', '.join(unclear)}" if unclear else ""))
    if a.template:
        (mod / "languages").mkdir(exist_ok=True)
        (mod / "languages" / "template.txt").write_bytes(template(texts).encode("utf-8"))
        return 0
    mistakes = 0
    for path in [mod / "languages" / f"{a.language}.txt"] if a.language else language_files(mod):
        have, bad = read_language(path) if path.exists() else ({}, [])
        left = missing(path.stem, texts, have)
        old = [t for t in have if t not in texts]
        mistakes += len(bad)
        print(f"{path.name}: {len(left)} missing, {len(old)} no longer in the mod, {len(bad)} mistakes")
        for line in bad:
            print("  " + line)
        if a.add and left:
            path.parent.mkdir(exist_ok=True)
            before = path.read_text(encoding="utf-8-sig") if path.exists() else ""
            new = "\n".join(entry(path.stem, t, one, f"{note} ({where})" if note else where, have.get(t, {}))
                            for t, (one, where, note) in left.items())
            path.write_text((before.rstrip("\n") + "\n\n" if before else "") + new, encoding="utf-8")
        elif a.language:
            for t, (_, where, _) in left.items():
                print(f"  missing ({where}): {t!r}")
            for t in old:
                print(f"  no longer in the mod: {t!r}")
    return 1 if mistakes else 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main())
