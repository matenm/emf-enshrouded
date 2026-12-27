"""tools/models/shared_normals.py: corners that touch share one normal, unless the surface has a true edge there."""
import copy
import math
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "tools", "models"))

import make_mod  # noqa: E402
import shared_normals  # noqa: E402


def unit(v):
    n = math.sqrt(sum(c * c for c in v))
    return tuple(c / n for c in v)


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def tangent(n):
    """A unit tangent square on n, with w -1."""
    t = (1.0, 0.0, 0.0)
    return unit(tuple(t[k] - n[k] * dot(t, n) for k in range(3))) + (-1.0,)


def roof(bend, material=0):
    """Two quads that meet along the z axis, `bend` degrees between their faces, each with corners and normals of its
    own (the way a texture seam splits a surface)."""
    a = math.radians(bend / 2)
    left, right = (-math.sin(a), math.cos(a), 0.0), (math.sin(a), math.cos(a), 0.0)
    x, y = math.cos(a), -math.sin(a)
    pos = [(-x, y, 0.0), (0.0, 0.0, 0.0), (0.0, 0.0, 1.0), (-x, y, 1.0),
           (0.0, 0.0, 0.0), (x, y, 0.0), (x, y, 1.0), (0.0, 0.0, 1.0)]
    nrm = [left] * 4 + [right] * 4
    return {"material": material, "pos": pos, "nrm": nrm, "tan": [tangent(n) for n in nrm], "uv": [(0.0, 0.0)] * 8,
            "skin": None, "lods": [[(0, 1, 2), (0, 2, 3), (4, 5, 6), (4, 6, 7)]]}


def test_corners_on_a_gentle_bend_share_a_normal():
    g = roof(30)
    changed = shared_normals.share([g], limit=60)
    assert changed == 4
    for a, b in ((1, 4), (2, 7)):
        assert g["nrm"][a] == g["nrm"][b]
        assert abs(g["nrm"][a][1] - 1.0) < 1e-9


def test_a_true_edge_stays_hard():
    g = roof(90)
    before = copy.deepcopy(g)
    assert shared_normals.share([g], limit=60) == 0
    assert g == before


def test_only_normals_and_tangents_change():
    g = roof(30)
    before = copy.deepcopy(g)
    shared_normals.share([g], limit=60)
    for key in ("pos", "uv", "skin", "lods", "material"):
        assert g[key] == before[key]
    for i in (0, 3, 5, 6):  # corners that touch nothing keep theirs to the bit
        assert g["nrm"][i] == before["nrm"][i] and g["tan"][i] == before["tan"][i]


def test_tangents_fit_the_new_normals():
    g = roof(50)
    shared_normals.share([g], limit=60)
    for n, t in zip(g["nrm"], g["tan"]):
        assert abs(dot(n, t[:3])) < 1e-9
        assert abs(math.sqrt(dot(t[:3], t[:3])) - 1.0) < 1e-9
        assert t[3] == -1.0


def test_surfaces_of_two_materials_share_too():
    g = roof(30)
    parts = []
    for first, material in ((0, 0), (4, 1)):
        part = {k: g[k][first:first + 4] for k in ("pos", "nrm", "tan", "uv")}
        parts.append(dict(part, material=material, skin=None, lods=[[(0, 1, 2), (0, 2, 3)]]))
    assert shared_normals.share(parts, limit=60) == 4
    assert parts[0]["nrm"][1] == parts[1]["nrm"][0]


def test_a_thin_sheets_two_sides_stay_apart():
    """A tuft of fur: the same quad twice, back to back, on the same corners."""
    g = {"material": 0, "pos": [(0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (1.0, 0.0, 1.0), (0.0, 0.0, 1.0)] * 2,
         "nrm": [(0.0, -1.0, 0.0)] * 4 + [(0.0, 1.0, 0.0)] * 4, "uv": [(0.0, 0.0)] * 8, "skin": None,
         "lods": [[(0, 1, 2), (0, 2, 3), (4, 6, 5), (4, 7, 6)]]}
    g["tan"] = [tangent(n) for n in g["nrm"]]
    before = copy.deepcopy(g)
    assert shared_normals.share([g], limit=60) == 0
    assert g == before


def test_a_tuft_on_smooth_skin_does_not_bend_the_skins_normal():
    """Three faces on one edge (a tuft stands on the skin): the skin's two halves still share, the tuft keeps its own."""
    g = roof(20)
    g["pos"] += [(0.0, 0.0, 0.0), (0.0, 0.0, 1.0), (0.0, 1.0, 0.5)]
    g["nrm"] += [(1.0, 0.0, 0.0)] * 3
    g["tan"] += [(0.0, 1.0, 0.0, 1.0)] * 3
    g["uv"] += [(0.0, 0.0)] * 3
    g["lods"][0].append((8, 9, 10))
    shared_normals.share([g], limit=60)
    assert g["nrm"][8] == (1.0, 0.0, 0.0)
    assert g["nrm"][1] == g["nrm"][4]
    assert abs(g["nrm"][1][1] - 1.0) < 1e-9


def test_a_face_without_area_does_not_matter():
    g = roof(30)
    g["lods"][0].append((1, 1, 2))
    assert shared_normals.share([g], limit=60) == 4
    assert abs(g["nrm"][1][1] - 1.0) < 1e-9


def test_a_model_that_is_smooth_already_is_left_as_it_was():
    """Normals that differ by rounding only: not a bit changes, so such a model builds the same bytes as before."""
    g = roof(0.02)
    before = copy.deepcopy(g)
    assert shared_normals.share([g], limit=60) == 0
    assert g == before


def test_the_build_shares_normals_on_every_body_of_ours_and_leaves_the_games_own_alone():
    ours, games = roof(30), roof(30)
    before = copy.deepcopy(games)
    assert make_mod.finish_groups({"name": "a", "glb": "a.glb"}, [ours]) == 4
    assert ours["nrm"][1] == ours["nrm"][4]
    assert make_mod.finish_groups({"name": "b", "new_skeleton": {}, "glb": "b.glb"}, [roof(30)]) == 4
    assert make_mod.finish_groups({"name": "c", "game_dump": "dump/c"}, [games]) == 0
    assert games == before
