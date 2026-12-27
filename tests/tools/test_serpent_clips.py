"""tools/models/serpent_clips.py: a snake whose body follows the path of the part before it."""
import math
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools", "models"))
import joint_animation as ja  # noqa: E402
import own_skeleton as osk  # noqa: E402
import serpent_clips as sc  # noqa: E402

I = (0.0, 0.0, 0.0, 1.0)
ONE = (1.0, 1.0, 1.0)


def snake():
    """A hub on the ground's axis height, ten joints of 0.1 m forward to the head (with a jaw), 25 of 0.12 m back."""
    names, parents, rest = ["root", "hub"], [None, 0], [(I, (0.0, 0.0, 0.0), ONE), (I, (0.0, 0.08, 0.2), ONE)]
    for i in range(10):
        parents.append(len(names) - 1)
        names.append("head" if i == 9 else "f%d" % i)
        rest.append((I, (0.0, 0.0, 0.1), ONE))
    names.append("jaw")
    parents.append(names.index("head"))
    rest.append((I, (0.0, -0.02, 0.05), ONE))
    names.append("b0")
    parents.append(1)
    rest.append((I, (0.0, 0.0, 0.0), ONE))
    for i in range(1, 26):
        parents.append(len(names) - 1)
        names.append("b%d" % i)
        rest.append((I, (0.0, 0.0, -0.12), ONE))
    return {"names": names, "parents": parents, "rest": rest}


BASE = {"head": "head", "hub": "hub", "tail": "b25"}
WALK = dict(BASE, slither={"speed": 1.6, "amp": 45, "wave": 2.0}, front=[0.1, 0.6], loop=True,
            keys=[{"t": 0, "lift": [[0, 0.1], [0.9, 0]]}])
STAY = dict(BASE, path=[[-4.0, 40], [-3.0, -60], [-2.0, 60], [-1.0, -30], [0.0, 0]], front=[0.6, 0.9], length=1.0,
            keys=[{"t": 0}])


class SerpentTests(unittest.TestCase):
    def setUp(self):
        self.sk = snake()
        self.rig = sc.Rig(self.sk, "head", "hub", "b25")

    def worlds(self, spec):
        frames, _ = sc.poses(self.sk, spec)
        return [osk.world(f, self.sk["parents"]) for f in frames]

    def test_the_spine_runs_from_the_head_to_the_tail(self):
        self.assertEqual(self.sk["names"][self.rig.joints[0]], "head")
        self.assertEqual(self.sk["names"][self.rig.joints[-1]], "b25")
        self.assertAlmostEqual(self.rig.length, 1.0 + 25 * 0.12)

    def test_a_straight_path_is_the_rest_pose(self):
        w = self.worlds(dict(BASE, path=[[0, 0]], length=0.1))[0]
        rest = osk.world(self.sk["rest"], self.sk["parents"])
        for a, b in zip(w, rest):
            self.assertLess(math.dist(a[1], b[1]), 1e-5)
            self.assertAlmostEqual(abs(sum(x * y for x, y in zip(a[0], b[0]))), 1.0, places=6)

    def test_a_slither_does_not_slip_sideways_at_its_speed(self):
        for speed in (1.6, 4.5):
            spec = dict(WALK, slither=dict(WALK["slither"], speed=speed))
            frames, seconds = sc.poses(self.sk, spec)
            got = sc.slip(self.sk, frames, seconds, self.rig.joints, speed)
            self.assertLess(got["side_rms"], 0.02 * speed)
            wrong = sc.slip(self.sk, frames, seconds, self.rig.joints, speed * 1.5)
            self.assertGreater(wrong["side_rms"], 0.1 * speed)  # the measure sees a wave at the wrong speed

    def test_a_slither_closes(self):
        w = self.worlds(WALK)
        for a, b in zip(w[0], w[-1]):
            self.assertLess(math.dist(a[1], b[1]), 1e-3)

    def test_the_head_goes_straight_while_the_body_swings(self):
        w = self.worlds(WALK)
        head, mid = self.rig.joints[0], self.rig.joints[-10]
        swing = [max(f[j][1][0] for f in w) - min(f[j][1][0] for f in w) for j in (head, mid)]
        self.assertLess(swing[0], 0.5 * swing[1])
        for f in w:
            ahead = osk.qrot(f[head][0], (0.0, 0.0, 1.0))
            self.assertGreater(ahead[2], 0.999)

    def test_a_body_carried_by_the_game_crawls_along_its_path(self):
        path = [[round(-6 + 0.1 * k, 3), 50 * math.sin(2 * math.pi * (-6 + 0.1 * k) / 2.0)] for k in range(101)]
        root = [[0, 0], [0.2, 0], [0.8, 1.5], [1.0, 1.5]]
        spec = dict(BASE, path=path, length=1.0, root=root, keys=[{"t": 0}])
        frames, seconds = sc.poses(self.sk, spec)
        gone = sc.curve(root)
        got = sc.slip(self.sk, frames, seconds, self.rig.joints, [gone(k / 60) for k in range(61)])
        self.assertLess(got["side_rms"], 0.06)
        held = sc.slip(self.sk, sc.poses(self.sk, dict(spec, root=[[0, 0]]))[0], seconds, self.rig.joints,
                       [gone(k / 60) for k in range(61)])
        self.assertGreater(held["side_rms"], 0.4)  # a clip that does not know of it slips
        w = [osk.world(f, self.sk["parents"]) for f in frames]
        hub = self.sk["names"].index("hub")
        self.assertLess(max(abs(f[hub][1][2] - w[0][hub][1][2]) for f in w), 0.002)

    def test_a_tense_body_bends_more_where_it_lies(self):
        w = self.worlds(dict(STAY, keys=[{"t": 0}, {"t": 0.5, "tense": 0.1}, {"t": 1.0, "tense": 0}]))
        tip = self.rig.joints[-1]
        self.assertGreater(math.dist(w[0][tip][1], w[30][tip][1]), 0.02)
        self.assertLess(math.dist(w[0][tip][1], w[-1][tip][1]), 1e-6)

    def test_aim_puts_the_head_over_the_line_it_is_told(self):
        neck = [[0, 0], [0.3, 40], [0.6, -20]]
        w = self.worlds(dict(STAY, aim=[0.0, 0.8], keys=[{"t": 0, "neck": neck}, {"t": 1.0, "side": 0.1}]))
        head = self.rig.joints[0]
        self.assertAlmostEqual(w[0][head][1][0], 0.0, delta=0.01)
        self.assertAlmostEqual(w[-1][head][1][0], 0.1, delta=0.01)

    def test_a_body_may_roll_more_in_one_place_than_in_another(self):
        w = self.worlds(dict(STAY, path=[[0, 0]], keys=[{"t": 0}, {"t": 1.0, "roll_body": [[0, 80], [2.0, 0]]}]))[-1]
        up = [osk.qrot(w[j][0], (0.0, 1.0, 0.0))[1] for j in self.rig.joints]
        self.assertAlmostEqual(math.degrees(math.acos(up[1])), 80, delta=5)
        self.assertAlmostEqual(up[-1], 1.0, places=5)

    def test_bones_keep_their_lengths(self):
        w = self.worlds(WALK)[7]
        for i, (a, b) in enumerate(zip(self.rig.joints, self.rig.joints[1:])):
            self.assertAlmostEqual(math.dist(w[a][1], w[b][1]), self.rig.s[i + 1] - self.rig.s[i], places=5)

    def test_a_strike_leaves_the_rest_of_the_body_where_it_lies(self):
        spec = dict(STAY, keys=[{"t": 0, "neck": [[0, 0], [0.3, 70], [0.6, -60]], "lift": [[0, 0.3], [0.8, 0]]},
                                {"t": 0.5, "neck": [[0, 0]], "ease": "in"}, {"t": 1.0}])
        w = self.worlds(spec)
        for j, s in zip(self.rig.joints, self.rig.s):
            if s > 1.1:
                self.assertLess(math.dist(w[0][j][1], w[30][j][1]), 0.01)
        head = self.rig.joints[0]
        self.assertGreater(w[30][head][1][2], w[0][head][1][2] + 0.1)

    def test_creep_slides_the_body_along_its_own_path(self):
        spec = dict(STAY, front=[0, 0], keys=[{"t": 0}, {"t": 1.0, "creep": 0.05, "ease": "line"}])
        frames, seconds = sc.poses(self.sk, spec)
        got = sc.slip(self.sk, frames, seconds, self.rig.joints, 0.0)
        self.assertAlmostEqual(got["along_mean"], 0.05, delta=0.003)
        self.assertLess(got["side_rms"], 0.003)

    def test_a_jaw_turns_and_keys_keep_what_they_leave_out(self):
        spec = dict(STAY, keys=[{"t": 0, "turn": {"jaw": ["x", 40]}, "pitch": 10}, {"t": 0.5}, {"t": 1.0}])
        w = self.worlds(spec)[45]
        jaw = osk.qrot(w[self.sk["names"].index("jaw")][0], (0.0, 0.0, 1.0))
        self.assertAlmostEqual(math.degrees(math.asin(jaw[1])), 10 - 40, places=3)

    def test_a_layer_adds_its_turns_on_its_own_clock(self):
        spec = dict(STAY, keys=[{"t": 0, "turn": {"jaw": ["x", 10]}}],
                    layers=[[{"t": 0}, {"t": 0.2, "turn": {"jaw": ["x", 30]}}, {"t": 0.4, "turn": {"jaw": ["x", 0]}}]])
        w = self.worlds(spec)
        down = [-math.degrees(math.asin(osk.qrot(f[self.sk["names"].index("jaw")][0], (0.0, 0.0, 1.0))[1])) for f in w]
        self.assertAlmostEqual(down[12], 40, places=3)
        self.assertAlmostEqual(down[40], 10, places=3)
        with self.assertRaises(ValueError):
            sc.poses(self.sk, dict(STAY, layers=[[{"t": 0, "creep": 1}]]))

    def test_clips_encode_and_loop(self):
        c = sc.clip(self.sk, WALK)
        self.assertEqual(c["flags"], 1)
        first, end = ja.sample(c, 0, self.sk["rest"]), ja.sample_end(c, self.sk["rest"])
        a, b = (osk.world(p, self.sk["parents"]) for p in (first, end))
        for x, y in zip(a, b):
            self.assertLess(math.dist(x[1], y[1]), 5e-3)

    def test_mistakes_are_refused(self):
        for bad in (dict(STAY, keys=[{"t": 0.2}]), dict(STAY, keys=[{"t": 0, "wobble": 1}]), dict(STAY, head="nose"),
                    dict(STAY, keys=[{"t": 0, "turn": {"chin": ["x", 3]}}]),
                    dict(STAY, keys=[{"t": 0}, {"t": 1, "ease": "bounce"}])):
            with self.assertRaises(ValueError):
                sc.poses(self.sk, bad)


if __name__ == "__main__":
    unittest.main()
