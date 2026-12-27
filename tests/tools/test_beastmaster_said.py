"""tools/beastmaster_said.py: what differs between two records of all that the mod says."""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "tools"))
import beastmaster_said as bs  # noqa: E402

BEFORE = "== one\nnote\tA\nnote\tB\n== two\nreply\t3 min\nreply\tBeastmaster's timings over 0 s: worst 0\n"


def test_another_order_and_the_timings_are_no_difference():
    after = "== one\nnote\tB\nnote\tA\n== two\nreply\tBeastmaster's timings over 0 s: worst 1\nreply\t3 min\n"
    assert bs.differences(BEFORE, after) == []


def test_a_changed_a_missing_and_a_second_line_are_found():
    after = "== one\nnote\tA\nnote\tA\nnote\tB\n== two\nreply\t3.0 min\n"
    assert bs.differences(BEFORE, after) == ["== one", "+ note\tA", "== two", "- reply\t3 min", "+ reply\t3.0 min"]


def test_texts_that_nobody_said():
    texts = {"{n} beasts come.": ("{n} beast comes.", "a.lua:1"), "Two\nrows {x}": (None, "a.lua:2"), "Never": (None, "a.lua:3")}
    said = "== t\nnote\t12 beasts come.\nreply\tTwo\\x0arows of it\n"
    assert bs.unsaid(texts, said) == [("a.lua:1", "{n} beast comes."), ("a.lua:3", "Never")]
