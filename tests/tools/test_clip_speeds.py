"""make_mod's "clip_speeds": a creature on a game creature's skeleton whose walk and run play at a pace of their own, from
its own copy of the animation graph; a pack without it is written as before."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools", "models"))
import make_mod  # noqa: E402

MOCK = os.path.join(HERE, "..", "..", "tools", "models", "mock_eml.lua")
GRAPH, COPY = "11111111-1111-4111-8111-111111111110", "22222222-2222-4222-8222-222222222220"
WALK, RUN = "aaaaaaaa-0000-4000-8000-000000000001", "bbbbbbbb-0000-4000-8000-000000000002"
JACKAL = {"name": "jackal", "model_guid": "m-1", "template_guid": "t-1", "source_model_guid": "src-model",
          "source_template": "Enemy_Wildbeast_wolf_earlygame", "template_name": "Jackal"}
STUB_DATA = """return {debugName = "jackal", boundingBox = {}, boundingSphere = {}, positionScale = {},
  positionOffset = {}, wholeModelRadius = 0.5, meshes = {{}}, lods = {{}}, skinningMap = {1}, jointCount = 1,
  indexData = {}, meshletData = {}, vertexData = {}, skinningData = {}, blendShapeData = {}}
"""


def jackal(**keys):
    return dict(JACKAL, clip_speeds={"graph": GRAPH, "graph_guid": COPY, "speeds": {WALK.upper(): 1.7, RUN: 1.5}}, **keys)


class ClipSpeeds(unittest.TestCase):
    def test_the_listing_has_the_graph_and_the_speeds(self):
        self.assertEqual(make_mod.listing_entry(jackal())["animation"],
                         {"graph": GRAPH, "graph_guid": COPY, "speeds": {WALK: 1.7, RUN: 1.5}})
        self.assertNotIn("animation", make_mod.listing_entry(JACKAL))

    def test_what_is_wrong_is_said(self):
        def refused(cfg, **keys):
            with self.assertRaises(SystemExit) as e:
                make_mod.listing_entry(dict(JACKAL, clip_speeds=cfg, **keys))
            return str(e.exception)
        good = jackal()["clip_speeds"]
        self.assertIn("graph_guid", refused({k: v for k, v in good.items() if k != "graph_guid"}))
        self.assertIn("a GUID of its own", refused(dict(good, graph_guid=GRAPH.upper())))
        self.assertIn("speeds", refused(dict(good, speeds={})))
        self.assertIn("walk", refused(dict(good, speeds={"walk": 1.2})))
        for bad in (0, -1, "2", True, 9):
            self.assertIn("speed", refused(dict(good, speeds={WALK: bad})))
        self.assertIn("own_proportions", refused(good, own_proportions={"graph": GRAPH}))

    def scripts(self, *cs):
        d = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, d, True)
        make_mod.write_scripts(d, {"id": "test_pack", "title": "Test", "creatures": list(cs)}, [make_mod.listing_entry(c) for c in cs])
        return d

    def test_a_pack_without_it_gets_mod_lua_as_it_was(self):
        with open(os.path.join(self.scripts(JACKAL), "mod.lua"), encoding="utf-8") as f:
            self.assertEqual(f.read(), make_mod.MOD_LUA % {"title": "Test", "id": "test_pack"})

    def mock(self, *cs, **env):
        d = self.scripts(*cs)
        for name, text in (("data", STUB_DATA), ("blob", 'return "blob"\n')):
            for c in cs:
                with open(os.path.join(d, "%s_%s.lua" % (c["name"], name)), "w", encoding="ascii", newline="\n") as f:
                    f.write(text)
        out = subprocess.run(["lua", MOCK, d], capture_output=True, text=True, timeout=60, env=dict(os.environ, **env))
        self.assertEqual(out.returncode, 0, out.stderr)
        return out.stdout

    @unittest.skipUnless(shutil.which("lua"), "needs lua 5.4 on PATH")
    def test_the_copy_plays_them_at_that_pace_and_the_creature_runs_it(self):
        """A blend space plays at the pace of the clip it names; other clips stay as they were."""
        text = self.mock(jackal())
        self.assertIn("graph %s node 1 %s speed 1.7" % (COPY, WALK), text)
        self.assertIn("graph %s node 2 %s speed 1.5" % (COPY, RUN), text)
        self.assertIn("node 3 99999999-9999-4999-8999-999999999999 speed 1\n", text)
        self.assertIn("graph %s node 4 blend speed 1.7" % COPY, text)
        self.assertIn("template Jackal keen::ecs::AnimationGraphResourceComponent2 animationGraph %s" % COPY, text)
        self.assertIn("graph %s hierarchy game" % COPY, text)

    @unittest.skipUnless(shutil.which("lua"), "needs lua 5.4 on PATH")
    def test_colour_versions_share_one_copy(self):
        dark = dict(jackal(), name="dark", model_guid="m-2", template_guid="t-2", template_name="Dark")
        text = self.mock(jackal(), dark)
        self.assertEqual(text.count("clips at a pace of their own"), 1)
        for name in ("Jackal", "Dark"):
            self.assertIn("template %s keen::ecs::AnimationGraphResourceComponent2 animationGraph %s" % (name, COPY), text)

    def test_one_copy_with_two_paces_is_refused(self):
        dark = dict(JACKAL, name="dark", clip_speeds={"graph": GRAPH, "graph_guid": COPY, "speeds": {RUN: 1.5}})
        with self.assertRaises(SystemExit) as e:
            self.scripts(jackal(), dark)
        self.assertIn("dark", str(e.exception))

    @unittest.skipUnless(shutil.which("lua"), "needs lua 5.4 on PATH")
    def test_a_game_that_changed_leaves_the_creature_out(self):
        for env, why in (({"MOCK_MISSING": GRAPH}, "was not found"), ({"MOCK_CLIP_GONE": "1"}, "plays no clip"),
                         ({"MOCK_SPEED_INPUT": "1"}, "sets the speed")):
            text = self.mock(jackal(), **env)
            self.assertIn(why, text)
            self.assertNotIn("template Jackal ", text)

    @unittest.skipUnless(shutil.which("lua"), "needs lua 5.4 on PATH")
    def test_a_slower_body_runs_from_a_lower_speed(self):
        """The game plays the run from ClientLocomotion.runSpeed on: it follows the Movement speeds."""
        text = self.mock(dict(JACKAL, template_set={"ClientLocomotion": {"runSpeed": {"mul": 0.5}}}))
        self.assertIn("template Jackal keen::ecs::ClientLocomotion runSpeed 2.9", text)


if __name__ == "__main__":
    unittest.main()
