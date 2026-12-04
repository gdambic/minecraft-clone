"""
minecraft_block_audit.py
========================

Usporedi sve Minecraftove blokove (registar iz jara, vidi minecraft_data.py) s
blokovima igre (Content/Data/Blocks.json) i svaki razvrsta prema odlukama iz
Docs/PLAN_AllBlocks.md: ima ga, ne radi se, ceka neki sustav ili ga treba
napraviti u odredenom koraku plana.

Obican Python, bez editora:

    python Scripts/minecraft_block_audit.py            # sazetak
    python Scripts/minecraft_block_audit.py --list     # i popis blokova po skupini
    python Scripts/minecraft_block_audit.py --write    # zapisi Docs/BLOCK_AUDIT.md

Pravila su u tablici RULES: prvo pravilo koje pristaje odreduje skupinu. Blok
koji ne pristaje nijednom pravilu je "nerazvrstano" i skripta zavrsi greskom.
"""

import json
import os
import re
import sys

import minecraft_data

PROJECT_DIR = minecraft_data.PROJECT_DIR
BLOCKS_JSON = os.path.join(PROJECT_DIR, "Content", "Data", "Blocks.json")
REPORT_PATH = os.path.join(PROJECT_DIR, "Docs", "BLOCK_AUDIT.md")

# Blokovi igre cije se ime ne dobije iz Minecraftovog id-a
NAME_OVERRIDES = {"grass_block": "Grass"}

# Skupine redom kojim se ispisuju
GROUPS = [
    ("have", "Ima ga igra"),
    ("step3", "Korak 3: obicne kocke"),
    ("step4", "Korak 4: oblici"),
    ("step5", "Korak 5: blokovi koji padaju i tlo"),
    ("step6", "Korak 6: biljke bez rasta"),
    ("step7", "Korak 7: spremnici i radni blokovi"),
    ("step8", "Korak 8: svjetla"),
    ("step9", "Korak 9: ostatak"),
    ("step10", "Korak 10: svijet"),
    ("wait_water", "Ceka vodu i lavu"),
    ("wait_health", "Ceka zdravlje igraca"),
    ("wait_light", "Ceka svjetlo neba"),
    ("wait_system", "Ceka svoj sustav (trajnost, zacaranja, napitci, zastave, karte, knjige, arheologija)"),
    ("wait_creature", "Ceka stvorenje ili vozilo"),
    ("out_redstone", "Ne radi se: redstone"),
    ("out_nether", "Ne radi se: Nether"),
    ("out_end", "Ne radi se: End"),
    ("out_technical", "Ne radi se: tehnicki blokovi bez predmeta"),
]

# (skupina, uzorak za id, uzorak za klasu bloka). Uzorak None = ne gleda se.
# Uzorak za klasu se trazi u cijelom lancu klasa bloka.
RULES = [
    # --- ne radi se ---------------------------------------------------------
    ("out_technical", r"^(air|cave_air|void_air|barrier|light|structure_void|structure_block|jigsaw|moving_piston|"
                      r"bubble_column|frosted_ice|test_block|test_instance_block|.*command_block)$", None),
    ("out_end", r"end_|purpur|chorus|shulker|dragon|ender_chest", None),
    # Glatki bazalt je Netherov, ali u Overworldu nastaje kao vanjski sloj ametistne geode (dio 10d)
    ("step10", r"^smooth_basalt$", None),
    ("out_nether", r"nether|crimson|warped|soul_|blackstone|glowstone|quartz|shroomlight|weeping|twisting|"
                   r"ancient_debris|respawn_anchor|lodestone|crying_obsidian|wither|piglin|beacon|"
                   r"^(basalt|polished_basalt|magma_block)$", None),
    ("out_redstone", None, r"^(RedStoneWireBlock|RepeaterBlock|ComparatorBlock|PistonBaseBlock|PistonHeadBlock|"
                           r"ObserverBlock|DispenserBlock|DropperBlock|HopperBlock|RedstoneLampBlock|PoweredBlock|"
                           r"TargetBlock|DaylightDetectorBlock|PressurePlateBlock|WeightedPressurePlateBlock|"
                           r"TripWireBlock|TripWireHookBlock|SculkSensorBlock|CalibratedSculkSensorBlock|"
                           r"SculkBlock|SculkVeinBlock|SculkCatalystBlock|SculkShriekerBlock|PoweredRailBlock|"
                           r"DetectorRailBlock|NoteBlock|CrafterBlock|LightningRodBlock|WeatheringLightningRodBlock|"
                           r"CopperBulbBlock|WeatheringCopperBulbBlock|TrappedChestBlock)$"),

    # --- ceka ---------------------------------------------------------------
    ("wait_water", r"^(water|lava|sponge|wet_sponge|lily_pad|kelp|kelp_plant|seagrass|tall_seagrass|sea_pickle|"
                   r"sea_lantern|conduit|farmland|sugar_cane|ice|frogspawn|turtle_egg|.*cauldron|"
                   r".*prismarine.*|.*coral.*|.*concrete_powder|wheat|carrots|potatoes|beetroots|dried_kelp_block|"
                   r"(attached_)?(melon|pumpkin)_stem|torchflower_crop|pitcher_crop)$", None),
    ("wait_health", r"^(cactus|cactus_flower|sweet_berry_bush|fire|campfire|tnt|.*anvil|pointed_dripstone|"
                    r"hay_block|.*_bed|powder_snow|cake|.*candle_cake|potted_cactus|"
                    # Svijece pali samo kresivo, a ono ceka vatru
                    r"(.*_)?candle)$", None),
    ("wait_light", r"^(brown_mushroom|red_mushroom|potted_brown_mushroom|potted_red_mushroom)$", None),
    ("wait_system", r"^(grindstone|enchanting_table|brewing_stand|smithing_table|loom|cartography_table|lectern|"
                    r"chiseled_bookshelf|.*banner|suspicious_sand|suspicious_gravel)$", None),
    ("wait_creature", r"^(beehive|bee_nest|honey_block|honeycomb_block|rail|sniffer_egg|dried_ghast|"
                      r".*froglight|infested_.*|creaking_heart|trial_spawner|vault|.*copper_golem_statue)$", None),

    # --- radi se ------------------------------------------------------------
    ("step9", r"copper|amethyst|slime_block|cobweb|bell|dripstone_block|heavy_core|resin", None),
    ("step9", None, r"^(SkullBlock|WallSkullBlock|PlayerHeadBlock|PlayerWallHeadBlock)$"),
    ("step8", r"lantern|candle|jack_o_lantern", None),
    ("step7", None, r"^(ChestBlock|BarrelBlock|BlastFurnaceBlock|SmokerBlock|StonecutterBlock|ComposterBlock|"
                    r"FlowerPotBlock|JukeboxBlock|SpawnerBlock|ShelfBlock|DecoratedPotBlock)$"),
    ("step4", None, r"^(SlabBlock|StairBlock|WallBlock|FenceBlock|FenceGateBlock|DoorBlock|TrapDoorBlock|"
                    r"IronBarsBlock|StainedGlassPaneBlock|LadderBlock|ScaffoldingBlock|CarpetBlock|WoolCarpetBlock|"
                    r"StandingSignBlock|WallSignBlock|"
                    r"CeilingHangingSignBlock|WallHangingSignBlock|ButtonBlock|ChainBlock|LeverBlock)$"),
    ("step5", r"^(sand|red_sand|gravel|dirt_path|snow|snow_block)$", None),
    ("step6", r"leaves|sapling|propagule|azalea|vine|^moss_|pale_moss|hanging_moss|lichen|^bamboo$|cocoa|pumpkin|melon|roots|"
              r"dripleaf|"
              r"petals|wildflowers|leaf_litter|spore_blossom|grass$|fern|bush|mushroom_block|mushroom_stem|"
              r"eyeblossom|torchflower|pitcher_plant", None),
    ("step6", None, r"^(FlowerBlock|TallFlowerBlock|DoublePlantBlock|TallGrassBlock)$"),
    ("step3", None, r"^(Block|RotatedPillarBlock|DropExperienceBlock|GlazedTerracottaBlock|StainedGlassBlock|"
                    r"TransparentBlock|TintedGlassBlock|HalfTransparentBlock|RedStoneOreBlock|GrassBlock|"
                    r"SnowyDirtBlock|MyceliumBlock|RootedDirtBlock|MudBlock|CraftingTableBlock|FurnaceBlock|"
                    r"TorchBlock|WallTorchBlock|RedstoneTorchBlock|RedstoneWallTorchBlock)$"),
]


def our_name(block_id):
    name = block_id.split(":")[-1]
    return NAME_OVERRIDES.get(name) or "".join(part.capitalize() for part in name.split("_"))


def our_blocks():
    """Svi blokovi igre: rucno pisani i oni koje pise build_block_data.py."""
    result = set()
    for path in (BLOCKS_JSON, os.path.join(os.path.dirname(BLOCKS_JSON), "Generated", "Blocks.json")):
        if os.path.isfile(path):
            with open(path, encoding="utf-8") as f:
                result |= {entry["blockType"] for entry in json.load(f)}
    return result


def classify(block_id, block, have):
    name = block_id.split(":")[-1]
    if our_name(block_id) in have:
        return "have"
    for group, id_pattern, class_pattern in RULES:
        if id_pattern and not re.search(id_pattern, name):
            continue
        if class_pattern and not any(re.search(class_pattern, c) for c in block["class"][:1]):
            continue
        return group
    return None


def audit():
    """{skupina: [id bloka bez prefiksa]} za sve Minecraftove blokove; nerazvrstani su pod None."""
    registry = minecraft_data.load_registry()
    have = our_blocks()
    result = {}
    for block_id, block in registry["blocks"].items():
        result.setdefault(classify(block_id, block, have), []).append(block_id.split(":")[-1])
    return result, have, registry


def main():
    result, have, registry = audit()
    known = {our_name(block_id) for block_id in registry["blocks"]}
    lines = ["# Popis Minecraftovih blokova", "",
             "Generirano: `python Scripts/minecraft_block_audit.py --write`. Ne uredivati rucno.", "",
             "Minecraft ima %d blokova. Razvrstani su prema odlukama iz `PLAN_AllBlocks.md`." % len(registry["blocks"]), ""]
    todo = 0
    for group, title in GROUPS:
        names = sorted(result.get(group, []))
        if group.startswith("step"):
            todo += len(names)
        print("%4d  %s" % (len(names), title))
        lines += ["## %s (%d)" % (title, len(names)), "", ", ".join(names) if names else "-", ""]
        if "--list" in sys.argv:
            print("      " + ", ".join(names))
    ours_only = sorted(have - known)
    print("%4d  Blokovi igre kojih u Minecraftu nema: %s" % (len(ours_only), ", ".join(ours_only)))
    print("%4d  JOS TREBA NAPRAVITI" % todo)
    lines += ["## Blokovi igre kojih u Minecraftu nema (%d)" % len(ours_only), "", ", ".join(ours_only) or "-", ""]

    if "--write" in sys.argv:
        with open(REPORT_PATH, "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(lines))
        print("Zapisano: " + REPORT_PATH)

    unclassified = sorted(result.get(None, []))
    if unclassified:
        print("NERAZVRSTANO (%d): %s" % (len(unclassified), ", ".join(unclassified)))
        sys.exit(1)


if __name__ == "__main__":
    main()
