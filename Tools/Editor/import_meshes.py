"""Imports normalized meshes into /Game/Generated with Nanite, box collision and our materials.

Poly Haven models: Art/Normalized/polyhaven/<name>.glb -> /Game/Generated/PolyHaven/SM_<name>,
  materials built from the original scanned textures (Art/Downloaded/polyhaven/models/<name>/textures).
Kit models (Blender scripts): Art/Export/<name>.glb -> /Game/Generated/Kit/SM_<name>,
  material slots mapped by name to /Game/Generated/Materials/Instances/MI_<slot>.
Optional argument: "kit" or "polyhaven" to import only one set.
"""
import json
import os
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import ART_DIR, EAL, GEN, MEL, import_file, import_texture, log, make_instance  # noqa: E402

# The editor subsystem doesn't exist in commandlets; the older library does the same job.
SMES = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem) or getattr(unreal, "EditorStaticMeshLibrary", None)
BOX = getattr(unreal, "ScriptCollisionShapeType", None) or getattr(unreal, "ScriptingCollisionShapeType")
SURFACE = unreal.load_asset(f"{GEN}/Materials/M_Surface")
MI_DIR = f"{GEN}/Materials/Instances"
FALLBACK = unreal.load_asset(f"{MI_DIR}/MI_Plastic_White")
FOLIAGE_SLOTS = {"Tulip_Petal", "Tulip_Stem", "Leaf_Green", "Foliage_Poplar", "Foliage_Willow"}


def finish_mesh(sm, nanite=True, collision=True):
    if nanite:
        settings = sm.get_editor_property("nanite_settings")
        settings.set_editor_property("enabled", True)
        sm.set_editor_property("nanite_settings", settings)
    if collision and SMES is not None:
        SMES.remove_collisions(sm)
        SMES.add_simple_collisions(sm, BOX.BOX)
    elif collision:
        log(f"no collision tool available for {sm.get_name()}")
    EAL.save_loaded_asset(sm)


def import_mesh(glb, dest_dir, final_name):
    final_path = f"{dest_dir}/{final_name}"
    staging = f"{dest_dir}/_staging/{final_name}"
    if EAL.does_directory_exist(staging):
        EAL.delete_directory(staging)
    assets = import_file(glb, staging)
    mesh = next((a for a in assets if isinstance(a, unreal.StaticMesh)), None)
    if mesh is None:
        log(f"no static mesh in {glb}")
        return None
    if EAL.does_asset_exist(final_path):
        # Replace in place so references stay valid.
        existing = unreal.load_asset(final_path)
        EAL.consolidate_assets(existing, [mesh])
        EAL.delete_asset(mesh.get_path_name())
        mesh = existing
    else:
        EAL.rename_asset(mesh.get_path_name(), final_path)
        mesh = unreal.load_asset(final_path)
    return mesh


def slot_names(sm):
    return [str(m.get_editor_property("material_slot_name")) for m in sm.get_editor_property("static_materials")]


def set_slot(sm, index, material):
    mats = sm.get_editor_property("static_materials")
    m = mats[index]
    m.set_editor_property("material_interface", material)
    mats[index] = m
    sm.set_editor_property("static_materials", mats)


def polyhaven_material(name, slot, tex_dir):
    """Builds MI_PH_<slot> from the model's own diff / nor_gl / arm textures."""
    files = os.listdir(tex_dir) if os.path.isdir(tex_dir) else []
    pick = lambda key: next((os.path.join(tex_dir, f) for f in files if f.startswith(slot) and f"_{key}_" in f), None)  # noqa: E731
    diff, nor, arm = pick("diff"), pick("nor_gl"), pick("arm")
    if not diff:
        # Single-material models name textures after the model, not the material.
        pick2 = lambda key: next((os.path.join(tex_dir, f) for f in files if f"_{key}_" in f), None)  # noqa: E731
        diff, nor, arm = pick2("diff"), pick2("nor_gl"), pick2("arm")
    dest = f"{GEN}/PolyHaven/{name}"
    textures = {}
    if diff:
        textures["BaseColor"] = import_texture(diff, dest, f"T_{slot}_D", "color")
    if nor:
        t = import_texture(nor, dest, f"T_{slot}_N", "normal")
        t.set_editor_property("flip_green_channel", True)  # OpenGL -> DirectX
        EAL.save_loaded_asset(t)
        textures["Normal"] = t
    if arm:
        textures["ARM"] = import_texture(arm, dest, f"T_{slot}_ARM", "mask")
    return make_instance(SURFACE, dest, f"MI_{slot}", scalars={"UVScale": 1.0, "UseARM": 1.0 if arm else 0.0}, textures=textures)


def import_polyhaven():
    src = os.path.join(ART_DIR, "Normalized", "polyhaven")
    count = 0
    for f in sorted(os.listdir(src)) if os.path.isdir(src) else []:
        if not f.endswith(".glb"):
            continue
        name = f[:-4]
        sm = import_mesh(os.path.join(src, f), f"{GEN}/PolyHaven", f"SM_{name}")
        if sm is None:
            continue
        tex_dir = os.path.join(ART_DIR, "Downloaded", "polyhaven", "models", name, "textures")
        for i, slot in enumerate(slot_names(sm)):
            set_slot(sm, i, polyhaven_material(name, slot, tex_dir))
        foliage = any(k in name for k in ("grass", "dandelion", "shrub", "tree"))
        finish_mesh(sm, nanite=True, collision=not foliage or "tree" in name)
        count += 1
        log(f"polyhaven {name}: slots {slot_names(sm)}")
    log(f"imported {count} poly haven meshes")


def import_kit():
    src = os.path.join(ART_DIR, "Export")
    manifest_path = os.path.join(src, "manifest.json")
    manifest = json.load(open(manifest_path)) if os.path.exists(manifest_path) else {}
    count = 0
    for f in sorted(os.listdir(src)) if os.path.isdir(src) else []:
        if not f.endswith(".glb"):
            continue
        name = f[:-4]
        sm = import_mesh(os.path.join(src, f), f"{GEN}/Kit", f"SM_{name}")
        if sm is None:
            continue
        for i, slot in enumerate(slot_names(sm)):
            mi = unreal.load_asset(f"{MI_DIR}/MI_{slot}") if EAL.does_asset_exist(f"{MI_DIR}/MI_{slot}") else None
            if mi is None:
                log(f"kit {name}: unknown slot {slot}, using fallback")
                mi = FALLBACK
            set_slot(sm, i, mi)
        is_fodder = name.startswith("tulip")
        finish_mesh(sm, nanite=True, collision=not is_fodder)
        count += 1
        log(f"kit {name}: slots {slot_names(sm)}")
    log(f"imported {count} kit meshes (manifest entries: {len(manifest)})")


which = sys.argv[1] if len(sys.argv) > 1 else "all"
if which in ("all", "polyhaven"):
    import_polyhaven()
if which in ("all", "kit"):
    import_kit()
log("IMPORT_MESHES_OK")
