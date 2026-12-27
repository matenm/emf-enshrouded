"""Compares all that Beastmaster says in its tests between two versions: a change to its code that must not change a text.

    python tools/beastmaster_said.py <commit> [--exe build/mini/t.exe] [--tests "care*,treat*"]

Runs the tests twice, with the mod as it is in <commit> and as it is here, each writing its messages, windows, wheels,
markers and network messages to a file (EMF_SAID, tests/lua_test_fake.h), and shows the first differences. Then it lists the texts written
out in say(...), say.n(...) and mark(...) that no test ever said: those are not proven by this. The exit code is 1 when
something differs.

Lines are compared test by test without their order: Lua goes through a table in another order in every run. The mod's
timings and the number in the name of the tests' folder are left out. A line that still differs now and then without a change is chosen by such an order: run it again.
"""
import argparse
import collections
import io
import os
import pathlib
import re
import subprocess
import sys
import tarfile
import tempfile

import beastmaster_texts

REPO = pathlib.Path(__file__).resolve().parents[1]


def run(exe, tests, mods, out):
    env = dict(os.environ, EMF_SAID=str(out), EMF_MODS=str(mods))
    return subprocess.Popen([str(exe), "-sf=*test_beastmaster.cpp"] + ([f"-tc={tests}"] if tests else []), env=env,
                            cwd=REPO, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL)


def unsaid(texts, said):
    """The texts of beastmaster_texts.mod_texts() that `said` has nowhere, with anything in their {places}."""
    def found(text):
        parts = re.split(r"\{\w+\}", text.replace("\\", "\\x5c").replace("\n", "\\x0a"))
        parts = [p for p in parts if p]  # a place at either end says nothing, and costs a search from every letter
        return re.search("[^\n]*?".join(re.escape(p) for p in parts), said) is not None
    return [(where, t) for text, (one, where, *_) in texts.items() for t in ([one] if one else []) + [text] if not found(t)]


def by_test(said):
    """{test: its lines, counted}"""
    out, now = {}, None
    for line in re.sub(r"est_\d+_", "est_", said).split("\n"):  # the test program's own folder
        if line.startswith("== "):
            now = out.setdefault(line[3:], collections.Counter())
        elif now is not None and line and "Beastmaster's timings over" not in line:
            now[line] += 1
    return out


def differences(before, after):
    a, b, out = by_test(before), by_test(after), []
    for test in sorted(a.keys() | b.keys()):
        old, new = a.get(test, collections.Counter()), b.get(test, collections.Counter())
        if old != new:
            out += [f"== {test}"] + [f"- {x}" for x in (old - new)] + [f"+ {x}" for x in (new - old)]
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("commit")
    ap.add_argument("--exe", default="build/mini/t.exe")
    ap.add_argument("--tests", default="")
    a = ap.parse_args(argv)
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        tar = subprocess.run(["git", "archive", a.commit, "mods/beastmaster"], cwd=REPO, capture_output=True, check=True).stdout
        with tarfile.open(fileobj=io.BytesIO(tar)) as t:
            t.extractall(tmp, filter="data")
        exe = (REPO / a.exe).resolve()
        two = [run(exe, a.tests, tmp / "mods", tmp / "before.txt"), run(exe, a.tests, REPO / "mods", tmp / "after.txt")]
        codes = [p.wait() for p in two]
        before, after = ((tmp / n).read_text(encoding="utf-8", errors="backslashreplace") for n in ("before.txt", "after.txt"))
    if not before or not after:
        print("nothing was said: is the test program built with this version of tests/lua_test_fake.h?")
        return 1
    diff = differences(before, after)
    for line in diff[:60]:
        print(line[:300])
    print(f"{before.count(chr(10))} lines before, {after.count(chr(10))} after: {'the same' if not diff else 'NOT the same'}"
          f" (the tests ended with {codes[0]} and {codes[1]})")
    left = unsaid(beastmaster_texts.mod_texts()[0], after)
    print(f"{len(left)} texts that no test said:")
    for where, t in left:
        print(f"  {where}: {t!r}")
    return 1 if diff else 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main())
