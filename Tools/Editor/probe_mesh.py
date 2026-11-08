import sys
import unreal
MEL = unreal.MaterialEditingLibrary
for name in sys.argv[1:] or ["plastic_monobloc_chair_01", "garden_gnome"]:
    sm = unreal.load_asset(f"/Game/Generated/PolyHaven/SM_{name}")
    if sm is None:
        unreal.log(f"PROBE {name}: missing")
        continue
    for m in sm.get_editor_property("static_materials"):
        mi = m.get_editor_property("material_interface")
        unreal.log(f"PROBE {name} slot={m.get_editor_property('material_slot_name')} mat={mi.get_path_name() if mi else None}")
        if isinstance(mi, unreal.MaterialInstanceConstant):
            for p in ("BaseColor", "Normal", "ARM"):
                t = MEL.get_material_instance_texture_parameter_value(mi, p)
                unreal.log(f"PROBE   {p} = {t.get_path_name() if t else None}")
            unreal.log(f"PROBE   UseARM={MEL.get_material_instance_scalar_parameter_value(mi, 'UseARM')} parent={mi.get_editor_property('parent').get_path_name()}")
