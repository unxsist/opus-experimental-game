"""Normalizes downloaded glTF models for Unreal: one mesh, transforms applied, origin at bottom center.

blender -b --factory-startup --python Tools/Blender/normalize_models.py -- <models_dir> <out_dir>
Each <models_dir>/<name>/*.gltf becomes <out_dir>/<name>.glb. Material slot names are kept
(the importer maps them to materials built from the original textures).
"""
import os
import sys

import bpy
from mathutils import Vector

argv = sys.argv[sys.argv.index("--") + 1:]
src_dir, out_dir = argv[0], argv[1]
os.makedirs(out_dir, exist_ok=True)


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def normalize(gltf_path, out_path):
    reset()
    bpy.ops.import_scene.gltf(filepath=gltf_path)
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    if not meshes:
        return False
    # Bake parent transforms.
    for o in bpy.context.scene.objects:
        o.select_set(o.type == "MESH")
    bpy.context.view_layer.objects.active = meshes[0]
    bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    # Poly Haven files often lay out several variants side by side. Keep the group of parts
    # whose bounds overlap the first part's group; drop the other variants.
    def bounds(o):
        cs = [o.matrix_world @ Vector(c) for c in o.bound_box]
        return (Vector((min(c.x for c in cs), min(c.y for c in cs), min(c.z for c in cs))),
                Vector((max(c.x for c in cs), max(c.y for c in cs), max(c.z for c in cs))))

    def overlap(a, b, tol=0.02):
        return all(a[0][i] - tol <= b[1][i] and b[0][i] - tol <= a[1][i] for i in range(3))

    boxes = {o.name: bounds(o) for o in meshes}
    group = [meshes[0]]
    changed = True
    while changed:
        changed = False
        for o in meshes:
            if o not in group and any(overlap(boxes[o.name], boxes[g.name]) for g in group):
                group.append(o)
                changed = True
    for o in meshes:
        if o not in group:
            bpy.data.objects.remove(o, do_unlink=True)
    meshes = group
    for o in bpy.context.scene.objects:
        o.select_set(o in meshes)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    # Origin at the bottom center of the bounds.
    corners = [obj.matrix_world @ Vector(c) for c in obj.bound_box]
    minz = min(c.z for c in corners)
    cx = (min(c.x for c in corners) + max(c.x for c in corners)) / 2
    cy = (min(c.y for c in corners) + max(c.y for c in corners)) / 2
    offset = Vector((-cx, -cy, -minz))
    obj.data.transform(__import__("mathutils").Matrix.Translation(offset))
    obj.location = (0, 0, 0)
    for o in list(bpy.context.scene.objects):
        if o != obj:
            bpy.data.objects.remove(o, do_unlink=True)
    bpy.ops.export_scene.gltf(filepath=out_path, export_format="GLB", use_selection=False,
                              export_image_format="NONE", export_materials="EXPORT", export_apply=True)
    dims = obj.dimensions
    print(f"NORMALIZED {os.path.basename(out_path)} size {dims.x:.2f} x {dims.y:.2f} x {dims.z:.2f} m, {len(obj.data.polygons)} faces")
    return True


ok = 0
for name in sorted(os.listdir(src_dir)):
    folder = os.path.join(src_dir, name)
    gltfs = [f for f in os.listdir(folder) if f.endswith(".gltf")] if os.path.isdir(folder) else []
    if not gltfs:
        continue
    try:
        ok += normalize(os.path.join(folder, gltfs[0]), os.path.join(out_dir, f"{name}.glb"))
    except Exception as e:  # keep going; report at the end
        print(f"FAILED {name}: {e}")
print(f"NORMALIZE_DONE {ok}")
