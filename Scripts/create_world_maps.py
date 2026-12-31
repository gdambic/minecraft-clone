"""
create_world_maps.py
====================

Napravi mapu svakog drugog svijeta (Docs/PLAN_Stargate.md) iz JSON-a u Content/Data/Worlds/ koji ima polje "map":
nova mapa je kopija glavne mape (GameDefaultMap, /Game/ThirdPerson/Lvl_ThirdPerson) s istim actorima, a actoru
AVoxelWorld upise ime JSON-a svijeta u WorldConfigName. Mapa koja vec postoji se ne dira, pa se skripta smije
pokretati vise puta; za ponovnu izradu mapu prvo obrisati u editoru.

Pokretanje headless (editor zatvoren):
    UnrealEditor-Cmd.exe MinecraftClone.uproject -run=pythonscript -script="Scripts/create_world_maps.py"
"""

import json
import os

import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
WORLDS_DIR = os.path.join(PROJECT_DIR, "Content", "Data", "Worlds")
TEMPLATE_MAP = "/Game/ThirdPerson/Lvl_ThirdPerson"


def log(text):
    unreal.log_warning("[TRAVEL] " + text)


def create_map(world_name, map_path):
    if unreal.EditorAssetLibrary.does_asset_exist(map_path):
        log("mapa %s vec postoji - preskacem" % map_path)
        return True

    level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not level_editor.new_level_from_template(map_path, TEMPLATE_MAP):
        unreal.log_error("[TRAVEL] nova mapa %s iz %s nije uspjela" % (map_path, TEMPLATE_MAP))
        return False

    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    voxel_worlds = [a for a in actors if isinstance(a, unreal.VoxelWorld)]
    if len(voxel_worlds) != 1:
        unreal.log_error("[TRAVEL] %s: ocekivan jedan VoxelWorld, nadeno %d" % (map_path, len(voxel_worlds)))
        return False
    voxel_worlds[0].set_editor_property("world_config_name", world_name)

    if not level_editor.save_current_level():
        unreal.log_error("[TRAVEL] spremanje mape %s nije uspjelo" % map_path)
        return False
    log("napravljena mapa %s za svijet %s (VoxelWorld %s)" % (map_path, world_name, voxel_worlds[0].get_name()))
    return True


def main():
    for file_name in sorted(os.listdir(WORLDS_DIR)):
        if not file_name.endswith(".json"):
            continue
        with open(os.path.join(WORLDS_DIR, file_name), encoding="utf-8") as f:
            config = json.load(f)
        if "map" in config:
            create_map(file_name[:-len(".json")], config["map"])


main()
