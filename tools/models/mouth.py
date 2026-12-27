"""A real mouth for a creature whose closed mouth is one skin: the lips are cut open and get an inside.

  python tools/models/mouth.py <mouth.json> <in.glb> <out.glb> [--uv=x,y,size] [--like=<glb>] [--set=key:value,...]

The mesh is cut along a lip line: a closed path of edges from the left corner of the mouth over the upper lip to the
right corner and back over the lower lip. What the line encloses (the crude teeth and the skin between the lips) goes;
an inside comes in its place: lips, gums, palate, floor, throat, a tongue and teeth, as a second primitive with the
material game_material_1 (the slot the skin does not wear; or, with --uv, in a square of a texture the model has
already). Nothing outside the line moves, unless "meet" or "chin" says so. The skin around the mouth is shared anew between
head and jaw: the upper lip follows the head, the lower the jaw, and over a few centimetres at the corner the one runs into
the other.

mouth.json (places in game space: x to the creature's left, y up, z forward, metres, each snapped to the nearest vertex):
  "upper", "lower": [[x, y, z], ...]  points of the lip line, both from the left corner to the right one
                                       (--like=<glb>: they are the places of that model, whose reshaped copy this is)
  "head", "jaw", "tongue": "j015", "j016", ["j018", "j019", "j020"]
  "straighten": {"degrees": 20, "pivot": "j015", "shift": 0, "bones": {"j015": 1, "j014": 0.5}}  optional, for a model
                                       made with its head to one side: first the head is turned about the upright
                                       through the bone "pivot" and moved "shift" metres across, by these shares
  other keys: SHAPE's (--set=key:value,... gives them on the command line)
"""
import heapq
import json
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gltf_in  # noqa: E402

# lengths are for a mouth SIZE long from corner to front, and grow with it
SIZE = 0.15
SHAPE = {
    "soft": 0.045,         # over this length from the corner the lips grow to their thickness
    "corner": 0.05,        # over this length of lip from the corner, head and jaw share the skin
    "columns": 21,         # points along each jaw
    "gum": 0.0,            # the gums this much higher (the teeth stand further out)
    "canine": 0.046,       # length of the upper canines
    "canine_low": 0.040,   # and of the lower ones
    "bare": "",            # "up" or "low": that jaw's canines lie outside the other lip when the mouth is shut (the jaw
                           # that is wider there); all others are tucked in
    "stout": 1.0,          # the upper canines this much thicker for their length
    "slide": 0.0,          # and follow the jaw with this share: short with the mouth shut, they come out as it opens
    "root": 0.25,          # and go on into the gum by this share of their length
    "lean": 1.2,           # the other teeth lean inward by at most this share of their height
    "tooth": 0.0165,       # height of the biggest cheek teeth
    "palate": 0.020, "floor": 0.017,
    "incisors": 1.12, "canine_at": (.030, .0215), "cheek": 6, "tongue_lift": .006, "tongue_moves": .9,
    "shut": 15.,           # degrees the jaw closes past the model's own pose in the clips
    "chin": 0.0,           # the lower jaw drawn back by this share of its length (a young one's muzzle is short)
    "narrow": 0.0,         # and its front made narrower by this share, so that the upper canines pass outside it
    "follow": 1.0,         # the jaw turns with this share of its bone: less than 1 opens and shuts less
    "held_open": 0.0,      # degrees the calm clips (walk, run) hold the jaw open: the lower jaw is turned up in the model by as
                           # much, so that they show it shut; every other clip opens it by so much less
    "behind": 0.10,        # the skin further than this from the mouth keeps its weights
    "slot": 0,             # the material slot of the skin (1 on the sabretooth); the mouth gets the other one
    "under": 0.,           # degrees: what hangs below the chin (a mane) goes along with the jaw, less and less over these
    "neck": [],            # bones whose hold on it the jaw then takes over
    "lip_up": 1., "lip_low": 1.,    # thickness of the lips: the teeth of a jaw stand this much further in
    "meet": 0.,            # the lower lip comes up to the upper one where the model's lips stand apart, and this much
    "meet_over": 0.35,     # further, behind it; the skin below follows, less and less over this length
}
# where things lie in the square texture: left, top, width, height
UPPER, LOWER, THROAT, TONGUE, TEETH = (0, 0, 1, .34), (0, .34, 1, .24), (0, .58, 1, .10), (0, .68, .6, .32), (.62, .68, .38, .32)
# rings from the lip inward: in from the lip, up from it (upper jaw), share of the way to the middle where the cheek is an arch
RINGS_UP = [(.0040, .0005, .10), (.0080, .0070, .20), (.0110, .0020, .32), (.0190, .0040, .50), (None, None, .74)]
RINGS_LOW = [(.0040, .0005, .10), (.0070, .0065, .20), (.0095, .0015, .32), (.0175, .0035, .50), (None, None, .74)]


def smooth(x):
    x = np.clip(x, 0, 1)
    return x * x * (3 - 2 * x)


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def weld(p, eps=2e-5):
    """(index of one vertex for each place, place of each vertex)"""
    _, first, inv = np.unique(np.round(p / eps).astype(np.int64), axis=0, return_index=True, return_inverse=True)
    return first, inv.ravel()


def graph(q, f):
    """{place: {neighbour: length}}"""
    g = {}
    for a, b in ((0, 1), (1, 2), (2, 0)):
        for i, j in zip(f[:, a].tolist(), f[:, b].tolist()):
            if i != j:
                d = float(np.linalg.norm(q[i] - q[j]))
                g.setdefault(i, {})[j] = d
                g.setdefault(j, {})[i] = d
    return g


def distances(g, starts, limit=1e9, blocked=()):
    dist, back, heap = {s: 0. for s in starts}, {}, [(0., s) for s in starts]
    while heap:
        d, i = heapq.heappop(heap)
        if d > dist[i] or d > limit:
            continue
        for j, w in g.get(i, {}).items():
            if j not in blocked and d + w < dist.get(j, 1e9):
                dist[j], back[j] = d + w, i
                heapq.heappush(heap, (d + w, j))
    return dist, back


def path_through(g, stops):
    """the shortest way along the edges through all the stops, no vertex twice"""
    out = [stops[0]]
    for a, b in zip(stops, stops[1:]):
        if a == b:
            continue
        used = set(out[:-1])
        dist, back = distances(g, [a], blocked=used)
        if b not in dist:
            raise ValueError("no way along the edges between two points of the lip line")
        leg = [b]
        while leg[-1] != a:
            leg.append(back[leg[-1]])
        out += leg[::-1][1:]
    return out


def split(f, loop):
    """a number per face: faces joined over an edge that is not part of the loop have the same one"""
    cut = {frozenset(e) for e in zip(loop, loop[1:] + loop[:1])}
    by_edge = {}
    for k, t in enumerate(f.tolist()):
        for a, b in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
            by_edge.setdefault(frozenset((a, b)), []).append(k)
    part = np.full(len(f), -1)
    n = 0
    for s in range(len(f)):
        if part[s] >= 0:
            continue
        part[s], stack = n, [s]
        while stack:
            t = f[stack.pop()].tolist()
            for a, b in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
                e = frozenset((a, b))
                if e in cut or len(e) < 2:
                    continue
                for o in by_edge[e]:
                    if part[o] < 0:
                        part[o] = n
                        stack.append(o)
        n += 1
    return part


def resample(p, t):
    """points of the polyline p at the shares t of its length, and its own points' shares"""
    d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]
    return np.stack([np.interp(t * d[-1], d, p[:, k]) for k in range(p.shape[1])], 1), d / d[-1], d[-1]


def strip(a, ta, b, tb):
    """triangles between two rows of indices with rising parameters"""
    i, j, out = 0, 0, []
    while i < len(a) - 1 or j < len(b) - 1:
        if j == len(b) - 1 or (i < len(a) - 1 and ta[i + 1] + ta[i] <= tb[j + 1] + tb[j]):
            out.append((a[i], a[i + 1], b[j]))
            i += 1
        else:
            out.append((a[i], b[j + 1], b[j]))
            j += 1
    return out


class Jaw:
    """One jaw's frame and lip line: x across (left corner to right), a forward, h away from the other jaw."""

    def __init__(self, line, up, n, size):
        self.line = line
        o = (line[0] + line[-1]) / 2
        x = unit(line[-1] - line[0])
        mid = resample(line, np.array([.5]))[0][0]
        f = mid - o
        f = unit(f - x * (f @ x))
        h = np.cross(x, f)
        self.o, self.x, self.f, self.h = o, x, f, h if h @ up > 0 else -h
        t = np.linspace(0, 1, n)
        t = t + .022 * np.sin(4 * np.pi * t)                   # closer together at the corners and the front
        self.t = t
        c, self.own, self.length = resample(line, t)
        c = self.local(c)
        soft = c.copy()
        for _ in range(2):
            soft[1:-1] = (soft[:-2] + 2 * soft[1:-1] + soft[2:]) / 4
        c = np.c_[c[:, :2] * .4 + soft[:, :2] * .6, soft[:, 2]]
        self.c = c
        d = np.gradient(c[:, :2], axis=0)
        nn = unit(np.stack([-d[:, 1], d[:, 0]], 1))
        inner = np.array([0, c[n // 2, 1] * .5]) - c[:, :2]
        self.n = nn * np.sign((nn * inner).sum(1))[:, None]
        self.n[0], self.n[-1] = (1, 0), (-1, 0)
        self.n = unit(self.n)
        self.size = size
        self.gap = np.minimum(t, 1 - t) * self.length            # length of lip from the nearer corner
        self.front = c[n // 2, 1]

    def local(self, p):
        return np.stack([(p - self.o) @ self.x, (p - self.o) @ self.f, (p - self.o) @ self.h], -1)

    def world(self, q):
        q = np.asarray(q, float)
        return self.o + q[..., :1] * self.x + q[..., 1:2] * self.f + q[..., 2:3] * self.h

    def rings(self, spec, middle, gum, lip=1., soft=.045):
        """local rows of points from the lip to the middle line"""
        s, c, n = self.size, self.c, len(self.c)
        fade = smooth(self.gap / (soft * s))[:, None]
        mid_x = (c[:, 0] + c[::-1, 0]) / 2
        mid_a = np.minimum((c[:, 1] + c[::-1, 1]) / 2, self.front - .036 * s)
        mids = np.stack([mid_x * 0, mid_a, np.full(n, middle * s)], 1)
        rows, last = [], None
        for d, h, share in spec:
            arch = c * (1 - share) + mids * share
            arch[:, 2] = c[:, 2] + (mids[:, 2] - c[:, 2]) * np.sin(share * np.pi / 2)
            if d is None:
                q = last * .45 + mids * .55
                q[:, 2] = last[:, 2] + (mids[:, 2] - last[:, 2]) * .82
            else:
                q = np.c_[c[:, :2] + self.n * d * lip * s, c[:, 2] + h * s + (gum * s if d > .004 else 0)]
                last = q
            rows.append(arch * (1 - fade) + q * fade)
        return rows, mids


class Builder:
    def __init__(self):
        self.p, self.uv, self.w, self.f, self.teeth = [], [], [], [], []

    def add(self, p, uv, w):
        """vertices: places, texture places, weights ({bone: share} each); returns their indices"""
        k = len(self.p)
        self.p += [np.asarray(x, float) for x in p]
        self.uv += [tuple(x) for x in uv]
        self.w += list(w)
        return list(range(k, len(self.p)))

    def quad(self, a, b, c, d):
        self.f += [(a, b, c), (a, c, d)]


def box(area, u, v):
    return area[0] + area[2] * (.01 + .98 * u), area[1] + area[3] * (.03 + .94 * v)


def facing(p, f, way):
    """the triangles turned so that their normals go along way(centre)"""
    f = np.array(f)
    n = np.cross(p[f[:, 1]] - p[f[:, 0]], p[f[:, 2]] - p[f[:, 0]])
    flip = (n * way(p[f].mean(1))).sum(1) < 0
    f[flip] = f[flip][:, ::-1]
    return f


def tooth(b, at, down, along, height, wide, thick, w, lean=(0, 0, 0), sides=6, rows=3, blade=0., root=.25):
    """a tooth standing on `at`, pointing `down`; `along` the jaw; blade: the share of its length its edge keeps;
    root: how far it goes on into the gum, as a share of its height"""
    down, along = unit(down), unit(along - down * (along @ down))
    out = np.cross(down, along)
    lean = np.asarray(lean, float)
    k0 = len(b.p)
    rings = []
    for r in range(rows):
        s = r / rows
        fat = (1 - s ** 1.6) * (1 if r else .92)
        fat_l = fat * (1 - blade) + blade * (1 - .25 * s)
        c = at + down * height * (s * (1 + root) - root) + lean * height * s * s
        a = np.arange(sides) * 2 * np.pi / sides + np.pi / sides
        p = c + np.outer(np.cos(a), along) * wide / 2 * fat_l + np.outer(np.sin(a), out) * thick / 2 * fat
        rings.append(b.add(p, [box(TEETH, i / (sides - 1), s * .9) for i in range(sides)], [w] * sides))
    tip = at + down * height + lean * height
    if blade:
        e = b.add([tip + along * wide * .28 * blade, tip - along * wide * .28 * blade], [box(TEETH, .3, 1), box(TEETH, .7, 1)], [w] * 2)
    else:
        e = b.add([tip], [box(TEETH, .5, 1)], [w])
    f = []
    for lo, hi in zip(rings, rings[1:]):
        for i in range(sides):
            j = (i + 1) % sides
            f += [(lo[i], lo[j], hi[j]), (lo[i], hi[j], hi[i])]
    top = rings[-1]
    for i in range(sides):
        j = (i + 1) % sides
        ci, cj = np.cos(i * 2 * np.pi / sides + np.pi / sides), np.cos(j * 2 * np.pi / sides + np.pi / sides)
        ei, ej = (e[0] if ci >= 0 else e[-1]), (e[0] if cj >= 0 else e[-1])
        f.append((top[i], top[j], ej))
        if ei != ej:
            f.append((top[i], ej, ei))
    p = np.array(b.p)
    mid = np.array([p[r].mean(0) for r in rings] + [tip])
    fa = facing(p, f, lambda c: c - mid[np.argmin(((c[:, None] - mid) ** 2).sum(-1), 1)])
    b.f += [tuple(t) for t in fa.tolist()]
    b.teeth.append({"at": at, "down": down, "height": height, "from": k0, "to": len(b.p), "bone": next(iter(w))})


def give_way(q, w, inv, m, lower, conf):
    """what hangs below the chin and behind it turns with the jaw, or the open jaw would pass through it"""
    o = m.places[conf["jaw"]]
    lip = q[lower[len(lower) // 2]]
    deg = lambda p: np.degrees(np.arctan2(o[1] - p[..., 1], p[..., 2] - o[2]))        # down from straight ahead
    half, reach = np.ptp(q[lower, 0]) / 2, np.linalg.norm((lip - o)[1:])
    a = deg(q) - deg(lip)
    far = np.linalg.norm((q - o)[:, 1:], axis=1) / reach
    share = (1 - smooth((a - 18) / conf["under"])) * smooth((a - 4) / 10) * (1 - smooth((np.abs(q[:, 0] - lip[0]) / half - 1) / .8))
    share = (share * (1 - smooth((far - 1.3) / .5)))[inv]
    bones = [m.names.index(b) for b in [conf["head"]] + list(conf["neck"])]
    ij = m.names.index(conf["jaw"])
    has = w[:, bones].sum(1) + w[:, ij]
    more = np.maximum(share * has - w[:, ij], 0)
    left = w[:, bones].sum(1)
    for b in bones:
        w[:, b] -= more * w[:, b] / np.maximum(left, 1e-9)
    w[:, ij] += more


def mouth_size(upper, n):
    """1 for a mouth SIZE long and .18 wide"""
    probe = Jaw(upper, np.array([0, 1., 0]), n, 1)
    return probe.front / SIZE * .5 + np.ptp(probe.c[:, 0]) / 2 / .09 * .5


def inside(upper, lower, joints, conf):
    """The mouth's inside between the two lip lines (glTF space, left corner to right): (places, uvs, weights, faces,
    smooth groups). joints: {name: place}."""
    s = conf.get("size") or None
    head, jaw = conf["head"], conf["jaw"]
    up = np.array([0, 1., 0])
    n = int(conf["columns"]) | 1
    s = s or mouth_size(upper, n)
    U, L = Jaw(upper, up, n, s), Jaw(lower, -up, n, s)
    b = Builder()
    corner = conf["corner"] * s
    both = lambda j: {head: 1 - j, jaw: j}
    share_u = lambda gap: .5 * (1 - smooth(gap / corner))
    parts, rows = {}, {}
    for J, name, spec, middle, area in ((U, "up", RINGS_UP, conf["palate"], UPPER), (L, "low", RINGS_LOW, conf["floor"], LOWER)):
        line, own = J.line, J.own
        turn = (lambda j: j) if name == "up" else (lambda j: 1 - j)
        gap0 = np.minimum(own, 1 - own) * J.length
        r0 = b.add(line, [box(area, t, 0) for t in own], [both(turn(share_u(g))) for g in gap0])
        rs, mids = J.rings(spec, middle, conf["gum"], conf["lip_" + name], conf["soft"])
        ids, taus = [], [x[2] for x in spec]
        for k, (r, tau) in enumerate(zip(rs, taus)):
            ids.append(b.add(J.world(r), [box(area, t, (k + 1) / 6) for t in J.t],
                             [both(turn(share_u(g) * (1 - tau))) for g in J.gap]))
        m = b.add(J.world(mids), [box(area, t, 1) for t in J.t], [both(turn(0.)) for _ in J.t])
        f = strip(r0, own, ids[0], J.t)
        for lo, hi in zip(ids, ids[1:] + [m]):
            f += strip(lo, J.t, hi, J.t)
        rows[name] = (r0, ids, m)
        parts[name] = (J, rs, mids, np.array(f))     # the middle line's two halves lie on each other
    # throat: a tube behind the corners
    (u0, ui, um), (l0, li, lm) = rows["up"], rows["low"]
    ring = [u0[0]] + [r[0] for r in ui] + [um[0]] + [r[-1] for r in ui[::-1]] + [u0[-1]] + [r[-1] for r in li] + [lm[0]] + \
        [r[0] for r in li[::-1]]
    p = np.array(b.p)
    base = p[ring]
    c = base.mean(0)
    back = unit(-(U.f + L.f) / 2 + up * .15)
    jw = np.array([b.w[i][jaw] for i in ring])
    prev, tube = None, []
    nr = len(ring)
    for k, (dist, wide, tall, v) in enumerate(((0, 1, 1, 0), (.014, .80, .80, .4), (.030, .45, .5, .8))):
        d = base - c
        lat = np.outer(d @ U.x, U.x)
        q = c + lat * wide + (d - lat) * tall + back * dist * s
        jk = jw * (1 - v) + .4 * v
        now = b.add(q, [box(THROAT, abs(2 * i / nr - 1), v) for i in range(nr)], [both(x) for x in jk])
        if prev:
            for i in range(nr):
                j = (i + 1) % nr
                tube += [(prev[i], prev[j], now[j]), (prev[i], now[j], now[i])]
        prev = now
    end = b.add([c + back * .040 * s], [box(THROAT, .5, 1)], [both(.4)])[0]
    tube += [(prev[i], prev[(i + 1) % nr], end) for i in range(nr)]
    p = np.array(b.p)
    tube = facing(p, tube, lambda q: (c + back * .01 * s) - q)
    # each sheet: the lip's first strip looks away from the skin it is sewn to, the rest follows
    for name in ("up", "low"):
        J, rs, mids, f = parts[name]
        a = np.cross(p[f[:, 1]] - p[f[:, 0]], p[f[:, 2]] - p[f[:, 0]])
        if (a @ -J.h).sum() < 0:
            f = f[:, ::-1]
        keep = np.linalg.norm(np.cross(p[f[:, 1]] - p[f[:, 0]], p[f[:, 2]] - p[f[:, 0]]), axis=1) > 1e-10
        b.f += [tuple(t) for t in f[keep].tolist()]
    b.f += [tuple(t) for t in tube.tolist()]
    soft = len(b.p)                                             # up to here one skin with one shading
    # teeth
    for name, wj in (("up", {head: 1.}), ("low", {jaw: 1.})):
        J, rs, _, _ = parts[name]
        crest = J.world(rs[2] * .62 + rs[3] * .38)
        half = len(crest) // 2
        for side in (1, -1):
            line = crest[half:] if side == 1 else crest[:half + 1][::-1]
            d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))]
            at = lambda x: np.array([np.interp(x, d, line[:, k]) for k in range(3)])
            way = lambda x: unit(at(x + .004 * s) - at(max(0, x - .004 * s)))
            lat = J.x * side
            tall = 1. if name == "up" else .85
            for i, (x, hgt, wd) in enumerate(((.0028, .0095, .0058), (.0084, .0105, .0060), (.0143, .0125, .0066))):
                x, k = x * s * conf["incisors"], tall * s
                tooth(b, at(x), -J.h + J.f * .18, way(x), hgt * k, wd * s, .0042 * s, wj, J.f * -.08, 4, 2, .75)
            can = conf["canine_at"][0 if name == "up" else 1] * s
            big = conf["canine" if name == "up" else "canine_low"]
            fat = big * (conf["stout"] if name == "up" else 1)
            bones = {head: 1 - conf["slide"], jaw: conf["slide"]} if name == "up" and conf["slide"] else wj
            tooth(b, at(can), -J.h + J.f * (.22 if name == "up" else .16) + lat * (.03 if name == "up" else .12), way(can),
                  big * s, .42 * fat * s, .33 * fat * s, bones,
                  -J.f * (.42 if name == "up" else .34), 7, 5, root=conf["root"] if name == "up" else .25)
            b.teeth[-1]["canine"] = unit(lat - way(can) * (lat @ way(can)))
            start, stop = can + .0125 * s, d[-1] - .026 * s
            cheek = conf["cheek"] if name == "up" else conf["cheek"]
            sizes = np.array([.6, .75, .9, 1.2, .95, .7][:cheek])
            w_ = sizes / sizes.sum() * max(stop - start, .02 * s)
            x = start
            for z, wd in zip(sizes, w_):
                m = x + wd / 2
                tooth(b, at(m), -J.h + lat * (.04 if name == "up" else -.05), way(m), conf["tooth"] * z * tall * s, wd * 1.12, .0092 * s * (.7 + .3 * z), wj,
                      (0, 0, 0), 4, 2, .30)
                x += wd
    # tongue: along the lower jaw, on the game's tongue bones
    J, rs, mids, _ = parts["low"]
    inner = rs[3]
    half = len(inner) // 2
    a0, a1 = -.022 * s, J.front - .020 * s
    wid = lambda a: max(np.interp(a, inner[:half + 1, 1], np.abs(inner[:half + 1, 0])), .004)
    bones = [(x, max(float(J.local(joints[x])[1]), a0 + .030 * s)) for x in conf["tongue"] if x in joints]
    rows_t = 11
    tr = []
    for k in range(rows_t):
        v = k / (rows_t - 1)
        a = a0 + (a1 - a0) * (1 - (1 - v) ** 1.35)
        tip = np.sqrt(max(0, 1 - max(0, (v - .72) / .30) ** 2))
        hw = min(wid(min(a, a1 - .012 * s)) * .86, .026 * s) * tip * (.92 + .08 * np.cos(v * 6))
        th = .0085 * s * (1 - .45 * v) * (.35 + .65 * tip)
        z = float(np.interp(a, J.c[:half + 1, 1], J.c[:half + 1, 2]))
        lift = conf["tongue_lift"] * s
        # h goes down in the lower jaw
        prof = [(-1, .15), (-.62, -.85), (0, -.55), (.62, -.85), (1, .15), (.5, 1), (-.5, 1)]
        q = [(x * hw, a, z + .004 * s - lift + y * th + (.010 * s * (1 - v) ** 2)) for x, y in prof]
        wt = {jaw: 1.}
        for nme, at_ in bones:
            x = float(smooth((a - at_) / (.045 * s) + .5)) * conf["tongue_moves"]
            wt = {kk: vv * (1 - x) for kk, vv in wt.items()}
            wt[nme] = x
        wt = {kk: vv for kk, vv in wt.items() if vv > 1e-4}
        tr.append(b.add(J.world(q), [box(TONGUE, v, y) for y in (0, .2, .4, .6, .8, .9, 1.)], [wt] * 7))
    tf = []
    for lo, hi in zip(tr, tr[1:]):
        for i in range(7):
            j = (i + 1) % 7
            tf += [(lo[i], lo[j], hi[j]), (lo[i], hi[j], hi[i])]
    tf += [(tr[-1][0], tr[-1][i], tr[-1][i + 1]) for i in range(1, 6)]
    p = np.array(b.p)
    cen = p[np.array(tr)].mean(1)
    tf = facing(p, tf, lambda q: q - cen[np.argmin(((q[:, None] - cen) ** 2).sum(-1), 1)] + np.array([0, 1e-9, 0]))
    b.f += [tuple(t) for t in tf.tolist()]
    return p, np.array(b.uv), b.w, np.array(b.f), soft, s, b.teeth, (U, L)


def nearest(p, a, b, c):
    """for each point the triangle nearest to it: (vector from the triangle to the point, that triangle's index)"""
    ab, ac, ap = b - a, c - a, p[:, None] - a
    d00, d01, d11 = (ab * ab).sum(-1), (ab * ac).sum(-1), (ac * ac).sum(-1)
    d20, d21 = (ap * ab).sum(-1), (ap * ac).sum(-1)
    den = np.maximum(d00 * d11 - d01 * d01, 1e-18)
    v, w = (d11 * d20 - d01 * d21) / den, (d00 * d21 - d01 * d20) / den
    best = np.where(((v >= 0) & (w >= 0) & (v + w <= 1))[..., None], a + v[..., None] * ab + w[..., None] * ac, 1e3)
    for s, e in ((a, b), (b, c), (c, a)):
        t = np.clip(((p[:, None] - s) * (e - s)).sum(-1) / np.maximum(((e - s) ** 2).sum(-1), 1e-18), 0, 1)
        q = s + t[..., None] * (e - s)
        nearer = ((p[:, None] - q) ** 2).sum(-1) < ((p[:, None] - best) ** 2).sum(-1)
        best = np.where(nearer[..., None], q, best)
    k = ((p[:, None] - best) ** 2).sum(-1).argmin(1)
    return p - best[np.arange(len(p)), k], k


def tuck(P, teeth, jaws, q, f, share, hinge, conf):
    """teeth that would stand out of the other jaw's skin when the mouth shuts tight ("shut" degrees past the pose the
    model has) are leaned inward and, if that is not enough, shortened; returns how many"""
    upper, lower = jaws
    o = np.array(hinge)
    n = 0
    tight = (conf["shut"] + conf["held_open"]) * conf["follow"]
    turns, sizes = ((tight * .63, 3), (tight, 1)), (1, .9, .8, .7, .6, .5)
    leans = (0, .003, .006, .009, .012, .015, .018, .022, .026)
    if conf["meet"]:                                            # lips that meet in the model's own pose hide the teeth there too
        turns, sizes, leans = ((0, 1),) + turns, sizes + (.4,), leans + (.031, .037)
    pair = {}                                                   # both upper or both lower canines are shortened alike
    tri = share[f]
    for t in teeth:
        low = t["bone"] == conf["jaw"]
        other = upper if low else lower
        skin = f[(tri < .1).all(1) if low else (tri > .9).all(1)]
        a, b, c = (q[skin[:, k]] for k in range(3))
        nn = unit(np.cross(b - a, c - a))
        p0 = P[t["from"]:t["to"]].copy()
        far = np.clip((p0 - t["at"]) @ t["down"] / t["height"], 0, None)
        x, y, _ = other.local(t["at"])                          # toward the middle of the mouth
        inward = unit(-other.x * x + other.f * min(0, other.front * .6 - y))

        def shut(p):
            """the tooth against the other jaw, the mouth held as in most clips and shut tight: (weight, for each point past
            the other lip how far it is outside the skin)"""
            for deg, weight in turns:
                x = np.radians(deg) * (-1 if low else 1)        # the jaw comes up; seen from the jaw, the head comes down
                y, z = p[:, 1] - o[1], p[:, 2] - o[2]
                r = np.stack([p[:, 0], o[1] + y * np.cos(x) - z * np.sin(x), o[2] + y * np.sin(x) + z * np.cos(x)], 1)
                loc = other.local(r)
                lip = np.interp(loc[:, 1], other.c[:len(other.c) // 2 + 1, 1], other.c[:len(other.c) // 2 + 1, 2])
                past = loc[:, 2] > lip - .001
                if past.any():
                    d, k = nearest(r[past], a, b, c)
                    yield weight, (d * nn[k]).sum(1)

        def out(p):
            """how far it stands out, most of all where the mouth is mostly held"""
            return sum(w * max(0, d.max() + .0025) for w, d in shut(p))
        if "canine" in t and conf["bare"] == ("low" if low else "up"):
            # outside the other lip: the root goes out to the lip's edge, and the tooth bows round the skin
            best = (9e9,)
            for move in np.arange(0, .0221, .002):
                for bow in np.arange(0, .0201, .002):
                    p = p0 + np.outer(np.minimum(1, .5 + far) * move + far ** 1.5 * bow, t["canine"])
                    cost = sum(w * np.clip(.0015 - d, 0, .02).mean() for w, d in shut(p)) + move * .03 + bow * .03
                    if cost < best[0]:
                        best = (cost, move, bow, p)
            P[t["from"]:t["to"]] = best[3]
            if conf.get("tell"):
                print(t["bone"], "canine at", other.local(t["at"])[:2].round(3), "moved %.3f bowed %.3f" % best[1:3],
                      [np.round([d.min(), d.max()], 4).tolist() for _, d in shut(best[3])])
            continue
        if out(p0) == 0:
            continue
        n += 1
        best = (9e9,)
        for size in [x for x in sizes if x <= pair.get(low, 1) or "canine" not in t]:
            for lean in leans:
                if lean > conf["lean"] * t["height"] and "canine" not in t:
                    break
                p = p0 - np.outer((far * t["height"]) * (1 - size), t["down"]) + np.outer(.35 + .65 * far ** 1.5, inward) * lean
                cost = out(p) + t["height"] * .25 * (1 - size) + lean * .06
                if cost < best[0]:
                    best = (cost, size, lean, p)
        t["size"], t["lean"], P[t["from"]:t["to"]] = best[1:]
        if "canine" in t:
            other_side = [u for u in teeth if "canine" in u and u["bone"] == t["bone"] and u is not t][0]
            if best[1] < other_side.get("size", 1):
                p = P[other_side["from"]:other_side["to"]]
                far = np.clip((p - other_side["at"]) @ other_side["down"] / other_side["height"], 0, None)
                keep = best[1] / other_side.get("size", 1)
                shorter = far * other_side["height"] * (1 - keep)
                P[other_side["from"]:other_side["to"]] = p - np.outer(shorter, other_side["down"])
                other_side["size"] = best[1]
            pair[low] = best[1]
        if conf.get("tell"):
            print(t["bone"], "tooth %.3f long at" % t["height"], other.local(t["at"])[:2].round(3), *best[1:3], "still out %.4f" % out(best[3]))
    return n


def normals(p, f, groups=None):
    """smooth normals over places that lie on each other"""
    key = p if groups is None else np.c_[p, groups]
    _, inv = weld(key)
    fn = np.cross(p[f[:, 1]] - p[f[:, 0]], p[f[:, 2]] - p[f[:, 0]])
    acc = np.zeros((inv.max() + 1, 3))
    for k in range(3):
        np.add.at(acc, inv[f[:, k]], fn)
    return unit(acc[inv])


def shares(q, f, keep, w_head, w_jaw, upper, lower, conf, size):
    """the jaw's share of head and jaw for every place of the skin that has either, NaN for the rest"""
    g = graph(q, f[keep])
    tot = w_head + w_jaw
    old = np.where(tot > 1e-6, w_jaw / np.maximum(tot, 1e-9), np.nan)
    corner = conf["corner"] * size
    fixed = {}
    for line, low in ((upper, 0), (lower, 1)):
        pts = q[line]
        d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))]
        for i, x in zip(line, np.minimum(d, d[-1] - d)):
            v = .5 * (1 - smooth(x / corner))
            fixed[i] = 1 - v if low else v
    ends = [upper[0], upper[-1]]
    dc = distances(g, ends)[0]
    du, dl = distances(g, upper[2:-2], blocked=set(lower))[0], distances(g, lower[2:-2], blocked=set(upper))[0]
    mid = (q[upper[0]] + q[upper[-1]]) / 2
    fwd = unit(q[upper[len(upper) // 2]] + q[lower[len(lower) // 2]] - 2 * mid)
    s = old.copy()
    near = {}
    for i in g:
        if np.isnan(old[i]) or i in fixed:
            continue
        m = min(du.get(i, 9), dl.get(i, 9), dc.get(i, 9))
        ahead = (q[i] - mid) @ fwd
        if ahead > corner * .8 and dc.get(i, 9) > corner * 1.6 and m < 1:
            s[i] = 0. if du.get(i, 9) < dl.get(i, 9) else 1.
            continue
        if m > conf["behind"] * size:
            continue
        near[i] = m
    for i, v in fixed.items():
        s[i] = v
    free = [i for i in near]
    index = {i: k for k, i in enumerate(free)}
    A, B = np.zeros((len(free), len(free))), np.zeros(len(free))
    for i in free:
        k = index[i]
        for j, d in g[i].items():
            c = 1 / max(d, 1e-4)
            if j in index:
                A[k, k] += c
                A[k, index[j]] -= c
            elif not np.isnan(s[j]):
                A[k, k] += c
                B[k] += c * s[j]
        A[k, k] += 1e-6
        B[k] += 1e-6 * old[i]
    if free:
        x = np.linalg.solve(A, B)
        fade = np.array([smooth((near[i] / size - conf["behind"] * .7) / (conf["behind"] * .3)) for i in free])
        s[free] = x * (1 - fade) + old[free] * fade
    return s


# ---- the file ----

class Glb:
    def __init__(self, path, slot=0):
        self.g, self.b = gltf_in.read_glb(path)
        self.b = bytearray(self.b)
        g = self.g
        for node in g["nodes"]:
            if "mesh" in node and "skin" in node:
                for pr in g["meshes"][node["mesh"]]["primitives"]:
                    if g["materials"][pr["material"]]["name"].startswith("game_material_%d" % slot):
                        self.node, self.prim = node, pr
        skin = g["skins"][self.node["skin"]]
        self.names = [g["nodes"][j]["name"].split("_")[0] for j in skin["joints"]]
        ibm = np.array(gltf_in.accessor(g, self.b, skin["inverseBindMatrices"])).reshape(-1, 4, 4).transpose(0, 2, 1)
        self.places = {n: np.linalg.inv(m)[:3, 3] for n, m in zip(self.names, ibm)}
        a = self.prim["attributes"]
        self.at = {k: np.array(gltf_in.accessor(g, self.b, v)) for k, v in a.items()}
        self.f = np.array(gltf_in.accessor(g, self.b, self.prim["indices"])).reshape(-1, 3)

    def put(self, a, kind, target=None):
        comp = {"<f4": 5126, "<u2": 5123, "<u4": 5125, "|u1": 5121}[a.dtype.str]
        while len(self.b) % 4:
            self.b.append(0)
        view = {"buffer": 0, "byteOffset": len(self.b), "byteLength": a.nbytes}
        if target:
            view["target"] = target
        self.g["bufferViews"].append(view)
        self.b.extend(np.ascontiguousarray(a).tobytes())
        acc = {"bufferView": len(self.g["bufferViews"]) - 1, "componentType": comp, "count": len(a), "type": kind}
        if kind == "VEC3":
            acc.update(min=a.min(0).tolist(), max=a.max(0).tolist())
        self.g["accessors"].append(acc)
        return len(self.g["accessors"]) - 1

    def primitive(self, at, f, material):
        kinds = {"POSITION": "VEC3", "NORMAL": "VEC3", "TANGENT": "VEC4", "TEXCOORD_0": "VEC2", "JOINTS_0": "VEC4", "WEIGHTS_0": "VEC4"}
        out = {"attributes": {}, "material": material}
        for k, v in at.items():
            v = v.astype("|u1" if k == "JOINTS_0" else "<f4")
            out["attributes"][k] = self.put(v, kinds[k], 34962)
        out["indices"] = self.put(np.asarray(f).ravel().astype("<u4" if len(at["POSITION"]) > 65535 else "<u2"), "SCALAR", 34963)
        return out

    def write(self, path):
        """what no accessor or picture uses any more is left out"""
        g = self.g
        used, views = {}, []
        body = bytearray()

        def view(i):
            if i not in used:
                v = dict(g["bufferViews"][i])
                raw = self.b[v.get("byteOffset", 0): v.get("byteOffset", 0) + v["byteLength"]]
                while len(body) % 4:
                    body.append(0)
                v["byteOffset"] = len(body)
                body.extend(raw)
                used[i] = len(views)
                views.append(v)
            return used[i]
        acc_used, accs = {}, []

        def acc(i):
            if i not in acc_used:
                a = dict(g["accessors"][i])
                a["bufferView"] = view(a["bufferView"])
                acc_used[i] = len(accs)
                accs.append(a)
            return acc_used[i]
        for me in g["meshes"]:
            for pr in me["primitives"]:
                pr["indices"] = acc(pr["indices"])
                pr["attributes"] = {k: acc(v) for k, v in pr["attributes"].items()}
        for sk in g["skins"]:
            sk["inverseBindMatrices"] = acc(sk["inverseBindMatrices"])
        for im in g.get("images", []):
            im["bufferView"] = view(im["bufferView"])
        g["accessors"], g["bufferViews"] = accs, views
        while len(body) % 4:
            body.append(0)
        g["buffers"] = [{"byteLength": len(body)}]
        js = json.dumps(g, separators=(",", ":")).encode()
        js += b" " * (-len(js) % 4)
        with open(path, "wb") as out:
            out.write(struct.pack("<III", 0x46546C67, 2, 28 + len(js) + len(body)) + struct.pack("<II", len(js), 0x4E4F534A) + js
                      + struct.pack("<II", len(body), 0x004E4942) + bytes(body))


def dense(m):
    w = np.zeros((len(m.at["POSITION"]), len(m.names)))
    for k in range(4):
        np.add.at(w, (np.arange(len(w)), m.at["JOINTS_0"][:, k]), m.at["WEIGHTS_0"][:, k])
    return w / w.sum(1, keepdims=True)


def four(w):
    o = np.argsort(-w, 1, kind="stable")[:, :4]
    v = np.take_along_axis(w, o, 1)
    return o * (v > 0), v / v.sum(1, keepdims=True)


def straighten(m, w, conf):
    """the head turned to look ahead: each vertex by its weights on the named bones, about the upright through the pivot"""
    a = np.radians(conf["degrees"])
    k = sum(w[:, m.names.index(b)] * s for b, s in conf["bones"].items()) * a
    o = m.places[conf["pivot"]]
    for key in [k for k in ("POSITION", "NORMAL", "TANGENT") if k in m.at]:
        v = m.at[key].astype(float)
        x, z = v[:, 0] - (o[0] if key == "POSITION" else 0), v[:, 2] - (o[2] if key == "POSITION" else 0)
        v[:, 0], v[:, 2] = x * np.cos(k) + z * np.sin(k), -x * np.sin(k) + z * np.cos(k)
        if key == "POSITION":
            v[:, 0] += o[0] + conf.get("shift", 0) * k / a
            v[:, 2] += o[2]
        m.at[key] = v


def follow(w, head, bones, k):
    """the jaw turns with share k of its bone, the rest of it holds to the head"""
    for b in bones:
        w[:, head] += w[:, b] * (1 - k)
        w[:, b] *= k


def turn_up(p, n, share, hinge, degrees):
    """places and normals with the jaw turned up about its bone, by each one's share of the jaw's weights: a clip that turns
    the bone down by as much shows them where they were"""
    a = np.radians(degrees)
    c, s = 1 - share + share * np.cos(a), share * np.sin(a)     # what the skinning makes of a place is this turn; and back
    k = c * c + s * s

    def up(v):
        return np.stack([v[:, 0], (v[:, 1] * c + v[:, 2] * s) / k, (v[:, 2] * c - v[:, 1] * s) / k], 1)
    return up(p - hinge) + hinge, unit(up(n))


def lip_line(q, f, conf):
    """indices of places along the upper and the lower lip, left corner to right"""
    snap = lambda p: int(np.argmin(np.linalg.norm(q - np.array(p) * [-1, 1, 1], axis=1)))
    g = graph(q, f)
    up = path_through(g, [snap(p) for p in conf["upper"]])
    taken = set(up[1:-1])
    g = {i: {j: d for j, d in nb.items() if j not in taken} for i, nb in g.items() if i not in taken}
    return up, path_through(g, [snap(p) for p in conf["lower"]])


def meet(q, f, keep, upper, lower, conf, size):
    """how far up each place of the skin goes for the lower lip to reach the upper one"""
    dl = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q[lower], axis=0), axis=1))]
    # the upper lip's height right over it: found across the front of the mouth, lengthwise at its sides
    top = np.interp(q[lower, 0], *zip(*sorted(zip(q[upper, 0], q[upper, 1]))))
    tip = np.argmax(q[upper, 2])
    left = np.interp(q[lower, 2], *zip(*sorted(zip(q[upper[:tip + 1], 2], q[upper[:tip + 1], 1]))))
    right = np.interp(q[lower, 2], *zip(*sorted(zip(q[upper[tip:], 2], q[upper[tip:], 1]))))
    t = dl / dl[-1]
    side = 1 - smooth((np.minimum(t, 1 - t) - .22) / .12)
    top = top * (1 - side) + np.where(t < .5, left, right) * side
    rise = np.maximum(top + conf["meet"] * size - q[lower, 1], 0)
    rise = np.minimum(rise, .05 * size) * smooth(np.minimum(dl, dl[-1] - dl) / (.03 * size))
    for _ in range(2):
        rise[1:-1] = (rise[:-2] + 2 * rise[1:-1] + rise[2:]) / 4
    g, up = graph(q, f[keep]), np.zeros(len(q))
    near, first = distances(g, lower, limit=conf["meet_over"] * SIZE * size, blocked=set(upper))
    of = dict(zip(lower, rise))
    for i, d in near.items():
        k = i
        while k in first:
            k = first[k]
        up[i] = of[k] * (1 - smooth(d / (conf["meet_over"] * SIZE * size)))
    return up


def make(conf, src, dst, uv=None, like=None, log=print):
    conf = dict({**SHAPE, **conf})
    m = Glb(src, conf["slot"])
    w = dense(m)
    marks = m.at["POSITION"].astype(float)
    if like:                                                    # the lip line is found on the model it was picked on
        o = Glb(like, conf["slot"])
        if len(o.f) != len(m.f):
            raise ValueError("%s and %s are not the same mesh" % (src, like))
        marks = o.at["POSITION"].astype(float)
    if conf.get("straighten"):
        straighten(m, w, conf["straighten"])
    p = m.at["POSITION"].astype(float)
    first, inv = weld(marks)
    q, f = p[first], inv[m.f]
    up, lo = lip_line(marks[first], f, conf)
    loop = up + lo[1:-1][::-1]
    part = split(f, loop)
    # the skin is the biggest piece at the line (armour may have cut the head off the body); enclosed is what else touches
    # the line, and every loose piece whose places all lie in the mouth
    on = np.isin(f, loop).any(1)
    skin = int(np.argmax(np.bincount(part, weights=np.isin(part, np.unique(part[on])).astype(float))))
    gone = np.isin(part, np.unique(part[on & (part != skin)]))
    if gone.sum() == 0 or gone.sum() > 1500:
        raise ValueError("the lip line does not close: %d faces inside" % gone.sum())
    box_lo, box_hi = q[f[gone]].min((0, 1)) - .002, q[f[gone]].max((0, 1)) + .002
    for k in np.unique(part):
        t = part == k
        if k != skin and not gone[t].any() and t.sum() < 200:
            v = q[f[t]].reshape(-1, 3)
            if (v > box_lo).all() and (v < box_hi).all() and np.abs(v[:, 0]).max() < .06:
                gone |= t
    ih, ij = m.names.index(conf["head"]), m.names.index(conf["jaw"])
    wq = w[first]
    if conf["chin"] or conf["narrow"]:
        size, jaws = (inside(q[up], q[lo], m.places, conf)[k] for k in (5, 7))
        s = np.nan_to_num(shares(q, f, ~gone, wq[:, ih], wq[:, ij], up, lo, conf, size))
        ahead = np.clip((q - (q[up[0]] + q[up[-1]]) / 2) @ jaws[1].f, 0, None)
        J = jaws[1]
        there, line, half = J.local(q), J.c, len(J.c) // 2
        left, right = line[:half + 1], line[half:][::-1]
        middle = (np.interp(there[:, 1], left[:, 1], left[:, 0]) + np.interp(there[:, 1], right[:, 1], right[:, 0])) / 2
        aside = (there[:, 0] - middle) * smooth(ahead / (.6 * J.front))
        q = q - np.outer(ahead * s * conf["chin"], J.f) - np.outer(aside * s * conf["narrow"], J.x)
        p = q[inv]
        m.at["POSITION"] = p
    if conf["meet"]:
        rise = meet(q, f, ~gone, up, lo, conf, conf.get("size") or mouth_size(q[up], int(conf["columns"]) | 1))
        q = q + np.outer(rise, [0, 1, 0])
        p = q[inv]
        m.at["POSITION"] = p
    P, UV, W, F, soft, size, teeth, jaws = inside(q[up], q[lo], m.places, conf)
    s = shares(q, f, ~gone, wq[:, ih], wq[:, ij], up, lo, conf, size)
    tucked = tuck(P, teeth, jaws, q, f[~gone], np.nan_to_num(s, nan=.5), m.places[conf["jaw"]], conf)
    sv = s[inv]
    ch = ~np.isnan(sv)
    tot = w[:, ih] + w[:, ij]
    old = w.copy()
    w[ch, ih], w[ch, ij] = (tot * (1 - np.nan_to_num(sv)))[ch], (tot * np.nan_to_num(sv))[ch]
    if conf["under"]:
        give_way(q, w, inv, m, lo, conf)
    follow(w, ih, [ij], conf["follow"])
    J, V = four(w)
    same = np.abs(w - old).max(1) < 1e-4
    J[same], V[same] = m.at["JOINTS_0"][same], m.at["WEIGHTS_0"][same]
    # the lip's rim follows the skin it is sewn to, whatever else the skin there hangs on
    names = m.names
    dw = np.zeros((len(P), len(names)))
    for i, x in enumerate(W):
        for k, v in x.items():
            dw[i, names.index(k)] = v
    n_up, n_lo = len(up), len(lo)
    low0 = n_up + len(RINGS_UP) * (int(conf["columns"]) | 1) + (int(conf["columns"]) | 1)
    follow(dw, ih, [ij] + [names.index(b) for b in conf["tongue"]], conf["follow"])
    dw[:n_up], dw[low0:low0 + n_lo] = w[first][up], w[first][lo]
    J2, V2 = four(dw)
    if conf["held_open"]:
        hinge, bones = m.places[conf["jaw"]], [ij] + [names.index(b) for b in conf["tongue"]]
        m.at["POSITION"], turned = turn_up(p, m.at["NORMAL"].astype(float), w[:, bones].sum(1), hinge, conf["held_open"])
        m.at["NORMAL"] = np.where(w[:, bones].sum(1)[:, None] > 0, turned, m.at["NORMAL"])
        P = turn_up(P, P * 0, dw[:, bones].sum(1), hinge, conf["held_open"])[0]
    # the skin without the enclosed faces
    F0 = m.f[~gone]
    used = np.unique(F0)
    to = np.full(len(p), -1)
    to[used] = np.arange(len(used))
    at = dict({k: v[used] for k, v in m.at.items()}, JOINTS_0=J[used], WEIGHTS_0=V[used])
    new = m.primitive(at, to[F0], m.prim["material"])
    m.prim.clear()
    m.prim.update(new)
    F2 = F
    # which way: across the lip line the two skins run in opposite directions
    edges = {(int(a), int(b)) for t in f[~gone] for a, b in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0]))}
    ids = {i: up[i] for i in range(n_up)}
    ids.update({low0 + i: lo[i] for i in range(n_lo)})
    wrong = right = 0
    for t in F2.tolist():
        for a, b in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
            if a in ids and b in ids:
                e = (ids[a], ids[b])
                wrong += e in edges
                right += e[::-1] in edges
    group = np.r_[np.zeros(soft), np.ones(len(P) - soft)]
    N2 = normals(P, F2, group)
    if uv is not None:
        UV = np.array(uv[:2]) + UV * uv[2]
        mats = [i for i, x in enumerate(m.g["materials"]) if x["name"].startswith("game_material_%d" % (1 - conf["slot"]))]
        mat = mats[0] if mats else m.prim["material"]           # or its own only one
    else:
        m.g["materials"].append({"name": "game_material_%d" % (1 - conf["slot"]), "doubleSided": True})
        mat = len(m.g["materials"]) - 1
    m.g["meshes"][m.node["mesh"]]["primitives"].append(
        m.primitive({"POSITION": P, "NORMAL": N2, "TEXCOORD_0": UV, "JOINTS_0": J2, "WEIGHTS_0": V2}, F2, mat))
    m.write(dst)
    told = {"lip": [n_up, n_lo], "enclosed faces": int(gone.sum()), "size": round(float(size), 3), "mouth": [len(P), len(F2)],
            "skin": [len(used), len(F0)], "was": [len(p), len(m.f)], "sewn": [right, wrong],
            "teeth tucked in": [tucked, len(teeth), min(t.get("size", 1) for t in teeth)], "weights changed": int((~same)[used].sum())}
    log(os.path.basename(dst), told)
    return told


def main(argv):
    opt = {a.split("=")[0]: a.split("=")[1] for a in argv if a.startswith("--") and "=" in a}
    conf, src, dst = [a for a in argv if not a.startswith("--")]
    with open(conf, encoding="utf-8") as fh:
        conf = json.load(fh)
    for k, v in (x.split(":") for x in opt.get("--set", "").split(",") if x):
        conf[k] = v if k == "bare" else float(v)
    make(conf, src, dst, uv=[float(x) for x in opt["--uv"].split(",")] if "--uv" in opt else None, like=opt.get("--like"))


if __name__ == "__main__":
    main(sys.argv[1:])
