"""make_mod.py's cache of encoded textures (EMF_TEXTURE_CACHE): the same file as without it, encoded once, never a stale one."""
import os
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools", "models"))
import make_mod  # noqa: E402

try:
    import numpy as np
    from PIL import Image
    import texture_blocks
except ImportError:
    np = None


@unittest.skipIf(np is None, "NumPy and Pillow are needed")
class TextureCache(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.cache = os.path.join(self.tmp.name, "cache")
        self.png = os.path.join(self.tmp.name, "albedo_mip00.png")
        self.paint(40)

    def paint(self, v):
        Image.fromarray(np.full((4, 4, 3), v, np.uint8)).save(self.png)

    def build(self, name="a", cache=True, kind="albedo"):
        target = os.path.join(self.tmp.name, "out.lua")
        with mock.patch.dict(os.environ, {"EMF_TEXTURE_CACHE": self.cache if cache else ""}), \
                mock.patch.object(texture_blocks, "encode_pngs", wraps=texture_blocks.encode_pngs) as enc:
            make_mod.write_blocks(target, name, kind, [self.png])
        with open(target, "rb") as f:
            return f.read(), enc.call_count

    def test_a_hit_is_the_same_file_and_encodes_nothing(self):
        plain, _ = self.build(cache=False)
        self.assertEqual(self.build(), (plain, 1))
        self.assertEqual(self.build(), (plain, 0))

    def test_another_picture_name_or_kind_is_encoded(self):
        first, _ = self.build()
        self.assertEqual(self.build(name="b")[1], 1)
        self.assertEqual(self.build(kind="normal")[1], 1)
        self.paint(200)
        second, calls = self.build()
        self.assertEqual(calls, 1)
        self.assertNotEqual(first, second)

    def test_a_broken_entry_is_encoded_again(self):
        plain, _ = self.build()
        for f in os.listdir(self.cache):
            with open(os.path.join(self.cache, f), "wb") as h:
                h.write(b"half")
        self.assertEqual(self.build(), (plain, 1))

    def test_without_the_variable_nothing_is_kept(self):
        self.build(cache=False)
        self.assertFalse(os.path.exists(self.cache))


if __name__ == "__main__":
    unittest.main()
