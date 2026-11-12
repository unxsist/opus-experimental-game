"""Imports the painted story panels (Art/Story/panels/*.png) as /Game/Generated/Story/<name>:
sRGB UI textures, no mip maps, never streamed (they are shown full screen, one at a time).

Rerunnable: a panel that is already there is imported again over itself, so a repainted picture
replaces the old one. Optional argument: a name prefix, to import only matching panels
(e.g. "T_Story_L2").
"""
import os
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import ART_DIR, EAL, GEN, import_file, log  # noqa: E402

STORY = f"{GEN}/Story"
SRC = os.path.join(ART_DIR, "Story", "panels")


def setup(tex):
    """Each property on its own: a name that this engine version does not know must not stop the rest."""
    wanted = [
        ("srgb", lambda: True),
        # BC7: close to lossless on painted pictures at a quarter of the memory of an uncompressed UI texture
        ("compression_settings", lambda: unreal.TextureCompressionSettings.TC_BC7),
        ("lod_group", lambda: unreal.TextureGroup.TEXTUREGROUP_UI),
        ("mip_gen_settings", lambda: unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS),
        ("never_stream", lambda: True),
        ("address_x", lambda: unreal.TextureAddress.TA_CLAMP),
        ("address_y", lambda: unreal.TextureAddress.TA_CLAMP),
    ]
    for name, value in wanted:
        try:
            tex.set_editor_property(name, value())
        except Exception as e:  # noqa: BLE001
            log(f"story: could not set {name} on {tex.get_name()}: {e}")


def import_panel(png, name):
    path = f"{STORY}/{name}"
    assets = import_file(png, STORY, name)
    tex = next((a for a in assets if isinstance(a, unreal.Texture2D)), None)
    if tex is None and EAL.does_asset_exist(path):
        # A reimport over an existing asset does not always report its path.
        loaded = unreal.load_asset(path)
        tex = loaded if isinstance(loaded, unreal.Texture2D) else None
    if tex is None:
        log(f"story: no texture from {png}")
        return None
    setup(tex)
    EAL.save_loaded_asset(tex)
    return tex


prefix = sys.argv[1] if len(sys.argv) > 1 else ""
names = []
if os.path.isdir(SRC):
    names = sorted(f[:-4] for f in os.listdir(SRC) if f.lower().endswith(".png") and f.startswith(prefix))
else:
    log(f"story: no folder {SRC}")
count = 0
failed = []
for name in names:
    try:
        tex = import_panel(os.path.join(SRC, name + ".png"), name)
    except Exception as e:  # noqa: BLE001
        log(f"story: {name} failed: {e}")
        tex = None
    if tex is None:
        failed.append(name)
        continue
    count += 1
    try:
        log(f"story {name}: {tex.blueprint_get_size_x()}x{tex.blueprint_get_size_y()}")
    except Exception:  # noqa: BLE001
        log(f"story {name}")
log(f"imported {count} story panels into {STORY}; failed: {failed}")
if count and not failed:
    log("IMPORT_STORY_OK")
