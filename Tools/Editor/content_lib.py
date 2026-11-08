"""Small helpers for building Unreal content from Python (editor only)."""
import os
import unreal

ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary

PROJECT_DIR = os.path.abspath(unreal.Paths.project_dir())
ART_DIR = os.path.join(PROJECT_DIR, "Art")
GEN = "/Game/Generated"


def log(msg):
    unreal.log(f"=== {msg}")


def struct(cls, **props):
    """Unreal Python structs don't take keyword arguments; set fields one by one."""
    s = cls()
    for k, v in props.items():
        s.set_editor_property(k, v)
    return s


def ensure_deleted(path):
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)


def import_file(filename, dest_path, dest_name=None, replace=True):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", filename)
    task.set_editor_property("destination_path", dest_path)
    if dest_name:
        task.set_editor_property("destination_name", dest_name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", replace)
    task.set_editor_property("save", False)
    ASSET_TOOLS.import_asset_tasks([task])
    return [unreal.load_asset(p) for p in task.get_editor_property("imported_object_paths")]


def import_texture(filename, dest_path, name, kind="color"):
    """kind: color (sRGB), normal, mask (linear), data (linear, uncompressed-ish)."""
    path = f"{dest_path}/{name}"
    tex = unreal.load_asset(path) if EAL.does_asset_exist(path) else None
    if tex is None:
        assets = import_file(filename, dest_path, name)
        tex = next((a for a in assets if isinstance(a, unreal.Texture2D)), None)
    if tex is None:
        raise RuntimeError(f"texture import failed: {filename}")
    if kind == "normal":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
    elif kind == "mask":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb", False)
    elif kind == "data":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        tex.set_editor_property("srgb", False)
    else:
        tex.set_editor_property("srgb", True)
    EAL.save_loaded_asset(tex)
    return tex


class Graph:
    """Builds a material graph with terse calls."""

    def __init__(self, path, name, **props):
        full = f"{path}/{name}"
        ensure_deleted(full)
        self.mat = ASSET_TOOLS.create_asset(name, path, unreal.Material, unreal.MaterialFactoryNew())
        self.path = full
        for k, v in props.items():
            self.mat.set_editor_property(k, v)
        self._y = 0

    def node(self, cls, x=-600, y=None, **props):
        if y is None:
            y = self._y
            self._y += 140
        e = MEL.create_material_expression(self.mat, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def scalar(self, name, value, **kw):
        return self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=value, **kw)

    def vector(self, name, color, **kw):
        return self.node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=unreal.LinearColor(*color), **kw)

    def tex_param(self, name, texture, sampler, uv=None, **kw):
        e = self.node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name=name, texture=texture, sampler_type=sampler, **kw)
        if uv is not None:
            self.link(uv, "", e, "UVs")
        return e

    def custom(self, code, inputs, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, description="Custom", **kw):
        e = self.node(unreal.MaterialExpressionCustom, code=code, output_type=output_type, description=description, **kw)
        e.set_editor_property("inputs", [struct(unreal.CustomInput, input_name=n) for n in inputs])
        return e

    def mpc(self, collection, name, **kw):
        return self.node(unreal.MaterialExpressionCollectionParameter, collection=collection, parameter_name=name, **kw)

    def link(self, a, a_out, b, b_in):
        if not MEL.connect_material_expressions(a, a_out, b, b_in):
            raise RuntimeError(f"link failed: {a.get_name()}.{a_out} -> {b.get_name()}.{b_in} in {self.path}")

    def out(self, a, a_out, prop):
        if not MEL.connect_material_property(a, a_out, prop):
            raise RuntimeError(f"output link failed: {a.get_name()}.{a_out} -> {prop} in {self.path}")

    def finish(self):
        MEL.layout_material_expressions(self.mat)
        MEL.recompile_material(self.mat)
        EAL.save_loaded_asset(self.mat)
        log(f"material {self.path}")
        return self.mat


def make_instance(parent, path, name, scalars=None, vectors=None, textures=None):
    full = f"{path}/{name}"
    ensure_deleted(full)
    mi = ASSET_TOOLS.create_asset(name, path, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    for k, v in (scalars or {}).items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in (vectors or {}).items():
        MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    for k, v in (textures or {}).items():
        MEL.set_material_instance_texture_parameter_value(mi, k, v)
    MEL.update_material_instance(mi)
    EAL.save_loaded_asset(mi)
    return mi
