"""A snake's clips from the way a snake moves: every part of the body follows the path of the part before it.

The skeleton: one chain of spine joints from the tail's tip through a hub joint to the head's joint (at the back of
the skull), then the head's own joints. In the rest pose the chain lies on the ground, so a joint's resting height is
its axis' height over the ground there. Distances s run back along the body from the head's joint (0) to the last
joint (its length); game space: x across, y up, z forward; headings are degrees about y from +z.

The body on the ground lies on a path: a curve on the ground whose heading is a function of the way u along it. The
point s of the body lies at u = creep - s, so when creep changes every point slides along the path and none sideways.
  slither   {"speed": metres per second, "amp": degrees, "wave": metres}: heading amp sin(2 pi u / wave); the creep
            runs at speed / (the mean forward part of a step along the path), so that the body goes forward at exactly
            `speed`. The game moves the creature itself: the clip is that motion seen from the creature. It is one
            wave long and closes. The neck, front of "front", is off the ground; it takes the wave out, so that the
            head goes straight ahead: "sway" is the part of the wave's swing left in the head.
  path      [[u, degrees], ...] (u = -s where creep is 0; a smooth curve through them): a body that stays.
In front of "front": [from, to] (metres; the change between them is eased) the body takes its headings from the keys
instead: a neck that rises, folds into an S and strikes, while the rest lies still.
root: [[t, metres], ...] (with path): how far the game carries the creature forward during the clip (a game attack's
root motion). The body then crawls along its path so that its hub goes just as far, and nothing slides sideways; the
path must reach that far in front of u = 0. With a path whose shape repeats after that way the clip ends as it began.
aim: [from, to] (with path): the neck between them bends a little more to one side, so that the head is over the line
`side` metres (a key's; 0) beside the creature's own: a strike that goes straight however the body lies.

Keys: [{"t": 0, ...}, ...], the first at t = 0. What a key leaves out keeps the value of the key before it.
  neck      [[s, degrees], ...]  headings in front (not with slither)
  lift      [[s, metres], ...]   how far the axis is above its resting height; 0 behind the last one
  creep     metres along the path (not with slither)
  tense     how much more the body on the path bends (0.05: its curves 5 % tighter; it pulls the tail in a little)
  side      with aim: metres of the head beside the middle line
  yaw, pitch, roll   the head's heading, its tip up and its roll, degrees in the world; roll_body rolls the body
            (one number, or [[s, degrees], ...] for a body that rolls more in one place)
  turn      {joint: [axis, degrees]}   turns of other joints about their own rest axes (a jaw)
  move      {joint: [x, y, z]}         their moves from rest, metres (a tongue)
  grow      {joint: [x, y, z]}         their scale (1 = rest: the breath in a joint with no children)
  ease      how the values come TO this key: "both" (slow, fast, slow: the default), "in" (ever faster: a strike),
            "out" (ever slower), "line", or "flow": a smooth curve through the keys around it
layers      [[key, ...], ...]: more keys on their own clocks, "turn" and "move" only, added to the others' (a tongue
            that flicks while the head sways)
"""
import bisect
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import joint_animation  # noqa: E402
import new_skeleton  # noqa: E402
import own_skeleton as osk  # noqa: E402

STEP = 0.01  # metres between the curve's samples
AXES = {"x": 0, "y": 1, "z": 2}
KEYS = ("t", "ease", "neck", "lift", "creep", "tense", "side", "yaw", "pitch", "roll", "roll_body", "turn", "move", "grow")
EASES = ("both", "in", "out", "line", "flow")


def smooth(x):
    x = max(0.0, min(1.0, x))
    return x * x * x * (x * (6 * x - 15) + 10)


def curve(knots, flat_ends=True):
    """A smooth function through [[x, value], ...]: cubic, without overshoot (monotone tangents), its ends' values
    kept outside."""
    xs, ys = [float(k[0]) for k in knots], [float(k[1]) for k in knots]
    if not xs or any(b <= a for a, b in zip(xs, xs[1:])):
        raise ValueError("a curve's points must rise: %r" % (knots,))
    n = len(xs)
    if n == 1:
        return lambda x: ys[0]
    d = [(ys[i + 1] - ys[i]) / (xs[i + 1] - xs[i]) for i in range(n - 1)]
    m = [0.0 if flat_ends else d[0]] + [0.0] * (n - 2) + [0.0 if flat_ends else d[-1]]
    for i in range(1, n - 1):
        if d[i - 1] * d[i] > 0:
            a, b = xs[i] - xs[i - 1], xs[i + 1] - xs[i]
            m[i] = 3 * (a + b) / ((2 * b + a) / d[i - 1] + (b + 2 * a) / d[i])

    def at(x):
        if x <= xs[0]:
            return ys[0]
        if x >= xs[-1]:
            return ys[-1]
        i = bisect.bisect_right(xs, x) - 1
        h = xs[i + 1] - xs[i]
        t = (x - xs[i]) / h
        return (ys[i] * (1 + 2 * t) * (1 - t) ** 2 + m[i] * h * t * (1 - t) ** 2
                + ys[i + 1] * t * t * (3 - 2 * t) + m[i + 1] * h * t * t * (t - 1))
    return at


class Rig:
    """The spine of a skeleton: joints from the head's back to the tail's tip, their s and resting heights."""

    def __init__(self, sk, head, hub, tail):
        names, parents = sk["names"], sk["parents"]
        for n in (head, hub, tail):
            if n not in names:
                raise ValueError("no joint %r in the skeleton" % n)

        def up_to_hub(j):
            out = [j]
            while names[out[-1]] != hub:
                p = parents[out[-1]]
                if p is None:
                    raise ValueError("%r does not hang on the hub %r" % (names[j], hub))
                out.append(p)
            return out
        front, back = up_to_hub(names.index(head)), up_to_hub(names.index(tail))[::-1]
        if len(front) + len(back) < 4:
            raise ValueError("the spine from %r to %r has fewer than three joints" % (head, tail))
        self.sk, self.world = sk, osk.world(sk["rest"], parents)
        self.joints, self.hub = front + back[1:], len(front) - 1
        pos = [self.world[j][1] for j in self.joints]
        self.s = [0.0]
        for a, b in zip(pos, pos[1:]):
            self.s.append(self.s[-1] + math.dist(a, b))
        self.length = self.s[-1]
        self.z = pos[self.hub][2]
        self.height = curve(sorted({s: p[1] for s, p in zip(self.s, pos)}.items()))
        self.frames = [_frame(d) for d in self._ways(pos)]

    def _ways(self, pos):
        """Where each joint's bone points, forward: in front of the hub to the joint before it, behind it from the
        joint after it (a joint on the same spot as the hub is the back half's first)."""
        out = []
        for i in range(len(pos)):
            if i == 0 or (i > self.hub and i < len(pos) - 1):
                a, b = (pos[0], pos[1]) if i == 0 else (pos[i], pos[i + 1])
            else:
                a, b = pos[i - 1], pos[i]
            out.append(tuple(x - y for x, y in zip(a, b)))
        return out


def _frame(forward, roll=0.0):
    n = math.sqrt(sum(c * c for c in forward))
    f = tuple(c / n for c in forward)
    n = math.hypot(f[0], f[2])
    if n < 1e-9:
        raise ValueError("a body that points straight up has no side")
    r = (f[2] / n, 0.0, -f[0] / n)
    u = (f[1] * r[2] - f[2] * r[1], f[2] * r[0] - f[0] * r[2], f[0] * r[1] - f[1] * r[0])
    a = math.radians(roll)
    c, s = math.cos(a), math.sin(a)
    r, u = tuple(c * x + s * y for x, y in zip(r, u)), tuple(c * y - s * x for x, y in zip(r, u))
    return new_skeleton._quat([[r[k], u[k], f[k]] for k in range(3)])


def _head_quat(yaw, pitch, roll):
    a, b = math.radians(yaw), math.radians(pitch)
    return _frame((math.cos(b) * math.sin(a), math.sin(b), math.cos(b) * math.cos(a)), roll)


def _axis_quat(axis, degrees):
    a = math.radians(degrees) / 2
    q = [0.0, 0.0, 0.0, math.cos(a)]
    q[AXES[axis]] = math.sin(a)
    return tuple(q)


class Path:
    """The ground path: heading(u) in radians and at(u), the point (x, z) with at(0) = (0, 0)."""

    def __init__(self, heading, lo, hi):
        self.heading, self.lo = heading, lo
        n = int(math.ceil((hi - lo) / STEP))
        self.points = [(0.0, 0.0)]
        for k in range(n):
            u = lo + k * STEP
            x, z = self.points[-1]
            hs = [heading(u), heading(u + STEP / 2), heading(u + STEP)]
            self.points.append((x + STEP * sum(w * math.sin(h) for w, h in zip((1, 4, 1), hs)) / 6,
                                z + STEP * sum(w * math.cos(h) for w, h in zip((1, 4, 1), hs)) / 6))
        x0, z0 = self._raw(0.0)
        self.points = [(x - x0, z - z0) for x, z in self.points]

    def _raw(self, u):
        f = (u - self.lo) / STEP
        k = max(0, min(len(self.points) - 2, int(math.floor(f))))
        f -= k
        a, b = self.points[k], self.points[k + 1]
        return a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f

    at = _raw


def slither(speed, amp, wave):
    """(the heading of the path, metres of path per metre forward, seconds per wave)."""
    a = math.radians(amp)
    n = 2000
    ahead = sum(math.cos(a * math.sin(2 * math.pi * k / n)) for k in range(n)) / n
    return (lambda u: a * math.sin(2 * math.pi * u / wave)), 1.0 / ahead, wave * ahead / speed


def _keyed(keys):
    """The keys with every value filled in: numbers, [[s, value]] lists and {joint: ...} of the key before."""
    if not keys or float(keys[0].get("t", -1)) != 0:
        raise ValueError("the first key is at t = 0")
    now = {"neck": [[0.0, 0.0]], "lift": [[0.0, 0.0]], "creep": 0.0, "tense": 0.0, "side": 0.0, "yaw": 0.0, "pitch": 0.0, "roll": 0.0,
           "roll_body": 0.0, "turn": {}, "move": {}, "grow": {}}
    out, last = [], -1.0
    for k in keys:
        for name in k:
            if name not in KEYS:
                raise ValueError("no serpent key %r (%s)" % (name, ", ".join(KEYS)))
        if float(k["t"]) <= last:
            raise ValueError("key times must rise")
        if k.get("ease", "both") not in EASES:
            raise ValueError("no ease %r (%s)" % (k["ease"], ", ".join(EASES)))
        last = float(k["t"])
        now = dict(now, **{n: v for n, v in k.items() if n not in ("t", "ease", "turn", "move", "grow")})
        for group in ("turn", "move", "grow"):
            now[group] = dict(now[group], **k.get(group, {}))
        out.append(dict(now, t=last, ease=k.get("ease", "both")))
    return out


def _sampled(keys, spots):
    """Each key as a flat {name: number}, neck and lift read at the spots."""
    out = []
    for k in keys:
        neck = curve(k["neck"])
        lift = curve(k["lift"] if len(k["lift"]) > 1 else k["lift"] + [[k["lift"][0][0] + 1.0, k["lift"][0][1]]])
        v = {("neck", i): neck(s) for i, s in enumerate(spots)}
        roll = k["roll_body"] if isinstance(k["roll_body"], (list, tuple)) else [[0.0, k["roll_body"]]]
        roll = curve(roll)
        v.update({("roll_body", i): roll(s) for i, s in enumerate(spots)})
        v.update({("lift", i): lift(s) for i, s in enumerate(spots)})
        v.update({(n, 0): float(k[n]) for n in ("creep", "tense", "side", "yaw", "pitch", "roll")})
        for j, (axis, deg) in k["turn"].items():
            v[("turn", j, axis)] = float(deg)
        for group in ("move", "grow"):
            for j, xyz in k[group].items():
                for c in range(3):
                    v[(group, j, c)] = float(xyz[c])
        out.append(v)
    return out


def _between(keys, flat, t, loop):
    """The values at time t."""
    i = max(i for i in range(len(keys)) if keys[i]["t"] <= t)
    if i == len(keys) - 1:
        return flat[i]
    a, b, ease = flat[i], flat[i + 1], keys[i + 1]["ease"]
    h = keys[i + 1]["t"] - keys[i]["t"]
    x = (t - keys[i]["t"]) / h
    if ease == "flow":
        n = len(keys)

        def slope(k, name, fill):
            if loop and k in (0, n - 1):
                lo, hi = n - 2, 1
                dt = keys[-1]["t"] - keys[n - 2]["t"] + keys[1]["t"]
            else:
                lo, hi = k - 1, k + 1
                if lo < 0 or hi >= n:
                    return 0.0
                dt = keys[hi]["t"] - keys[lo]["t"]
            return (flat[hi].get(name, fill) - flat[lo].get(name, fill)) / dt
    e = {"both": x * x * (3 - 2 * x), "in": x * x, "out": 1 - (1 - x) ** 2, "line": x}.get(ease)
    out = {}
    for name in set(a) | set(b):
        fill = 1.0 if name[0] == "grow" else 0.0
        va, vb = a.get(name, fill), b.get(name, fill)
        if e is not None:
            out[name] = va + (vb - va) * e
        else:
            out[name] = (va * (1 + 2 * x) * (1 - x) ** 2 + slope(i, name, fill) * h * x * (1 - x) ** 2
                         + vb * x * x * (3 - 2 * x) + slope(i + 1, name, fill) * h * x * x * (x - 1))
    return out


def _layers(spec):
    """[(keys, flat keys)] of the spec's layers."""
    out = []
    for layer in spec.get("layers", []):
        for k in layer:
            if set(k) - {"t", "ease", "turn", "move"}:
                raise ValueError("a layer's key has only t, ease, turn and move: %r" % (sorted(k),))
        keys = _keyed(layer)
        out.append((keys, _sampled(keys, [])))
    return out


def _lay(rig, headings, heights, anchor, spot):
    """The points of the spine's joints: the body's curve from its headings (radians) and heights at every STEP, its
    point `anchor` (a sample's number) on `spot` (x, z)."""
    n = len(headings)
    flat = []
    for k in range(n - 1):
        rise = heights[k] - heights[k + 1]
        flat.append(math.sqrt(max(0.0, STEP * STEP - rise * rise)))
    pts = [None] * n
    pts[anchor] = spot
    for k in range(anchor, n - 1):
        h = (headings[k] + headings[k + 1]) / 2
        pts[k + 1] = (pts[k][0] - flat[k] * math.sin(h), pts[k][1] - flat[k] * math.cos(h))
    for k in range(anchor - 1, -1, -1):
        h = (headings[k] + headings[k + 1]) / 2
        pts[k] = (pts[k + 1][0] + flat[k] * math.sin(h), pts[k + 1][1] + flat[k] * math.cos(h))

    def at(s):
        f = s / STEP
        k = max(0, min(n - 2, int(f)))
        f -= k
        a, b = pts[k], pts[k + 1]
        return (a[0] + (b[0] - a[0]) * f, heights[k] + (heights[k + 1] - heights[k]) * f, a[1] + (b[1] - a[1]) * f)

    out = [None] * len(rig.s)
    out[rig.hub] = at(rig.s[rig.hub])
    for order in (range(rig.hub - 1, -1, -1), range(rig.hub + 1, len(rig.s))):
        prev = rig.hub
        for i in order:  # each bone keeps its length
            bone = abs(rig.s[i] - rig.s[prev])
            want = at(rig.s[i])
            way = tuple(a - b for a, b in zip(want, out[prev]))
            d = math.sqrt(sum(c * c for c in way))
            out[i] = tuple(p + c * bone / d for p, c in zip(out[prev], way)) if bone > 1e-9 else out[prev]
            prev = i
    return out


def _aimed(headings, bump, anchor, x, want):
    """The headings with so much of the bump that the head's point is at `want` across (the anchor's is at x)."""
    def off(c):
        h = [w + c * b for w, b in zip(headings, bump)]
        return x + sum(STEP * math.sin((h[k] + h[k + 1]) / 2) for k in range(anchor)) - want
    a, b = -1.0, 1.0
    for _ in range(40):
        m = (a + b) / 2
        a, b = (m, b) if off(m) < 0 else (a, m)
    return [w + (a + b) / 2 * c for w, c in zip(headings, bump)]


def _way(path, u, ahead):
    """How far along the path from u a point goes until it is `ahead` metres further forward."""
    if ahead <= 0:
        return 0.0
    z = path.at(u)[1] + ahead
    end = path.lo + STEP * (len(path.points) - 1)
    if path.at(end)[1] < z:
        raise ValueError("the path ends before the creature has gone %.2f m" % ahead)
    a, b = 0.0, end - u
    for _ in range(50):
        m = (a + b) / 2
        a, b = (m, b) if path.at(u + m)[1] < z else (a, m)
    return (a + b) / 2


def poses(sk, spec, fps=60):
    """(the poses of every frame with the closing one, seconds): local rotation, position and scale per joint."""
    rig = Rig(sk, spec["head"], spec["hub"], spec["tail"])
    keys = _keyed(spec.get("keys") or [{"t": 0}])
    lo, hi = (float(v) for v in spec.get("front", (0.0, 0.0)))
    n = int(math.ceil(rig.length / STEP)) + 2
    spots = [k * STEP for k in range(n)]
    anchor = min(n - 1, int(math.ceil(hi / STEP)))
    base = [rig.height(s) for s in spots]
    flat = _sampled(keys, spots)
    layers = _layers(spec)
    own = [1.0 - smooth((s - lo) / (hi - lo)) if hi > lo else 0.0 for s in spots]
    loop = bool(spec.get("loop"))
    sl = spec.get("slither")
    if sl:
        heading, per_metre, seconds = slither(float(sl["speed"]), float(sl["amp"]), float(sl["wave"]))
        wave, sway = float(sl["wave"]), float(sl.get("sway", 0.4))
        if keys[-1]["t"] > 0:
            seconds_keys = keys[-1]["t"]
            for k in keys:
                k["t"] *= seconds / seconds_keys
        path = Path(heading, -rig.length - 2 * wave, 2 * wave)
        rate = wave / seconds
        bump = [math.sin(math.pi * min(1.0, s / hi)) ** 2 if hi > 0 else 0.0 for s in spots]
    else:
        seconds = float(spec["length"])
        knots = curve([[u, math.radians(d)] for u, d in spec["path"]])
        gone = curve(spec.get("root") or [[0, 0]])
        if spec.get("aim"):
            p, q = (float(c) for c in spec["aim"])
            bump = [math.sin(math.pi * max(0.0, min(1.0, (s - p) / (q - p)))) ** 2 for s in spots]
        path = Path(knots, -rig.length - 1.0, 1.0 + 4 * gone(seconds))
    frames = max(1, int(round(seconds * fps)))
    out = []
    # where the path lies: the hub's place on it, the creep 0 (a slither: its mean), over the hub's resting place
    s_hub = rig.s[rig.hub]
    if sl:
        ks = [path.at(-s_hub + wave * k / 64)[1] - wave / per_metre * k / 64 for k in range(64)]
        z0 = rig.z - sum(ks) / len(ks)
        x0 = -sum(path.at(wave * k / 64)[0] for k in range(64)) / 64
    else:
        x0, z0 = float(spec.get("side", 0.0)), rig.z - path.at(-s_hub)[1]
        x0 -= path.at(-s_hub)[0]
    for f in range(frames + 1):
        t = seconds * f / frames
        v = dict(_between(keys, flat, t, loop))
        for more, more_flat in layers:
            for name, x in _between(more, more_flat, t, False).items():
                if name[0] in ("turn", "move"):
                    v[name] = v.get(name, 0.0) + x
        ahead = float(sl["speed"]) * t if sl else gone(t)
        creep = rate * t if sl else v[("creep", 0)] + _way(path, -s_hub, ahead)
        tight = 1.0 + v[("tense", 0)]
        heights = [b + max(-b, v[("lift", k)]) for k, b in enumerate(base)]
        px, pz = path.at(creep - spots[anchor])
        spot = (px + x0, pz + z0 - ahead)
        if sl:
            wavy = [(1 - o) * path.heading(creep - s) for s, o in zip(spots, own)]
            headings = _aimed(wavy, bump, anchor, spot[0], sway * spot[0])
        else:
            headings = [o * math.radians(v[("neck", k)]) + ((1 - o) * tight * path.heading(creep - s) if o < 1 else 0.0)
                        for k, (s, o) in enumerate(zip(spots, own))]
            if spec.get("aim"):
                headings = _aimed(headings, bump, anchor, spot[0], v[("side", 0)])
        pts = _lay(rig, headings, heights, anchor, spot)
        out.append(_pose(rig, pts, v))
    return out, seconds


def _pose(rig, pts, v):
    sk, rest = rig.sk, rig.world
    parents = sk["parents"]
    placed = {}
    for i, (j, way) in enumerate(zip(rig.joints, rig._ways(pts))):
        if i == 0:
            q = osk.qmul(_head_quat(v[("yaw", 0)], v[("pitch", 0)], v[("roll", 0)]), rest[j][0])
        else:
            q = osk.qmul(osk.qmul(_frame(way, v[("roll_body", int(round(rig.s[i] / STEP)))]), osk.qconj(rig.frames[i])), rest[j][0])
        placed[j] = (q, pts[i])
    extra = {}
    for name, x in v.items():
        if name[0] in ("turn", "move", "grow"):
            if name[1] not in sk["names"]:
                raise ValueError("no joint %r in the skeleton" % name[1])
            extra.setdefault(sk["names"].index(name[1]), []).append((name[0], name[2], x))
    world, out = [], []
    for j, (q, t, sc) in enumerate(sk["rest"]):
        p = parents[j]
        if j in placed and p is not None:
            pq, pp = world[p]
            inv = osk.qconj(pq)
            wq, wp = placed[j]
            q, t = osk.qmul(inv, wq), osk.qrot(inv, tuple(a - b for a, b in zip(wp, pp)))
        for kind, which, x in extra.get(j, ()):
            if kind == "turn":
                q = osk.qmul(q, _axis_quat(which, x))
            elif kind == "move":
                t = tuple(c + (x if k == which else 0.0) for k, c in enumerate(t))
            else:
                sc = tuple(c * (x if k == which else 1.0) for k, c in enumerate(sc))
        out.append((q, t, sc))
        if p is None:
            world.append((q, t))
        else:
            pq, pp = world[p]
            world.append((osk.qmul(pq, q), tuple(a + b for a, b in zip(pp, osk.qrot(pq, t)))))
    return out


def clip(sk, spec, fps=60, hierarchy_hash=0):
    """The game clip of a spec (module doc)."""
    frames, _ = poses(sk, spec, fps)
    return joint_animation.encode(frames, sk["rest"], fps=fps, loop=bool(spec.get("loop")),
                                  hierarchy_hash=hierarchy_hash)


def slip(sk, frames, seconds, joints, speed, off_ground=0.01):
    """How the body slides over the ground when the creature goes forward at `speed` (metres per second, or a list: the
    metres it has gone at each frame): per joint of the spine (indices, head to tail) that is at most off_ground above
    its resting height, its speed square to the body and along it. {"side_rms", "side_max", "along_mean"} in metres per second."""
    parents = sk["parents"]
    rest = osk.world(sk["rest"], parents)
    joints = [j for i, j in enumerate(joints) if i == 0 or math.dist(rest[j][1], rest[joints[i - 1]][1]) > 1e-6]
    dt = seconds / (len(frames) - 1)
    worlds = [osk.world(f, parents) for f in frames]
    gone = speed if isinstance(speed, (list, tuple)) else [speed * dt * k for k in range(len(frames))]
    side, along = [], []
    for k in range(len(frames) - 1):
        for i in range(1, len(joints) - 1):
            a, b = worlds[k][joints[i]][1], worlds[k + 1][joints[i]][1]
            if max(a[1], b[1]) - rest[joints[i]][1][1] > off_ground:
                continue
            vx, vz = (b[0] - a[0]) / dt, (b[2] - a[2] + gone[k + 1] - gone[k]) / dt
            ps = [worlds[m][joints[i + e]][1] for m in (k, k + 1) for e in (-1, 1)]
            dx, dz = ps[0][0] + ps[2][0] - ps[1][0] - ps[3][0], ps[0][2] + ps[2][2] - ps[1][2] - ps[3][2]
            n = math.hypot(dx, dz)
            side.append((vx * dz - vz * dx) / n)
            along.append((vx * dx + vz * dz) / n)
    if not side:
        raise ValueError("no joint is on the ground")
    return {"side_rms": math.sqrt(sum(v * v for v in side) / len(side)), "side_max": max(abs(v) for v in side),
            "along_mean": sum(along) / len(along)}
