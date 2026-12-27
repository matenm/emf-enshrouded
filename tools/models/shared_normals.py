"""Corners that touch share one normal, so the shading runs on over a texture seam as it does on the game's creatures.

A model whose texture is cut into many small islands has several corners at one place, and generators often give each
its own normal: the light then breaks along every seam into sharp triangles. share() lets two faces that meet at an
edge share the normals there when the bend between them is within a limit; sharper edges (horns, claws, hooves,
buckles, tufts of fur) stay hard. Only normals and tangents change: no corner is added, taken away or moved.
"""
import math

LIMIT = 60.0     # degrees: a sharper bend between two faces is a true edge
AGAINST = 75.0   # degrees: a corner whose normal is farther from the shared one keeps its own
AGREE = 0.5      # degrees: normals this close are the same already (the game stores them in about such steps)
PLACE = 1e4      # corners within 0.1 mm of each other are at one place


def _sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _length(a):
    return math.sqrt(_dot(a, a))


def _fit_tangent(t, n):
    """The tangent turned square onto the normal n, its w kept; one that lies along n gets another direction."""
    d = _dot(t, n)
    s = (t[0] - n[0] * d, t[1] - n[1] * d, t[2] - n[2] * d)
    if _length(s) < 1e-6:
        s = _cross(n, (1.0, 0.0, 0.0) if abs(n[0]) < 0.9 else (0.0, 1.0, 0.0))
    ln = _length(s)
    return (s[0] / ln, s[1] / ln, s[2] / ln, t[3])


def _pairs(sides, cos_limit):
    """The faces that go on into each other over one edge: for each, at most one other, the flattest first."""
    found = []
    for i in range(len(sides)):
        for k in range(i + 1, len(sides)):
            a, b = sides[i], sides[k]
            bend = _dot(a[3], b[3])
            if a[2] != b[2] and bend >= cos_limit:  # neighbours run along their common edge in opposite directions
                found.append((-bend, i, k))
    used = set()
    for _, i, k in sorted(found):
        if i not in used and k not in used:
            used.update((i, k))
            yield sides[i], sides[k]


def share(groups, limit=LIMIT):
    """Change the groups' normals and tangents in place; returns the number of corners changed."""
    pos = [p for g in groups for p in g["pos"]]
    nrm = [n for g in groups for n in g["nrm"]]
    ids = {}
    place = [ids.setdefault((round(p[0] * PLACE), round(p[1] * PLACE), round(p[2] * PLACE)), len(ids)) for p in pos]
    weight = [0.0] * len(pos)  # the angle a corner's faces take up there
    edges, base = {}, 0
    for g in groups:
        for tri in g["lods"][0]:
            t = [i + base for i in tri]
            face = _cross(_sub(pos[t[1]], pos[t[0]]), _sub(pos[t[2]], pos[t[0]]))
            area = _length(face)
            if area < 1e-12 or len({place[i] for i in t}) < 3:
                continue
            face = (face[0] / area, face[1] / area, face[2] / area)
            for c in range(3):
                a, b, o = t[c], t[(c + 1) % 3], t[(c + 2) % 3]
                u, v = _sub(pos[b], pos[a]), _sub(pos[o], pos[a])
                weight[a] += math.atan2(area, _dot(u, v))
                forward = place[a] < place[b]
                key = (place[a], place[b]) if forward else (place[b], place[a])
                edges.setdefault(key, []).append((a, b, True, face) if forward else (b, a, False, face))
        base += len(g["pos"])
    parent = list(range(len(pos)))

    def root(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    cos_limit = math.cos(math.radians(limit)) - 1e-9
    for sides in edges.values():
        for one, two in _pairs(sides, cos_limit):
            for i, k in ((one[0], two[0]), (one[1], two[1])):
                parent[root(i)] = root(k)
    together = {}
    for i in range(len(pos)):
        together.setdefault(root(i), []).append(i)
    new = {}
    cos_agree = math.cos(math.radians(AGREE))
    cos_against = math.cos(math.radians(AGAINST))
    for members in together.values():
        if len(members) < 2 or all(_dot(nrm[members[0]], nrm[i]) > cos_agree for i in members):
            continue
        s = [sum(nrm[i][k] * weight[i] for i in members) for k in range(3)]
        ln = _length(s)
        if ln < 1e-9:
            continue
        n = (s[0] / ln, s[1] / ln, s[2] / ln)
        for i in members:
            if nrm[i] != n and _dot(nrm[i], n) >= cos_against:
                new[i] = n
    base = 0
    for g in groups:
        for i in range(len(g["pos"])):
            n = new.get(base + i)
            if n:
                g["nrm"][i] = n
                g["tan"][i] = _fit_tangent(g["tan"][i], n)
        base += len(g["pos"])
    return len(new)
