"""Imports the Blender kit (Art/Export/*.glb) into /Game/Generated/Kit as Nanite meshes and maps
material slots by name to /Game/Generated/Materials/MI_Kit_<slot>.

Optional argument: a name prefix, to import only matching assets (e.g. "robot").
"""
import os
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import ART_DIR, EAL, GEN, import_file, log  # noqa: E402

MAT = f"{GEN}/Materials"
KIT = f"{GEN}/Kit"
TRANSLUCENT = {"Glass_Clear"}


def import_mesh(glb, final_name):
    final_path = f"{KIT}/{final_name}"
    staging = f"{KIT}/_staging/{final_name}"
    if EAL.does_directory_exist(staging):
        EAL.delete_directory(staging)
    assets = import_file(glb, staging)
    mesh = next((a for a in assets if isinstance(a, unreal.StaticMesh)), None)
    if mesh is None:
        log(f"no static mesh in {glb}")
        return None
    if EAL.does_asset_exist(final_path):
        EAL.delete_asset(final_path)
    EAL.rename_asset(mesh.get_path_name(), final_path)
    return unreal.load_asset(final_path)


prefix = sys.argv[1] if len(sys.argv) > 1 else ""
src = os.path.join(ART_DIR, "Export")
count = 0
missing = set()
for f in sorted(os.listdir(src)):
    if not f.endswith(".glb") or not f.startswith(prefix):
        continue
    name = f[:-4]
    sm = import_mesh(os.path.join(src, f), f"SM_{name}")
    if sm is None:
        continue
    slots = [str(m.get_editor_property("material_slot_name")) for m in sm.get_editor_property("static_materials")]
    for i, slot in enumerate(slots):
        path = f"{MAT}/MI_Kit_{slot}"
        if EAL.does_asset_exist(path):
            sm.set_material(i, unreal.load_asset(path))
        else:
            missing.add(slot)
    settings = sm.get_editor_property("nanite_settings")
    settings.set_editor_property("enabled", not (set(slots) & TRANSLUCENT))
    sm.set_editor_property("nanite_settings", settings)
    EAL.save_loaded_asset(sm)
    count += 1
    log(f"kit {name}: {slots}")
if EAL.does_directory_exist(f"{KIT}/_staging"):
    EAL.delete_directory(f"{KIT}/_staging")
log(f"imported {count} kit meshes; slots without a material: {sorted(missing)}")
log("IMPORT_MESHES_OK")
