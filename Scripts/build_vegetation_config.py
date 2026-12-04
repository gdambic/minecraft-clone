"""
build_vegetation_config.py
==========================

Iz klijentskog jara lokalne Minecraft Java instalacije procita biljke koje
Minecraft stavlja na povrsinu (korak vegetal_decoration u
data/minecraft/worldgen/biome/*.json, placed_feature + configured_feature) i
upise ih u Content/Data/WorldGen/Vegetation.json.

Obican Python, bez editora:

    python Scripts/build_vegetation_config.py

Redoslijed znacajki je Minecraftov: svaki biom zadaje redoslijed svojih
znacajki, a zajednicki redoslijed je topoloski poredak svih (FeatureSorter).
Sva stabla (trees_*) su jedan cvor, jer igra ima jedan prolaz stabala; znacajka
ispred njega dobiva "beforeTrees": true.

Prenose se samo nakupine (random_patch i flower) s jednim blokom
(simple_block); znacajke koje cekaju blokove ili sustave igre su u SKIPPED s
razlogom. Skripta pregazi cijelu datoteku.
"""

import json
import os
import sys
import zipfile

sys.dont_write_bytecode = True
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from build_underground_config import WORLDGEN, block_name, find_client_jar  # noqa: E402

PROJECT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CONFIG_PATH = os.path.join(PROJECT_DIR, "Content", "Data", "WorldGen", "Vegetation.json")

# (biom u jaru, nas biom)
BIOME_SOURCES = [("plains", "Plains"), ("desert", "Desert"), ("beach", "Beach"), ("ocean", "Ocean"),
                 ("stony_peaks", "StonyPeaks")]

TREES = "trees"

# Znacajke koje se ne prenose, s razlogom (Docs/PLAN_AllBlocks.md, odluke 2, 4 i 5)
SKIPPED = {
    "glow_lichen": "multiface_growth u spiljama, nije nakupina na povrsini",
    "brown_mushroom_normal": "gljive cekaju (odluka 2)",
    "red_mushroom_normal": "gljive cekaju (odluka 2)",
    "patch_sugar_cane": "secerna trska ceka vodu kao blok",
    "patch_sugar_cane_desert": "secerna trska ceka vodu kao blok",
    "patch_cactus_desert": "kaktus ceka stetu od bloka",
    "patch_firefly_bush_near_water": "uvjet trazi blok vode u susjedstvu",
    "seagrass_normal": "morska trava ceka vodu kao blok",
    "kelp_cold": "alge cekaju vodu kao blok",
}


def read_json(jar, path):
    return json.loads(jar.read(WORLDGEN + path + ".json"))


def convert_state(state):
    result = {"block": block_name(state["Name"])}
    if state.get("Properties"):
        result["properties"] = state["Properties"]
    return result


def convert_provider(name, provider):
    kind = provider["type"].split(":")[-1]
    if kind == "simple_state_provider":
        return {"type": "simple", "state": convert_state(provider["state"])}
    if kind == "weighted_state_provider":
        return {"type": "weighted", "entries": [dict(convert_state(entry["data"]), weight=entry["weight"])
                                                for entry in provider["entries"]]}
    if kind == "noise_threshold_provider":
        noise = provider["noise"]
        return {
            "type": "noise",
            "seed": provider["seed"],
            "scale": provider["scale"],
            "firstOctave": noise["firstOctave"],
            "amplitudes": noise["amplitudes"],
            "threshold": provider["threshold"],
            "highChance": provider["high_chance"],
            "default": convert_state(provider["default_state"]),
            "low": [convert_state(state) for state in provider["low_states"]],
            "high": [convert_state(state) for state in provider["high_states"]],
        }
    raise ValueError("{0}: nepodrzan izvor bloka {1}".format(name, kind))


def convert_predicate(name, predicate, feature):
    """matching_blocks zrak na mjestu biljke (uvijek) i blok ispod ("below")."""
    kind = predicate["type"].split(":")[-1]
    if kind == "all_of":
        for child in predicate["predicates"]:
            convert_predicate(name, child, feature)
        return
    if kind != "matching_blocks":
        raise ValueError("{0}: nepodrzan uvjet {1}".format(name, predicate))
    blocks = predicate["blocks"] if isinstance(predicate["blocks"], list) else [predicate["blocks"]]
    offset = predicate.get("offset", [0, 0, 0])
    if offset == [0, 0, 0] and blocks == ["minecraft:air"]:
        return
    if offset == [0, -1, 0]:
        feature["below"] = [block_name(value) for value in blocks]
        return
    raise ValueError("{0}: nepodrzan uvjet {1}".format(name, predicate))


def convert_feature(jar, name):
    placed = read_json(jar, "placed_feature/" + name)
    configured = read_json(jar, "configured_feature/" + placed["feature"].split(":")[-1])
    if configured["type"] not in ("minecraft:random_patch", "minecraft:flower"):
        raise ValueError("{0}: nepodrzana znacajka {1}".format(name, configured["type"]))

    feature = {"name": name}
    for modifier in placed["placement"]:
        kind = modifier["type"].split(":")[-1]
        if kind == "count":
            if not isinstance(modifier["count"], int):
                raise ValueError("{0}: nepodrzan count {1}".format(name, modifier["count"]))
            feature["count"] = modifier["count"]
        elif kind == "noise_threshold_count":
            feature["noiseCount"] = {"level": modifier["noise_level"], "below": modifier["below_noise"],
                                     "above": modifier["above_noise"]}
        elif kind == "rarity_filter":
            feature["oneInChunks"] = modifier["chance"]
        elif kind == "heightmap":
            if modifier["heightmap"] not in ("MOTION_BLOCKING", "WORLD_SURFACE_WG"):
                raise ValueError("{0}: nepodrzana karta visina {1}".format(name, modifier["heightmap"]))
            feature["heightmap"] = modifier["heightmap"]
        elif kind not in ("in_square", "biome"):
            raise ValueError("{0}: nepodrzan placement {1}".format(name, kind))

    config = configured["config"]
    feature["tries"] = config["tries"]
    feature["xzSpread"] = config["xz_spread"]
    feature["ySpread"] = config["y_spread"]
    inner = config["feature"]
    if inner["feature"]["type"] != "minecraft:simple_block":
        raise ValueError("{0}: nepodrzana unutarnja znacajka {1}".format(name, inner["feature"]["type"]))
    if inner["feature"]["config"].get("schedule_tick"):
        raise ValueError("{0}: schedule_tick nije podrzan".format(name))
    feature["provider"] = convert_provider(name, inner["feature"]["config"]["to_place"])
    for modifier in inner["placement"]:
        if modifier["type"] != "minecraft:block_predicate_filter":
            raise ValueError("{0}: nepodrzan unutarnji placement {1}".format(name, modifier["type"]))
        convert_predicate(name, modifier["predicate"], feature)
    return feature


def sorted_features(orders):
    """Topoloski poredak (Kahn); medu slobodnima prva je znacajka koja se prva pojavila."""
    first_seen = []
    before = {}
    for order in orders:
        for index, name in enumerate(order):
            if name not in first_seen:
                first_seen.append(name)
                before.setdefault(name, set())
            if index > 0:
                before[name].add(order[index - 1])
    result = []
    while len(result) < len(first_seen):
        ready = [name for name in first_seen if name not in result and before[name] <= set(result)]
        if not ready:
            raise ValueError("biomi zadaju proturjecan redoslijed znacajki")
        result.append(ready[0])
    return result


def main():
    jar_path = find_client_jar()
    if jar_path is None:
        print("nema Minecraft jara")
        return 1

    orders = []
    biomes_of = {}
    with zipfile.ZipFile(jar_path) as jar:
        for biome_file, our_biome in BIOME_SOURCES:
            biome = read_json(jar, "biome/" + biome_file)
            # GenerationStep.Decoration: vegetal_decoration je deseti korak
            order = []
            for entry in biome["features"][9]:
                name = entry.split(":")[-1]
                name = TREES if name.startswith("trees_") else name
                if name not in order:
                    order.append(name)
                biomes_of.setdefault(name, []).append(our_biome)
            orders.append(order)

        features = []
        seen_trees = False
        for name in sorted_features(orders):
            if name == TREES:
                seen_trees = True
                continue
            if name in SKIPPED:
                print("preskoceno {0}: {1}".format(name, SKIPPED[name]))
                continue
            feature = convert_feature(jar, name)
            if not seen_trees:
                feature["beforeTrees"] = True
            feature["biomes"] = biomes_of[name]
            features.append(feature)

    with open(CONFIG_PATH, "w", encoding="utf-8", newline="\n") as handle:
        json.dump({"features": features}, handle, indent=2)
        handle.write("\n")
    print("{0}: {1} znacajki iz {2}".format(CONFIG_PATH, len(features), jar_path))
    return 0


if __name__ == "__main__":
    sys.exit(main())
