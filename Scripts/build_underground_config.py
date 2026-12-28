"""
build_underground_config.py
===========================

Iz klijentskog jara lokalne Minecraft Java instalacije procita nakupine kamena
i rude (data/minecraft/worldgen/placed_feature + configured_feature) i upise ih
u Content/Data/WorldGen/Underground.json kao "features", zajedno sa slojevima
("layers": Bedrock na dnu, Deepslate u dubini), diskovima pijeska, gline i
sljunka na dnu pod vodom ("disks", DiskFeature) i ametistnim geodama ("geodes",
GeodeFeature, korak local_modifications). Dio "caves" ostaje netaknut.

Obican Python, bez editora:

    python Scripts/build_underground_config.py

Redoslijed nakupina je redoslijed kojim ih Minecraft postavlja u biomu plains
(korak underground_ores u worldgen/biome/plains.json); Emerald dolazi iz
stony_peaks i ogranicen je na nas biom StonyPeaks.

Visine se preracunavaju iz Minecraftovog Y u nas Z: razina mora je kod njih 63,
kod nas 0, pa je Z = Y - 63. Dno Minecraftovog svijeta (Y = -64) je Z = -127.

Skripta pregazi "layers", "features", "disks" i "geodes" - rucne izmjene u tim dijelovima se gube.
Nova ruda koja nije iz Minecrafta dodaje se u EXTRA_FEATURES dolje ili rucno u
JSON (i tada se ova skripta vise ne pokrece).
"""

import json
import os
import re
import sys
import zipfile

PROJECT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CONFIG_PATH = os.path.join(PROJECT_DIR, "Content", "Data", "WorldGen", "Underground.json")
MINECRAFT_VERSIONS_DIR = os.path.join(os.environ.get("APPDATA", ""), ".minecraft", "versions")

SEA_LEVEL_Y = 63
MIN_Y = -64
MAX_Y = 319

WORLDGEN = "data/minecraft/worldgen/"
TAGS = "data/minecraft/tags/block/"

# Nakupine koje ne prenosimo: infested_stone (srebrne ribice)
SKIPPED_FEATURES = {"ore_infested"}

# (biom u jaru, nas biom ili None = svi biomi)
BIOME_SOURCES = [("plains", None), ("stony_peaks", "StonyPeaks")]

# Rucno dodane nakupine (isti oblik kao unosi u "features")
# Kositar (Docs/PLAN_Bow.md) nije Minecraftov: raspored bakrene rude (ore_copper), ali 10 pokusaja umjesto 16
EXTRA_FEATURES = [
    {
        "name": "ore_tin",
        "attempts": 10,
        "height": {"type": "triangle", "min": -79, "max": 49},
        "size": 10,
        "discardOnAirExposure": 0.0,
        "targets": [
            {"replace": ["Stone", "Granite", "Diorite", "Andesite"], "block": "TinOre"},
            {"replace": ["Deepslate", "Tuff"], "block": "DeepslateTinOre"},
        ],
    },
]


def _version_key(name):
    return [int(part) if part.isdigit() else part for part in re.split(r"(\d+)", name)]


def find_client_jar():
    if not os.path.isdir(MINECRAFT_VERSIONS_DIR):
        return None
    for version in sorted(os.listdir(MINECRAFT_VERSIONS_DIR), key=_version_key, reverse=True):
        jar = os.path.join(MINECRAFT_VERSIONS_DIR, version, version + ".jar")
        if os.path.isfile(jar):
            return jar
    return None


# Minecraftova imena koja se u EBlockType zovu drugacije
NAME_OVERRIDES = {"grass_block": "Grass"}


def block_name(minecraft_id):
    """minecraft:deepslate_coal_ore -> DeepslateCoalOre (ime u EBlockType)"""
    name = minecraft_id.split(":")[-1]
    return NAME_OVERRIDES.get(name) or "".join(part.capitalize() for part in name.split("_"))


def anchor_to_z(anchor):
    if "absolute" in anchor:
        y = anchor["absolute"]
    elif "above_bottom" in anchor:
        y = MIN_Y + anchor["above_bottom"]
    else:
        y = MAX_Y - anchor["below_top"]
    return y - SEA_LEVEL_Y


def convert_feature(jar, name, biome):
    placed = json.loads(jar.read(WORLDGEN + "placed_feature/" + name + ".json"))
    configured_name = placed["feature"].split(":")[-1]
    configured = json.loads(jar.read(WORLDGEN + "configured_feature/" + configured_name + ".json"))
    if configured["type"] != "minecraft:ore":
        return None

    feature = {"name": name}
    for modifier in placed["placement"]:
        kind = modifier["type"].split(":")[-1]
        if kind == "count":
            count = modifier["count"]
            if isinstance(count, dict):
                feature["attemptsMin"] = count["min_inclusive"]
                feature["attemptsMax"] = count["max_inclusive"]
            else:
                feature["attempts"] = count
        elif kind == "rarity_filter":
            feature["oneInChunks"] = modifier["chance"]
        elif kind == "height_range":
            height = modifier["height"]
            height_type = height["type"].split(":")[-1]
            if height_type not in ("uniform", "trapezoid") or height.get("plateau", 0) != 0:
                raise ValueError("{0}: nepodrzana raspodjela visine {1}".format(name, height))
            feature["height"] = {
                "type": "uniform" if height_type == "uniform" else "triangle",
                "min": anchor_to_z(height["min_inclusive"]),
                "max": anchor_to_z(height["max_inclusive"]),
            }
        elif kind not in ("in_square", "biome"):
            raise ValueError("{0}: nepodrzan placement {1}".format(name, kind))

    config = configured["config"]
    feature["size"] = config["size"]
    feature["discardOnAirExposure"] = config["discard_chance_on_air_exposure"]
    feature["targets"] = []
    for target in config["targets"]:
        rule = target["target"]
        if "tag" in rule:
            tag = json.loads(jar.read(TAGS + rule["tag"].split(":")[-1] + ".json"))
            replace = [block_name(value) for value in tag["values"]]
        else:
            replace = [block_name(rule["block"])]
        feature["targets"].append({"replace": replace, "block": block_name(target["state"]["Name"])})
    if biome:
        feature["biomes"] = [biome]
    return feature


def convert_disk(jar, name):
    """disk_* iz koraka underground_ores: count, in_square, OCEAN_FLOOR_WG, voda, biom."""
    placed = json.loads(jar.read(WORLDGEN + "placed_feature/" + name + ".json"))
    configured = json.loads(jar.read(WORLDGEN + "configured_feature/" + placed["feature"].split(":")[-1] + ".json"))
    if configured["type"] != "minecraft:disk":
        raise ValueError("{0}: nije disk".format(name))

    disk = {"name": name, "attempts": 1}
    for modifier in placed["placement"]:
        kind = modifier["type"].split(":")[-1]
        if kind == "count":
            disk["attempts"] = modifier["count"]
        elif kind == "heightmap":
            if modifier["heightmap"] != "OCEAN_FLOOR_WG":
                raise ValueError("{0}: nepodrzana karta visina {1}".format(name, modifier["heightmap"]))
        elif kind == "block_predicate_filter":
            predicate = modifier["predicate"]
            if predicate["type"] != "minecraft:matching_fluids" or predicate["fluids"] != "minecraft:water":
                raise ValueError("{0}: nepodrzan filtar {1}".format(name, predicate))
        elif kind not in ("in_square", "biome"):
            raise ValueError("{0}: nepodrzan placement {1}".format(name, kind))

    config = configured["config"]
    radius = config["radius"]
    if isinstance(radius, int):
        disk["radiusMin"] = disk["radiusMax"] = radius
    elif radius["type"] == "minecraft:uniform":
        disk["radiusMin"] = radius["min_inclusive"]
        disk["radiusMax"] = radius["max_inclusive"]
    else:
        raise ValueError("{0}: nepodrzan polumjer {1}".format(name, radius))
    disk["halfHeight"] = config["half_height"]

    provider = config["state_provider"]
    disk["block"] = block_name(provider["fallback"]["state"]["Name"])
    for rule in provider["rules"]:
        condition = rule["if_true"]
        if (condition["type"] != "minecraft:matching_blocks" or condition.get("offset") != [0, -1, 0]
                or condition["blocks"] not in ("minecraft:air", ["minecraft:air"])):
            raise ValueError("{0}: nepodrzano pravilo {1}".format(name, condition))
        disk["belowAir"] = block_name(rule["then"]["state"]["Name"])

    target = config["target"]
    if target["type"] != "minecraft:matching_blocks":
        raise ValueError("{0}: nepodrzan cilj {1}".format(name, target))
    blocks = target["blocks"] if isinstance(target["blocks"], list) else [target["blocks"]]
    disk["replace"] = [block_name(value) for value in blocks]
    return disk


def game_block_names():
    """Imena iz EBlockType: oznaka iz jara navodi i blokove koje igra nema (portal Enda, trezor)."""
    path = os.path.join(PROJECT_DIR, "Source", "MinecraftClone", "Blocks", "BlockType.h")
    text = open(path, encoding="utf-8").read()
    body = text[text.index("enum class EBlockType"):]
    body = body[body.index("{") + 1:body.index("};")]
    body = re.sub(r"//[^\n]*", "", body)
    return {re.split(r"[\s=(]", entry.strip())[0] for entry in body.split(",") if entry.strip()}


def tag_blocks(jar, tag, known):
    values = json.loads(jar.read(TAGS + tag.lstrip("#").split(":")[-1] + ".json"))["values"]
    result = []
    for value in values:
        if value.startswith("#"):
            result += tag_blocks(jar, value, known)
        elif block_name(value) in known:
            result.append(block_name(value))
    return result


def uniform(name, value):
    if isinstance(value, int):
        return value, value
    if value["type"] != "minecraft:uniform":
        raise ValueError("{0}: nepodrzana raspodjela {1}".format(name, value))
    return value["min_inclusive"], value["max_inclusive"]


def simple_state(name, provider):
    if provider["type"] != "minecraft:simple_state_provider":
        raise ValueError("{0}: nepodrzan izvor bloka {1}".format(name, provider))
    return block_name(provider["state"]["Name"])


def convert_geode(jar, name, known):
    """amethyst_geode iz koraka local_modifications: rarity_filter, in_square, height_range, biome."""
    placed = json.loads(jar.read(WORLDGEN + "placed_feature/" + name + ".json"))
    configured = json.loads(jar.read(WORLDGEN + "configured_feature/" + placed["feature"].split(":")[-1] + ".json"))
    if configured["type"] != "minecraft:geode":
        raise ValueError("{0}: nije geoda".format(name))

    geode = {"name": name, "oneInChunks": 1}
    for modifier in placed["placement"]:
        kind = modifier["type"].split(":")[-1]
        if kind == "rarity_filter":
            geode["oneInChunks"] = modifier["chance"]
        elif kind == "height_range":
            height = modifier["height"]
            if height["type"] != "minecraft:uniform":
                raise ValueError("{0}: nepodrzana raspodjela visine {1}".format(name, height))
            geode["minZ"] = anchor_to_z(height["min_inclusive"])
            geode["maxZ"] = anchor_to_z(height["max_inclusive"])
        elif kind not in ("in_square", "biome"):
            raise ValueError("{0}: nepodrzan placement {1}".format(name, kind))

    config = configured["config"]
    blocks = config["blocks"]
    geode["filling"] = simple_state(name, blocks["filling_provider"])
    geode["inner"] = simple_state(name, blocks["inner_layer_provider"])
    geode["alternateInner"] = simple_state(name, blocks["alternate_inner_layer_provider"])
    geode["middle"] = simple_state(name, blocks["middle_layer_provider"])
    geode["outer"] = simple_state(name, blocks["outer_layer_provider"])
    geode["innerPlacements"] = [block_name(state["Name"]) for state in blocks["inner_placements"]]
    geode["cannotReplace"] = tag_blocks(jar, blocks["cannot_replace"], known)
    geode["invalidBlocks"] = tag_blocks(jar, blocks["invalid_blocks"], known)
    layers = config["layers"]
    geode["layers"] = {"filling": layers["filling"], "inner": layers["inner_layer"], "middle": layers["middle_layer"],
                       "outer": layers["outer_layer"]}
    crack = config["crack"]
    geode["crack"] = {"chance": crack["generate_crack_chance"], "baseSize": crack["base_crack_size"],
                      "pointOffset": crack["crack_point_offset"]}
    geode["usePotentialPlacementsChance"] = config["use_potential_placements_chance"]
    geode["useAlternateLayer0Chance"] = config["use_alternate_layer0_chance"]
    geode["placementsRequireLayer0Alternate"] = config["placements_require_layer0_alternate"]
    geode["outerWallDistanceMin"], geode["outerWallDistanceMax"] = uniform(name, config["outer_wall_distance"])
    geode["distributionPointsMin"], geode["distributionPointsMax"] = uniform(name, config["distribution_points"])
    geode["pointOffsetMin"], geode["pointOffsetMax"] = uniform(name, config["point_offset"])
    geode["minGenOffset"] = config["min_gen_offset"]
    geode["maxGenOffset"] = config["max_gen_offset"]
    geode["noiseMultiplier"] = config["noise_multiplier"]
    geode["invalidBlocksThreshold"] = config["invalid_blocks_threshold"]
    return geode


def main():
    jar_path = find_client_jar()
    if jar_path is None:
        print("nema Minecraft jara u " + MINECRAFT_VERSIONS_DIR)
        return 1

    features = []
    disks = []
    geodes = []
    seen = set()
    known = game_block_names()
    with zipfile.ZipFile(jar_path) as jar:
        for biome_file, our_biome in BIOME_SOURCES:
            biome = json.loads(jar.read(WORLDGEN + "biome/" + biome_file + ".json"))
            for step in biome["features"]:
                for entry in step:
                    name = entry.split(":")[-1]
                    if name.endswith("_geode") and name not in seen:
                        seen.add(name)
                        geodes.append(convert_geode(jar, name, known))
                        continue
                    if name.startswith("disk_") and name not in seen:
                        seen.add(name)
                        disks.append(convert_disk(jar, name))
                        continue
                    if not name.startswith("ore_") or name in seen or name in SKIPPED_FEATURES:
                        continue
                    seen.add(name)
                    feature = convert_feature(jar, name, our_biome)
                    if feature:
                        features.append(feature)
    features.extend(EXTRA_FEATURES)

    with open(CONFIG_PATH, "r", encoding="utf-8") as handle:
        config = json.load(handle)

    # Slojevi iz surface_rule u worldgen/noise_settings/overworld.json:
    # bedrock_floor (puno na dnu, nista 5 slojeva iznad) i deepslate
    # (puno na Y <= 0, nista na Y >= 8), s nasumicnim prijelazom izmedu
    config["layers"] = {
        "bedrock": {"block": "Bedrock", "layers": 5},
        "deepslate": {
            "block": "Deepslate",
            "replaces": "Stone",
            "fullAtAndBelow": 0 - SEA_LEVEL_Y,
            "noneAtAndAbove": 8 - SEA_LEVEL_Y,
        },
    }
    config["features"] = features
    config["disks"] = disks
    config["geodes"] = geodes

    with open(CONFIG_PATH, "w", encoding="utf-8", newline="\n") as handle:
        json.dump(config, handle, indent=2)
        handle.write("\n")
    print("{0}: {1} nakupina, {2} diska i {3} geoda iz {4}".format(CONFIG_PATH, len(features), len(disks), len(geodes),
                                                                  jar_path))
    return 0


if __name__ == "__main__":
    sys.exit(main())
