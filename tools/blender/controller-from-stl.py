# controller-from-stl.py - turn a controller STL into the two .glb files the mod draws when the runtime has no models.
#
#   .\tools\blender-run.ps1 tools\blender\controller-from-stl.py -- --stl <right-controller.stl> --out assets\models\controllers
#
# Writes controller_right.glb and controller_left.glb: scaled to metres, decimated, in the OpenXR GRIP pose frame (origin
# the middle of the handle, -Z the way the fist points, +Y out of the top of the fist, +X right), one dark material, the left
# one mirrored. Empty nodes mark the controls (thumbstick, button_a/b or button_x/y, system or menu, trigger, grip, thumbrest):
# controller_models.cpp points the F10 preview's label lines at them.
#
# The anchors are placed from the SOURCE model's axes (the Printables "Meta Quest 3 right controller" STL: face on +Z, the HEAD
# at -Y and the handle toward +Y, millimetres; the transform below was tuned in a headset around that); another model needs
# its own ANCHORS (STL space, mm) and --tilt/--units. Exported in glTF space as is.
import argparse
import math
import sys

import bpy
import bmesh
from mathutils import Matrix, Vector

p = argparse.ArgumentParser()
p.add_argument("--stl", required=True)
p.add_argument("--out", required=True)
p.add_argument("--tris", type=int, default=3000)
p.add_argument("--units", default="auto", help="mm | in | m | auto (guessed from the longest side)")
p.add_argument("--tilt", type=float, default=10.0, help="degrees the handle axis (bottom to head) points above -Z in the grip frame: on Touch the grip pose runs along the handle (docs/VERIFICATION.md, aimtrim)")
p.add_argument("--color", type=float, default=0.03, help="linear grey of the shell")
p.add_argument("--scale", type=float, default=1.18, help="size on top of the real one (tuned in the headset, 2026-12-21)")
p.add_argument("--yaw", type=float, default=180.0, help="degrees turned about the grip frame's up axis, Y (headset check: it faced the wrong way)")
p.add_argument("--pitch", type=float, default=60.0, help="degrees the head tips forward and down about +X (headset check)")
a = p.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])

# Where each control is in the SOURCE model, mm (x, y); z is taken from the surface (see surface_z).
# face controls sit on the +Z face; trigger / grip are measured on the side.
# Read off a face-on orthographic render of the STL (mm, +Z face; the head is at -Y in this file).
FACE = {"thumbstick": (-12.5, -81), "button_a": (-1.2, -64.5), "button_b": (9.3, -77), "system": (15, -98), "thumbrest": (25, -68)}
TRIGGER_XY = (3.5, -38)


def import_stl():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.stl_import(filepath=a.stl)
    o = bpy.context.selected_objects[0]
    return o


def vcos(o):
    return [v.co.copy() for v in o.data.vertices]


def report(vs):
    lo = Vector((min(v.x for v in vs), min(v.y for v in vs), min(v.z for v in vs)))
    hi = Vector((max(v.x for v in vs), max(v.y for v in vs), max(v.z for v in vs)))
    return lo, hi


def mean(vs):
    s = Vector()
    for v in vs:
        s += v
    return s / max(len(vs), 1)


o = import_stl()
vs = vcos(o)
lo, hi = report(vs)
size = hi - lo
longest = max(size)
print("BVR bbox", tuple(round(x, 3) for x in lo), tuple(round(x, 3) for x in hi), "longest", round(longest, 3))
if a.units == "auto":
    units = "mm" if 50 < longest < 400 else "in" if 2 < longest < 16 else "m"
else:
    units = a.units
k = {"mm": 0.001, "in": 0.0254, "m": 1.0}[units]
print("BVR units guessed:", units, "-> longest side %.3f m" % (longest * k))

# Handle axis (STL space): from the head's centre to the handle's bottom. Anchors, handle middle.
ymin, ymax = lo.y, hi.y
bottom = mean([v for v in vs if v.y < ymin + 0.1 * size.y])
mid_band = [v for v in vs if ymin + 0.25 * size.y < v.y < ymin + 0.40 * size.y]
handle_mid = mean(mid_band)
head = mean([v for v in vs if v.y > ymax - 0.35 * size.y])
axis = (head - bottom).normalized()  # up the handle
print("BVR handle axis (bottom->head)", tuple(round(x, 3) for x in axis))


def surface_z(xy, radius=4.0):
    near = [v for v in vs if (v.x - xy[0]) ** 2 + (v.y - xy[1]) ** 2 < radius ** 2]
    return max(v.z for v in near) if near else hi.z


anchors = {n: Vector((xy[0], xy[1], surface_z(xy))) for n, xy in FACE.items()}
tr = [v for v in vs if (v.x - TRIGGER_XY[0]) ** 2 + (v.y - TRIGGER_XY[1]) ** 2 < 5 ** 2 and v.z < 0]  # the back, not the face
anchors["trigger"] = mean(tr) if tr else Vector((TRIGGER_XY[0], TRIGGER_XY[1], 0))
gband = [v for v in vs if ymax - 0.4 * size.y < v.y < ymax - 0.1 * size.y]  # the handle (toward +Y in this file)
anchors["grip"] = Vector((min(v.x for v in gband), mean(gband).y, mean(gband).z))  # palm side of the handle

# STL space -> grip frame: scale, move the handle's middle to the origin, then turn about X until the handle axis (bottom to head)
# points forward along -Z (a little up), as the grip pose of a Touch controller runs along its handle.
up = axis
lean_now = math.atan2(-up.z, up.y)  # angle of the axis from +Y toward -Z
turn = lean_now - (math.pi / 2 - math.radians(a.tilt))
R = Matrix.Rotation(turn, 4, "X")
print("BVR handle axis in source %.1f deg from +Y toward -Z, turning %.1f deg about X" % (math.degrees(lean_now), math.degrees(turn)))
# Then the headset corrections, in the grip frame: size, turned about Y, head tipped forward (negative about +X).
P = Matrix.Rotation(math.radians(-a.pitch), 4, "X") @ Matrix.Rotation(math.radians(a.yaw), 4, "Y") @ Matrix.Scale(a.scale, 4)
T = P @ R @ Matrix.Scale(k, 4) @ Matrix.Translation(-handle_mid)


def build(left):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.stl_import(filepath=a.stl)
    ob = bpy.context.selected_objects[0]
    ob.name = "body"
    ob.data.transform(T)
    ob.rotation_mode = "XYZ"
    ob.scale = (1, 1, 1)
    bpy.context.view_layer.objects.active = ob
    # decimate
    tris = len(ob.data.polygons)
    mod = ob.modifiers.new("d", "DECIMATE")
    mod.ratio = min(1.0, a.tris / tris)
    bpy.ops.object.modifier_apply(modifier=mod.name)
    # mirror
    if left:
        ob.data.transform(Matrix.Scale(-1, 4, (1, 0, 0)))
        bm = bmesh.new()
        bm.from_mesh(ob.data)
        bmesh.ops.reverse_faces(bm, faces=bm.faces)
        bm.to_mesh(ob.data)
        bm.free()
    ob.data.polygons.foreach_set("use_smooth", [True] * len(ob.data.polygons))
    ob.data.update()
    mat = bpy.data.materials.new("shell")
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (a.color, a.color, a.color * 1.05, 1)
    bsdf.inputs["Roughness"].default_value = 0.6
    ob.data.materials.append(mat)
    names = dict(anchors)
    if left:
        names = {({"button_a": "button_x", "button_b": "button_y", "system": "menu"}).get(n, n): v for n, v in names.items()}
    for n, v in names.items():
        w = T @ v
        if left:
            w.x = -w.x
        e = bpy.data.objects.new(n, None)
        e.empty_display_type = "SPHERE"
        e.empty_display_size = 0.003
        e.location = w
        bpy.context.scene.collection.objects.link(e)
    return len(ob.data.polygons), names


import os

os.makedirs(a.out, exist_ok=True)
for left in (False, True):
    n, names = build(left)
    path = os.path.join(a.out, "controller_%s.glb" % ("left" if left else "right"))
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=False, export_apply=True, export_normals=True,
                              export_texcoords=False, export_cameras=False, export_lights=False)
    print("BVR wrote", path, n, "triangles")
    if not left:
        for nm, v in names.items():
            print("BVR anchor", nm, tuple(round(x, 4) for x in (T @ v)))
