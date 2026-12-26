"""texture_blocks.py: PNG levels as BC7, BC5 and BC1 blocks, checked with Pillow's DDS decoder; and make_mod's
"blocks": true, which writes a texture's maps that way."""
import io
import os
import struct
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools", "models"))
import make_mod  # noqa: E402

try:
    import numpy as np
    from PIL import Image
    import texture_blocks as tb
except ImportError:  # python -I has no user packages
    np = Image = tb = None

NEEDS = unittest.skipUnless(tb is not None, "needs NumPy and Pillow")
DXGI = {"BC1_RGB_unorm_block": 71, "BC5_unorm_block": 83, "BC7_srgb_block": 98}


def decoded(data, w, h, fmt, mode="RGB"):
    header = struct.pack("<4s7I44x", b"DDS ", 124, 0x81007, h, w, len(data), 0, 1)
    header += struct.pack("<2I4s5I", 32, 4, b"DX10", 0, 0, 0, 0, 0) + struct.pack("<5I", 0x1000, 0, 0, 0, 0)
    header += struct.pack("<5I", DXGI[fmt], 3, 0, 1, 0)
    return np.asarray(Image.open(io.BytesIO(header + data)).convert(mode)).astype(int)


def read(path):
    with open(path, encoding="ascii") as f:
        return f.read()


def smooth(side):
    y, x = np.mgrid[0:side, 0:side] / float(side)
    img = np.stack([0.5 + 0.4 * np.sin(5 * x + y), 0.5 + 0.4 * np.cos(4 * y), 0.3 + 0.4 * x * y], -1)
    return np.round(img * 255).astype(np.uint8)


@NEEDS
class Blocks(unittest.TestCase):
    def psnr(self, img, fmt, channels=3):
        back = decoded(tb.encode(img, fmt), img.shape[1], img.shape[0], fmt)
        err = (back[..., :channels] - img[..., :channels].astype(int)).astype(float)
        return 10 * np.log10(255 ** 2 / max((err ** 2).mean(), 1e-9))

    def test_a_smooth_picture_comes_back_closely(self):
        img = smooth(64)
        # one colour line a block is the most mode 6 can follow: within 1 dB of the best line without any rounding
        px = img.reshape(16, 4, 16, 4, 3).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 3).astype(float)
        d = px - px.mean(1, keepdims=True)
        left = np.linalg.eigvalsh(np.einsum("nki,nkj->nij", d, d))[:, :2].sum() / px.size
        self.assertGreater(self.psnr(img, "BC7_srgb_block"), 10 * np.log10(255 ** 2 / left) - 1)
        self.assertGreater(self.psnr(img, "BC5_unorm_block", 2), 45)
        self.assertGreater(self.psnr(img, "BC1_RGB_unorm_block"), 33)

    def test_flat_blocks(self):
        for c in ((0, 0, 0), (255, 255, 255), (128, 128, 255), (255, 0, 0), (13, 77, 200)):
            img = np.full((4, 4, 3), c, np.uint8)
            for fmt, limit, n in (("BC7_srgb_block", 1, 3), ("BC5_unorm_block", 0, 2), ("BC1_RGB_unorm_block", 5, 3)):
                back = decoded(tb.encode(img, fmt), 4, 4, fmt)
                self.assertLessEqual(abs(back[..., :n] - img[..., :n].astype(int)).max(), limit, (c, fmt))

    def test_a_cut_out_keeps_its_edge_and_its_colours(self):
        img = np.dstack([smooth(64), np.full((64, 64), 255, np.uint8)])
        y, x = np.mgrid[0:64, 0:64]
        cut = y > 40 + 9 * np.sin(x / 5.0)
        img[cut] = (255, 0, 255, 0)  # the colour under the cut must not reach the texels that stay
        back = decoded(tb.encode(img, "BC7_srgb_block"), 64, 64, "BC7_srgb_block", "RGBA")
        self.assertTrue((back[..., 3][cut] <= 1).all())
        self.assertTrue((back[..., 3][~cut] >= 254).all())
        err = (back[..., :3] - img[..., :3].astype(int))[~cut].astype(float)
        self.assertGreater(10 * np.log10(255 ** 2 / (err ** 2).mean()), 35)

    def test_soft_alpha_is_followed(self):
        a = np.round(np.linspace(0, 255, 64))[None, :].repeat(64, 0).astype(np.uint8)
        back = decoded(tb.encode(np.dstack([smooth(64), a]), "BC7_srgb_block"), 64, 64, "BC7_srgb_block", "RGBA")
        self.assertLessEqual(abs(back[..., 3] - a.astype(int)).max(), 4)

    def test_a_full_alpha_changes_nothing(self):
        img = smooth(32)
        full = np.dstack([img, np.full((32, 32), 255, np.uint8)])
        for f in DXGI:
            self.assertEqual(tb.encode(full, f), tb.encode(img, f))

    def test_a_picture_file_keeps_its_alpha(self):
        img = np.dstack([smooth(8), np.zeros((8, 8), np.uint8)])
        path = os.path.join(tempfile.mkdtemp(), "a.png")
        Image.fromarray(img, "RGBA").save(path)
        levels, size = tb.encode_pngs([path], "BC7_srgb_block")
        self.assertEqual(size, (8, 8))
        self.assertTrue((decoded(levels[0], 8, 8, "BC7_srgb_block", "RGBA")[..., 3] <= 1).all())

    def test_noise_is_followed(self):
        img = np.random.default_rng(1).integers(0, 256, (32, 32, 3), np.uint8)
        self.assertGreater(self.psnr(img, "BC7_srgb_block"), 11)
        self.assertGreater(self.psnr(img, "BC5_unorm_block", 2), 25)
        self.assertGreater(self.psnr(img, "BC1_RGB_unorm_block"), 11)

    def test_sizes_and_order(self):
        img = np.zeros((8, 8, 3), np.uint8)
        img[:4, 4:] = 255  # the second block of the first row
        for fmt, size in (("BC7_srgb_block", 16), ("BC5_unorm_block", 16), ("BC1_RGB_unorm_block", 8)):
            data = tb.encode(img, fmt)
            self.assertEqual(len(data), 4 * size)
            self.assertNotEqual(data[size:2 * size], data[:size])
            self.assertEqual(data[:size], data[2 * size:3 * size])

    def test_a_large_picture_is_the_same_in_parts(self):
        img = smooth(64)
        whole = {f: tb.encode(img, f) for f in DXGI}
        old, tb.CHUNK = tb.CHUNK, 7
        try:
            for f in DXGI:
                self.assertEqual(tb.encode(img, f), whole[f])
        finally:
            tb.CHUNK = old

    def test_part_blocks_and_unknown_formats_are_refused(self):
        with self.assertRaises(ValueError):
            tb.encode(np.zeros((6, 4, 3), np.uint8), "BC7_srgb_block")
        with self.assertRaises(ValueError):
            tb.encode(np.zeros((4, 4, 3), np.uint8), "BC3_unorm_block")


@NEEDS
class PackMaps(unittest.TestCase):
    def folder(self, kinds, side=16):
        d = tempfile.mkdtemp()
        for kind in kinds:
            s, n = side, 0
            while s:
                Image.fromarray(smooth(side)[:s, :s]).save(os.path.join(d, "%s_mip%02d.png" % (kind, n)))
                s, n = s // 2, n + 1
        return d

    def test_blocks_writes_every_map_as_raw_levels(self):
        src, d = tempfile.mkdtemp(), self.folder(("albedo", "normal", "material"))
        self.assertEqual(make_mod.write_maps(src, "x", d, blocks=True), ["normal", "material"])
        for kind, fmt in (("albedo", "BC7_srgb_block"), ("normal", "BC5_unorm_block"), ("material", "BC1_RGB_unorm_block")):
            text = read(os.path.join(src, "x_%s.lua" % kind))
            self.assertIn('raw = true, format = "%s", width = 16, height = 16' % fmt, text)
            self.assertEqual(len([l for l in text.splitlines() if l.startswith('"')]), 5)

    def test_without_blocks_the_maps_are_png_levels(self):
        src = tempfile.mkdtemp()
        make_mod.write_maps(src, "x", self.folder(("albedo",)))
        self.assertIn("PNG levels", read(os.path.join(src, "x_albedo.lua")))

    def test_the_mod_gets_the_raw_writer_but_no_donor_code(self):
        lua = make_mod.with_parts(make_mod.MOD_LUA, make_mod.RAW_LUA)
        self.assertIn("write_raw_texture(im.texture, source)", lua)
        self.assertNotIn("emissive_source", lua)

    def test_write_scripts_puts_the_raw_writer_in_for_blocks_only(self):
        def lua(texture):
            src = tempfile.mkdtemp()
            make_mod.write_scripts(src, {"id": "t", "props": [{"name": "x", "texture": texture}]}, [],
                                   props=[{"name": "x", "texture": {"slot": 1}}])
            with open(os.path.join(src, "mod.lua"), encoding="utf-8") as f:
                return f.read()
        self.assertIn("write_raw_texture(im.texture, source)", lua({"blocks": True}))
        self.assertNotIn("write_raw_texture", lua({}))


if __name__ == "__main__":
    unittest.main()
