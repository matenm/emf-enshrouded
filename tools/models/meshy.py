"""Meshy API client for the creature pipeline (standard library only). Spends credits: every call says what it costs.

The key comes from the environment variable MESHY_API_KEY (on Windows also read from the user's registry environment,
so a key set with [Environment]::SetEnvironmentVariable works without restarting). It is never printed.

  python meshy.py balance
  python meshy.py preview "<prompt>" [--polycount 12000] [--pose t-pose|a-pose]    (about 20 credits)
      the mesh without textures, to look at before paying for them
  python meshy.py refine <preview task id> ["<texture prompt>"]                    (about 10 credits)
      textures for that mesh (a retexture task); without a texture prompt the preview's own prompt is used
  python meshy.py image <picture> [<picture> ...] [--prompt "<texture prompt>"] [--polycount 12000] [--smart]
      a textured model from 1-4 pictures of one object (png, jpg, webp), e.g. renders of a free rig's rest pose:
      30 credits; --smart (one picture): Meshy's game-ready Smart Topology mesh (meshy-t2.5), 15 credits
  python meshy.py retexture <task id> "<texture prompt>" [--keep-uv]
      new textures on a model Meshy made, the same geometry (10 credits); --keep-uv keeps its UV layout
  python meshy.py status <task id>
  python meshy.py download <task id> <folder>                                      (model .glb, textures, thumbnail)
This is Meshy's API v2 (v1 stops on 2027-03-15): every kind of task is read at /v2/tasks/<id>, so --kind, which the
v1 routes needed, is accepted and ignored. Textures are made by TEXTURE_MODEL.
Every request is appended to meshy_log.txt next to the downloads folder you pass (or the current folder).
"""
import base64
import json
import os
import sys
import time
import urllib.request

API = "https://api.meshy.ai/openapi/v2"
TEXTURE_MODEL = "meshy-7"  # v2 wants it named on every textured task; it has no "latest"


def api_key():
    key = os.environ.get("MESHY_API_KEY")
    if not key and sys.platform == "win32":
        import winreg
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, "Environment") as k:
            key = winreg.QueryValueEx(k, "MESHY_API_KEY")[0]
    if not key:
        raise SystemExit("MESHY_API_KEY is not set")
    return key


def call(method, path, body=None):
    req = urllib.request.Request(API + path, method=method,
                                 data=json.dumps(body).encode() if body is not None else None,
                                 headers={"Authorization": "Bearer " + api_key(), "Content-Type": "application/json"})
    try:
        with urllib.request.urlopen(req, timeout=60) as r:
            return json.loads(r.read().decode() or "{}")
    except urllib.error.HTTPError as e:
        raise SystemExit("Meshy said %d: %s" % (e.code, e.read().decode()[:500]))


MIME = {".png": "image/png", ".jpg": "image/jpeg", ".jpeg": "image/jpeg", ".webp": "image/webp"}


def data_uri(path):
    ext = os.path.splitext(path)[1].lower()
    if ext not in MIME:
        raise SystemExit("%s: a picture is png, jpg or webp" % path)
    if not os.path.isfile(path):
        raise SystemExit("%s: no such picture" % path)
    with open(path, "rb") as f:
        return "data:%s;base64,%s" % (MIME[ext], base64.b64encode(f.read()).decode("ascii"))


def task_id(r):
    """The new task's id from a create answer ("id"; text-to-3d also repeats it as "result")."""
    return r.get("id") or r.get("result")


def read_task(task):
    return call("GET", "/tasks/" + task)


def image_task(args):
    """(path, body, credits) for an image task: one picture to image-to-3d, two to four to multi-image-to-3d."""
    opts = {"--prompt", "--polycount", "--smart"}
    pics, i = [], 0
    while i < len(args):
        if args[i] in ("--prompt", "--polycount"):
            i += 2
        elif args[i] in opts:
            i += 1
        else:
            pics.append(args[i])
            i += 1
    if not 1 <= len(pics) <= 4:
        raise SystemExit("image takes 1 to 4 pictures")
    smart = "--smart" in args
    if smart and len(pics) > 1:
        raise SystemExit("--smart takes one picture (Meshy's multi-picture models have no Smart Topology)")
    uris = [data_uri(p) for p in pics]
    poly = int(args[args.index("--polycount") + 1]) if "--polycount" in args else 12000
    body = {"ai_model": "latest", "should_texture": True, "texture_model": TEXTURE_MODEL, "enable_pbr": True,
            "topology": "triangle", "target_polycount": poly, "target_formats": ["glb"]}
    if smart:
        body["ai_model"] = "meshy-t2.5"
    else:
        body["should_remesh"] = True
    if "--prompt" in args:
        body["texture_prompt"] = args[args.index("--prompt") + 1]
    if len(uris) == 1:
        body["image_url"] = uris[0]
        return "/image-to-3d", body, 15 if smart else 30
    body["image_urls"] = uris
    return "/multi-image-to-3d", body, 30


def log(line, folder="."):
    with open(os.path.join(folder, "meshy_log.txt"), "a", encoding="utf-8") as f:
        f.write(time.strftime("%Y-%m-%d %H:%M:%S ") + line + "\n")


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    cmd, args = sys.argv[1], sys.argv[2:]
    if cmd == "balance":
        print(json.dumps(call("GET", "/balance")))
    elif cmd == "preview":
        prompt = args[0]
        poly = int(args[args.index("--polycount") + 1]) if "--polycount" in args else 12000
        body = {"prompt": prompt, "ai_model": "latest", "should_texture": False, "should_remesh": True,
                "target_polycount": poly, "topology": "triangle", "target_formats": ["glb"]}
        if "--pose" in args:
            body["pose_mode"] = args[args.index("--pose") + 1]
        r = call("POST", "/text-to-3d", body)
        log("preview %s polycount %d prompt=%r" % (task_id(r), poly, prompt))
        print("preview task", task_id(r))
    elif cmd == "refine":
        prompt = args[1] if len(args) > 1 else (read_task(args[0]).get("input") or {}).get("prompt")
        if not prompt:
            raise SystemExit("task %s has no prompt of its own: give a texture prompt" % args[0])
        body = {"input_task_id": args[0], "texture_prompt": prompt, "texture_model": TEXTURE_MODEL,
                "enable_pbr": True, "target_formats": ["glb"]}
        r = call("POST", "/retexture", body)
        log("refine %s of %s prompt=%r" % (task_id(r), args[0], prompt))
        print("refine task", task_id(r))
    elif cmd == "image":
        path, body, credits = image_task(args)
        r = call("POST", path, body)
        log("%s %s pictures %d polycount %d prompt=%r (about %d credits)" % (
            path.rsplit("/", 1)[-1], task_id(r), len(body.get("image_urls", [1])), body["target_polycount"],
            body.get("texture_prompt"), credits))
        print("%s task %s (about %d credits)" % (
            path.rsplit("/", 1)[-1], task_id(r), credits))
    elif cmd == "retexture":
        if len(args) < 2:
            raise SystemExit(__doc__)
        body = {"input_task_id": args[0], "texture_prompt": args[1], "texture_model": TEXTURE_MODEL,
                "enable_pbr": True, "uv_mode": "preserve" if "--keep-uv" in args else "regenerate",
                "target_formats": ["glb"]}
        r = call("POST", "/retexture", body)
        log("retexture %s of %s prompt=%r (about 10 credits)" % (task_id(r), args[0], args[1]))
        print("retexture task %s (about 10 credits)" % task_id(r))
    elif cmd == "status":
        r = read_task(args[0])
        keep = {k: r.get(k) for k in ("id", "type", "status", "progress", "consumed_credits", "task_error")}
        print(json.dumps(keep))
    elif cmd == "download":
        task, folder = args[0], args[1]
        os.makedirs(folder, exist_ok=True)
        r = read_task(task)
        out = r.get("output") or {}
        if r.get("status") != "SUCCEEDED":
            raise SystemExit("task is %s (%s%%)" % (r.get("status"), r.get("progress")))
        files = []
        for fmt, url in (out.get("model_urls") or {}).items():
            if fmt == "glb" and url:
                files.append(("%s.glb" % task, url))
        for i, tex in enumerate(out.get("texture_urls") or []):
            for kind, url in tex.items():
                if url:
                    files.append(("%s_tex%d_%s.png" % (task, i, kind), url))
        if out.get("thumbnail_url"):
            files.append(("%s_thumb.png" % task, out["thumbnail_url"]))
        for name, url in files:
            urllib.request.urlretrieve(url, os.path.join(folder, name))
            print("saved", os.path.join(folder, name))
        with open(os.path.join(folder, task + ".json"), "w", encoding="utf-8") as f:
            json.dump({k: v for k, v in r.items() if k != "output"}, f, indent=2)
        log("downloaded %s (%d files)" % (task, len(files)), folder)
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main()
