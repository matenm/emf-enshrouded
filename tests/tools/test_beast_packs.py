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
                    # the models in mouths2 are those of hind_paws with a mouth, the bears in armour those with no fur through it
                    self.assertIn(Path(c["glb"]).parent.name, ("mouths",) if name.endswith("armour") else ("hind_paws", "mouths2"), c["name"])
                    used.append(c["name"])
        self.assertEqual(len(used), 66)  # 25 grown ones, 20 young, three legends; six bears in three armours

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

    def test_the_aurochs_wears_the_body_whose_legs_stand_on_the_boars_bones(self):
        beasts = json.loads((PACKS / "beastmaster_beasts.json").read_text(encoding="utf-8"))["creatures"]
        aurochs = next(c for c in beasts if c["name"] == "beastmaster_aurochs")
        self.assertTrue(aurochs["glb"].endswith("/aurochs2/aurochs_2.glb"), aurochs["glb"])
        self.assertTrue(aurochs["texture"]["albedo_dir"].endswith("/aurochs2/tex"), aurochs["texture"]["albedo_dir"])
        self.assertEqual((aurochs["model_guid"][-2:], aurochs["template_guid"][-2:], aurochs["texture"]["material_guid"][-2:]), ("01", "02", "03"))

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

    def test_a_wolf_in_armour_has_the_mouth_too_model_and_texture_together(self):
        wolves = [c for c in json.loads((PACKS / "beastmaster_armour.json").read_text(encoding="utf-8"))["creatures"] if "wolf" in c["name"]]
        self.assertEqual(len(wolves), 12)
        for c in wolves:
            self.assertEqual(Path(c["glb"]).parent.name, "mouths", c["name"])
            for t in c["more_textures"]:
                if "albedo_dir" in t:
                    self.assertIn("/mouths/tex/", t["albedo_dir"], c["name"])
        self.assertEqual(sum("albedo_dir" in t for c in wolves for t in c["more_textures"]), 3)

    def test_a_bear_in_armour_wears_the_body_no_fur_shows_through(self):
        bears = [c for c in json.loads((PACKS / "beastmaster_armour.json").read_text(encoding="utf-8"))["creatures"] if "bear" in c["name"]]
        self.assertEqual(len(bears), 18)
        for c in bears:
            self.assertEqual(Path(c["glb"]).parent.name, "mouths", c["name"])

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
        self.assertEqual(len(slowed), 4)  # the four snakes

    def test_big_beasts_go_as_fast_as_their_feet_nearly(self):
        """Their body moves faster than the game creature's (walk, run): its clips step further on a bigger body."""
        paces = {}
        for name in ("beastmaster_beasts", "beastmaster_wilds"):
            for c in json.loads((PACKS / f"{name}.json").read_text(encoding="utf-8"))["creatures"]:
                m = c.get("template_set", {}).get("Movement", {})
                walk, run = ({m.get(f"dataStorage[{i}]", {"mul": 1})["mul"] for i in ii} for ii in ((2, 3, 6, 8), (4, 5, 9)))
                if "snake" not in c["name"]:
                    self.assertEqual((len(walk), len(run)), (1, 1), c["name"])
                    paces[c["name"]] = (*walk, *run)
        fast = {n: p for n, p in paces.items() if max(p) > 1}
        for name, pace in {"beastmaster_aurochs": (1.1, 1), "wilds_elk": (1.3, 1.15), "wilds_elk_white": (1.45, 1.27),
                           "wilds_elk_dark": (1.45, 1.27), "wilds_elk_grey": (1.45, 1.27), "wilds_legend_sunmane": (1.2, 1.05),
                           "wilds_legend_thornveil": (1.15, 1)}.items():
            self.assertEqual(fast[name], pace, name)
        self.assertEqual(fast["wilds_legend_mossback"], (1.4, 1.15))  # no faster: a player has to get away from it

    def test_every_cat_fox_and_monitor_lizard_has_the_mouth_with_an_inside(self):
        used = []
        for c in json.loads((PACKS / "beastmaster_wilds.json").read_text(encoding="utf-8"))["creatures"]:
            kind = next((k for k in ("fox", "panther", "lynx", "lion", "lizard", "sunmane", "thornveil") if k in c["name"]), None)
            self.assertEqual(Path(c["glb"]).parent.name == "mouths2", kind is not None, c["name"])
            if kind == "lizard":  # one material: the mouth is in the lizard's own picture, in every coat
                self.assertNotIn("more_textures", c)
                self.assertIn("/mouths2/tex/lizard", c["texture"]["albedo_dir"])
                self.assertEqual(Path(c["glb"]).name, "lizard_2.glb")  # shut in the crocodile's walk and run
            elif kind:
                (inside,) = c["more_textures"]
                self.assertEqual(inside["slot"], 1 if kind == "fox" else 0, c["name"])  # a cat's skin wears slot 1
                self.assertEqual("albedo_dir" in inside, c["name"] in ("wilds_fox", "wilds_panther"), c["name"])
            if kind:
                used.append(c["name"])
        self.assertEqual(len(used), 50)


if __name__ == "__main__":
    unittest.main()
