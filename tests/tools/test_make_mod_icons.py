"""make_mod's "icons": a pack's item pictures become Lua modules a content script hands to set_icon."""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools", "models"))
import make_mod  # noqa: E402


class IconModules(unittest.TestCase):
    def test_levels_largest_first_and_stale_modules_removed(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, pics = os.path.join(tmp, "src"), os.path.join(tmp, "pics")
            os.makedirs(src)
            os.makedirs(pics)
            for level, data in ((0, b"BIG"), (1, b"mid"), (10, b"s")):
                with open(os.path.join(pics, "albedo_mip%02d.png" % level), "wb") as f:
                    f.write(data)
            with open(os.path.join(src, "icon_gone.lua"), "w") as f:
                f.write("return {}\n")
            with open(os.path.join(src, "icon_test.lua.keep"), "w") as f:
                f.write("x")
            make_mod.write_icons(src, {"falchion": pics}, lambda p: p)
            self.assertFalse(os.path.exists(os.path.join(src, "icon_gone.lua")))
            self.assertTrue(os.path.exists(os.path.join(src, "icon_test.lua.keep")))
            text = open(os.path.join(src, "icon_falchion.lua"), encoding="ascii").read()
            order = [text.index(make_mod.lua_bytes(b)) for b in (b"BIG", b"mid", b"s")]
            self.assertEqual(order, sorted(order))
            self.assertIn("return {", text)

    def test_a_folder_without_levels_and_a_bad_name_are_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            with self.assertRaises(SystemExit):
                make_mod.write_icons(tmp, {"falchion": tmp}, lambda p: p)
            with self.assertRaises(SystemExit):
                make_mod.write_icons(tmp, {"Bad Name": tmp}, lambda p: p)


if __name__ == "__main__":
    unittest.main()
