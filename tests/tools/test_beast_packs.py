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
                    self.assertEqual(Path(c["glb"]).parent.name, "hind_paws", c["name"])
                    used.append(c["name"])
        self.assertEqual(len(used), 66)  # 25 grown ones, 20 young, three legends, six bears in three armours

    def test_lynx_lioness_and_spotted_panther_coats_are_the_ones_painted_toward_the_paw(self):
        painted = []
        for c in json.loads((PACKS / "beastmaster_wilds.json").read_text(encoding="utf-8"))["creatures"]:
            seam = Path(c.get("glb", "")).name in ("lynx.glb", "lioness.glb") or c["name"] in ("wilds_panther_golden", "wilds_panther_snow")
            if c.get("texture") and seam:
                self.assertIn("/hind_paws/tex/", c["texture"]["albedo_dir"], c["name"])
                painted.append(c["name"])
        self.assertEqual(len(painted), 11)

    def test_the_aurochs_wears_the_body_whose_legs_stand_on_the_boars_bones(self):
        beasts = json.loads((PACKS / "beastmaster_beasts.json").read_text(encoding="utf-8"))["creatures"]
        aurochs = next(c for c in beasts if c["name"] == "beastmaster_aurochs")
        self.assertTrue(aurochs["glb"].endswith("/aurochs2/aurochs_2.glb"), aurochs["glb"])
        self.assertTrue(aurochs["texture"]["albedo_dir"].endswith("/aurochs2/tex"), aurochs["texture"]["albedo_dir"])
        self.assertEqual((aurochs["model_guid"][-2:], aurochs["template_guid"][-2:], aurochs["texture"]["material_guid"][-2:]), ("01", "02", "03"))

    def test_a_beast_that_runs_slower_than_its_game_creature_still_plays_its_run(self):
        """The game plays the run from 0.99 x ClientLocomotion's runSpeed on: one slowed without it only ever walks."""
        slowed = []
        for path in sorted(PACKS.glob("beastmaster_*.json")):
            for c in json.loads(path.read_text(encoding="utf-8")).get("creatures", ()):
                own = c.get("template_set", {})
                run = own.get("Movement", {}).get("dataStorage[4]", {"mul": 1})["mul"]
                limit = own.get("ClientLocomotion", {}).get("runSpeed", {"mul": 1})["mul"]
                if run < 1:
                    slowed.append(c["name"])
                self.assertLessEqual(limit, run, c["name"])
        self.assertEqual(len(slowed), 5)  # the aurochs and the four snakes


if __name__ == "__main__":
    unittest.main()
