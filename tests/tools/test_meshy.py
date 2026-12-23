"""tools/models/meshy.py: the requests it sends (the API is not called: no credits)."""
import base64
import contextlib
import io
import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools", "models"))
import meshy  # noqa: E402


class Fixture(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.old_cwd = os.getcwd()
        os.chdir(self.tmp.name)
        self.calls = []
        self.real_call = meshy.call
        meshy.call = lambda method, path, body=None: self.calls.append((method, path, body)) or {"result": "task-1"}
        self.pngs = []
        for i in range(5):
            p = os.path.join(self.tmp.name, "view%d.png" % i)
            with open(p, "wb") as f:
                f.write(b"\x89PNG fake %d" % i)
            self.pngs.append(p)

    def tearDown(self):
        meshy.call = self.real_call
        os.chdir(self.old_cwd)
        self.tmp.cleanup()

    def run_main(self, *args):
        old = sys.argv
        sys.argv = ["meshy.py"] + list(args)
        out = io.StringIO()
        try:
            with contextlib.redirect_stdout(out):
                meshy.main()
        finally:
            sys.argv = old
        return out.getvalue()


class ImageTests(Fixture):
    def test_one_image(self):
        out = self.run_main("image", self.pngs[0], "--prompt", "black panther, short glossy fur")
        method, path, body = self.calls[0]
        self.assertEqual((method, path), ("POST", "/image-to-3d"))
        self.assertTrue(body["image_url"].startswith("data:image/png;base64,"))
        self.assertEqual(base64.b64decode(body["image_url"].split(",", 1)[1]), b"\x89PNG fake 0")
        self.assertEqual(body["texture_prompt"], "black panther, short glossy fur")
        self.assertTrue(body["should_texture"] and body["enable_pbr"] and body["should_remesh"])
        self.assertEqual((body["target_polycount"], body["topology"], body["ai_model"]), (12000, "triangle", "latest"))
        self.assertEqual((body["texture_model"], body["target_formats"]), ("meshy-7", ["glb"]))
        self.assertIn("task-1", out)
        self.assertIn("30 credits", out)

    def test_several_images(self):
        self.run_main("image", *self.pngs[:3], "--polycount", "8000")
        method, path, body = self.calls[0]
        self.assertEqual((method, path), ("POST", "/multi-image-to-3d"))
        self.assertEqual(len(body["image_urls"]), 3)
        self.assertEqual(body["target_polycount"], 8000)

    def test_smart_topology_for_one_image(self):
        out = self.run_main("image", self.pngs[0], "--smart")
        body = self.calls[0][2]
        self.assertEqual(body["ai_model"], "meshy-t2.5")
        self.assertNotIn("model_type", body)  # v2 refuses it: the model's name alone says Smart Topology
        self.assertNotIn("should_remesh", body)
        self.assertIn("15 credits", out)

    def test_mistakes_are_refused_before_any_call(self):
        for args in ([], self.pngs, self.pngs[:2] + ["--smart"], [os.path.join(self.tmp.name, "missing.png")]):
            with self.assertRaises(SystemExit, msg=str(args)):
                self.run_main("image", *args)
        self.assertEqual(self.calls, [])

    def test_retexture(self):
        """New textures on a model Meshy made (the same geometry) from a text prompt: 10 credits."""
        out = self.run_main("retexture", "abc", "a black panther, short glossy black fur", "--keep-uv")
        method, path, body = self.calls[0]
        self.assertEqual((method, path), ("POST", "/retexture"))
        self.assertEqual(body, {"input_task_id": "abc", "texture_prompt": "a black panther, short glossy black fur",
                                "texture_model": "meshy-7", "enable_pbr": True, "uv_mode": "preserve",
                                "target_formats": ["glb"]})
        self.assertIn("10 credits", out)
        self.calls.clear()
        meshy.call = lambda method, path, body=None: self.calls.append((method, path, body)) or {"status": "SUCCEEDED"}
        self.run_main("status", "def", "--kind", "retexture")
        self.assertEqual(self.calls[0][1], "/tasks/def")
        self.calls.clear()
        self.run_main("retexture", "abc", "grey fur")
        self.assertEqual(self.calls[0][2]["uv_mode"], "regenerate")

    def test_status_of_image_tasks(self):
        meshy.call = lambda method, path, body=None: self.calls.append((method, path, body)) or {"id": "t", "status": "SUCCEEDED"}
        self.run_main("status", "abc", "--kind", "image")
        self.run_main("status", "abc", "--kind", "multi")
        self.run_main("status", "abc")
        self.assertEqual([c[1] for c in self.calls], ["/tasks/abc"] * 3)  # v2: one route for every kind of task

    def test_preview_is_the_mesh_alone_and_refine_textures_it(self):
        self.run_main("preview", "a grey wolf", "--pose", "a-pose")
        method, path, body = self.calls[0]
        self.assertEqual((method, path), ("POST", "/text-to-3d"))
        self.assertNotIn("mode", body)  # preview/refine modes stop on 2027-03-15
        self.assertEqual((body["should_texture"], body["pose_mode"], body["prompt"]), (False, "a-pose", "a grey wolf"))
        self.calls.clear()
        meshy.call = lambda method, path, body=None: self.calls.append((method, path, body)) or {
            "id": "task-2", "input": {"prompt": "a grey wolf"}}
        out = self.run_main("refine", "task-1")
        self.assertEqual([c[:2] for c in self.calls], [("GET", "/tasks/task-1"), ("POST", "/retexture")])
        self.assertEqual(self.calls[1][2], {"input_task_id": "task-1", "texture_prompt": "a grey wolf",
                                            "texture_model": "meshy-7", "enable_pbr": True, "target_formats": ["glb"]})
        self.assertIn("task-2", out)
        self.calls.clear()
        self.run_main("refine", "task-1", "white winter fur")
        self.assertEqual(len(self.calls), 1)
        self.assertEqual(self.calls[0][2]["texture_prompt"], "white winter fur")

    def test_download_reads_the_files_under_output(self):
        saved = []
        meshy.call = lambda method, path, body=None: {
            "id": "t", "status": "SUCCEEDED", "input": {"prompt": "p"},
            "output": {"model_urls": {"glb": "u-glb", "fbx": "u-fbx"}, "thumbnail_url": "u-thumb",
                       "texture_urls": [{"base_color": "u-col", "normal": None}]}}
        real = meshy.urllib.request.urlretrieve
        meshy.urllib.request.urlretrieve = lambda url, path: saved.append((url, os.path.basename(path)))
        try:
            self.run_main("download", "t", os.path.join(self.tmp.name, "out"))
        finally:
            meshy.urllib.request.urlretrieve = real
        self.assertEqual(saved, [("u-glb", "t.glb"), ("u-col", "t_tex0_base_color.png"), ("u-thumb", "t_thumb.png")])


if __name__ == "__main__":
    unittest.main()
