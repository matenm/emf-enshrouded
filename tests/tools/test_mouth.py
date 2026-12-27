"""mouth.py cuts a mouth into a closed skin and builds its inside: tried on a snout made here, a tube with a wide end and
two bones."""
import json
import os
import shutil
import struct
import sys
import tempfile
import unittest

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools", "models"))
import gltf_in  # noqa: E402
import mouth  # noqa: E402
import mouth_texture  # noqa: E402

BONES = {"j015": (0, 1.07, .70), "j016": (0, 1.03, .72), "j018": (0, 1.03, .78), "j019": (0, 1.03, .83), "j020": (0, 1.03, .88)}
RINGS, ROUND = 25, 32
LIPS = (6, 24)     # rings of the corner and of the front end


def snout():
    """a closed tube along z: (places, faces, index of ring r at step a); step 0 is the creature's left, 8 the top"""
    p = []
    for r in range(RINGS):
        z = .70 + r * .0125
        wide = .075 - .035 * r / (RINGS - 1)
        for a in range(ROUND):
            x = 2 * np.pi * a / ROUND
            p.append((wide * np.cos(x), 1.03 + .06 * np.sin(x), z))
    f = []
    for r in range(RINGS - 1):
        for a in range(ROUND):
            i, j = r * ROUND + a, r * ROUND + (a + 1) % ROUND
            f += [(i, j, i + ROUND), (j, j + ROUND, i + ROUND)]
    p += [(0, 1.03, .70), (0, 1.03, .70 + (RINGS - 1) * .0125)]
    back, front, last = len(p) - 2, len(p) - 1, (RINGS - 1) * ROUND
    for a in range(ROUND):
        b = (a + 1) % ROUND
        f += [(b, a, back), (last + a, last + b, front)]
    return np.array(p, float), np.array(f), lambda r, a: r * ROUND + a % ROUND


def write_glb(path, p, f):
    """the snout as a skinned model, all of it on the head bone (glTF space: x mirrored, faces turned round)"""
    q = p * [-1, 1, 1]
    n = q - [0, 1.03, 0]
    n[:, 2] = 0
    n[-2:] = [[0, 0, -1], [0, 0, 1]]
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    ibm = np.tile(np.eye(4), (len(BONES), 1, 1))
    ibm[:, :3, 3] = -np.array(list(BONES.values())) * [-1, 1, 1]
    joints, weights = np.zeros((len(p), 4), "u1"), np.zeros((len(p), 4), "f4")
    weights[:, 0] = 1
    arrays = [(q.astype("f4"), 5126, "VEC3"), (n.astype("f4"), 5126, "VEC3"), (np.zeros((len(p), 2), "f4"), 5126, "VEC2"),
              (joints, 5121, "VEC4"), (weights, 5126, "VEC4"), (f[:, ::-1].astype("u2").ravel(), 5123, "SCALAR"),
              (ibm.transpose(0, 2, 1).astype("f4"), 5126, "MAT4")]
    body, views, accs = b"", [], []
    for a, comp, kind in arrays:
        body += b"\0" * (-len(body) % 4)
        views.append({"buffer": 0, "byteOffset": len(body), "byteLength": a.nbytes})
        accs.append({"bufferView": len(views) - 1, "componentType": comp, "count": len(a), "type": kind})
        body += np.ascontiguousarray(a).tobytes()
    body += b"\0" * (-len(body) % 4)
    nodes = [{"name": k + "_bone"} for k in BONES] + [{"name": "snout", "mesh": 0, "skin": 0}]
    g = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": list(range(len(nodes)))}], "nodes": nodes,
         "skins": [{"joints": list(range(len(BONES))), "inverseBindMatrices": 6}], "materials": [{"name": "game_material_0"}],
         "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2, "JOINTS_0": 3, "WEIGHTS_0": 4},
                                     "indices": 5, "material": 0}]}],
         "buffers": [{"byteLength": len(body)}], "bufferViews": views, "accessors": accs}
    text = json.dumps(g).encode()
    text += b" " * (-len(text) % 4)
    with open(path, "wb") as fh:
        fh.write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(body)))
        fh.write(struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(body), b"BIN\0") + body)


class Mouth(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.d = tempfile.mkdtemp()
        cls.addClassCleanup(shutil.rmtree, cls.d, True)
        p, f, at = snout()
        cls.src, cls.dst = os.path.join(cls.d, "in.glb"), os.path.join(cls.d, "out.glb")
        write_glb(cls.src, p, f)
        a, b = LIPS
        front = [at(b, k) for k in range(0, 17, 2)]
        lower = [at(b, k) for k in range(32, 15, -2)]
        cls.corners = p[[at(a, 0), at(a, 16)]]
        # a slit one step high on each side, open at the front end
        up = [at(a, 0)] + [at(r, 1) for r in range(a + 1, b)] + front[1:-1] + [at(r, 15) for r in range(b - 1, a, -1)] + [at(a, 16)]
        lo = [at(a, 0)] + [at(r, 31) for r in range(a + 1, b)] + lower[1:-1] + [at(r, 17) for r in range(b - 1, a, -1)] + [at(a, 16)]
        cls.conf = {"upper": p[up].tolist(), "lower": p[lo].tolist(), "head": "j015", "jaw": "j016",
                    "tongue": ["j018", "j019", "j020"]}
        cls.told = mouth.make(cls.conf, cls.src, cls.dst, log=lambda *a: None)
        cls.g, cls.b = gltf_in.read_glb(cls.dst)
        cls.prims = cls.g["meshes"][0]["primitives"]

    def read(self, prim, key):
        return np.array(gltf_in.accessor(self.g, self.b, prim["attributes"][key]))

    def test_the_inside_is_a_second_primitive_of_modest_size(self):
        self.assertEqual([self.g["materials"][p["material"]]["name"] for p in self.prims], ["game_material_0", "game_material_1"])
        self.assertLess(self.told["mouth"][1] - sum(self.told["lip"]), 1500)     # a triangle more for every point of the lip line
        self.assertGreater(self.told["enclosed faces"], 0)

    def test_it_is_sewn_to_the_lips_with_its_faces_the_right_way_out(self):
        right, wrong = self.told["sewn"]
        self.assertEqual(wrong, 0)
        self.assertEqual(right, sum(self.told["lip"]) - 2)

    def test_the_skin_outside_the_line_stays_where_it_was(self):
        g, b = gltf_in.read_glb(self.src)
        old = np.array(gltf_in.accessor(g, b, g["meshes"][0]["primitives"][0]["attributes"]["POSITION"])).round(5)
        new = self.read(self.prims[0], "POSITION").round(5)
        self.assertLessEqual({tuple(x) for x in new.tolist()}, {tuple(x) for x in old.tolist()})

    def test_weights_add_up_and_the_lips_part(self):
        for prim in self.prims:
            np.testing.assert_allclose(self.read(prim, "WEIGHTS_0").sum(1), 1, atol=1e-4)
        p, j, w = (self.read(self.prims[0], k) for k in ("POSITION", "JOINTS_0", "WEIGHTS_0"))
        jaw = (w * (j == list(BONES).index("j016"))).sum(1)
        front = p[:, 2] > .95
        self.assertGreater(jaw[front & (p[:, 1] < 1.0)].min(), .95)
        self.assertLess(jaw[front & (p[:, 1] > 1.06)].max(), .05)
        for c in self.corners * [-1, 1, 1]:
            share = jaw[np.linalg.norm(p - c, axis=1) < 1e-4]
            self.assertTrue(((share > .3) & (share < .7)).all(), share)

    def test_a_young_ones_jaw_is_drawn_back_and_turns_less(self):
        out = os.path.join(self.d, "young.glb")
        mouth.make(dict(self.conf, chin=.2, follow=.8), self.src, out, log=lambda *a: None)
        g, b = gltf_in.read_glb(out)
        at = g["meshes"][0]["primitives"][0]["attributes"]
        p, j, w = (np.array(gltf_in.accessor(g, b, at[k])) for k in ("POSITION", "JOINTS_0", "WEIGHTS_0"))
        jaw = (w * (j == list(BONES).index("j016"))).sum(1)
        self.assertAlmostEqual(jaw.max(), .8, places=3)
        self.assertLess(p[p[:, 1] < 1.0][:, 2].max(), .98)
        self.assertAlmostEqual(p[p[:, 1] > 1.06][:, 2].max(), 1.0, places=4)

    def test_the_upper_canines_can_lie_outside_a_narrower_lower_jaw(self):
        def built(**more):
            out = os.path.join(self.d, "canines.glb")
            mouth.make(dict(self.conf, **more), self.src, out, log=lambda *a: None)
            g, b = gltf_in.read_glb(out)
            return [np.array(gltf_in.accessor(g, b, x["attributes"]["POSITION"])) for x in g["meshes"][0]["primitives"]]
        (skin, inside), (skin2, inside2) = built(), built(bare="up", narrow=.3)
        chin, chin2 = (np.abs(x[(x[:, 1] < 1.0) & (x[:, 2] > .97)][:, 0]).max() for x in (skin, skin2))
        self.assertLess(chin2, chin * .8)
        np.testing.assert_allclose(skin[skin[:, 1] > 1.06], skin2[skin2[:, 1] > 1.06], atol=5e-4)
        # the lowest points of the upper jaw's teeth are the canines' tips
        tip, tip2 = (np.abs(x[(x[:, 2] > .94) & (x[:, 1] > .985)][:, 0]).max() for x in (inside, inside2))
        self.assertGreater(tip2, tip)

    def built(self, **more):
        """the snout's skin and inside: (places, share of the jaw bone) of each, made with other values"""
        out = os.path.join(self.d, "other.glb")
        told = mouth.make(dict(self.conf, **more), self.src, out, log=lambda *a: None)
        self.assertEqual(told["sewn"][1], 0)
        g, b = gltf_in.read_glb(out)
        parts = []
        for prim in g["meshes"][0]["primitives"]:
            p, j, w = (np.array(gltf_in.accessor(g, b, prim["attributes"][k])) for k in ("POSITION", "JOINTS_0", "WEIGHTS_0"))
            parts.append((p, (w * (j == list(BONES).index("j016"))).sum(1)))
        return parts

    def test_thicker_lips_put_the_teeth_further_in(self):
        (_, (thin, _)), (_, (thick, _)) = self.built(), self.built(lip_up=2., lip_low=2.)
        teeth = slice(len(thin) // 2, None)   # the lips and gums come first, the teeth after them
        self.assertLess(thick[teeth, 2].max(), thin[teeth, 2].max())

    def test_the_lower_lip_can_come_up_to_the_upper_one(self):
        (apart, _), _ = self.built()
        (near, jaw), _ = self.built(meet=.001)
        self.assertEqual(len(apart), len(near))
        rise = near[:, 1] - apart[:, 1]
        self.assertGreaterEqual(rise.min(), -1e-6)
        self.assertGreater(rise.max(), .002)
        self.assertLess(np.abs(rise[jaw < .05]).max(), 1e-6)   # the upper lip stays

    def test_skin_that_hangs_under_the_jaw_goes_with_it(self):
        (p, still), _ = self.built(neck=["j015"], behind=.03)
        (_, moved), _ = self.built(neck=["j015"], behind=.03, under=70)
        under = p[:, 1] < 1.0
        self.assertGreater(moved[under].sum(), still[under].sum())

    def test_the_upper_canines_come_out_with_the_jaw(self):
        out = os.path.join(self.d, "slide.glb")

        def shares(**more):
            mouth.make(dict(self.conf, **more), self.src, out, log=lambda *a: None)
            g, b = gltf_in.read_glb(out)
            x = g["meshes"][0]["primitives"][1]["attributes"]
            j, w = (np.array(gltf_in.accessor(g, b, x[k])) for k in ("JOINTS_0", "WEIGHTS_0"))
            np.testing.assert_allclose(w.sum(1), 1, atol=1e-5)
            jaw = [i for i, n in enumerate(g["skins"][0]["joints"]) if g["nodes"][n]["name"].startswith(self.conf["jaw"])][0]
            return np.where(j == jaw, w, 0).sum(1)
        still, moved = shares(), shares(slide=.06)
        d = np.abs(moved - still) > 1e-6
        self.assertEqual(d.sum(), 72)                           # two canines of five rings of seven and a tip
        np.testing.assert_allclose(moved[d], .06, atol=1e-5)

    def test_a_jaw_the_clips_hold_open_is_turned_up_in_the_model(self):
        """held_open: a clip that opens the jaw by as many degrees shows the mouth as the model had it."""
        def built(**keys):
            out = os.path.join(self.d, "held.glb")
            mouth.make(dict(self.conf, **keys), self.src, out, log=lambda *a: None)
            g, b = gltf_in.read_glb(out)
            parts = []
            for pr in g["meshes"][0]["primitives"]:
                a = {k: np.array(gltf_in.accessor(g, b, v)) for k, v in pr["attributes"].items()}
                names = np.array([g["nodes"][n]["name"][:4] for n in g["skins"][0]["joints"]])[a["JOINTS_0"]]
                parts.append((a, np.where(np.isin(names, ["j016", "j018", "j019", "j020"]), a["WEIGHTS_0"], 0).sum(1)))
            return parts
        o = np.array(BONES["j016"])
        for (plain, _), (turned, share) in zip(built(follow=.5, shut=12.), built(follow=.5, shut=0., held_open=12.)):
            p, q = plain["POSITION"], turned["POSITION"]
            head, jaw = share == 0, share > .4
            self.assertTrue(head.any() and jaw.any())
            np.testing.assert_allclose(q[head], p[head], atol=1e-6)
            self.assertGreater((q - p)[jaw & (p[:, 2] > o[2] + .1), 1].min(), .008)
            y, z = q[:, 1] - o[1], q[:, 2] - o[2]                # the clip: the bone turned down by 12 degrees
            c, s = np.cos(np.radians(12)), np.sin(np.radians(12))
            opened = np.stack([q[:, 0], o[1] + y * c - z * s, o[2] + z * c + y * s], 1)
            shown = q + (opened - q) * share[:, None]
            self.assertLess(np.abs(shown - p).max(), 1e-4)
            np.testing.assert_allclose(np.linalg.norm(turned["NORMAL"], axis=1), 1, atol=1e-3)

    def test_a_square_of_a_texture_the_model_has(self):
        g, b = gltf_in.read_glb(self.src)
        out = os.path.join(self.d, "square.glb")
        m = mouth.Glb(self.src)
        m.g["materials"].append({"name": "game_material_1"})
        with_armour = os.path.join(self.d, "armour.glb")
        m.write(with_armour)
        mouth.make(self.conf, with_armour, out, uv=[.5, .25, .125], log=lambda *a: None)
        g, b = gltf_in.read_glb(out)
        self.assertEqual(len(g["materials"]), 2)
        uv = np.array(gltf_in.accessor(g, b, g["meshes"][0]["primitives"][1]["attributes"]["TEXCOORD_0"]))
        self.assertTrue((uv >= [.5, .25]).all() and (uv <= [.625, .375]).all())


class Texture(unittest.TestCase):
    def test_every_level_down_to_one_pixel(self):
        self.assertEqual([x.shape for x in mouth_texture.levels(mouth_texture.paint(64))],
                         [(n, n, 3) for n in (64, 32, 16, 8, 4, 2, 1)])

    def test_painted_into_a_see_through_corner_it_is_solid(self):
        d = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, d, True)
        src, out = os.path.join(d, "src"), os.path.join(d, "out")
        os.makedirs(src)
        mouth_texture.save(np.zeros((64, 64, 4)), os.path.join(src, "albedo_mip00.png"))
        mouth_texture.main([out, "--into=" + src, "--at=0.5,0.5,0.25"])
        with mouth_texture.Image.open(os.path.join(out, "albedo_mip00.png")) as im:
            a = np.array(im)
        self.assertTrue((a[32:48, 32:48, 3] == 255).all())
        self.assertEqual(int((a[..., 3] > 0).sum()), 16 * 16)
        self.assertGreater(a[32:48, 32:48, 0].mean(), 60)


if __name__ == "__main__":
    unittest.main()
