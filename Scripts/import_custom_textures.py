"""
import_custom_textures.py
=========================

Uveze slike iz `Resources/Textures/Custom/` (lukovi, strijela, pero, kositar i bronca;
Docs/PLAN_Bow.md):

  1. pokrene make_custom_textures.py, koji napravi privremene slike koje jos ne postoje
     (postojece, i korisnikove, ostaju kakve jesu)
  2. rude uveze u /Game/Blocks/Textures kao T_<Blok>_Top/_Side/_Bottom
  3. predmete uveze u /Game/Items/Textures kao T_Item_<Predmet>; luk jos i tri slike
     napinjanja T_Item_<Luk>_Pulling0..2, a strijela sliku strijele u letu T_Projectile_<Strijela>
  4. pokrene build_block_materials.py (pixel-art postavke, MI_* rude) i
     generate_item_sprites.py (ikone)

Zamjena slike: prepisati PNG u Resources/Textures/Custom/ istim imenom i pokrenuti ovu skriptu.

Pokretanje iz editora:   Tools > MinecraftClone > Import Custom Textures

Pokretanje headless:     UnrealEditor-Cmd.exe MinecraftClone.uproject
                         -run=pythonscript -script="Scripts/import_custom_textures.py"
"""

import os
import sys

import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SOURCE_DIR = os.path.join(PROJECT_DIR, "Resources", "Textures", "Custom")

BLOCK_TEXTURE_DIR = "/Game/Blocks/Textures"
ITEM_TEXTURE_DIR = "/Game/Items/Textures"

# PNG -> blok (ista slika na svim stranama)
BLOCKS = {
    "tin_ore.png": "TinOre",
    "deepslate_tin_ore.png": "DeepslateTinOre",
    "stargateum.png": "Stargateum",
}

# PNG -> ime teksture u ITEM_TEXTURE_DIR
ITEMS = {
    "raw_tin.png": "T_Item_RawTin",
    "tin_ingot.png": "T_Item_TinIngot",
    "bronze_ingot.png": "T_Item_BronzeIngot",
    "feather.png": "T_Item_Feather",
    "arrow.png": "T_Item_Arrow",
    "arrow_projectile.png": "T_Projectile_Arrow",
}
for _file, _item in (("tin", "TinBow"), ("bronze", "BronzeBow"), ("golden", "GoldenBow")):
    ITEMS["%s_bow.png" % _file] = "T_Item_" + _item
    for _stage in range(3):
        ITEMS["%s_bow_pulling_%d.png" % (_file, _stage)] = "T_Item_%s_Pulling%d" % (_item, _stage)

EAL = unreal.EditorAssetLibrary

_failures = []


def _fail(message):
    _failures.append(message)
    unreal.log_error("[CustomTextures] " + message)


def _info(message):
    unreal.log("[CustomTextures] " + message)


def import_task(source, destination_path, destination_name):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", source)
    task.set_editor_property("destination_path", destination_path)
    task.set_editor_property("destination_name", destination_name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    return task


def main():
    # Privremene slike koje jos ne postoje (stdlib, bez Unreala)
    scripts_dir = os.path.join(PROJECT_DIR, "Scripts")
    if scripts_dir not in sys.path:
        sys.path.insert(0, scripts_dir)
    import make_custom_textures
    make_custom_textures.main()

    tasks = []
    expected = []
    for png, block in sorted(BLOCKS.items()):
        source = os.path.join(SOURCE_DIR, png)
        if not os.path.isfile(source):
            _fail("nema slike " + source)
            continue
        for face in ("Top", "Side", "Bottom"):
            name = "T_{0}_{1}".format(block, face)
            tasks.append(import_task(source, BLOCK_TEXTURE_DIR, name))
            expected.append("{0}/{1}".format(BLOCK_TEXTURE_DIR, name))
    for png, name in sorted(ITEMS.items()):
        source = os.path.join(SOURCE_DIR, png)
        if not os.path.isfile(source):
            _fail("nema slike " + source)
            continue
        tasks.append(import_task(source, ITEM_TEXTURE_DIR, name))
        expected.append("{0}/{1}".format(ITEM_TEXTURE_DIR, name))

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    imported = [path for path in expected if EAL.does_asset_exist(path)]
    for path in expected:
        if path not in imported:
            _fail("uvoz nije uspio: {0}".format(path))
    _info("uvezeno {0} od {1} tekstura".format(len(imported), len(expected)))

    # Pixel-art postavke tekstura i MI_* po bloku, pa ikone
    for script in ("build_block_materials.py", "generate_item_sprites.py"):
        with open(os.path.join(scripts_dir, script), "r", encoding="utf-8") as handle:
            exec(compile(handle.read(), script, "exec"), {"__name__": "__main__"})

    if _failures:
        for message in _failures:
            unreal.log_error("[CustomTextures] NEUSPJEH: " + message)
    else:
        _info("=== gotovo bez gresaka ===")


main()
