"""The Beastmaster and Necromancer packs ship their textures as finished blocks: PNG levels would be encoded on every player's PC each
time the mods are applied (about 1.3 s a texture, minutes for all of them), and take twice the download."""
import json
import unittest
from pathlib import Path

PACKS = Path(__file__).resolve().parents[2] / "tools" / "models" / "packs"


class Textures(unittest.TestCase):
    def test_every_texture_is_written_as_blocks(self):
        for name in ("beastmaster_armour", "beastmaster_bear", "beastmaster_beasts", "beastmaster_wilds", "necromancer_undead"):
            pack = json.loads((PACKS / f"{name}.json").read_text(encoding="utf-8"))
            textures = {c["name"]: c["texture"] for k in ("creatures", "props") for c in pack.get(k, ()) if "texture" in c}
            textures |= {f"{c['name']} slot {t['slot']}": t for c in pack.get("creatures", ()) for t in c.get("more_textures", ())
                         if "texture_of" not in t}
            self.assertTrue(textures, name)
            self.assertEqual([n for n, t in textures.items() if t.get("blocks") is not True], [], name)

    def test_the_beastmaster_packs_are_binary(self):
        for name in ("beastmaster_armour", "beastmaster_bear", "beastmaster_beasts", "beastmaster_wilds"):
            pack = json.loads((PACKS / f"{name}.json").read_text(encoding="utf-8"))
            self.assertIs(pack.get("binary"), True, name)

    def test_everything_on_the_sabretooth_has_front_paws_made_from_its_hind_paws(self):
        used = []
        for name in ("beastmaster_armour", "beastmaster_bear", "beastmaster_wilds"):
            for c in json.loads((PACKS / f"{name}.json").read_text(encoding="utf-8"))["creatures"]:
                if "sabretooth" in c["source_model_json"]:
                    # the models in mouths2 are those of hind_paws with a mouth
                    self.assertIn(Path(c["glb"]).parent.name, ("hind_paws", "mouths2"), c["name"])
                    used.append(c["name"])
        self.assertEqual(len(used), 54)  # 25 grown ones, 20 young, three legends, six bears in armour

    def test_lynx_lioness_and_spotted_panther_coats_are_the_ones_painted_toward_the_paw(self):
        painted = []
        for c in json.loads((PACKS / "beastmaster_wilds.json").read_text(encoding="utf-8"))["creatures"]:
            seam = Path(c.get("glb", "")).name in ("lynx.glb", "lioness.glb") or c["name"] in ("wilds_panther_golden", "wilds_panther_snow")
            if c.get("texture") and seam:
                # the lynx's pictures in mouths2 are those of hind_paws with the line between the lips
                folder = "mouths2" if "lynx" in c["name"] else "hind_paws"
                self.assertIn(f"/{folder}/tex/", c["texture"]["albedo_dir"], c["name"])
                painted.append(c["name"])
        self.assertEqual(len(painted), 11)

    def test_every_wolf_hyena_and_jackal_has_the_mouth_with_an_inside(self):
        used = []
        for c in json.loads((PACKS / "beastmaster_wilds.json").read_text(encoding="utf-8"))["creatures"]:
            if any(k in c["name"] for k in ("wolf", "hyena", "jackal", "stormcrest")):
                self.assertEqual(Path(c["glb"]).parent.name, "mouths", c["name"])
                (inside,) = c["more_textures"]
                self.assertEqual(inside["slot"], 1, c["name"])
                self.assertEqual("albedo_dir" in inside, c["name"] == "wilds_wolf")  # the others wear the first wolf's
                used.append(c["name"])
        self.assertEqual(len(used), 27)

    def test_every_cat_fox_and_monitor_lizard_has_the_mouth_with_an_inside(self):
        used = []
        for c in json.loads((PACKS / "beastmaster_wilds.json").read_text(encoding="utf-8"))["creatures"]:
            kind = next((k for k in ("fox", "panther", "lynx", "lion", "lizard", "sunmane", "thornveil") if k in c["name"]), None)
            self.assertEqual(Path(c["glb"]).parent.name == "mouths2", kind is not None, c["name"])
            if kind == "lizard":  # one material: the mouth is in the lizard's own picture, in every coat
                self.assertNotIn("more_textures", c)
                self.assertIn("/mouths2/tex/lizard", c["texture"]["albedo_dir"])
            elif kind:
                (inside,) = c["more_textures"]
                self.assertEqual(inside["slot"], 1 if kind == "fox" else 0, c["name"])  # a cat's skin wears slot 1
                self.assertEqual("albedo_dir" in inside, c["name"] in ("wilds_fox", "wilds_panther"), c["name"])
            if kind:
                used.append(c["name"])
        self.assertEqual(len(used), 50)


if __name__ == "__main__":
    unittest.main()
