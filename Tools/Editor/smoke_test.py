"""Headless editor smoke test: proves we can create and save assets from Python."""
import unreal

tools = unreal.AssetToolsHelpers.get_asset_tools()
path = "/Game/Generated/Smoke"
name = "M_SmokeTest"
if unreal.EditorAssetLibrary.does_asset_exist(f"{path}/{name}"):
    unreal.EditorAssetLibrary.delete_asset(f"{path}/{name}")
mat = tools.create_asset(name, path, unreal.Material, unreal.MaterialFactoryNew())
mel = unreal.MaterialEditingLibrary
color = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -300, 0)
color.set_editor_property("constant", unreal.LinearColor(0.8, 0.1, 0.1, 1.0))
mel.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
mel.recompile_material(mat)
ok = unreal.EditorAssetLibrary.save_asset(f"{path}/{name}")
unreal.log(f"SMOKE_TEST saved={ok} version={unreal.SystemLibrary.get_engine_version()}")
