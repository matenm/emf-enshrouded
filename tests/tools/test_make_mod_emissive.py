"""make_mod's emissive maps: "emissive" as an optional map of a texture, a linear float picture written as BC6H
unsigned float levels ("emissive_float", tools/models/emissive_bc6h.py), and the donor material ("emissive_donor")
for a model whose own material has no emissive image."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools", "models"))
import make_mod  # noqa: E402

try:
    import numpy as np
    import emissive_bc6h as bc6h
except ImportError:  # python -I has no user packages: the float tests need NumPy
    np = bc6h = None

MOCK = os.path.join(HERE, "..", "..", "tools", "models", "mock_eml.lua")
NEEDS_NUMPY = unittest.skipUnless(np is not None, "needs NumPy")
NEEDS_LUA = unittest.skipUnless(shutil.which("lua"), "needs lua 5.4 on PATH")
DONOR = "4c5df886-5a06-4a86-a4a8-c4d26ccad2fa"

BEAR = {"name": "beast_bear", "model_guid": "m-1", "template_guid": "t-1", "source_model_guid": "src-model",
        "source_template": "Enemy_Wildbeast_wolf_earlygame", "template_name": "Beast_Bear"}
STUB_DATA = """return {debugName = "beast_bear", boundingBox = {}, boundingSphere = {}, positionScale = {},
  positionOffset = {}, wholeModelRadius = 0.5, meshes = {{}}, lods = {{}}, skinningMap = {1}, jointCount = 1,
  indexData = {}, meshletData = {}, vertexData = {}, skinningData = {}, blendShapeData = {}}
"""
PNG16 = b"\x89PNG\r\n\x1a\n\x00\x00\x00\x0dIHDR\x00\x00\x00\x10\x00\x00\x00\x10"
GROUPS = [{"material": 0}]


def round_trip(img):
    img = np.asarray(img, dtype=np.float64)
    return bc6h.decode(bc6h.encode(img), img.shape[1], img.shape[0]).astype(np.float64)


@NEEDS_NUMPY
class Bc6hBlocks(unittest.TestCase):
    """What a block keeps of its texels. The numbers are the format's: an end colour is 10 bits a channel, one step
    of it is 31 steps of a half float, 3.1 % of the value at the bottom of an octave."""

    def test_a_flat_block_comes_back_within_one_end_value_step(self):
        for v in np.geomspace(0.03, 60.0, 200):
            img = np.full((4, 4, 3), v)
            self.assertLess(np.abs(round_trip(img) - img).max() / v, 0.031, v)
        colour = np.full((4, 4, 3), 1.0) * [2.0, 0.7, 0.1]
        self.assertLess((np.abs(round_trip(colour) - colour) / colour).max(), 0.031)

    def test_black_stays_black(self):
        self.assertEqual(round_trip(np.zeros((8, 8, 3))).max(), 0.0)

    def test_values_above_one_are_kept(self):
        img = np.full((4, 4, 3), 1.0) * [4.0, 2.5, 1.2]
        back = round_trip(img)
        self.assertGreater(back.min(), 1.1)
        self.assertLess((np.abs(back - img) / img).max(), 0.031)
        self.assertAlmostEqual(float(round_trip(np.full((4, 4, 3), 1.0)).max()), 1.0, places=6)

    def test_a_gradient_within_an_octave_is_followed(self):
        for lo, hi in ((1.0, 2.0), (0.25, 0.5)):
            img = np.linspace(lo, hi, 16).reshape(4, 4, 1) * np.ones(3)
            self.assertLess((np.abs(round_trip(img) - img) / img).max(), 0.031, (lo, hi))

    def test_a_wide_gradient_is_right_in_linear_light(self):
        """A block has 16 steps between its two end colours, spaced near a logarithm, and the ends are chosen by the
        error in linear light. Over several octaves (measured on these two ramps): no texel is off by more than 8 %
        of the block's brightest value, a texel in the brighter half by no more than 11 % of its own."""
        for img in (np.linspace(0.1, 3.0, 16), np.geomspace(0.5, 4.0, 16)):
            img = img.reshape(4, 4, 1) * np.array([1.0, 0.6, 0.2])
            back = round_trip(img)
            self.assertLess(np.abs(back - img).max(), 0.08 * img.max())
            bright = img.max(-1) >= 0.5 * img.max()  # a texel's error against its own brightest channel
            self.assertLess((np.abs(back - img).max(-1)[bright] / img.max(-1)[bright]).max(), 0.11)

    def test_an_even_ramp_from_black_is_the_weak_case(self):
        """An even ramp from black to 3.0 inside one block does not fit steps spaced near a logarithm: texels are off
        by up to a quarter of the brightest value (measured 23 %). A glow map's edge blocks are like this."""
        img = np.linspace(0.0, 3.0, 16).reshape(4, 4, 1) * np.array([1.0, 0.6, 0.2])
        back = round_trip(img)
        self.assertLess(np.abs(back - img).max(), 0.25 * img.max())
        self.assertLess(np.abs(back - img).sum(), 0.18 * img.sum())
        self.assertLess(abs(back.max() - 3.0) / 3.0, 0.031)  # the brightest texel itself is kept

    def test_lit_next_to_black_does_not_spill(self):
        """A block that is half black, half lit: the black texels stay black, the lit ones their colour."""
        img = np.zeros((4, 4, 3))
        img[:, 2:] = [4.0, 2.0, 0.5]
        back = round_trip(img)
        self.assertEqual(back[:, :2].max(), 0.0)
        self.assertLess((np.abs(back[:, 2:] - img[:, 2:]) / img[:, 2:]).max(), 0.035)

    def test_an_unlit_texel_gets_at_most_the_leak(self):
        """Whatever end colours win, a texel without light decodes to at most LEAK of the block's brightest value
        (0.03 at least): no glow where there is none."""
        rng = np.random.default_rng(7)
        for _ in range(200):
            img = np.zeros((4, 4, 3))
            lit = rng.random((4, 4)) < 0.5
            img[lit] = (rng.random(3) * 4 + 0.1) * rng.uniform(0.2, 1.0, (int(lit.sum()), 1))
            back = round_trip(img)
            if lit.any() and not lit.all():
                self.assertLessEqual(back[~lit].max(), max(bc6h.LEAK * img.max(), 0.03))

    def test_the_bytes_are_mode_3_blocks_row_by_row_from_the_top(self):
        img = np.zeros((8, 12, 3))
        img[4:, :4] = 2.0  # the first block of the second row of blocks
        data = bc6h.encode(img)
        self.assertEqual(len(data), 2 * 3 * 16)
        self.assertTrue(all(data[i] & 0x1F == 0x03 for i in range(0, len(data), 16)))
        back = bc6h.decode(data, 12, 8)
        self.assertGreater(back[4:, :4].min(), 1.9)
        self.assertEqual(back[:4].max(), 0.0)
        self.assertEqual(data[:16], data[16:32])        # black blocks are the same bytes
        self.assertNotEqual(data[48:64], data[:16])     # block 3 = row 1, column 0

    def test_a_level_that_is_not_whole_blocks_is_refused(self):
        with self.assertRaises(ValueError):
            bc6h.encode(np.zeros((6, 8, 3)))

    def test_many_blocks_are_encoded_in_parts_with_the_same_bytes(self):
        rng = np.random.default_rng(3)
        img = rng.random((16, 16, 3)) * 3
        whole = bc6h.encode(img)
        old = bc6h.CHUNK
        self.addCleanup(setattr, bc6h, "CHUNK", old)
        bc6h.CHUNK = 5
        self.assertEqual(bc6h.encode(img), whole)


@NEEDS_NUMPY
class Bc6hLevels(unittest.TestCase):
    def save(self, array):
        d = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, d, True)
        path = os.path.join(d, "glow.npy")
        np.save(path, array)
        return path

    def test_the_chain_halves_down_to_one_texel_and_small_levels_are_one_block(self):
        levels, side = bc6h.encode_levels(np.full((16, 16, 3), 0.5))
        self.assertEqual(side, 16)
        self.assertEqual([len(b) for b in levels], [256, 64, 16, 16, 16])  # 16, 8, 4, 2, 1
        levels, side = bc6h.encode_levels(np.full((64, 64, 3), 0.5), 32)
        self.assertEqual(side, 32)
        self.assertEqual([len(b) for b in levels], [1024, 256, 64, 16, 16, 16])
        self.assertEqual([lv.shape[0] for lv in bc6h.mip_levels(np.zeros((8, 8, 3)))], [8, 4, 2, 1])

    def test_a_level_is_the_mean_of_the_texels_above_it_in_linear_light(self):
        lin = np.zeros((8, 8, 3))
        lin[0, 0] = 8.0  # one texel far above 1.0
        levels = bc6h.mip_levels(lin)
        self.assertAlmostEqual(float(levels[1][0, 0, 0]), 2.0)
        self.assertAlmostEqual(float(levels[3][0, 0, 0]), 8.0 / 64)
        half = bc6h.mip_levels(lin, 4)
        self.assertEqual(half[0].shape, (4, 4, 3))
        self.assertAlmostEqual(float(half[0][0, 0, 0]), 2.0)

    def test_a_level_under_4x4_repeats_its_texels(self):
        two = np.arange(12, dtype=np.float64).reshape(2, 2, 3)
        block = bc6h.at_least_4x4(two)
        self.assertEqual(block.shape, (4, 4, 3))
        self.assertTrue((block[2:, 2:] == two).all() and (block[:2, 2:] == two).all())

    def test_the_file_is_read_with_its_rows_from_the_bottom(self):
        a = np.zeros((8, 8, 3), dtype=np.float32)
        a[0] = 3.0  # the file's first row: the picture's bottom
        lin = bc6h.load_linear(self.save(a))
        self.assertEqual(lin.dtype, np.float64)
        self.assertEqual(float(lin[-1].min()), 3.0)
        self.assertEqual(float(lin[:-1].max()), 0.0)
        levels, _ = bc6h.encode_levels(lin)
        back = bc6h.decode(levels[0], 8, 8)
        self.assertGreater(back[7].min(), 2.9)   # the last row of the level: the bottom
        self.assertEqual(back[:4].max(), 0.0)

    def test_a_file_that_is_no_square_float_picture_is_refused(self):
        for bad in (np.zeros((8, 4, 3), np.float32), np.zeros((8, 8, 4), np.float32), np.zeros((8, 8), np.float32),
                    np.zeros((12, 12, 3), np.float32), np.zeros((8, 8, 3), np.uint8),
                    np.full((8, 8, 3), np.nan, np.float32)):
            with self.assertRaises(SystemExit, msg=str(bad.shape)):
                bc6h.load_linear(self.save(bad))
        with self.assertRaises(SystemExit):
            bc6h.load_linear(os.path.join(os.path.dirname(self.save(np.zeros((8, 8, 3), np.float32))), "none.npy"))

    def test_a_size_that_is_no_power_of_two_or_above_the_source_is_refused(self):
        for bad in (0, 3, 12, 16, -4, 4.0, True):
            with self.assertRaises(SystemExit, msg=str(bad)):
                bc6h.mip_levels(np.zeros((8, 8, 3)), bad)

    def test_the_module_says_what_the_raw_writer_needs(self):
        levels, side = bc6h.encode_levels(np.full((8, 8, 3), 2.0))
        text = bc6h.lua_module("glow_axe", levels, side, make_mod.lua_bytes)
        lines = text.split("\n")
        self.assertEqual(lines[0], "-- generated by tools/models/make_mod.py: emissive of glow_axe, 4 levels of BC6H "
                                   "float blocks (largest first)")
        self.assertEqual(lines[1], 'return { raw = true, format = "BC6H_ufloat_block", width = 8, height = 8, levels = {')
        self.assertEqual(lines[2:6], [make_mod.lua_bytes(b) + ("," if i < 3 else "") for i, b in enumerate(levels)])
        self.assertEqual(lines[6:], ["} }", ""])
        text.encode("ascii")

    @NEEDS_LUA
    def test_lua_reads_the_module_back_as_the_same_bytes(self):
        rng = np.random.default_rng(5)
        levels, side = bc6h.encode_levels(rng.random((8, 8, 3)) * 4)
        d = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, d, True)
        with open(os.path.join(d, "m.lua"), "w", encoding="ascii", newline="\n") as f:
            f.write(bc6h.lua_module("m", levels, side, make_mod.lua_bytes))
        with open(os.path.join(d, "show.lua"), "w", encoding="ascii", newline="\n") as f:
            f.write('local m = dofile(arg[1]); io.write(m.format, " ", m.width, " ", m.height, " ", tostring(m.raw))\n'
                    'for _, l in ipairs(m.levels) do io.write(" "); for i = 1, #l do io.write(string.format("%02x", '
                    'l:byte(i))) end end\n')
        out = subprocess.run(["lua", os.path.join(d, "show.lua"), os.path.join(d, "m.lua")], capture_output=True,
                             text=True, timeout=60)
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertEqual(out.stdout.split(), ["BC6H_ufloat_block", "8", "8", "true"] + [b.hex() for b in levels])


class EmissiveMaps(unittest.TestCase):
    def folders(self, files):
        d = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, d, True)
        tex, src = os.path.join(d, "tex"), os.path.join(d, "src")
        os.makedirs(tex)
        os.makedirs(src)
        for n in files:
            with open(os.path.join(tex, n), "wb") as f:
                f.write(b"PNG")
        return d, tex, src

    def test_emissive_levels_beside_the_albedo_are_an_optional_map(self):
        _, tex, src = self.folders(("albedo_mip00.png", "emissive_mip00.png", "emissive_mip01.png"))
        self.assertEqual(make_mod.write_maps(src, "bear", tex), ["emissive"])
        with open(os.path.join(src, "bear_emissive.lua"), encoding="ascii") as f:
            text = f.read()
        self.assertIn("emissive of bear, 2 PNG levels", text)
        self.assertNotIn("raw", text)

    def test_an_emissive_map_the_folder_no_longer_has_loses_its_file(self):
        _, tex, src = self.folders(("albedo_mip00.png",))
        open(os.path.join(src, "bear_emissive.lua"), "w").close()
        self.assertEqual(make_mod.write_maps(src, "bear", tex), [])
        self.assertEqual(os.listdir(src), ["bear_albedo.lua"])
        open(os.path.join(src, "bear_emissive.lua"), "w").close()
        make_mod.remove_maps(src, "bear")
        self.assertEqual(os.listdir(src), [])

    def test_a_creature_taken_out_of_the_pack_loses_its_emissive_file(self):
        _, _, src = self.folders(())
        for n in ("gone_emissive.lua", "kept_emissive.lua"):
            open(os.path.join(src, n), "w").close()
        make_mod.remove_stale(src, {"kept"})
        self.assertEqual(os.listdir(src), ["kept_emissive.lua"])

    def texture(self, d, **keys):
        return {"name": "bear", "texture": dict({"albedo_dir": "tex", "slot": 0, "material_guid": "mat-ours"}, **keys)}

    def entry(self, d, src, **keys):
        return make_mod.texture_entry(self.texture(d, **keys), src, lambda p: os.path.join(d, p), GROUPS)

    def test_a_texture_without_the_emissive_keys_is_listed_as_before(self):
        d, _, src = self.folders(("albedo_mip00.png", "normal_mip00.png"))
        self.assertEqual(self.entry(d, src), ({"slot": 0, "material_guid": "mat-ours", "flat_size": 128,
                                               "maps": ["normal"]}, False))
        d, _, src = self.folders(("albedo_mip00.png",))
        c = {"name": "bear", "texture": {"albedo_dir": "tex", "slot": 0, "flat_size": 64}}
        entry, changed = make_mod.texture_entry(c, src, lambda p: os.path.join(d, p), GROUPS)
        self.assertTrue(changed)
        self.assertEqual(entry, {"slot": 0, "material_guid": c["texture"]["material_guid"], "flat_size": 64})

    def test_the_donor_is_listed_by_guid_or_by_name(self):
        d, _, src = self.folders(("albedo_mip00.png", "emissive_mip00.png"))
        entry, _ = self.entry(d, src, emissive_donor=DONOR.upper())
        self.assertEqual(entry["maps"], ["emissive"])
        self.assertEqual(entry["emissive_donor"], DONOR)
        entry, _ = self.entry(d, src, emissive_donor="name:wpn_dagger_t7_common_01")
        self.assertEqual(entry["emissive_donor_name"], "wpn_dagger_t7_common_01")
        self.assertNotIn("emissive_donor", entry)

    def test_emissive_keys_that_do_not_fit_are_refused(self):
        d, _, src = self.folders(("albedo_mip00.png", "emissive_mip00.png"))
        for bad in ("wpn_dagger", "name:", 7, "", DONOR[:-1]):
            with self.assertRaises(SystemExit, msg=repr(bad)):
                self.entry(d, src, emissive_donor=bad)
        with self.assertRaises(SystemExit):  # PNG levels have their own sizes
            self.entry(d, src, emissive_size=512)
        with self.assertRaises(SystemExit):
            self.entry(d, src, emissive_float="none.npy")
        d, _, src = self.folders(("albedo_mip00.png",))
        with self.assertRaises(SystemExit):  # a donor for no emissive map
            self.entry(d, src, emissive_donor=DONOR)

    @NEEDS_NUMPY
    def test_a_float_picture_becomes_raw_levels_whatever_the_folder_has(self):
        d, _, src = self.folders(("albedo_mip00.png", "emissive_mip00.png"))
        lin = np.zeros((16, 16, 3), dtype=np.float32)
        lin[:4] = [4.0, 1.0, 0.25]
        np.save(os.path.join(d, "glow.npy"), lin)
        entry, _ = self.entry(d, src, emissive_float="glow.npy", emissive_size=8, emissive_donor=DONOR)
        self.assertEqual(entry, {"slot": 0, "material_guid": "mat-ours", "flat_size": 128, "maps": ["emissive"],
                                 "emissive_donor": DONOR})
        with open(os.path.join(src, "bear_emissive.lua"), encoding="ascii") as f:
            text = f.read()
        levels, side = bc6h.encode_levels(bc6h.load_linear(os.path.join(d, "glow.npy")), 8)
        self.assertEqual(text, bc6h.lua_module("bear", levels, side, make_mod.lua_bytes))
        self.assertIn("width = 8, height = 8", text)
        with self.assertRaises(SystemExit):
            self.entry(d, src, emissive_float="glow.npy", emissive_size=32)  # above the picture's own 16


class EmissiveModLua(unittest.TestCase):
    """The generated mod.lua: the same text as ever for a pack without an emissive map; with one, the raw texture
    writer and the donor, run against the mock."""

    def scripts(self, d, texture=None, props=()):
        entry = make_mod.listing_entry(dict(BEAR))
        if texture:
            entry["texture"] = texture
        make_mod.write_scripts(d, {"id": "test_pack", "title": "Test"}, [entry], props=props)
        with open(os.path.join(d, "mod.lua"), encoding="utf-8") as f:
            return f.read()

    def temp(self):
        d = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, d, True)
        return d

    def test_a_pack_without_an_emissive_map_gets_mod_lua_as_it_was(self):
        plain = {"slot": 0, "material_guid": "mat-ours-0001", "flat_size": 4, "maps": ["normal", "material"]}
        for texture in (None, plain):
            text = self.scripts(self.temp(), texture)
            self.assertEqual(text, make_mod.MOD_LUA % {"title": "Test", "id": "test_pack"})
            for word in ("write_raw_texture", "emissive"):
                self.assertNotIn(word, text)
        prop = {"name": "axe", "source_model_guid": "s", "model_guid": "m", "texture": plain}
        text = self.scripts(self.temp(), None, props=[prop])
        self.assertEqual(text, make_mod.MOD_LUA % {"title": "Test", "id": "test_pack"} + make_mod.PROPS_LUA)

    def test_an_emissive_map_adds_its_parts_and_changes_nothing_else(self):
        glow = {"slot": 0, "material_guid": "mat-ours-0001", "flat_size": 4, "maps": ["emissive"]}
        plain = self.scripts(self.temp())
        for text in (self.scripts(self.temp(), glow),
                     self.scripts(self.temp(), None, props=[{"name": "axe", "source_model_guid": "s", "model_guid": "m",
                                                             "texture": glow}])[:-len(make_mod.PROPS_LUA)]):
            self.assertIn("local function write_raw_texture(tex, source)", text)
            self.assertIn("srcmat = emissive_source(c, srcmat)", text)
            for old, new in make_mod.EMISSIVE_LUA:
                self.assertEqual(text.count(new), 1)
                text = text.replace(new, old)
            self.assertEqual(text, plain)

    def test_every_emissive_part_still_has_its_place_in_mod_lua(self):
        lua = make_mod.MOD_LUA % {"title": "Test", "id": "test_pack"}
        for old, _ in make_mod.EMISSIVE_LUA:
            self.assertEqual(lua.count(old), 1, old)
        with self.assertRaises(SystemExit):
            make_mod.with_emissive(lua.replace("-- the average colour of a game texture", "-- x"))

    def run_mock(self, texture, emissive, env=None):
        d = self.temp()
        self.scripts(d, texture)
        for name, text in (("data", STUB_DATA), ("blob", 'return "blob"\n'),
                           ("albedo", "return { %s }\n" % make_mod.lua_bytes(PNG16)), ("emissive", emissive)):
            with open(os.path.join(d, "beast_bear_%s.lua" % name), "w", encoding="ascii", newline="\n") as f:
                f.write(text)
        return subprocess.run(["lua", MOCK, d], capture_output=True, text=True, timeout=60,
                              env=dict(os.environ, **(env or {})))

    RAW = ('return { raw = true, format = "BC6H_ufloat_block", width = 32, height = 32, levels = {\n%s\n} }\n'
           % ",\n".join('"%s"' % ("x" * n) for n in (1024, 256, 64, 16, 16, 16)))
    PNG = "return { %s }\n" % make_mod.lua_bytes(PNG16)

    def glow(self, **keys):
        return dict({"slot": 0, "material_guid": "mat-ours-0001", "flat_size": 4, "maps": ["emissive"]}, **keys)

    @NEEDS_LUA
    def test_raw_levels_go_into_the_source_materials_emissive_image_as_they_are(self):
        out = self.run_mock(self.glow(), self.RAW, {"MOCK_EMISSIVE": "1"})
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertIn("emissive BC6H_ufloat_block (6 raw levels)", out.stdout)
        # 1024 + 256 + 64 + 16 * 3 bytes; no level reaches 4 KB: all of them in the mip tail, no ranges
        self.assertIn("mat-ours-0001 image 1 BC6H_ufloat_block 32x32 levels 6 tail sort 12345 ranges \n", out.stdout)
        self.assertIn("mat-ours-0001 image 2 BC7_srgb_block 16x16", out.stdout)   # our albedo
        self.assertIn("mat-ours-0001 image 3 BC5_unorm_block 4x4", out.stdout)    # flat
        self.assertNotIn("donor", out.stdout)
        self.assertNotIn("warning", out.stdout)

    @NEEDS_LUA
    def test_png_levels_go_through_the_encoder(self):
        out = self.run_mock(self.glow(), self.PNG, {"MOCK_EMISSIVE": "1"})
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertIn("mat-ours-0001 image 1 BC6H_ufloat_block 16x16", out.stdout)
        self.assertNotIn("raw levels", out.stdout)

    @NEEDS_LUA
    def test_a_source_material_without_an_emissive_image_is_exchanged_for_the_donor(self):
        for keys in ({"emissive_donor": "glow"}, {"emissive_donor_name": "mock_glow"}):
            out = self.run_mock(self.glow(**keys), self.RAW)
            self.assertEqual(out.returncode, 0, out.stderr)
            self.assertIn("beast_bear: material copied from the emissive donor mock_glow (glow) in place of mock_mat-0",
                          out.stdout)
            # the copy has the donor's three images, not the source material's four
            self.assertIn("mat-ours-0001 image 1 BC6H_ufloat_block 32x32 levels 6", out.stdout)
            self.assertIn("mat-ours-0001 image 2 BC7_srgb_block 16x16", out.stdout)
            self.assertIn("mat-ours-0001 image 3 BC5_unorm_block 4x4", out.stdout)
            self.assertNotIn("mat-ours-0001 image 4", out.stdout)
            self.assertNotIn("warning", out.stdout)

    @NEEDS_LUA
    def test_a_source_material_with_an_emissive_image_is_kept_though_a_donor_is_named(self):
        out = self.run_mock(self.glow(emissive_donor="glow"), self.RAW, {"MOCK_EMISSIVE": "1"})
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertNotIn("donor", out.stdout)
        self.assertIn("mat-ours-0001 image 5 BC4_unorm_block", out.stdout)  # the source material's images, all five

    @NEEDS_LUA
    def test_emissive_without_an_image_for_it_and_without_a_donor_is_a_warning(self):
        out = self.run_mock(self.glow(), self.RAW)
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertIn('warning:\ttest_pack:\tbeast_bear: the source material mock_mat-0 has no emissive image: give the '
                      'texture an "emissive_donor" (a game material that has one)', out.stdout)
        self.assertIn("beast_bear: texture failed, keeping the source material: the source material mock_mat-0 has no "
                      "emissive image", out.stdout)
        self.assertNotIn("mat-ours-0001 image", out.stdout)   # no material of ours was made
        self.assertIn("added beast_bear:", out.stdout)         # the creature itself stays

    @NEEDS_LUA
    def test_a_donor_that_is_gone_or_has_no_emissive_image_is_a_warning(self):
        for keys, why in (({"emissive_donor": "gone"}, "the emissive donor material gone was not found"),
                          ({"emissive_donor": "dull"}, "the emissive donor material mock_dull (dull) has no emissive "
                                                       "image either"),
                          ({"emissive_donor_name": "nobody"}, "the emissive donor: no game material is named nobody")):
            out = self.run_mock(self.glow(**keys), self.RAW)
            self.assertEqual(out.returncode, 0, out.stderr)
            self.assertIn("warning:\ttest_pack:\tbeast_bear: " + why, out.stdout)
            self.assertNotIn("mat-ours-0001 image", out.stdout)

    @NEEDS_LUA
    def test_raw_levels_of_the_wrong_size_or_format_are_refused(self):
        short = self.RAW.replace('"%s"' % ("x" * 256), '"%s"' % ("x" * 255))
        out = self.run_mock(self.glow(), short, {"MOCK_EMISSIVE": "1"})
        self.assertIn("texture failed, keeping the source material", out.stdout)
        self.assertIn("raw level 2 has the wrong size", out.stdout)
        other = self.RAW.replace("BC6H_ufloat_block", "BC7_srgb_block")
        out = self.run_mock(self.glow(), other, {"MOCK_EMISSIVE": "1"})
        self.assertIn("the raw levels are BC7_srgb_block, the texture is BC6H_ufloat_block", out.stdout)


if __name__ == "__main__":
    unittest.main()
