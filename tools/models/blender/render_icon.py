"""Blender (headless): an item picture of a weapon model, as the game shows weapons in the bag: on a clear background,
grip at the lower left, tip at the upper right, slightly turned so the flat side and an edge show. Writes the levels
albedo_mip00.png (size x size) down to 1x1 into the output folder, which make_mod's "icons" reads.

    blender -b --factory-startup --python render_icon.py -- <weapon.glb> <out folder> [--texture <albedo.png>]
        [--size 256] [--turn 25] [--tilt 45] [--fill 0.9]

The glb is one of ours in Blender's axes after import: length along +Z, thin along X.
--turn: degrees about the weapon's length, so an edge shows; --tilt: degrees the weapon leans to the right;
--fill: how much of the picture's width and height the weapon may take."""
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Euler, Vector

argv = sys.argv[sys.argv.index("--") + 1:]
glb, out_dir = argv[0], argv[1]


def opt(name, default):
    return argv[argv.index(name) + 1] if name in argv else default


size, turn, tilt = int(opt("--size", 256)), float(opt("--turn", 25)), float(opt("--tilt", 45))
fill, texture = float(opt("--fill", 0.9)), opt("--texture", None)
os.makedirs(out_dir, exist_ok=True)

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=glb)
meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
if not meshes:
    raise SystemExit("render_icon: no mesh in %s" % glb)
pivot = bpy.data.objects.new("pivot", None)
bpy.context.scene.collection.objects.link(pivot)
for o in meshes:
    world = o.matrix_world.copy()
    o.parent = pivot
    o.matrix_world = world
    if texture:
        for slot in o.material_slots:
            mat = slot.material
            mat.use_nodes = True
            bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
            tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
            tex.image = bpy.data.images.load(texture)
            tex.interpolation = "Closest"
            mat.node_tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
# turn about the length (Z), then lean towards +Y (screen right for a camera on +X looking back at the origin)
pivot.rotation_euler = (Euler((math.radians(-tilt), 0, 0)).to_matrix()
                        @ Euler((0, 0, math.radians(turn))).to_matrix()).to_euler()
bpy.context.view_layer.update()

corners = [o.matrix_world @ Vector(c) for o in meshes for c in o.bound_box]
lo = Vector(min(c[i] for c in corners) for i in range(3))
hi = Vector(max(c[i] for c in corners) for i in range(3))
centre = (lo + hi) / 2
cam_data = bpy.data.cameras.new("cam")
cam_data.type = "ORTHO"
cam_data.ortho_scale = max(hi.y - lo.y, hi.z - lo.z) / fill
cam = bpy.data.objects.new("cam", cam_data)
bpy.context.scene.collection.objects.link(cam)
cam.location = (hi.x + 5.0, centre.y, centre.z)
cam.rotation_euler = (math.radians(90), 0, math.radians(90))
scene = bpy.context.scene
scene.camera = cam
for name, rot, strength in (("key", (math.radians(50), 0, math.radians(120)), 3.5),
                            ("fill", (math.radians(70), 0, math.radians(30)), 1.2)):
    light = bpy.data.lights.new(name, "SUN")
    light.energy = strength
    ob = bpy.data.objects.new(name, light)
    ob.rotation_euler = rot
    scene.collection.objects.link(ob)
world = bpy.data.worlds.new("w")
world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value = (0.35, 0.35, 0.38, 1)
scene.world = world
engines = [i.identifier for i in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items]
scene.render.engine = next(e for e in ("BLENDER_EEVEE_NEXT", "BLENDER_EEVEE", "BLENDER_WORKBENCH") if e in engines)
scene.render.film_transparent = True
scene.render.resolution_x = scene.render.resolution_y = size * 4  # rendered large, averaged down
scene.render.resolution_percentage = 100
scene.render.image_settings.file_format = "PNG"
scene.render.image_settings.color_mode = "RGBA"
scene.view_settings.view_transform = "Standard"
big = os.path.join(out_dir, "_render.png")
scene.render.filepath = big
bpy.ops.render.render(write_still=True)

img = bpy.data.images.load(big)
px = np.array(img.pixels[:], dtype=np.float32).reshape(size * 4, size * 4, 4)
px[..., :3] *= px[..., 3:4]  # average with the colour weighted by its cover, so clear pixels add no dark rim


def halve(a, by):
    n = a.shape[0] // by
    return a.reshape(n, by, n, by, 4).mean(axis=(1, 3))


level, n, index = halve(px, 4), size, 0
while True:
    out = level.copy()
    cover = np.maximum(out[..., 3:4], 1e-6)
    out[..., :3] = np.clip(out[..., :3] / cover, 0, 1)
    image = bpy.data.images.new("mip", n, n, alpha=True)
    image.alpha_mode = "STRAIGHT"
    image.pixels = out.ravel().tolist()
    image.filepath_raw = os.path.join(out_dir, "albedo_mip%02d.png" % index)
    image.file_format = "PNG"
    image.save()
    if n == 1:
        break
    level, n, index = halve(level, 2), n // 2, index + 1
os.remove(big)
print("render_icon: wrote %d levels into %s" % (index + 1, out_dir))
