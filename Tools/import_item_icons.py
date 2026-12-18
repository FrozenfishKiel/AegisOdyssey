"""Run in UnrealEditor-Cmd with -run=pythonscript -script=<absolute path>."""
from pathlib import Path
import unreal

folder = "/Game/Games/UI/InventoryMenu/Art/ItemIcons"
source = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())) / folder.removeprefix("/Game/")
library = unreal.EditorAssetLibrary
for png in sorted(source.glob("T_ItemIcon_*.png")):
    asset_path = f"{folder}/{png.stem}"
    if library.does_asset_exist(asset_path):
        unreal.log(f"Already imported: {asset_path}")
        continue
    task = unreal.AssetImportTask()
    task.filename = str(png)
    task.destination_path = folder
    task.automated = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = library.load_asset(asset_path)
    if not isinstance(texture, unreal.Texture2D):
        raise RuntimeError(f"Texture import failed: {png}")
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property("srgb", True)
    if not library.save_loaded_asset(texture):
        raise RuntimeError(f"Could not save: {asset_path}")
    unreal.log(f"Imported UI icon: {asset_path}")
