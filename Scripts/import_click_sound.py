"""
import_click_sound.py
=====================

Uveze Minecraftov zvuk klika (`random/click.ogg`) u
`/Game/Audio/Blocks/Click/Random_Click`. Njime se oglasavaju poluga
(`block.lever.click`) i kameni gumb (`block.stone_button.click_on/off`);
visinu i glasnocu zadaje kod (VoxelWorldUse.cpp).

Datoteka nije u jaru nego u Minecraftovom spremistu asseta pod hashom, koji se
cita iz `.minecraft/assets/indexes/<verzija>.json`.

Pokretanje headless:     UnrealEditor-Cmd.exe MinecraftClone.uproject
                         -run=pythonscript -script="Scripts/import_click_sound.py"
"""

import glob
import json
import os
import re
import shutil

import unreal

ASSETS_DIR = os.path.join(os.environ.get("APPDATA", ""), ".minecraft", "assets")
SOUND_NAME = "minecraft/sounds/random/click.ogg"
PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SOURCE_FILE = os.path.join(PROJECT_DIR, "Saved", "MinecraftSounds", "random", "click.ogg")


def _version_key(path):
    return [int(part) if part.isdigit() else part for part in re.split(r"(\d+)", os.path.basename(path))]


def extract():
    indexes = sorted(glob.glob(os.path.join(ASSETS_DIR, "indexes", "*.json")), key=_version_key)
    if not indexes:
        return False
    with open(indexes[-1], encoding="utf-8") as f:
        entry = json.load(f)["objects"].get(SOUND_NAME)
    if not entry:
        return False
    stored = os.path.join(ASSETS_DIR, "objects", entry["hash"][:2], entry["hash"])
    os.makedirs(os.path.dirname(SOURCE_FILE), exist_ok=True)
    shutil.copyfile(stored, SOURCE_FILE)
    return True


if not extract():
    unreal.log_warning("[ClickSound] {0} nije naden u {1}".format(SOUND_NAME, ASSETS_DIR))
else:
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", SOURCE_FILE)
    task.set_editor_property("destination_path", "/Game/Audio/Blocks/Click")
    task.set_editor_property("destination_name", "Random_Click")
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    if task.get_editor_property("imported_object_paths"):
        unreal.log("[ClickSound] uvezen /Game/Audio/Blocks/Click/Random_Click")
    else:
        unreal.log_warning("[ClickSound] import nije uspio: {0}".format(SOURCE_FILE))
