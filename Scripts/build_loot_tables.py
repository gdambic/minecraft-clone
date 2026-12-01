"""Tablice plijena blokova iz Minecraft jara (Docs/PLAN_AllBlocks.md, korak 2).

Za svaki blok iz Content/Data/Blocks.json prepise njegovu tablicu plijena iz jara
nepromijenjenu u Content/Data/LootTables/<id bloka>.json. Koja je tablica bloka
pise u registry.json (BlockBehaviour.getLootTable iz scripts/minecraft_data.py):
zidna baklja nema svoju nego dobiva tablicu baklje (dropsLike), pa wall_torch.json
sadrzi tablicu torch. Igra ih cita u UBlockRegistry i racuna kao Minecraftov
LootTable (LootTable.cpp). Blok bez tablice (Bedrock) ne ispusta nista, a blok
kojeg u Minecraftu nema (Limestone) ispusta svoj "dropItemType".

Pokretanje: python Scripts/build_loot_tables.py
"""

import json
import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import minecraft_block_audit
import minecraft_data

OUT_DIR = os.path.join(minecraft_data.PROJECT_DIR, "Content", "Data", "LootTables")

# Tablice branja (harvest/<ime>) blokova koje igra ima
HARVEST_TABLES = ("cave_vine",)

# Tablice plijena stvorenja koja igra ima (entities/<ime>, dio 7b); s njima i tablice na koje upucuju
# unosi "loot_table" (vuna ovce po boji, entities/sheep/<boja>)
ENTITY_TABLES = ("pig", "sheep")


def nested_tables(node):
    """Id-evi tablica iz unosa vrste loot_table, bilo gdje u tablici."""
    found = []
    if isinstance(node, dict):
        if node.get("type") == "minecraft:loot_table" and isinstance(node.get("value"), str):
            found.append(node["value"].split(":")[-1])
        for value in node.values():
            found += nested_tables(value)
    elif isinstance(node, list):
        for value in node:
            found += nested_tables(value)
    return found


def main():
    jar = minecraft_data.open_jar()
    have = minecraft_block_audit.our_blocks()
    with open(minecraft_data.REGISTRY_PATH, encoding="utf-8") as f:
        registry = json.load(f)["blocks"]
    by_our_name = {minecraft_block_audit.our_name(block_id): block_id for block_id in registry}

    os.makedirs(OUT_DIR, exist_ok=True)
    for old in os.listdir(OUT_DIR):
        if old.endswith(".json"):
            os.remove(os.path.join(OUT_DIR, old))

    written, missing = [], []
    for block in sorted(have):
        block_id = by_our_name.get(block)
        table_id = registry[block_id].get("lootTable") if block_id else None
        if not table_id:
            missing.append(block)
            continue
        table = minecraft_data.read_json(jar, "data/minecraft/loot_table/%s.json" % table_id.split(":")[-1])
        name = block_id.split(":")[-1]
        with open(os.path.join(OUT_DIR, name + ".json"), "w", encoding="utf-8", newline="\n") as f:
            json.dump(table, f, indent=2)
            f.write("\n")
        written.append(name)

    # Tablice plijena desnog klika na blok (LootContextParamSets.BLOCK_INTERACT, Block.dropFromBlockInteractLootTable):
    # branje bobica spiljske vrijeze (CaveVines.use, BuiltInLootTables.HARVEST_CAVE_VINE)
    harvest_dir = os.path.join(OUT_DIR, "Harvest")
    os.makedirs(harvest_dir, exist_ok=True)
    for name in HARVEST_TABLES:
        table = minecraft_data.read_json(jar, "data/minecraft/loot_table/harvest/%s.json" % name)
        with open(os.path.join(harvest_dir, name + ".json"), "w", encoding="utf-8", newline="\n") as f:
            json.dump(table, f, indent=2)
            f.write("\n")

    # Tablice stvorenja: Entities/<put iza entities/>.json, npr. Entities/sheep/white.json za entities/sheep/white
    entities_dir = os.path.join(OUT_DIR, "Entities")
    if os.path.isdir(entities_dir):
        shutil.rmtree(entities_dir)
    pending = ["entities/" + name for name in ENTITY_TABLES]
    entity_written = set()
    while pending:
        table_id = pending.pop()
        if table_id in entity_written:
            continue
        table = minecraft_data.read_json(jar, "data/minecraft/loot_table/%s.json" % table_id)
        path = os.path.join(entities_dir, *table_id.split("/")[1:]) + ".json"
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            json.dump(table, f, indent=2)
            f.write("\n")
        entity_written.add(table_id)
        pending += nested_tables(table)

    print("Zapisano tablica: %d u %s, stvorenja %d" % (len(written), OUT_DIR, len(entity_written)))
    print("Bez tablice: %s" % (", ".join(missing) or "-"))


if __name__ == "__main__":
    main()
