"""Blender (headless): a young animal from a grown one that stands on a game skeleton (fit_to_game_skeleton.py's glb).

  blender --background --factory-startup --python tools/models/blender/young.py -- <grown.glb> <out.glb> [key=value ...]

Every joint stays where it is, so the game's animations fit as before and the texture coordinates are the grown one's
(it wears the same texture, and every coat of it). The flesh moves around the joints, each vertex by its weights: a big
head with a short muzzle, a thick short neck, a round body, thick legs with big paws, a short tail. The size is the
creature's own ScaleComponent. The keys and their defaults: SHAPE below. Bones are told apart by the game wolf's slots:
the head is _Head and what hangs on it, the legs what hangs under the hip and shoulder joints, the tail what hangs on
the pelvis behind it, the body the rest."""
import sys

import bpy
from mathutils import Vector

SHAPE = {"head": 1.6, "muzzle": 0.52, "neck": 1.3, "body": 1.26, "belly": 0.09, "leg": 1.5, "paw": 1.6, "tail": 0.6,
         "tail_thick": 0.95}


def limbs(arm):
    """{bone name: part}, and each leg bone's line (its head, its child's head) in the world."""
    part, line = {}, {}
    bones = arm.data.bones
    head = next(b for b in bones if b.name.endswith("_Head"))
    pelvis = next(b for b in bones if b.name.endswith("_Pelvis"))
    where = {b.name: arm.matrix_world @ b.head_local for b in bones}

    def mark(b, name):
        part[b.name] = name
        for c in b.children:
            mark(c, name)

    for b in bones:
        part[b.name] = "body"
    mark(head, "head")
    neck = head.parent
    while neck and not neck.name.endswith("_Chest"):
        part[neck.name] = "neck"
        neck = neck.parent
    for b in bones:
        low = min([where[c.name].z for c in b.children_recursive] or [where[b.name].z])
        if b.parent and part[b.name] == "body" and low < where[pelvis.name].z * 0.12 and abs(where[b.name].x) > 0.02:
            mark(b, "leg")
    for b in pelvis.children:
        chain = b.children_recursive
        if part[b.name] == "body" and chain and all(abs(where[c.name].x) < 0.02 for c in chain) and \
                where[b.name].y > where[pelvis.name].y + 0.02 and all(where[c.name].y > where[pelvis.name].y for c in chain):
            mark(b, "tail")
    for b in bones:
        if part[b.name] == "leg":
            line[b.name] = (where[b.name], where[b.children[0].name] if b.children else where[b.name])
    # a paw grows as one piece: every bone of a leg whose own joint is near the ground takes the highest such joint
    paw = {}
    low = where[pelvis.name].z * 0.25
    for b in bones:
        if part[b.name] == "leg" and where[b.name].z < low:
            top = b
            while top.parent and part[top.parent.name] == "leg" and where[top.parent.name].z < low:
                top = top.parent
            paw[b.name] = where[top.name]
    return part, line, where, head, pelvis, paw


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    src, out = args[:2]
    k = dict(SHAPE)
    for a in args[2:]:
        name, value = a.split("=")
        if name not in k:
            raise SystemExit("no such key: %s (%s)" % (name, ", ".join(sorted(k))))
        k[name] = float(value)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=src)
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    for o in [o for o in bpy.data.objects if o.type == "MESH" and not o.vertex_groups]:
        bpy.data.objects.remove(o)  # the importer's bone shape
    part, line, where, head, pelvis, paw = limbs(arm)
    ground = min((o.matrix_world @ v.co).z for o in bpy.data.objects if o.type == "MESH" for v in o.data.vertices)
    tall = where[pelvis.name].z - ground
    tail = next((where[b.name] for b in pelvis.children if part[b.name] == "tail"), None)
    spine = [where[b.name] for b in arm.data.bones if part[b.name] == "body" and abs(where[b.name].x) < 0.02
             and where[b.name].z > tall * 0.5]
    skull = where[head.name]

    def spine_z(y):
        a = min(spine, key=lambda p: abs(p.y - y))
        return a.z

    def moved(p, bone):
        """Where bone's part wants a vertex at p."""
        what = part[bone]
        if what == "head":
            d = p - skull
            if d.y < -0.06:  # the muzzle, shorter the further out
                d.y = -0.06 + (d.y + 0.06) * k["muzzle"]
            return skull + d * k["head"]
        if what == "neck":
            c = where[bone]
            return Vector((p.x * k["neck"], p.y, c.z + (p.z - c.z) * k["neck"]))
        if what == "tail" and tail:
            d = p - tail
            return tail + Vector((d.x * k["tail_thick"], d.y * k["tail"], d.z * k["tail"]))
        if what == "leg" and bone in paw:
            c = paw[bone]
            return Vector((c.x + (p.x - c.x) * k["paw"], c.y + (p.y - c.y) * k["paw"],
                           ground + (p.z - ground) * (1 + (k["paw"] - 1) * 0.4)))
        if what == "leg":
            a, b = line[bone]
            along = b - a
            t = max(0.0, min(1.0, (p - a).dot(along) / along.length_squared)) if along.length > 1e-4 else 0.0
            c = a + along * t
            low = max(0.0, min(1.0, 1 - (p.z - ground) / (0.22 * tall)))
            by = k["leg"] + (k["paw"] - k["leg"]) * low
            if p.z > tall * 0.72:  # the thigh and the shoulder go over into the body
                by = 1 + (by - 1) * max(0.0, 1 - (p.z - tall * 0.72) / (0.3 * tall))
            q = c + (p - c) * by
            q.z = p.z + (q.z - p.z) * (1 - low)  # the soles stay on the ground
            return q
        c = spine_z(p.y)
        q = Vector((p.x * k["body"], p.y, c + (p.z - c) * (1 + (k["body"] - 1) * 0.5)))
        if p.z < c:
            q.z -= k["belly"] * min(1.0, (c - p.z) / (0.3 * tall))
        return q

    for o in [o for o in bpy.data.objects if o.type == "MESH"]:
        me, mw, back = o.data, o.matrix_world, o.matrix_world.inverted()
        names = {g.index: g.name for g in o.vertex_groups}
        new = []
        for v in me.vertices:
            p = mw @ v.co
            total = sum(g.weight for g in v.groups if names[g.group] in part) or 1.0
            q = Vector((0, 0, 0))
            for g in v.groups:
                if names[g.group] in part:
                    q += moved(p, names[g.group]) * (g.weight / total)
            new.append(back @ q)
        # the seams between parts: a few rounds of smoothing of the moves (not of the shape); vertices at one place
        # (texture seams) move as one
        move = [n - v.co for n, v in zip(new, me.vertices)]
        place = {}
        for v in me.vertices:
            place.setdefault(tuple(round(c, 5) for c in v.co), len(place))
        ids = [place[tuple(round(c, 5) for c in v.co)] for v in me.vertices]
        acc = [[Vector((0, 0, 0)), 0] for _ in place]
        for i, m in zip(ids, move):
            acc[i][0] += m
            acc[i][1] += 1
        at = [a / n for a, n in acc]
        near = [set() for _ in place]
        for e in me.edges:
            a, b = ids[e.vertices[0]], ids[e.vertices[1]]
            if a != b:
                near[a].add(b)
                near[b].add(a)
        for _ in range(12):
            at = [(m + sum((at[j] for j in n), Vector((0, 0, 0))) / len(n)) / 2 if n else m for m, n in zip(at, near)]
        me.shade_smooth()
        for v, i in zip(me.vertices, ids):
            v.co = v.co + at[i]
        me.update()
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", use_selection=True, export_animations=False,
                              export_normals=True, export_texcoords=True, export_skins=True)
    counts = {}
    for p in part.values():
        counts[p] = counts.get(p, 0) + 1
    print("YOUNG", counts, out)


main()
