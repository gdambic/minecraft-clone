"""Podaci blokova iz Minecrafta (Docs/PLAN_AllBlocks.md, odjeljak 5a).

Za svaki Minecraftov blok koji audit (minecraft_block_audit.py) stavi u zadani korak
skripta napise sve sto igra o njemu treba, umjesto ruke:

  1. vrstu bloka i predmeta na kraj enuma (BlockType.h, ItemType.h) i zvucnu grupu
     na kraj EBlockSoundGroup (BlockSoundTypes.h); postojece vrijednosti ne dira
  2. Content/Data/Generated/Blocks.json i Items.json: cvrstoca, alat, svjetlo,
     prozirnost, zvucna grupa, ime, materijal, stanja i zakret po stanju (iz
     blockstates JSON-a), gorivo
  3. Content/Data/Generated/BlockSounds.json: sampleovi po zvucnoj grupi iz
     Minecraftovog sounds.json (uvozi ih import_block_sounds.py)
  4. Content/Data/Recipes/: svi recepti iz jara (oblikovani, bezoblicni, taljenje)
     ciji rezultat igra ima i za koje ima sastojke; mapa se svaki put prepise
     cijela, pa recepte ne pise ruka
  5. Intermediate/MinecraftData/block_textures.json: teksture svake kocke (gornja,
     bocna, donja) za uvoz tekstura

Rucno pisani Content/Data/Blocks.json i Items.json se ne diraju; generirane
datoteke se svaki put prepisu cijele. Nakon nje: python Scripts/build_loot_tables.py.

Pokretanje: python Scripts/build_block_data.py
(napise sve korake iz STEPS; generirane datoteke uvijek sadrze sve gotove korake)
"""

import csv
import json
import math
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import minecraft_block_audit as audit
import minecraft_data
import png_util

PROJECT_DIR = minecraft_data.PROJECT_DIR
DATA_DIR = os.path.join(PROJECT_DIR, "Content", "Data")
GENERATED_DIR = os.path.join(DATA_DIR, "Generated")
SOURCE_DIR = os.path.join(PROJECT_DIR, "Source", "MinecraftClone")
TEXTURES_PATH = os.path.join(minecraft_data.CACHE_DIR, "block_textures.json")
SOUND_MANIFEST = os.path.join(PROJECT_DIR, "Saved", "MinecraftSounds", "manifest.csv")

MATERIAL = "/Game/Blocks/Materials/MI_{0}.MI_{0}"

# Gotovi koraci plana. Korak s klasama je dio koraka audita: samo blokovi tih Minecraftovih klasa.
STEPS = [
    ("step3", None),
    ("step4", {"SlabBlock", "WoolCarpetBlock", "CarpetBlock", "ChainBlock", "ButtonBlock",     # dio 4a
               "FenceBlock", "WallBlock", "IronBarsBlock", "StainedGlassPaneBlock",             # dio 4b
               "StairBlock",                                                                      # dio 4c
               "DoorBlock", "TrapDoorBlock", "FenceGateBlock",                                    # dio 4d
               "LadderBlock",                                                                     # dio 4e
               "StandingSignBlock", "WallSignBlock", "CeilingHangingSignBlock", "WallHangingSignBlock",  # dio 4f1
               "ScaffoldingBlock"}),                                                              # dio 4e2
    ("step5", None),
    ("step6", {"TintedParticleLeavesBlock", "UntintedParticleLeavesBlock", "MangroveLeavesBlock",     # dio 6a
               "SaplingBlock", "MangrovePropaguleBlock", "AzaleaBlock",
               "TallGrassBlock", "BushBlock", "FireflyBushBlock", "DryVegetationBlock", "ShortDryGrassBlock",   # dio 6b
               "TallDryGrassBlock", "FlowerBlock", "EyeblossomBlock", "DoublePlantBlock", "TallFlowerBlock",
               "PumpkinBlock", "CarvedPumpkinBlock", "Block", "HugeMushroomBlock",                  # dio 6d (Block: lubenica)
               "BonemealableFeaturePlacerBlock", "MangroveRootsBlock", "RotatedPillarBlock",
               "FlowerBedBlock", "LeafLitterBlock", "MossyCarpetBlock", "GlowLichenBlock", "VineBlock",   # dio 6e
               "HangingRootsBlock", "HangingMossBlock", "SporeBlossomBlock",
               "CocoaBlock", "CaveVinesBlock", "CaveVinesPlantBlock", "BambooStalkBlock", "BambooSaplingBlock",   # dio 6f
               "BigDripleafBlock", "BigDripleafStemBlock", "SmallDripleafBlock"}),
    ("step7", {"ChestBlock", "BarrelBlock",                                                       # dio 7a
               "BlastFurnaceBlock", "SmokerBlock",                                                # dio 7b
               "StonecutterBlock",                                                                # dio 7c
               "ComposterBlock", "FlowerPotBlock",                                                 # dio 7d
               "ShelfBlock", "JukeboxBlock", "DecoratedPotBlock",                                 # dio 7e
               "SpawnerBlock"}),                                                                  # dio 7f
    # Svijece cekaju kresivo (pali ih samo FlintAndSteelItem), a kresivo ceka vatru (odluka 4)
    ("step8", {"LanternBlock", "CarvedPumpkinBlock"}),
    ("step9", lambda short, block: copper_family(short) in COPPER_9A + COPPER_9B or short in PART_9C + PART_9D + PART_9E + PART_9F),   # dijelovi 9a-9f
    ("step10", None),   # dio 10d: glatki bazalt, vanjski sloj ametistne geode
]

# Dio 9a: bakrene kocke, rezana ploca i stepenice u svim stupnjevima oksidacije i s voskom, te blok sirovog bakra
COPPER_9A = ("copper", "copper_block", "cut_copper", "chiseled_copper", "copper_grate", "cut_copper_slab",
             "cut_copper_stairs", "raw_copper_block")
# Dio 9b: bakreni oblici (vrata, poklopci, resetke prozora, lanci, fenjeri, skrinje) i bakrena baklja
COPPER_9B = ("copper_door", "copper_trapdoor", "copper_bars", "copper_chain", "copper_lantern", "copper_chest",
             "copper_torch", "copper_wall_torch")

# Dio 9c: ametist (blok, pupajuci, tri pupoljka i grozd), smola (blok, cigle s plocom, stepenicama, zidom i isklesane,
# grumen), kapljicnjak i teska jezgra
PART_9C = ("amethyst_block", "budding_amethyst", "small_amethyst_bud", "medium_amethyst_bud", "large_amethyst_bud",
           "amethyst_cluster", "resin_block", "resin_bricks", "resin_brick_slab", "resin_brick_stairs", "resin_brick_wall",
           "chiseled_resin_bricks", "resin_clump", "dripstone_block", "heavy_core")

# Dio 9d: blok sluzi (odbija i usporava lika, SlimeBlock) i paucina (usporava lika u sebi, WebBlock)
PART_9D = ("slime_block", "cobweb")

# Dio 9e: zvono (BellBlock, BellBlockEntity)
PART_9E = ("bell",)

# Dio 9f: glave mobova (SkullBlock, WallSkullBlock, PlayerHeadBlock). Kostur withera i piglin su Netherovi, zmaj Endov
PART_9F = ("skeleton_skull", "skeleton_wall_skull", "zombie_head", "zombie_wall_head", "creeper_head", "creeper_wall_head",
           "player_head", "player_wall_head")


def base_class(block):
    """
    Minecraftova klasa bloka bez sloja oksidacije (WeatheringCopperDoorBlock -> DoorBlock) i bakrene skrinje
    (CopperChestBlock -> ChestBlock): bakreni blok se ponasa kao osnovni, oksidaciju nosi polje "weathering".
    """
    return next((c for c in block["class"] if not c.startswith("Weathering") and c != "CopperChestBlock"), block["class"][0])


def copper_family(short):
    """Ime bakrenog bloka bez voska i stupnja oksidacije (waxed_exposed_cut_copper -> cut_copper)."""
    short = short[len("waxed_"):] if short.startswith("waxed_") else short
    for stage in ("exposed_", "weathered_", "oxidized_"):
        if short.startswith(stage):
            return short[len(stage):]
    return short


# Boja lisca po BlockColors (provjereno u bytecodeu): smreka i breza stalna boja (FoliageColor
# FOLIAGE_EVERGREEN, FOLIAGE_BIRCH), ostalo navedeno boja bioma; tresnja, azaleja i blijedi hrast bez boje
LEAF_TINTS = {"spruce_leaves": "evergreen", "birch_leaves": "birch", "oak_leaves": "foliage", "jungle_leaves": "foliage",
              "acacia_leaves": "foliage", "dark_oak_leaves": "foliage", "mangrove_leaves": "foliage"}

# Biljka uz VegetationBlock.mayPlaceOn (oznaka dirt) stoji jos i na ovim blokovima (AzaleaBlock, MangrovePropaguleBlock)
VEGETATION_ALSO_ON = {"AzaleaBlock": ["clay"], "MangrovePropaguleBlock": ["clay"]}

# Biljka koja ne stoji na oznaci dirt nego na drugoj (DryVegetationBlock.mayPlaceOn, provjereno u bytecodeu)
VEGETATION_TAG = {"DryVegetationBlock": "dry_vegetation_may_place_on", "ShortDryGrassBlock": "dry_vegetation_may_place_on",
                  "TallDryGrassBlock": "dry_vegetation_may_place_on",
                  # SmallDripleafBlock.mayPlaceOn: oznaka small_dripleaf_placeable (uz vodu i dirt, a vode nema)
                  "SmallDripleafBlock": "small_dripleaf_placeable"}

# Kostano brasno (BonemealableBlock, dio 6c; provjereno u bytecodeu): sto performBonemeal radi po klasi.
#   Grow = blok postaje "block" (TallGrassBlock.getGrownBlock: paprat velika paprat, ostalo visoka trava;
#          dvostruka biljka samo ako opstaje i iznad je zrak), Spread = "block" na slobodnog vodoravnog
#          susjeda gdje opstaje (findSpreadableNeighbourPos), Drop = ispusti svoj predmet (TallFlowerBlock),
#   Below = "block" ispod ako je ondje zrak (MangroveLeavesBlock.createNewHangingPropagule, RootedDirtBlock),
#   Age = viseca sadnica mangrove odraste za jedan. Travnati blok (GrassBlock) je rucno pisan u Blocks.json.
# Sadnica, azaleja i stojeca sadnica mangrove rastu u stablo, kojeg igra nema: brasno na njima ne radi nista.
BONEMEAL = {
    "TallGrassBlock": lambda short: {"type": "Grow", "block": "LargeFern" if short == "fern" else "TallGrass"},
    "ShortDryGrassBlock": lambda short: {"type": "Grow", "block": "TallDryGrass"},
    "BushBlock": lambda short: {"type": "Spread", "block": camel(short)},
    "FireflyBushBlock": lambda short: {"type": "Spread", "block": camel(short)},
    "TallDryGrassBlock": lambda short: {"type": "Spread", "block": "ShortDryGrass"},
    "TallFlowerBlock": lambda short: {"type": "Drop"},
    "MangroveLeavesBlock": lambda short: {"type": "Below", "block": "MangrovePropagule", "properties": {"hanging": "true"}},
    "RootedDirtBlock": lambda short: {"type": "Below", "block": "HangingRoots"},
    "MangrovePropaguleBlock": lambda short: {"type": "Age"},
    # Dio 6e: FlowerBedBlock dobije komad vise (na cetiri ispusti sebe), GlowLichenBlock se sirenjem
    # (MultifaceSpreader) prosiri na jednu stranicu, HangingMossBlock naraste ispod vrha,
    # MossyCarpetBlock na sebi postavi tepih sa stranicama (createTopperWithSideChance)
    "FlowerBedBlock": lambda short: {"type": "Segment"},
    "GlowLichenBlock": lambda short: {"type": "Multiface"},
    "HangingMossBlock": lambda short: {"type": "HangingMoss"},
    "MossyCarpetBlock": lambda short: {"type": "MossyCarpet"},
    # Dio 6f: CocoaBlock odraste za jedan, CaveVinesBlock i CaveVinesPlantBlock dobiju bobice, BambooStalkBlock
    # naraste 1-2 bloka, BambooSaplingBlock iznad sebe stvori bambus, BigDripleafBlock i BigDripleafStemBlock
    # naraste za blok, SmallDripleafBlock postane veliki kapljicasti list nasumicne visine
    "CocoaBlock": lambda short: {"type": "Cocoa"},
    "CaveVinesBlock": lambda short: {"type": "CaveVines"},
    "CaveVinesPlantBlock": lambda short: {"type": "CaveVines"},
    "BambooStalkBlock": lambda short: {"type": "Bamboo"},
    "BambooSaplingBlock": lambda short: {"type": "BambooSapling"},
    "BigDripleafBlock": lambda short: {"type": "BigDripleaf"},
    "BigDripleafStemBlock": lambda short: {"type": "BigDripleafStem"},
    "SmallDripleafBlock": lambda short: {"type": "SmallDripleaf"},
}

# BonemealableFeaturePlacerBlock (dio 6d): configured_feature koji brasno postavi iznad bloka (Blocks: moss_block ima
# CaveFeatures.MOSS_PATCH_BONEMEAL, provjereno u bytecodeu); feature je vegetation_patch iz jara (bonemeal_feature)
BONEMEAL_FEATURES = {"moss_block": "moss_patch_bonemeal", "pale_moss_block": "pale_moss_patch_bonemeal"}

# Skare desnim klikom izrezbare blok (PumpkinBlock.useItemOn): bundeva postaje izrezbarena bundeva
SHEARS_CARVE = {"pumpkin": "carved_pumpkin"}

# Biljke kojima je obris Minecraftov getShape iz dumpa (plant_shape)
PLANT_BEHAVIORS = ("Vegetation", "MangrovePropagule", "Eyeblossom", "DoublePlant", "HangingRoots", "HangingMoss", "SporeBlossom",
                   "Cocoa", "CaveVines", "CaveVinesPlant", "BambooSapling", "BigDripleaf", "BigDripleafStem")

# Blokovi slozeni iz dijelova kojima je obris po stanju (state_shapes): komadi latica i lisca na tlu,
# stranice lisaja, povijuse i blijedog mahovinastog tepiha
STATE_SHAPE_BEHAVIORS = ("FlowerBed", "LeafLitter", "Multiface", "Vine", "MossyCarpet",
                         # Bambus je multipart (nema varijanti): obris s velikim liscem je 10 piksela, inace 6
                         "Bamboo",
                         # Fenjer: stojeci i viseci obris (LanternBlock.SHAPE_STANDING, SHAPE_HANGING)
                         "Lantern",
                         # Pupoljak i grozd ametista: obris po smjeru (AmethystClusterBlock.shapes, Shapes.rotateAll)
                         "AmethystCluster")

# BlockColors (provjereno u bytecodeu): boja trave bioma na plohama s tintindex; ostale biljke bez boje.
# Latice i divlje cvijece (dio 6e) boju trave daju samo plohama s tintindex 1 (stabljike), a model
# druge plohe i nema s tintindex.
GRASS_TINTS = ("short_grass", "fern", "bush", "tall_grass", "large_fern", "pink_petals", "wildflowers", "potted_fern")

# BlockColors za blokove s modelom koji nisu trava: povijusa ima boju lisca bioma, lisce na tlu boju
# suhog lisca (BiomeColors.getAverageDryFoliageColor, colormap/dry_foliage.png)
MODEL_TINTS = {"vine": "foliage", "leaf_litter": "dryFoliage"}

# Ponasanje bloka s modelom po Minecraftovoj klasi
MODEL_BEHAVIORS = {
    "SlabBlock": "Slab",
    "SkullBlock": "Skull",
    "PlayerHeadBlock": "Skull",
    "WallSkullBlock": "WallSkull",
    "PlayerWallHeadBlock": "WallSkull",
    "BellBlock": "Bell",
    "ComposterBlock": "Composter",
    "ShelfBlock": "Shelf",
    "DecoratedPotBlock": "DecoratedPot",
    "FlowerPotBlock": "FlowerPot",
    "ButtonBlock": "Button",
    "ChainBlock": "Pillar",
    "WoolCarpetBlock": "Carpet",
    "CarpetBlock": "Carpet",
    "FenceBlock": "Fence",
    "WallBlock": "Wall",
    "IronBarsBlock": "Pane",
    "StainedGlassPaneBlock": "Pane",
    "StairBlock": "Stairs",
    "DoorBlock": "Door",
    "TrapDoorBlock": "Trapdoor",
    "FenceGateBlock": "FenceGate",
    "LadderBlock": "Ladder",
    "StandingSignBlock": "StandingSign",
    "WallSignBlock": "WallSign",
    "CeilingHangingSignBlock": "CeilingHangingSign",
    "WallHangingSignBlock": "WallHangingSign",
    "ScaffoldingBlock": "Scaffolding",
    "SaplingBlock": "Vegetation",
    "AzaleaBlock": "Vegetation",
    "TallGrassBlock": "Vegetation",
    "BushBlock": "Vegetation",
    "FireflyBushBlock": "Vegetation",
    "DryVegetationBlock": "Vegetation",
    "ShortDryGrassBlock": "Vegetation",
    "TallDryGrassBlock": "Vegetation",
    "FlowerBlock": "Vegetation",
    "EyeblossomBlock": "Eyeblossom",
    "DoublePlantBlock": "DoublePlant",
    "TallFlowerBlock": "DoublePlant",
    "MangrovePropaguleBlock": "MangrovePropagule",
    "SnowLayerBlock": "SnowLayer",
    "DirtPathBlock": "DirtPath",
    "HugeMushroomBlock": "HugeMushroom",
    "MangroveRootsBlock": "MangroveRoots",
    "FlowerBedBlock": "FlowerBed",
    "LeafLitterBlock": "LeafLitter",
    "MossyCarpetBlock": "MossyCarpet",
    "GlowLichenBlock": "Multiface",
    # Grumen smole (dio 9c): MultifaceBlock bez svjetla i bez sirenja brasnom
    "MultifaceBlock": "Multiface",
    "VineBlock": "Vine",
    "HangingRootsBlock": "HangingRoots",
    "HangingMossBlock": "HangingMoss",
    "SporeBlossomBlock": "SporeBlossom",
    "CocoaBlock": "Cocoa",
    "ChestBlock": "Chest",
    "BarrelBlock": "Barrel",
    "BlastFurnaceBlock": "Furnace",
    "SmokerBlock": "Furnace",
    # StonecutterBlock.getStateForPlacement: facing suprotno od pogleda, kao glazirana terakota
    "StonecutterBlock": "Facing",
    "CaveVinesBlock": "CaveVines",
    "CaveVinesPlantBlock": "CaveVinesPlant",
    "BambooStalkBlock": "Bamboo",
    "BambooSaplingBlock": "BambooSapling",
    "BigDripleafBlock": "BigDripleaf",
    "BigDripleafStemBlock": "BigDripleafStem",
    "SmallDripleafBlock": "DoublePlant",
    "LanternBlock": "Lantern",
    # Bakrena baklja (dio 9b); obicna baklja je rucno pisana
    "TorchBlock": "Torch",
    "WallTorchBlock": "WallTorch",
    # Dio 9c: pupoljak i grozd ametista (facing = kliknuta stranica, na cvrstoj stranici iza sebe); teska jezgra je
    # model bez pravila postavljanja i opstanka (HeavyCoreBlock ima samo obris)
    "AmethystClusterBlock": "AmethystCluster",
    "HeavyCoreBlock": "None",
    # Dio 9d: blok sluzi je model od dvije kocke (vanjska i unutarnja), paucina krizni model bez kolizije
    "SlimeBlock": "Slime",
    "WebBlock": "Cobweb",
}

# BambooStalkBlock.getCollisionShape (provjereno u bytecodeu): Block.column(3, 0, 16) pomaknut za getOffset.
# Dump kutiju ispisuje vec pomaknutu za polozaj (0, 0, 0), a igra pomak dodaje instanci, pa ide nepomaknuta.
BAMBOO_COLLISION = [[6.5, 0, 6.5, 9.5, 16, 9.5]]

# Ponasanja kojima Minecraftova kolizija nije kutija oko modela: kolizija po stanju iz dumpa
# (ograda i zid su visoki 1.5 bloka, otvorena vrata ograde nemaju koliziju)
STATE_COLLISION = {"Fence", "Wall", "Pane", "Stairs", "Door", "Trapdoor", "FenceGate", "Ladder", "WallHangingSign", "SnowLayer",
                   "MossyCarpet", "BigDripleaf", "Cocoa", "Composter", "FlowerPot", "Shelf", "DecoratedPot", "Lantern",
                   "AmethystCluster", "Bell", "Skull", "WallSkull"}

# Znakovi nemaju model u blockstates JSON-u: crta ih SignRenderer/HangingSignRenderer iz entitetskog
# modela (entityModels u dumpu). Renderer modelu doda pomak, zakret oko y za -getYRotationDegrees,
# drugi pomak i mjerilo (s, -s, -s); provjereno u bytecodeu. Po ponasanju: (model po svojstvu
# attached, pomak prije zakreta, pomak poslije zakreta, mjerilo, mapa teksture u textures/)
SIGN_RENDER = {
    "StandingSign": ({None: "sign_standing"}, (0.5, 0.5, 0.5), (0.0, 0.0, 0.0), 2.0 / 3.0, "entity/signs/"),
    "WallSign": ({None: "sign_wall"}, (0.5, 0.5, 0.5), (0.0, -0.3125, -0.4375), 2.0 / 3.0, "entity/signs/"),
    # HangingSignRenderer.AttachmentType.byBlockState: attached=true crta lance u obliku slova V
    "CeilingHangingSign": ({"false": "hanging_ceiling", "true": "hanging_ceiling_middle"},
                           (0.5, 0.9375, 0.5), (0.0, -0.3125, 0.0), 1.0, "entity/signs/hanging/"),
    "WallHangingSign": ({None: "hanging_wall"}, (0.5, 0.9375, 0.5), (0.0, -0.3125, 0.0), 1.0, "entity/signs/hanging/"),
}
# Velicina teksture znaka (LayerDefinition.create(mesh, 64, 32) u createSignLayer i createHangingSignLayer)
SIGN_TEXTURE_SIZE = (64, 32)

# Skrinja nema model u blockstates JSON-u: crta je ChestRenderer iz ChestModel (entityModels chest_single,
# chest_left i chest_right u dumpu), provjereno u bytecodeu. Renderer modelu doda samo zakret oko y za
# -facing.toYRot, bez mjerila; poklopac i brava se zakrenu oko osi x za -otvorenost * 90 stupnjeva oko
# pomaka dijela lid (ChestModel.setupAnim). Tekstura po vrsti (Sheets.chooseMaterial) je 64 x 64.
CHEST_KINDS = (("single", "entity/chest/normal"), ("left", "entity/chest/normal_left"), ("right", "entity/chest/normal_right"))


def chest_kinds(short):
    """
    Teksture skrinje po vrsti (Sheets.chooseMaterial): bakrena skrinja po stupnju oksidacije (CopperChestBlock.weatherState,
    s voskom isti), copper, copper_exposed, copper_weathered, copper_oxidized
    """
    if "copper_chest" not in short:
        return CHEST_KINDS
    stage = next((s for s in ("exposed", "weathered", "oxidized") if s in short), None)
    base = "entity/chest/copper" + ("_" + stage if stage else "")
    return (("single", base), ("left", base + "_left"), ("right", base + "_right"))
CHEST_TEXTURE_SIZE = 64

# Ukrasna posuda (dio 7e) nema model u blockstates JSON-u: crta je DecoratedPotRenderer iz dva sloja (entityModels
# decorated_pot_base: vrat, gornja i donja ploha, tekstura 32 x 32; decorated_pot_sides: cetiri strane, 16 x 16),
# provjereno u bytecodeu. Renderer modelu doda samo zakret oko y za 180 - facing.toYRot oko sredine bloka. Strana
# bez krhotine (posuda od cigli) crta Sheets.DECORATED_POT_SIDE. Lom alatom iz oznake breaks_decorated_pots razbije
# posudu (cracked) i tada zvuci po SoundType.DECORATED_POT_CRACKED (getSoundType); inace po DECORATED_POT.
POT_LAYERS = (("decorated_pot_base", "entity/decorated_pot/decorated_pot_base", 32),
              ("decorated_pot_sides", "entity/decorated_pot/decorated_pot_side", 16))
POT_SOUND, POT_CRACKED_SOUND = "DECORATED_POT", "DECORATED_POT_CRACKED"

# Zvono (dio 9e): tijelo crta BellRenderer iz BellModel (entityModels bell_body) teksturom entity/bell/bell_body (32 x 32)
BELL_TEXTURE, BELL_TEXTURE_SIZE = "entity/bell/bell_body", 32

# Glave mobova (dio 9f) nemaju model u blockstates JSON-u: crta ih SkullBlockRenderer iz SkullModel, provjereno u bytecodeu.
# Po vrsti (prva rijec id-a): model iz LayerDefinitions (skull_mob = createMobHeadLayer 64 x 32, skull_humanoid =
# createHumanoidHeadLayer sa sesirom, 64 x 64) i tekstura iz SKIN_BY_TYPE (igrac: DefaultPlayerSkin.getDefaultTexture,
# DEFAULT_SKINS[6] = slim/steve)
SKULL_KINDS = {"skeleton": ("skull_mob", "entity/skeleton/skeleton", (64, 32)),
               "creeper": ("skull_mob", "entity/creeper/creeper", (64, 32)),
               "zombie": ("skull_humanoid", "entity/zombie/zombie", (64, 64)),
               "player": ("skull_humanoid", "entity/player/slim/steve", (64, 64))}

# Tekst na znaku (dio 4f2), provjereno u bytecodeu. Visina retka i najveca sirina retka su iz bloka
# entiteta (SignBlockEntity 10 i 90, HangingSignBlockEntity 9 i 60), pomak teksta iz renderera
# (SignRenderer.TEXT_OFFSET, HangingSignRenderer.TEXT_OFFSET), a mjerilo je 0.015625 * getSignTextRenderScale
# (2/3 za obicni znak, 0.9 za viseci). Naslov prozora za upis je kljuc iz en_us.json.
SIGN_TEXT = {
    "sign": {"lineHeight": 10, "maxWidth": 90, "textOffset": [0.0, 0.33333334, 0.046666667],
             "textScale": 0.015625 * 0.6666667, "editTitle": "sign.edit"},
    "hanging": {"lineHeight": 9, "maxWidth": 60, "textOffset": [0.0, -0.32, 0.073],
                "textScale": 0.015625 * 0.9, "editTitle": "hanging_sign.edit"},
}

# Minecraftov font (assets/minecraft/font/default.json): bitmap slike slozene jedna ispod druge u atlas
# T_FontAtlas. Unifont je u jaru prazan (dolazi kao zaseban paket), pa ga igra nema.
FONT_JSON = os.path.join(GENERATED_DIR, "Font.json")
UI_TEXTURES_PATH = os.path.join(minecraft_data.CACHE_DIR, "ui_textures.json")

# Zvuk desnog klika po klasi: (BlockSetType ili WoodType, dogadaj ukljucivanja, iskljucivanja)
USE_SOUNDS = {
    "DoorBlock": ("setType", "doorOpen", "doorClose"),
    "TrapDoorBlock": ("setType", "trapdoorOpen", "trapdoorClose"),
    "ButtonBlock": ("setType", "buttonClickOn", "buttonClickOff"),
    "FenceGateBlock": ("woodType", "fenceGateOpen", "fenceGateClose"),
    "LeverBlock": (None, "minecraft:block.lever.click", "minecraft:block.lever.click"),
    # ChestBlockEntity.playSound i BarrelBlockEntity.playSound pri prvom otvaranju i zadnjem zatvaranju
    # Zvukove skrinje dump cita iz ChestBlock.openSound i closeSound (bakrena skrinja ima svoje po stupnju)
    "ChestBlock": ("chestSounds", 0, 1),
    "BarrelBlock": (None, "minecraft:block.barrel.open", "minecraft:block.barrel.close"),
}

# Oznake blokova koje pravila igre citaju (Content/Data/Generated/BlockTags.json). Uz
# Minecraftove oznake "connection_exception" je Block.isExceptionForConnection (provjereno
# u bytecodeu): lisce, barijera, bundeve, lubenica i shulker kutije.
GAME_TAGS = ("copper_chests", "dirt", "logs", "leaves", "wool", "dry_vegetation_may_place_on", "walls", "fences", "wooden_fences", "wall_post_override", "climbable", "all_hanging_signs",
             "wall_hanging_signs", "snow_layer_cannot_survive_on", "snow_layer_can_survive_on", "moss_replaceable",
             "pale_oak_logs",
             # Dio 6f: kakao na deblu prasume, podloga bambusa i kapljicastih listova, mac (ToolMaterial.applySwordProperties)
             "jungle_logs", "bamboo_plantable_on", "big_dripleaf_placeable", "small_dripleaf_placeable",
             "sword_instantly_mines", "sword_efficient",
             # Dio 10c: stablo u generaciji zauzme mjesto biljke (TreeFeature.validTreePos)
             "replaceable_by_trees")

# Oznake iz pravila komponente alata (Tool.Rule u jaru): kopanje i pravo na plijen po bloku. Blokovi koji nisu
# Minecraftovi dobivaju clanstvo iz GAME_TAG_MEMBERS (kositrena ruda trazi kamenu krampu kao bakrena)
TOOL_RULE_TAGS = ("mineable/pickaxe", "mineable/axe", "mineable/shovel", "mineable/hoe",
                  "incorrect_for_wooden_tool", "incorrect_for_stone_tool", "incorrect_for_copper_tool",
                  "incorrect_for_iron_tool", "incorrect_for_gold_tool", "incorrect_for_diamond_tool",
                  "incorrect_for_netherite_tool")
GAME_TAG_MEMBERS = {
    "mineable/pickaxe": ("Limestone", "TinOre", "DeepslateTinOre", "Stargateum"),
    "needs_stone_tool": ("TinOre", "DeepslateTinOre"),
}

# Komponente predmeta koje igra mijenja (odstupanje od jara): buzdovan je Terrarijin cep (Docs/PLAN_Mace.md) s
# upotrebom svakih 45 tickova (60 / 45 napada u sekundi umjesto Minecraftovih 0.6); steta je ista kao u jaru
GAME_ITEM_COMPONENTS = {
    # Lukovi igre (Docs/PLAN_Bow.md) su Minecraftov BowItem s drugom brzinom hica
    "TinBow": {"behavior": "Bow"}, "BronzeBow": {"behavior": "Bow"}, "GoldenBow": {"behavior": "Bow"},
    "Mace": {"behavior": "Mace", "attributeModifiers": [
        {"attribute": "attack_damage", "amount": 5, "operation": "add_value", "slot": "mainhand"},
        {"attribute": "attack_speed", "amount": round(60 / 45 - 4, 6), "operation": "add_value", "slot": "mainhand"}]},
}

# Ponasanje predmeta (FItemBehavior::Create) po Minecraftovoj klasi predmeta; predmet koji postavlja blok je BlockItem
# i bez toga, ostali su osnova
ITEM_BEHAVIORS = {"AxeItem": "Axe", "ShovelItem": "Shovel", "BoneMealItem": "BoneMeal", "HoneycombItem": "Honeycomb",
                  "SpawnEggItem": "SpawnEgg", "BowItem": "Bow"}

# Oznake predmeta koje tablice plijena traze u match_tool ("items": "#minecraft:..."): grozd ametista krampom daje 4 krhotine
GAME_ITEM_TAGS = ("cluster_max_harvestables",)

# ShovelItem.FLATTENABLES (provjereno u bytecodeu): lopata desnim klikom pravi zemljani put
FLATTENABLES = ("grass_block", "dirt", "podzol", "coarse_dirt", "mycelium", "rooted_dirt")
CONNECTION_EXCEPTIONS = ("barrier", "carved_pumpkin", "jack_o_lantern", "melon", "pumpkin")

# Predmeti koje korak donosi uz blokove (odluka 6): boje
EXTRA_ITEMS = {
    # Grumen snijega: plijen i sastojak snijega (bacanje ceka projektile)
    "step5": ["snowball"],
    # Skare (ShearsItem): kopaju lisce i vunu, s njima trava i lisce ispustaju sebe
    # Kostano brasno (BoneMealItem) i kost, od koje se pravi (kost ce ispustati kostur)
    "step6": ["shears", "bone_meal", "bone",
              # Kriska lubenice: plijen i sastojak lubenice (hrana se ne jede dok nema gladi)
              "melon_slice"],
    # Hrana (odluka 6): svinja i ovca ispustaju sirovo meso po tablicama plijena, peci i dimilica ga peku
    "step7": ["porkchop", "cooked_porkchop", "mutton", "cooked_mutton",
              # Tegla (dio 7d) se pravi od cigli; cigla se pece od grude gline, koju ispusta glina
              "clay_ball", "brick",
              # Jaja za stvaranje (dio 7f): samo stvorenja koja igra ima s modelom (svinja jos nema BP_Pig)
              "sheep_spawn_egg", "zombie_spawn_egg"],
    # Fenjer se pravi od grumena zeljeza oko baklje; grumen od poluge
    "step8": ["iron_nugget"],
    # Sace (HoneycombItem) voskom zaustavi oksidaciju bakra; daju ga pcele (odluka 8), pa lezi samo u izlozbi
    "step9": ["honeycomb",
              # Bakreni grumen (dio 9b): sastojak bakrenog lanca, fenjera i baklje; dobiva se iz poluge i taljenjem bakrenih alata
              "copper_nugget",
              # Dio 9c: krhotina ametista (plijen grozda, sastojak ametistnog bloka) i cigla smole (taljenjem grumena smole)
              "amethyst_shard", "resin_brick",
              # Dio 9d: konac (plijen paucine bez skara) i sluzava kuglica (sastojak bloka sluzi; sluzi nema, pa lezi u izlozbi)
              "string", "slime_ball"],
    "step3": ["white_dye", "orange_dye", "magenta_dye", "light_blue_dye", "yellow_dye", "lime_dye", "pink_dye",
              "gray_dye", "light_gray_dye", "cyan_dye", "purple_dye", "blue_dye", "brown_dye", "green_dye",
              "red_dye", "black_dye"],
}

# Predmeti bez izvora u igri (odluke 6 i 8): leze u izlozbi kod spawna ("showcase" u Items.json)
SHOWCASE_ITEMS = ("bone", "green_dye", "black_dye", "honeycomb", "slime_ball")

# Visoka pec i dimilica (dio 7b), provjereno u bytecodeu: BlastFurnaceBlockEntity i SmokerBlockEntity primaju samo
# recepte svoje vrste (RecipeType.BLASTING, SMOKING) i gorivo im gori upola krace (getBurnDuration / 2); animateTick
# visoke peci pusta dim na prednjoj stranici, dimilice na vrhu. Obicna pec (rucno pisana) prima smelting.
FURNACE_RECIPE_TYPES = {"BlastFurnaceBlock": "blasting", "SmokerBlock": "smoking"}

# Recepti koji se ne prevode: beton nastaje samo iz praha (odluka 2)
SKIP_RECIPE = re.compile(r"concrete")

# Recepti igre koji nisu iz Minecrafta (Docs/PLAN_Bow.md), vec u formatu igre: kositar se tali kao sirovi bakar,
# bronca je slitina tri bakrene i jedne kositrene poluge, a luk je Minecraftov uzorak luka s polugama umjesto stapova
def _bow_recipe(bow, ingot):
    return {"id": bow, "type": "shaped", "pattern": [" #X", "# X", " #X"],
            "key": {"#": {"item": ingot}, "X": {"item": "String"}}, "result": {"item": bow, "count": 1}, "gridSize": 3}


GAME_RECIPES = {
    "smelting_tin_ingot_from_smelting_raw_tin": {"id": "tin_ingot_from_smelting_raw_tin", "type": "smelting",
                                                 "ingredient": {"item": "RawTin"}, "result": {"item": "TinIngot", "count": 1},
                                                 "cookingTime": 200},
    "blasting_tin_ingot_from_blasting_raw_tin": {"id": "tin_ingot_from_blasting_raw_tin", "type": "blasting",
                                                 "ingredient": {"item": "RawTin"}, "result": {"item": "TinIngot", "count": 1},
                                                 "cookingTime": 100},
    "recipe_bronze_ingot": {"id": "bronze_ingot", "type": "shapeless",
                            "ingredients": [{"item": "CopperIngot"}, {"item": "CopperIngot"}, {"item": "CopperIngot"},
                                            {"item": "TinIngot"}],
                            "result": {"item": "BronzeIngot", "count": 4}, "gridSize": 2},
    "recipe_tin_bow": _bow_recipe("TinBow", "TinIngot"),
    "recipe_bronze_bow": _bow_recipe("BronzeBow", "BronzeIngot"),
    "recipe_golden_bow": _bow_recipe("GoldenBow", "GoldIngot"),
}

# Kocka iz modela: roditelj -> (gornja, bocna, donja) kljuc teksture u modelu
CUBE_PARENTS = {
    "block/cube_all": ("all", "all", "all"),
    "block/leaves": ("all", "all", "all"),
    "block/cube_column": ("end", "side", "end"),
    "block/cube_column_horizontal": ("end", "side", "end"),
    "block/cube_column_uv_locked_x": ("end", "side", "end"),
    "block/cube_column_uv_locked_y": ("end", "side", "end"),
    "block/cube_column_uv_locked_z": ("end", "side", "end"),
    "block/cube_bottom_top": ("top", "side", "bottom"),
    # Kocka s prednjom stranicom (izrezbarena bundeva): "front" uz tri obicne, materijal M_VoxelBlock_Front
    "block/orientable": ("top", "side", "top"),
    "block/cube_north_west_mirrored_all": ("all", "all", "all"),
    "block/template_glazed_terracotta": ("pattern", "pattern", "pattern"),
    "block/cube": ("up", "north", "down"),
}


def game_tag(jar, name, _seen=None):
    """Clanovi oznake bloka s ugnijezdenim oznakama, uz clanove iz GAME_TAG_MEMBERS (imena igre)."""
    seen = _seen if _seen is not None else set()
    if name in seen:
        return set()
    seen.add(name)
    result = set(GAME_TAG_MEMBERS.get(name, ()))
    data = minecraft_data.read_json(jar, "data/minecraft/tags/block/%s.json" % name)
    for value in (data or {}).get("values", []):
        if isinstance(value, dict):
            value = value["id"]
        if value.startswith("#"):
            result |= game_tag(jar, value[1:].split(":")[-1], seen)
        else:
            result.add(camel(value))
    return result


def item_components(item, game_blocks):
    """Ponasanje (klasa predmeta) i komponente alata, oruzja i modifikatora atributa iz dumpa, s imenima igre."""
    result = {}
    behavior = next((ITEM_BEHAVIORS[c] for c in item["class"] if c in ITEM_BEHAVIORS), None)
    if behavior:
        result["behavior"] = behavior
    tool = item.get("tool")
    if tool:
        rules = []
        for rule in tool["rules"]:
            out = {}
            if "tag" in rule:
                out["tag"] = rule["tag"].split(":")[-1]
            else:
                out["blocks"] = sorted(camel(b) for b in rule["blocks"] if camel(b) in game_blocks)
                if not out["blocks"]:
                    continue
            for key in ("speed", "correctForDrops"):
                if key in rule:
                    out[key] = rule[key]
            rules.append(out)
        result["tool"] = {"defaultMiningSpeed": tool["defaultMiningSpeed"], "damagePerBlock": tool["damagePerBlock"],
                          "rules": rules}
    if "weapon" in item:
        result["weapon"] = item["weapon"]
    if "attributeModifiers" in item:
        result["attributeModifiers"] = [dict(m, attribute=m["attribute"].split(":")[-1]) for m in item["attributeModifiers"]]
    return result


def camel(identifier):
    return audit.our_name(identifier)


def snake_of_sound(name):
    return "".join(part.capitalize() for part in name.lower().split("_"))


def load_json(path, default):
    if not os.path.isfile(path):
        return default
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def write_json(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        json.dump(data, f, indent=2, ensure_ascii=False)
        f.write("\n")


def append_enum(header, enum_name, names, comment):
    """Dopisi vrijednosti kojih jos nema na kraj enuma; vraca dopisane."""
    path = os.path.join(SOURCE_DIR, header)
    with open(path, encoding="utf-8", newline="") as f:
        text = f.read()
    eol = "\r\n" if "\r\n" in text else "\n"
    text = text.replace("\r\n", "\n")
    start = text.index("enum class " + enum_name)
    end = text.index("};", start)
    body = text[start:end]
    existing = set(re.findall(r"^\s*(\w+)\s*(?:=\s*\w+\s*)?,?\s*(?://.*)?$", body, re.M))
    new = [n for n in names if n not in existing]
    if not new:
        return []
    stripped = body.rstrip()
    if not stripped.endswith(","):
        # Zadnja vrijednost moze imati komentar iza sebe: zarez ide prije komentara
        last_line_start = stripped.rfind("\n") + 1
        last_line = stripped[last_line_start:]
        code, sep, rest = last_line.partition("//")
        last_line = code.rstrip() + "," + ((" " + sep + rest) if sep else "")
        stripped = stripped[:last_line_start] + last_line
    if comment not in text:
        stripped += "\n\n\t" + comment
    stripped += "\n" + ",\n".join("\t" + n for n in new) + "\n"
    text = text[:start] + stripped + text[end:]
    with open(path, "w", encoding="utf-8", newline="") as f:
        f.write(text.replace("\n", eol))
    return new


class Jar:
    def __init__(self):
        self.jar = minecraft_data.open_jar()
        self.lang = minecraft_data.read_json(self.jar, "assets/minecraft/lang/en_us.json")
        self.tags = {}

    def json(self, path):
        return minecraft_data.read_json(self.jar, path)

    def block_tag(self, name):
        if name not in self.tags:
            self.tags[name] = set(minecraft_data.read_tag(self.jar, "block", name))
        return self.tags[name]

    def item_tag(self, name):
        key = "item:" + name
        if key not in self.tags:
            self.tags[key] = minecraft_data.read_tag(self.jar, "item", name)
        return self.tags[key]

    def model_textures(self, model):
        """(lanac roditelja, teksture) modela, teksture razrijesene kroz roditelje i #reference."""
        chain, textures = [], {}
        while model:
            name = model.split(":")[-1]
            data = self.json("assets/minecraft/models/%s.json" % name)
            if data is None:
                break
            chain.append(name)
            for key, value in data.get("textures", {}).items():
                textures.setdefault(key, value)
            model = data.get("parent")
        for _ in range(4):
            for key, value in textures.items():
                if value.startswith("#"):
                    textures[key] = textures.get(value[1:], value)
        return chain, textures


def cube_textures(jar, block_id):
    """{"top", "side", "bottom"} -> ime teksture u assets/minecraft/textures/block, ili None ako nije kocka."""
    states = jar.json("assets/minecraft/blockstates/%s.json" % block_id)
    if not states or "variants" not in states:
        return None
    variants = states["variants"]
    # Stanje kojim blok stoji uspravno (axis=y) ili prvo
    key = "axis=y" if "axis=y" in variants else next(iter(variants))
    variant = variants[key][0] if isinstance(variants[key], list) else variants[key]
    chain, textures = jar.model_textures(variant["model"])
    parent = next((c for c in chain if c in CUBE_PARENTS), None)
    if not parent:
        return None
    top, side, bottom = CUBE_PARENTS[parent]
    pick = lambda key: textures.get(key, "").split(":")[-1].replace("block/", "")
    result = {"top": pick(top), "side": pick(side), "bottom": pick(bottom), "parent": parent}
    if parent == "block/orientable":
        result["front"] = pick("front")
    return result


# Stup s modelom po osi umjesto zakreta (tresnja, bambus: cube_column_uv_locked_*):
# isti zakret kao obicno deblo. Razlika je samo u zakretu bocne teksture (uvlock).
UV_LOCKED_AXIS = {"axis=x": {"x": 90, "y": 90}, "axis=y": {}, "axis=z": {"x": 90}}


def state_variants(jar, block_id, properties):
    """Zakret po stanju iz blockstates JSON-a: {"axis=x": {"x": 90, "yaw": 90}}."""
    states = jar.json("assets/minecraft/blockstates/%s.json" % block_id)
    result = {}
    for key, variant in (states or {}).get("variants", {}).items():
        variant = variant[0] if isinstance(variant, list) else variant
        if "uv_locked" in "".join(jar.model_textures(variant["model"])[0]):
            variant = UV_LOCKED_AXIS.get(key, variant)
        if not key or not all(part.split("=")[0] in properties for part in key.split(",")):
            continue
        entry = {}
        if variant.get("x"):
            entry["x"] = variant["x"]
        if variant.get("y"):
            entry["yaw"] = variant["y"]
        result[key] = entry
    return result


FACES = ("down", "up", "north", "south", "west", "east")


def default_face_uv(face, start, end):
    """FaceBakery.defaultFaceUV (provjereno u bytecodeu): UV lica bez "uv" iz polozaja elementa."""
    fx, fy, fz = start
    tx, ty, tz = end
    return {
        "down": [fx, 16 - tz, tx, 16 - fz],
        "up": [fx, fz, tx, tz],
        "north": [16 - tx, 16 - ty, 16 - fx, 16 - fy],
        "south": [fx, 16 - ty, tx, 16 - fy],
        "west": [fz, 16 - ty, tz, 16 - fy],
        "east": [16 - tz, 16 - ty, 16 - fz, 16 - fy],
    }[face]


def resolve_model(jar, model):
    """(elementi, teksture) modela: elementi najblizeg modela u lancu koji ih ima, teksture djeteta gaze roditeljeve."""
    elements, textures = None, {}
    while model:
        data = jar.json("assets/minecraft/models/%s.json" % model.split(":")[-1])
        if data is None:
            break
        for key, value in data.get("textures", {}).items():
            textures.setdefault(key, value)
        if elements is None and "elements" in data:
            elements = data["elements"]
        model = data.get("parent")
    for _ in range(6):
        for key, value in list(textures.items()):
            if value.startswith("#"):
                textures[key] = textures.get(value[1:], value)
    return elements or [], textures


def translate_models(jar, short, keep_cull=False):
    """
    Blockstates i modeli bloka u format igre: "model" (prvi), "models" (ostali po imenu),
    "variants" ili "multipart", te popis tekstura koje se slijeva nadesno slazu u T_<Blok>.
    """
    states = jar.json("assets/minecraft/blockstates/%s.json" % short)
    names = []

    def pick(variant):
        variant = variant[0] if isinstance(variant, list) else variant
        if variant["model"] not in names:
            names.append(variant["model"])
        return variant

    for variant in states.get("variants", {}).values():
        pick(variant)
    for part in states.get("multipart", []):
        pick(part["apply"])

    atlas = []
    models = {model: translate_model(jar, model, atlas, keep_cull) for model in names}
    # Model predmeta (ikona): Minecraftov items/<id>.json, npr. gumb crta oak_button_inventory
    item_model = (jar.json("assets/minecraft/items/%s.json" % short) or {}).get("model", {}).get("model")
    icon = translate_model(jar, item_model, atlas) if item_model else models[names[0]]
    if not icon["elements"]:
        icon = None   # predmet je ravna slika (item/generated): ikona je tekstura predmeta
    if len(atlas) > 1:
        for model in models.values():
            model["textureSize"] = [16 * len(atlas), 16]

    def short_name(model):
        return model.split("/")[-1]

    # Multipart dijelove trazi po imenu, pa su tada svi modeli imenovani; inace je prvi "model"
    multipart = "multipart" in states
    if multipart:
        result = {"models": {short_name(m): models[m] for m in names}}
    else:
        result = {"model": models[names[0]]}
        if len(names) > 1:
            result["models"] = {short_name(m): models[m] for m in names[1:]}

    def apply(variant):
        out = {}
        if variant.get("x"):
            out["x"] = variant["x"]
        if variant.get("y"):
            out["yaw"] = variant["y"]
        if multipart or variant["model"] != names[0]:
            out["model"] = short_name(variant["model"])
        if variant.get("uvlock"):
            out["uvlock"] = True
        return out

    if "variants" in states:
        variants = {key: apply(pick(v)) for key, v in states["variants"].items() if key}
        if variants:
            result["variants"] = variants
    if "multipart" in states:
        parts = []
        for part in states["multipart"]:
            out = {"when": part["when"]} if "when" in part else {}
            out["apply"] = apply(pick(part["apply"]))
            parts.append(out)
        result["multipart"] = parts
    return result, {"atlas": atlas, "icon": icon}


def translate_model(jar, model, atlas, keep_cull=False):
    """Jedan Minecraftov model u format igre; teksture se dodaju u atlas, UV se pomakne na njihovo mjesto."""
    elements, textures = resolve_model(jar, model)
    out = []
    for element in elements:
        faces = {}
        for face in FACES:
            data = element.get("faces", {}).get(face)
            if data is None:
                continue
            texture = textures.get(data["texture"].lstrip("#"), data["texture"]).split(":")[-1]
            if texture not in atlas:
                atlas.append(texture)
            uv = list(data.get("uv") or default_face_uv(face, element["from"], element["to"]))
            slot = atlas.index(texture) * 16
            uv[0] += slot
            uv[2] += slot
            faces[face] = {"uv": uv}
            if data.get("rotation"):
                faces[face]["rotation"] = data["rotation"]
            # Ploha koju BlockColors boji (boja bioma, ako je blok ima)
            if "tintindex" in data:
                faces[face]["tint"] = True
            if keep_cull and "cullface" in data:
                faces[face]["cullface"] = data["cullface"]
        out_element = {"from": element["from"], "to": element["to"], "faces": faces}
        if "rotation" in element:
            rotation = element["rotation"]
            out_element["rotation"] = {"origin": rotation["origin"], "axis": rotation["axis"], "angle": rotation["angle"]}
            # BlockElementRotation.computeRescale: element se okomito na os rastegne za 1 / max(|cos|, |sin|)
            if rotation.get("rescale"):
                out_element["rotation"]["rescale"] = True
        # Svijetli dio modela (krijesnice, oko-cvijet): crta se svjetlinom light_emission bez obzira na okolinu
        if element.get("light_emission"):
            out_element["lightEmission"] = element["light_emission"]
        out.append(out_element)
    return {"elements": out}


def _matmul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]


def _translate(x, y, z):
    return [[1, 0, 0, x], [0, 1, 0, y], [0, 0, 1, z], [0, 0, 0, 1]]


def _rotation_zyx(z, y, x):
    """JOML Quaternionf.rotationZYX(z, y, x) kao matrica: Rz * Ry * Rx (ModelPart.translateAndRotate)."""
    cz, sz, cy, sy, cx, sx = math.cos(z), math.sin(z), math.cos(y), math.sin(y), math.cos(x), math.sin(x)
    rz = [[cz, -sz, 0, 0], [sz, cz, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]]
    ry = [[cy, 0, sy, 0], [0, 1, 0, 0], [-sy, 0, cy, 0], [0, 0, 0, 1]]
    rx = [[1, 0, 0, 0], [0, cx, -sx, 0], [0, sx, cx, 0], [0, 0, 0, 1]]
    return _matmul(_matmul(rz, ry), rx)


def _apply(m, v, w=1.0):
    return [m[i][0] * v[0] + m[i][1] * v[1] + m[i][2] * v[2] + m[i][3] * w for i in range(3)]


def sign_quads(part, matrix, out, texture_size=SIGN_TEXTURE_SIZE, u_offset=0, parts=None):
    """
    Cetverokuti entitetskog modela u celiji: vrhovi u Minecraftovim pikselima (0..16), UV u pikselima teksture
    (u pomaknut za u_offset kad je tekstura dio slozene). parts: samo ti izravni dijelovi korijena.
    """
    x, y, z, rx, ry, rz = part["pose"]
    matrix = _matmul(matrix, _translate(x / 16.0, y / 16.0, z / 16.0))
    if rx or ry or rz:
        matrix = _matmul(matrix, _rotation_zyx(rz, ry, rx))
    for cube in part["cubes"]:
        for face in cube:
            vertices = [_apply(matrix, [v[0] / 16.0, v[1] / 16.0, v[2] / 16.0]) for v in face["vertices"]]
            # Kocka debljine nula (lanci) ima lica bez povrsine: ne crtaju se
            a, b, c = vertices[0], vertices[1], vertices[2]
            cross = [(b[1] - a[1]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[1] - a[1]),
                     (b[2] - a[2]) * (c[0] - a[0]) - (b[0] - a[0]) * (c[2] - a[2]),
                     (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])]
            if sum(value * value for value in cross) < 1e-12:
                continue
            normal = _apply(matrix, face["normal"], 0.0)
            length = math.sqrt(sum(value * value for value in normal))
            out.append({
                "normal": [round(value / length, 5) for value in normal],
                "vertices": [[round(p * 16.0, 4) for p in position]
                             + [round(v[3] * texture_size[0] + u_offset, 4), round(v[4] * texture_size[1], 4)]
                             for position, v in zip(vertices, face["vertices"])],
            })
    for name, child in part["children"].items():
        if parts is None or name in parts:
            sign_quads(child, matrix, out, texture_size, u_offset)


def sign_models(jar, block, behavior, properties):
    """
    Modeli i stanja znaka: model za zakret 0 (SignRenderer/HangingSignRenderer.translateSign), a svako
    stanje dobiva zakret getYRotationDegrees (rotation * 22.5 ili facing.toYRot) i Minecraftov obris
    stanja iz dumpa, jer obris stojeceg znaka ostaje isti kad se znak zakrene za 22.5 stupnjeva.
    """
    by_attached, before, after, scale, texture_dir = SIGN_RENDER[behavior]
    matrix = _matmul(_matmul(_translate(*before), _translate(*after)),
                     [[scale, 0, 0, 0], [0, -scale, 0, 0], [0, 0, -scale, 0], [0, 0, 0, 1]])
    models = {}
    for attached, name in by_attached.items():
        quads = []
        sign_quads(jar.entity_models[name], matrix, quads)
        models[attached] = {"textureSize": list(SIGN_TEXTURE_SIZE), "quads": quads}

    to_y_rot = {"south": 0, "west": 90, "north": 180, "east": 270}   # Direction.toYRot
    variants = {}
    for state in block["states"]:
        values = dict(part.split("=") for part in state["state"].split(",") if part)
        if values.get("waterlogged") == "true":
            continue
        key = ",".join("%s=%s" % (k, values[k]) for k in properties if k in values)
        yaw = int(values["rotation"]) * 22.5 if "rotation" in values else to_y_rot[values["facing"]]
        boxes = state["shape"]
        # Obris je jedna kutija: zidni viseci znak u Minecraftu ima dvije (ploca i greda), ovdje kutiju oko obje
        shape = [min(b[i] for b in boxes) for i in range(3)] + [max(b[i] for b in boxes) for i in range(3, 6)]
        variant = {"yaw": yaw, "shape": shape}
        if values.get("attached") == "true":
            variant["model"] = "middle"
        variants[key] = variant
    result = {"model": models[None if None in models else "false"], "variants": variants}
    if "true" in models:
        result["models"] = {"middle": models["true"]}
    # Tekst se crta istim pomacima i zakretom kao model, pa zatim svojim pomakom i mjerilom
    kind = "hanging" if "Hanging" in behavior else "sign"
    text = dict(SIGN_TEXT[kind], renderOrigin=list(before), renderOffset=list(after))
    text["editTitle"] = jar.lang[SIGN_TEXT[kind]["editTitle"]]
    if kind == "hanging":
        # HangingSignEditScreen crta textures/gui/hanging_signs/<drvo>.png umjesto modela
        text["guiTexture"] = "T_HangingSignGui_" + camel(block["woodType"]["name"])
        jar.sign_gui_textures[text["guiTexture"]] = "gui/hanging_signs/" + block["woodType"]["name"]
    result["sign"] = text
    return result, {"atlas": [texture_dir + block["woodType"]["name"]], "icon": None}


def chest_models(jar, block, properties):
    """
    Modeli i stanja skrinje. Za svaku vrstu (type single, left, right) tri modela: cijela zatvorena skrinja,
    samo donji dio (stanje lid=open: poklopac tada crta AVoxelWorld kao zaseban mesh koji se otvara) i
    poklopac s bravom u zatvorenom polozaju. Svojstvo lid nije Minecraftovo: govori je li poklopac podignut.
    Teksture tri vrste slazu se slijeva nadesno u T_Chest.
    """
    identity = _translate(0.0, 0.0, 0.0)
    kinds = chest_kinds(block["id"].split(":")[-1]) if "id" in block else CHEST_KINDS
    size = [CHEST_TEXTURE_SIZE * len(kinds), CHEST_TEXTURE_SIZE]
    models = {}
    pivot = None
    for slot, (kind, _texture) in enumerate(kinds):
        root = jar.entity_models["chest_" + kind]
        for suffix, parts in (("", ("bottom", "lid", "lock")), ("_open", ("bottom",)), ("_lid", ("lid", "lock"))):
            quads = []
            sign_quads(root, identity, quads, (CHEST_TEXTURE_SIZE, CHEST_TEXTURE_SIZE), slot * CHEST_TEXTURE_SIZE, parts)
            models[kind + suffix] = {"textureSize": size, "quads": quads}
        lid = root["children"]["lid"]["pose"]
        if root["children"]["lock"]["pose"] != lid or any(lid[3:]):
            sys.exit("chest_%s: brava se ne okrece oko iste tocke kao poklopac" % kind)
        pivot = lid[:3]

    to_y_rot = {"south": 0, "west": 90, "north": 180, "east": 270}   # Direction.toYRot
    variants, collision = {}, {}
    for state in block["states"]:
        values = dict(part.split("=") for part in state["state"].split(",") if part)
        if values.get("waterlogged") == "true":
            continue
        boxes = state["shape"]
        shape = [min(b[i] for b in boxes) for i in range(3)] + [max(b[i] for b in boxes) for i in range(3, 6)]
        for lid in properties["lid"]:
            values["lid"] = lid
            key = ",".join("%s=%s" % (k, values[k]) for k in properties)
            model = values["type"] + ("_open" if lid == "open" else "")
            variant = {"yaw": to_y_rot[values["facing"]], "shape": shape}
            if model != "single":
                variant["model"] = model
            variants[key] = variant
            collision[key] = state["collision"]
    result = {"model": models.pop("single"), "models": models, "variants": variants, "collision": collision,
              "chestLidPivot": pivot}
    return result, {"atlas": [texture for _kind, texture in kinds], "icon": result["model"]}


def pot_models(jar, block, properties):
    """
    Model i stanja ukrasne posude: oba sloja DecoratedPotRendera u jednom modelu, teksture slojeva slozene
    slijeva nadesno u T_DecoratedPot. Zakret stanja je facing.toYRot - 180 (renderer zakrece za 180 - toYRot).
    """
    identity = _translate(0.0, 0.0, 0.0)
    size = [sum(layer[2] for layer in POT_LAYERS), max(layer[2] for layer in POT_LAYERS)]
    quads, offset = [], 0
    for name, _texture, layer_size in POT_LAYERS:
        sign_quads(jar.entity_models[name], identity, quads, (layer_size, layer_size), offset)
        offset += layer_size
    to_y_rot = {"south": 0, "west": 90, "north": 180, "east": 270}   # Direction.toYRot
    variants = {}
    for state in block["states"]:
        values = dict(part.split("=") for part in state["state"].split(",") if part)
        if values.get("waterlogged") == "true":
            continue
        key = ",".join("%s=%s" % (k, values[k]) for k in properties)
        boxes = state["shape"]
        shape = [min(b[i] for b in boxes) for i in range(3)] + [max(b[i] for b in boxes) for i in range(3, 6)]
        variants[key] = {"yaw": (to_y_rot[values["facing"]] + 180) % 360, "shape": shape}
    model = {"textureSize": size, "quads": quads}
    return {"model": model, "variants": variants}, {"atlas": [layer[1] for layer in POT_LAYERS], "icon": model}


def _rotate_quads_y(quads, degrees):
    """Cetverokuti zakrenuti oko okomite osi kroz sredinu celije: obrat zakreta y iz blockstates JSON-a za degrees."""
    angle = math.radians(degrees)
    c, s = round(math.cos(angle), 6), round(math.sin(angle), 6)
    out = []
    for quad in quads:
        nx, ny, nz = quad["normal"]
        vertices = [[round(8 + (x - 8) * c + (z - 8) * s, 4), y, round(8 - (x - 8) * s + (z - 8) * c, 4), u, v]
                    for x, y, z, u, v in quad["vertices"]]
        out.append({"normal": [round(nx * c + nz * s, 5), ny, round(-nx * s + nz * c, 5)], "vertices": vertices})
    return out


def bell_models(jar, block, properties):
    """
    Modeli i stanja zvona (dio 9e). Okvir je Minecraftov model iz blockstates JSON-a (bell_floor, bell_ceiling, bell_wall,
    bell_between_walls), a tijelo crta BellRenderer iz BellModel bez zakreta po smjeru (provjereno u bytecodeu). Za svaki
    okvir i zakret jedan model s tijelom, kojem je tijelo zakrenuto natrag da u svijetu ostane nezakrenuto, i jedan bez
    tijela (stanje shaking=true: tijelo tada crta AVoxelWorld kao zaseban mesh koji se ljulja). Model "body" je samo
    tijelo. Svojstvo shaking nije Minecraftovo. Teksture okvira slazu se slijeva nadesno, a tijelo (32 x 32) je zadnje.
    """
    states = jar.json("assets/minecraft/blockstates/bell.json")["variants"]
    atlas = []
    frames = {}
    for variant in states.values():
        name = variant["model"].split("/")[-1]
        if name not in frames:
            frames[name] = translate_model(jar, variant["model"], atlas)["elements"]
    slot = 16 * len(atlas)
    size = [slot + BELL_TEXTURE_SIZE, BELL_TEXTURE_SIZE]
    root = jar.entity_models["bell_body"]
    body = []
    sign_quads(root, _translate(0.0, 0.0, 0.0), body, (BELL_TEXTURE_SIZE, BELL_TEXTURE_SIZE), slot)
    pose = root["children"]["bell_body"]["pose"]
    if any(pose[3:]):
        sys.exit("bell_body: tijelo zvona ima zakret u mirovanju")

    models = {"body": {"textureSize": size, "quads": body}}
    for name, elements in frames.items():
        models[name] = {"textureSize": size, "elements": elements}
    variants, collision = {}, {}
    for state in block["states"]:
        values = dict(part.split("=") for part in state["state"].split(",") if part)
        source = states["attachment=%s,facing=%s" % (values["attachment"], values["facing"])]
        frame, yaw = source["model"].split("/")[-1], source.get("y", 0)
        whole = "%s_y%d" % (frame, yaw)
        if whole not in models:
            models[whole] = {"textureSize": size, "elements": frames[frame], "quads": _rotate_quads_y(body, yaw)}
        boxes = state["shape"]
        shape = [min(b[i] for b in boxes) for i in range(3)] + [max(b[i] for b in boxes) for i in range(3, 6)]
        for shaking in properties["shaking"]:
            values["shaking"] = shaking
            key = ",".join("%s=%s" % (k, values[k]) for k in properties)
            variants[key] = {"model": frame if shaking == "true" else whole, "yaw": yaw, "shape": shape}
            collision[key] = state["collision"]
    default = variants[",".join("%s=%s" % (k, v[0]) for k, v in properties.items())]["model"]
    for variant in variants.values():
        if variant["model"] == default:
            del variant["model"]
    result = {"model": models.pop(default), "models": models, "variants": variants, "collision": collision,
              "bellPivot": pose[:3]}
    return result, {"atlas": atlas + [BELL_TEXTURE], "icon": None}


def skull_models(jar, block, short, behavior, properties):
    """
    Model i stanja glave mobova (dio 9f), po SkullBlockRenderer.submitSkull: stojeca glava pomak (0.5, 0, 0.5), zidna
    (0.5 - stepX * 0.25, 0.25, 0.5 - stepZ * 0.25) od facing, pa mjerilo (-1, -1, 1) i zakret glave oko y za
    rotationDegrees (SkullModel.setupAnim). Mjerilo (-1, -1, 1) je zakret za 180 oko z, pa je zakret glave u svijetu
    -rotationDegrees: isto sto i yaw znaka. rotationDegrees je rotation * 22.5 za stojecu i facing.getOpposite().toYRot
    za zidnu (extractRenderState), pa je model zidne glave sagraden za facing=north (yaw 0) i ostali smjerovi ga zakrecu.
    """
    layer, texture, size = SKULL_KINDS[short.split("_")[0]]
    offset = (0.5, 0.0, 0.5) if behavior == "Skull" else (0.5, 0.25, 0.75)
    matrix = _matmul(_translate(*offset), [[-1, 0, 0, 0], [0, -1, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]])
    quads = []
    sign_quads(jar.entity_models[layer], matrix, quads, size)
    model = {"textureSize": list(size), "quads": quads}

    opposite_y_rot = {"north": 0, "east": 90, "south": 180, "west": 270}   # facing.getOpposite().toYRot
    variants = {}
    for state in block["states"]:
        values = dict(part.split("=") for part in state["state"].split(",") if part)
        key = ",".join("%s=%s" % (k, values[k]) for k in properties if k in values)
        yaw = int(values["rotation"]) * 22.5 if "rotation" in values else opposite_y_rot[values["facing"]]
        boxes = state["shape"]
        shape = [min(b[i] for b in boxes) for i in range(3)] + [max(b[i] for b in boxes) for i in range(3, 6)]
        variants[key] = {"yaw": yaw, "shape": shape}
    if behavior != "Skull":
        return {"model": model, "variants": variants}, {"atlas": [texture], "icon": None}
    # Ikona: SkullSpecialRenderer crta glavu s yRot 180 (lice na jug), a template_skull u gui ima zakret [30, 45, 0] kao
    # skrinja (lice lijevo), pomak 3 piksela gore i mjerilo 1 umjesto 0.625 bloka. Ikona kocke je blok u mjerilu 0.625,
    # pa se glava oko sredista bloka poveca za 1 / 0.625 i digne za 3 / 0.625 piksela
    grow = 1.0 / 0.625
    icon_quads = []
    for quad in _rotate_quads_y(quads, 180):
        vertices = [[round(8 + (x - 8) * grow, 4), round(8 + (y - 8) * grow + 3 * grow, 4), round(8 + (z - 8) * grow, 4), u, v]
                    for x, y, z, u, v in quad["vertices"]]
        icon_quads.append({"normal": quad["normal"], "vertices": vertices})
    icon = {"textureSize": list(size), "quads": icon_quads}
    return {"model": model, "variants": variants}, {"atlas": [texture], "icon": icon}


def build_font(jar):
    """
    Font.json: slova Minecraftovih bitmap fontova, po BitmapProvider.Definition.load (provjereno u
    bytecodeu). Celija je slika / broj znakova u retku i stupcu, mjerilo = height / visina celije,
    sirina slova je zadnji stupac celije s alfom razlicitom od 0 (getActualGlyphWidth), pomak
    pisaca (int)(0.5 + sirina * mjerilo) + 1. Slovo se crta od x 0 do celija * mjerilo i od y
    7 - ascent (GlyphBitmap.getTop) do toga plus visina celije * mjerilo. Prvi izvor koji ima znak
    pobjeduje (FontSet). Vraca opis atlasa za uvoz.
    """
    import png_util
    providers = []
    for provider in minecraft_data.read_json(jar.jar, "assets/minecraft/font/default.json")["providers"]:
        if provider["type"] == "reference":
            providers += minecraft_data.read_json(jar.jar, "assets/minecraft/font/%s.json"
                                                  % provider["id"].split(":")[-1])["providers"]
        else:
            providers.append(provider)
    space, glyphs, sheets = {}, {}, []
    atlas_width, atlas_y = 0, 0
    for provider in providers:
        if provider["type"] == "space":
            for char, advance in provider["advances"].items():
                space.setdefault(char, advance)
            continue
        if provider["type"] != "bitmap":
            continue
        name = provider["file"].split(":")[-1].replace(".png", "")
        width, height, rgba = png_util.decode_png(jar.jar.read("assets/minecraft/textures/" + name + ".png"))
        rows = provider["chars"]
        cell_w, cell_h = width // len(rows[0]), height // len(rows)
        scale = provider.get("height", 8) / float(cell_h)
        top = 7 - provider["ascent"]
        for row, chars in enumerate(rows):
            for column, char in enumerate(chars):
                if char == "\u0000" or char in glyphs or char in space:
                    continue
                actual = 0
                for x in range(cell_w - 1, -1, -1):
                    if any(rgba[((row * cell_h + y) * width + column * cell_w + x) * 4 + 3]
                           for y in range(cell_h)):
                        actual = x + 1
                        break
                glyphs[char] = [ord(char), column * cell_w, atlas_y + row * cell_h, cell_w, cell_h,
                                round(cell_w * scale, 4), top, round(top + cell_h * scale, 4),
                                int(0.5 + actual * scale) + 1]
        sheets.append({"texture": name, "y": atlas_y, "width": width, "height": height})
        atlas_width = max(atlas_width, width)
        atlas_y += height
    # Popisi po kodu znaka, ne objekti po znaku: Unrealov FJsonObject kljuceve ne razlikuje po velikom slovu
    write_json(FONT_JSON, {
        "atlasSize": [atlas_width, atlas_y],
        # [kod znaka, pomak]
        "space": [[ord(char), advance] for char, advance in space.items()],
        # [kod znaka, u, v, sirina celije, visina celije (pikseli atlasa), desni rub, gornji rub, donji rub, pomak]
        "glyphs": sorted(glyphs.values()),
    })
    return {"width": atlas_width, "height": atlas_y, "sheets": sheets}


def state_collision(block, properties):
    """Minecraftova kolizija svakog stanja (kutije u pikselima) po kljucu stanja igre; waterlogged=true se preskace."""
    result = {}
    for state in block["states"]:
        values = dict(part.split("=") for part in state["state"].split(",") if part)
        if values.get("waterlogged") == "true":
            continue
        key = ",".join("%s=%s" % (k, values[k]) for k in properties if k in values)
        result[key] = state["collision"]
    return result


def center_support(block, properties):
    """Block.canSupportCenter donje i gornje stranice po kljucu stanja igre ("du", npr. "10" = samo donja), kad se
    mijenja sa stanjem (fenjer, lanac po osi, stepenice, poklopci); inace None. Svojstva koja igra nema uzimaju se iz
    zadanog stanja; waterlogged=true se preskace."""
    default = next((s for s in block["states"] if s.get("default")), block["states"][0])
    default_values = dict(part.split("=") for part in default["state"].split(",") if part)
    result = {}
    for state in block["states"]:
        values = dict(part.split("=") for part in state["state"].split(",") if part)
        if values.get("waterlogged") == "true" or any(values[k] != default_values[k] for k in values
                                                       if k not in properties and k != "waterlogged"):
            continue
        # Svojstvo koje Minecraft nema (lid skrinje, shaking zvona) ne mijenja oslonac: kljuc za svaku vrijednost
        keys = [""]
        for k in properties:
            choices = [values[k]] if k in values else properties[k]
            keys = [(key + "," if key else "") + "%s=%s" % (k, choice) for key in keys for choice in choices]
        for key in keys:
            result[key] = state.get("center", "00")[:2]
    return result if len(set(result.values())) > 1 else None


def use_sounds(block):
    """(dogadaj ukljucivanja, iskljucivanja) desnog klika ili None"""
    for cls in block["class"]:
        spec = USE_SOUNDS.get(cls)
        if spec:
            source, on, off = spec
            if source is None:
                return on, off
            if source in block:
                return block[source][on], block[source][off]
            return None
    return None


def plant_shape(entry, block):
    """
    Obris biljke iz dumpa (getShape; niska trava 13 piksela, cvijet 10), ne kutija oko modela. Isti u svim
    stanjima ide na blok, inace na svaku varijantu (sadnica mangrove po dobi). Vise kutija (azaleja) -> kutija oko njih.
    """
    def union(boxes):
        return [min(b[i] for b in boxes) for i in range(3)] + [max(b[i] for b in boxes) for i in range(3, 6)]

    states = [s for s in block["states"] if "waterlogged=true" not in s["state"]]
    shapes = {tuple(union(s["shape"])) for s in states if s["shape"]}
    if len(shapes) == 1:
        entry["shape"] = list(shapes.pop())
        return
    for key, variant in entry.get("variants", {}).items():
        wanted = set(key.split(","))
        state = next((s for s in states if wanted <= set(s["state"].split(","))), None)
        if state and state["shape"]:
            variant["shape"] = union(state["shape"])


def state_shapes(block, properties):
    """Obris svakog stanja iz dumpa (getShape) kao jedna kutija oko njegovih kutija, po kljucu stanja igre."""
    result = {}
    for state in block["states"]:
        values = dict(part.split("=") for part in state["state"].split(",") if part)
        if values.get("waterlogged") == "true" or not state["shape"]:
            continue
        boxes = state["shape"]
        key = ",".join("%s=%s" % (k, values[k]) for k in properties if k in values)
        result[key] = [min(b[i] for b in boxes) for i in range(3)] + [max(b[i] for b in boxes) for i in range(3, 6)]
    return result


def int_range(provider):
    """IntProvider iz jara -> [najmanje, najvise] (constant ili uniform)"""
    if isinstance(provider, int):
        return [provider, provider]
    if provider.get("type") == "minecraft:uniform":
        return [provider["min_inclusive"], provider["max_inclusive"]]
    sys.exit("Nepoznat IntProvider: %s" % provider)


def state_of(data):
    """BlockState iz jara ({"Name", "Properties"}) -> {"block", "properties"} igre"""
    out = {"block": camel(data["Name"])}
    if data.get("Properties"):
        out["properties"] = data["Properties"]
    return out


def bonemeal_feature(jar, feature_id):
    """
    VegetationPatchFeature iz configured_feature (dio 6d): podloga iz ground_state na stupcima kvadra xz_radius,
    vegetacija (simple_block s weighted_state_provider) na vegetation_chance stupaca. Bytecode je provjeren
    za vegetation_patch s povrsinom floor; drugo se ne prevodi.
    """
    feature = jar.json("data/minecraft/worldgen/configured_feature/%s.json" % feature_id)
    config = feature["config"]
    if feature["type"] != "minecraft:vegetation_patch" or config["surface"] != "floor":
        sys.exit("%s: nije vegetation_patch na podu" % feature_id)
    if config["ground_state"]["type"] != "minecraft:simple_state_provider":
        sys.exit("%s: ground_state nije simple_state_provider" % feature_id)
    vegetation = jar.json("data/minecraft/worldgen/configured_feature/%s.json" % config["vegetation_feature"]["feature"].split(":")[-1])
    to_place = vegetation["config"]["to_place"]
    if vegetation["type"] != "minecraft:simple_block" or to_place["type"] != "minecraft:weighted_state_provider" or config["vegetation_feature"]["placement"]:
        sys.exit("%s: vegetacija nije simple_block s weighted_state_provider" % feature_id)
    return {
        "type": "Feature",
        "ground": state_of(config["ground_state"]["state"])["block"],
        "replaceable": config["replaceable"].lstrip("#").split(":")[-1],
        "depth": int_range(config["depth"]),
        "extraBottomBlockChance": config["extra_bottom_block_chance"],
        "extraEdgeColumnChance": config["extra_edge_column_chance"],
        "verticalRange": config["vertical_range"],
        "xzRadius": int_range(config["xz_radius"]),
        "vegetationChance": config["vegetation_chance"],
        "vegetation": [dict(state_of(e["data"]), weight=e["weight"]) for e in to_place["entries"]],
    }


def split_by_cullface(models):
    """
    Model korijenja mangrove (MangroveRootsBlock) po cullface: elementi bez njega su jezgra, a tanke plohe na rubu
    bloka (cullface north, ...) idu u model svoje stranice, koji se crta dok je svojstvo te stranice true.
    """
    model = models["model"]
    core, sides = [], {}
    for element in model["elements"]:
        culls = {face.pop("cullface", None) for face in element["faces"].values()}
        if culls == {None}:
            core.append(element)
        elif len(culls) == 1:
            sides.setdefault(culls.pop(), []).append(element)
        else:
            sys.exit("element s vise cullface: %s" % element)
    base = {k: v for k, v in model.items() if k != "elements"}
    result = {"models": {"core": dict(base, elements=core)}, "multipart": [{"apply": {"model": "core"}}]}
    for side in FACES:
        if side in sides:
            result["models"][side] = dict(base, elements=sides[side])
            result["multipart"].append({"when": {side: "true"}, "apply": {"model": side}})
    return result


def block_entry(jar, block_id, block, item_name, sound_group):
    name = camel(block_id)
    short = block_id.split(":")[-1]
    state = next((s for s in block["states"] if s.get("default")), block["states"][0])
    entry = {
        "blockType": name,
        "dropItemType": item_name,
        "placeableFromItem": item_name,
        "timeToDestroy": round(block["hardness"] * 1.5, 4) if block["hardness"] >= 0 else -1,
    }
    # Blok bez predmeta (mladica bambusa, tijelo spiljske vrieze) ili ciji predmet postavlja drugi blok (stabljika
    # velikog kapljicastog lista): predmet ga ne postavlja; sto ispada kaze tablica plijena
    item = jar.registry_items.get(block["item"], {})
    if block["item"] == "minecraft:air":
        entry["dropItemType"] = "None"
        entry["placeableFromItem"] = "None"
    elif item.get("block") != block_id:
        entry["placeableFromItem"] = "None"
    # Alat i razinu ne pise blok: pravila alata citaju oznake mineable i incorrect_for_*_tool (TOOL_RULE_TAGS)
    if state["requiresTool"]:
        entry["requiresTool"] = True
    entry["soundGroup"] = sound_group
    entry["displayName"] = jar.lang.get("block.minecraft." + short, name)
    # Blok koji reagira na nasumicni tick (snijeg se topi)
    if state["randomTicks"]:
        entry["randomTicks"] = True
    entry["material"] = MATERIAL.format(name)
    # BlockBehaviour.canBeReplaced (trava): predmet postavljen na nju ili kraj nje zauzme njeno mjesto
    if state["replaceable"]:
        entry["replaceable"] = True
    # Nasumicni pomak modela po polozaju (OffsetType); obris ga prati samo kad ga getShape pomakne (cvijet)
    if "offset" in block:
        entry["offset"] = {k: v for k, v in block["offset"].items() if k != "samples"}
        if block.get("shapeOffset"):
            entry["shapeOffset"] = True
    if state["light"]:
        entry["lightLevel"] = state["light"]
    # Trenje bloka (BlockBehaviour.Properties.friction; zadano 0.6): kretanje po njemu (LivingEntity.travel), sluz 0.8
    if block.get("friction", 0.6) != 0.6:
        entry["friction"] = round(block["friction"], 4)
    # Prozirna kocka (staklo): ne sakriva susjede; propusta svjetlo ako mu je lightBlock 0
    if not state["occlude"]:
        entry["fullCube"] = False
        entry["translucent"] = True
        if state["lightBlock"] == 0:
            entry["blocksLight"] = False

    # AxeItem.STRIPPABLES: deblo i drvo -> oguljena inacica (provjereno u jaru: isto pravilo imena)
    if "minecraft:stripped_" + short in jar.registry_blocks and not short.startswith("stripped_"):
        entry["strippedBlock"] = camel("stripped_" + short)
    # Bakar (dio 9a): stupanj oksidacije i sljedeci stupanj (ChangeOverTimeBlock, WeatheringCopper.NEXT_BY_BLOCK) i
    # inacica s voskom (HoneycombItem.WAXABLES); struganje sjekirom ide obrnutim smjerom tih tablica
    if "weathering" in block:
        weathering = block["weathering"]
        entry["weathering"] = {"age": weathering["age"], "chance": weathering["chance"]}
        if "next" in weathering:
            entry["weathering"]["next"] = camel(weathering["next"])
    if "waxed" in block:
        entry["waxedBlock"] = camel(block["waxed"])
    if base_class(block) in BONEMEAL:
        entry["bonemeal"] = BONEMEAL[base_class(block)](short)
    if short in BONEMEAL_FEATURES:
        entry["bonemeal"] = bonemeal_feature(jar, BONEMEAL_FEATURES[short])
    if short in SHEARS_CARVE:
        entry["shearsCarve"] = camel(SHEARS_CARVE[short])

    # Blok s modelom (ploca, tepih, gumb, lanac): stanja i modeli iz jara, svojstva po zadanom stanju
    behavior = MODEL_BEHAVIORS.get(base_class(block))
    if behavior:
        defaults = dict(part.split("=") for part in state["state"].split(",") if part)
        entry.pop("translucent", None)
        entry.pop("blocksLight", None)
        # ItemBlockRenderTypes u 1.21.11: svako staklo i staklena ploca su u sloju TRANSLUCENT, a i blok sluzi
        if "glass" in short or base_class(block) == "SlimeBlock":
            entry["translucent"] = True
        entry["behavior"] = behavior
        entry["fullCube"] = False
        # LightEngine oduzima max(1, lightBlock): lightBlock 1 (paucina, sluz, lisce) propusta svjetlo kao zrak
        entry["blocksLight"] = state["lightBlock"] > 1
        entry["sturdy"] = state["sturdy"] == "111111"
        # BaseTorchBlock.canSurvive: canSupportCenter gornje stranice ("center" iz dumpa, redom down, up, ...)
        if state.get("center", "00")[1] == "1":
            entry["supportsCenter"] = True
        if not state["collision"]:
            entry["collision"] = False
        if "setType" in block and behavior in ("Door", "Trapdoor"):
            entry["openByHand"] = block["setType"]["canOpenByHand"]
        if "ticksToStayPressed" in block:
            entry["pressTicks"] = block["ticksToStayPressed"]
        # TorchBlock.flameParticle: bakrena baklja ima zeleni plamen (copper_fire_flame, isti FlameParticle)
        if block.get("flameParticle", "minecraft:flame") != "minecraft:flame":
            entry["flameParticle"] = block["flameParticle"].split(":")[-1]
        properties = {k: sorted(v, key=lambda value: value != defaults.get(k))
                      for k, v in block["properties"].items() if k != "waterlogged"}
        if properties:
            entry["properties"] = properties
        if behavior in STATE_COLLISION:
            entry["collision"] = state_collision(block, properties)
        if short in GRASS_TINTS:
            entry["biomeTint"] = "grass"
        elif short in MODEL_TINTS:
            entry["biomeTint"] = MODEL_TINTS[short]
        # GlowLichenBlock.emission(7): svjetlo 7 dok ima ijednu stranicu, a lisaj bez stranica ne postoji
        # Grumen smole ima lightBlock 1, a LightEngine oduzima max(1, lightBlock): svjetlo prolazi kao kroz zrak
        if behavior == "Multiface":
            entry["lightLevel"] = max(s["light"] for s in block["states"])
            entry["blocksLight"] = state["lightBlock"] > 1
            if not entry["lightLevel"]:
                del entry["lightLevel"]
        if behavior in ("Vegetation", "MangrovePropagule", "Eyeblossom", "DoublePlant"):
            also = VEGETATION_ALSO_ON.get(base_class(block))
            if also:
                entry["placeOn"] = [camel(b) for b in also]
            if base_class(block) in VEGETATION_TAG:
                entry["placeOnTag"] = VEGETATION_TAG[base_class(block)]
            # Azaleja ima koliziju (grm), ostale biljke ne
            if state["collision"]:
                entry["collision"] = state_collision(block, properties)
        # ScaffoldingBlock.getCollisionShape ovisi o liku (iznad skele, Shift), pa blok nema kolizije
        # u svijetu, a kutiju za nisan zadrzava; pod pod nogama racuna UVoxelCharacterMovement
        if behavior == "Scaffolding":
            entry["collision"] = {key: [] for key in state_collision(block, properties)}
        # HugeMushroomBlock: puna neprozirna kocka (occlude u dumpu), stranice po susjedima istog bloka
        if behavior == "HugeMushroom":
            entry["fullCube"] = True
        # MangroveRootsBlock: svjetlo prolazi kao kroz lisce (lightBlock 1); plohe na rubu bloka po svojstvima stranica
        # (Block.shouldRenderFace s cullface i MangroveRootsBlock.skipRendering), koja nisu Minecraftova stanje bloka
        if behavior == "MangroveRoots":
            entry["blocksLight"] = state["lightBlock"] > 1
            models, textures = translate_models(jar, short, keep_cull=True)
            entry.update(split_by_cullface(models))
            entry["properties"] = {side: ["true", "false"] for side in FACES}
            entry["atlas"] = textures
            return entry
        # Svjetlo po stanju (spiljske vrijeze s bobicama 14, CaveVines.emission): uz varijantu cija stanja svijetle
        lights = {s["light"] for s in block["states"]}
        if len(lights) > 1 and behavior != "Multiface":
            entry.pop("lightLevel", None)
        if behavior == "Bamboo":
            entry["collision"] = {key: BAMBOO_COLLISION for key in state_collision(block, properties)}
        # Skrinja i bacva (dio 7a): 27 polja, desni klik otvara prozor spremnika (ChestMenu). Svjetlo prolazi kroz skrinju
        # kao kroz zrak (lightBlock 1, kao lisce); bacva je puna neprozirna kocka.
        if behavior in ("Chest", "Barrel"):
            entry["containerSize"] = 27
        if behavior == "Chest":
            entry["blocksLight"] = state["lightBlock"] > 1
            entry["properties"]["lid"] = ["closed", "open"]
            models, textures = chest_models(jar, dict(block, id=block_id), entry["properties"])
            entry.update(models)
            entry["atlas"] = textures
            return entry
        if behavior == "Barrel":
            entry["fullCube"] = True
        # Zvono (dio 9e): desni klik po pravoj strani zazvoni (BellBlock.onHit), tijelo se ljulja 50 tickova
        if behavior == "Bell":
            entry["properties"]["shaking"] = ["false", "true"]
            models, textures = bell_models(jar, block, entry["properties"])
            entry.update(models)
            entry["atlas"] = textures
            return entry
        # Polica (dio 7e): tri polja (ShelfBlockEntity), desni klik zamijeni predmet iz ruke s poljem pod nisanom.
        # Svjetlo prolazi kao kroz skrinju (lightBlock 1).
        if behavior == "Shelf":
            entry["containerSize"] = 3
            entry["blocksLight"] = state["lightBlock"] > 1
        # Ukrasna posuda (dio 7e): jedno polje (DecoratedPotBlockEntity) koje prima jednu hrpu, model iz renderera
        if behavior == "DecoratedPot":
            entry["containerSize"] = 1
            entry["blocksLight"] = state["lightBlock"] > 1
            entry["shatterTools"] = jar.item_tag("breaks_decorated_pots")
            entry["crackedSoundGroup"] = snake_of_sound(POT_CRACKED_SOUND)
            models, textures = pot_models(jar, block, entry["properties"])
            entry.update(models)
            entry["atlas"] = textures
            return entry
        # Visoka pec i dimilica: puna neprozirna kocka s tri polja i prozorom peci, kao rucno pisana pec
        if behavior == "Furnace":
            entry["fullCube"] = True
            entry["containerSize"] = 3
            entry["recipeType"] = FURNACE_RECIPE_TYPES[base_class(block)]
        # Tegla (dio 7d): blok biljke koju drzi (FlowerPotBlock.potted); prazna tegla ga nema
        if behavior == "FlowerPot" and block["potted"] != "minecraft:air":
            entry["pottedPlant"] = camel(block["potted"])
        # Rezac kamena (dio 7c): smjer kao glazirana terakota (Facing), a desni klik otvara StonecutterMenu (ponasanje
        # Stonecutter); blok nema sadrzaj, ulaz se pri zatvaranju vraca igracu
        if base_class(block) == "StonecutterBlock":
            entry["behavior"] = "Stonecutter"
        # Glave mobova (dio 9f): zidna se ne postavlja sama, predmet je nosi kao wallBlock (StandingAndWallBlockItem).
        # Svjetlo prolazi kao kroz zrak (lightBlock 0), a glava ne otpada kad nestane blok uz nju (nema canSurvive)
        if behavior in ("Skull", "WallSkull"):
            if behavior == "WallSkull":
                entry["placeableFromItem"] = "None"
            models, textures = skull_models(jar, block, short, behavior, properties)
            entry.update(models)
            entry["atlas"] = textures
            return entry
        if behavior in SIGN_RENDER:
            # Zidni znak se ne postavlja sam: predmet postavlja stojeci (ili stropni) i nosi zidni kao wallBlock
            if behavior in ("WallSign", "WallHangingSign"):
                entry["placeableFromItem"] = "None"
            models, textures = sign_models(jar, block, behavior, properties)
            entry.update(models)
            entry["atlas"] = textures
            return entry
        models, textures = translate_models(jar, short)
        entry.update(models)
        entry["atlas"] = textures
        if len(lights) > 1 and behavior != "Multiface":
            for key, variant in entry.get("variants", {}).items():
                wanted = set(key.split(","))
                light = max(s["light"] for s in block["states"] if wanted <= set(s["state"].split(",")))
                if light:
                    variant["lightLevel"] = light
        # Obris iz dumpa i za rezac kamena: Block.column(16, 0, 9), a pila u modelu seze do vrha bloka
        # Paucina: obris je puna kocka (Block.getShape), a krizni model je uzi
        if behavior in PLANT_BEHAVIORS or behavior in ("FlowerPot", "Torch", "WallTorch", "Cobweb") or base_class(block) in ("StonecutterBlock", "HeavyCoreBlock"):
            plant_shape(entry, block)
        if behavior in STATE_SHAPE_BEHAVIORS:
            entry["stateShapes"] = state_shapes(block, properties)
        return entry

    # LeavesBlock: kocka s izrezanim pikselima i stanjem koje ne mijenja izgled (udaljenost do debla,
    # postavio igrac). Svjetlo prolazi kao kroz zrak: LightEngine oduzima max(1, lightBlock), a lisce ima 1.
    # Susjede sakriva kao i dosad hrastovo lisce (Minecraft ih s "fancy" grafikom crta).
    if "LeavesBlock" in block["class"]:
        defaults = dict(part.split("=") for part in state["state"].split(",") if part)
        entry.pop("fullCube", None)
        entry.pop("translucent", None)
        entry["blocksLight"] = False
        entry["sturdy"] = False
        entry["masked"] = True
        entry["behavior"] = "Leaves"
        entry["properties"] = {k: sorted(v, key=lambda value: value != defaults.get(k))
                               for k, v in block["properties"].items() if k in ("distance", "persistent")}
        if short in LEAF_TINTS:
            entry["biomeTint"] = LEAF_TINTS[short]
        return entry

    # Stvaratelj (dio 7f): kocka s izrezanim pikselima. Model cube_all_inner_faces ima i unutarnje plohe sa zrcaljenim
    # UV-om, sto je isto sto i dvostrani masked materijal. Ne sakriva susjede (occlude false), svjetlo prolazi kao kroz
    # lisce (lightBlock 1); vrstu stvorenja i kasnjenje nosi sadrzaj bloka (SpawnerBlockEntity, BaseSpawner)
    if base_class(block) == "SpawnerBlock":
        entry.pop("translucent", None)
        entry["fullCube"] = False
        entry["blocksLight"] = state["lightBlock"] > 1
        entry["masked"] = True
        entry["behavior"] = "Spawner"
        return entry

    # Bakrena resetka (dio 9a): kocka s izrezanim pikselima (ItemBlockRenderTypes: CUTOUT), ne sakriva susjede i
    # propusta svjetlo (occlude false, lightBlock 0)
    if "WaterloggedTransparentBlock" in block["class"]:
        entry.pop("translucent", None)
        entry["fullCube"] = False
        entry["blocksLight"] = state["lightBlock"] > 0
        entry["masked"] = True
        return entry

    # Gramofon (dio 7e): kocka s jednim poljem (JukeboxBlockEntity) i svojstvom has_record, koje ne mijenja izgled
    if base_class(block) == "JukeboxBlock":
        entry["behavior"] = "Jukebox"
        entry["containerSize"] = 1
        entry["properties"] = {"has_record": ["false", "true"]}
        return entry

    # Stanja koja mijenjaju izgled: os stupa i smjer glazirane terakote
    # Stanje 0 je ono koje svijet upisuje bez stanja: zadana vrijednost ide prva (deblo axis=y)
    # FallingBlock (pijesak, crveni pijesak): pada bez oslonca, kao sljunak
    if any(cls.endswith("FallingBlock") for cls in block["class"]):
        entry["behavior"] = "Falling"
    # BuddingAmethystBlock: u nasumicnom ticku na susjednoj stranici nastane ili naraste pupoljak
    if "BuddingAmethystBlock" in block["class"]:
        entry["behavior"] = "BuddingAmethyst"
    # PumpkinBlock: skare je izrezbare (useItemOn)
    if base_class(block) == "PumpkinBlock":
        entry["behavior"] = "Pumpkin"
    defaults = dict(part.split("=") for part in state["state"].split(",") if part)
    properties = {k: sorted(v, key=lambda value: value != defaults.get(k))
                  for k, v in block["properties"].items() if k in ("axis", "facing")}
    if properties:
        entry["properties"] = properties
        entry["variants"] = state_variants(jar, short, properties)
        entry["behavior"] = "Pillar" if "axis" in properties else "Facing"
    return entry


def grass_color(jar, temperature, downfall):
    """GrassColor.get -> ColorMapColorUtil.get (provjereno u bytecodeu): piksel iz colormap/grass.png."""
    width, _height, rgba = png_util.decode_png(jar.jar.read("assets/minecraft/textures/colormap/grass.png"))
    downfall *= temperature
    index = (int((1.0 - downfall) * 255.0) << 8 | int((1.0 - temperature) * 255.0)) * 4
    return "%02X%02X%02X" % tuple(rgba[index:index + 3])


def item_texture(jar, item_id):
    """
    Tekstura ravnog predmeta (item/generated): layer0 iz Minecraftovog modela predmeta. Predmet
    koji items/<id>.json boji (trava: "minecraft:grass" s temperaturom i vlagom) dobiva i boju.
    """
    short = item_id.split(":")[-1]
    definition = (jar.json("assets/minecraft/items/%s.json" % short) or {}).get("model", {})
    model = definition.get("model")
    # Predmet koji crta renderer (minecraft:special, ukrasna posuda): osnovni model je u "base"
    if isinstance(model, dict):
        model = definition.get("base")
    _elements, textures = resolve_model(jar, model) if model else ([], {})
    texture = textures.get("layer0", "item/" + short).split(":")[-1]
    tint = next((t for t in definition.get("tints", []) if t.get("type") == "minecraft:grass"), None)
    if tint:
        return {"texture": texture, "tint": grass_color(jar, tint["temperature"], tint["downfall"])}
    # Stalna boja (povijusa: "minecraft:constant" -12012264, ARGB)
    tint = next((t for t in definition.get("tints", []) if t.get("type") == "minecraft:constant"), None)
    if tint:
        return {"texture": texture, "tint": "%06X" % (tint["value"] & 0xFFFFFF)}
    return texture


def item_entry(jar, item_id, fuel, display_block=None):
    name = camel(item_id)
    short = item_id.split(":")[-1]
    entry = {"itemType": name}
    item = jar.registry_items.get(item_id, {})
    # StandingAndWallBlockItem (znak): zidna inacica bloka koji predmet postavlja
    if "wallBlock" in item:
        entry["wallBlock"] = camel(item["wallBlock"])
    if item.get("maxStack", 64) != 64:
        entry["maxStackSize"] = item["maxStack"]
    # DyeItem: boja teksta koju boja daje znaku (DyeColor.textColor, SignApplicator)
    if short.endswith("_dye") and short[:-4] in jar.dye_text_colors:
        entry["signTextColor"] = jar.dye_text_colors[short[:-4]]
    if short in fuel:
        entry["burnTime"] = fuel[short]
    # Ploca (JukeboxPlayable): pjesma iz data/minecraft/jukebox_song (zvuk, trajanje, opis) i natpis "Now Playing"
    if "jukeboxSong" in item:
        song = jar.json("data/minecraft/jukebox_song/%s.json" % item["jukeboxSong"].split(":")[-1])
        entry["jukeboxSong"] = {"soundEvent": song["sound_event"].split(":")[-1], "lengthInSeconds": song["length_in_seconds"],
                                "comparatorOutput": song["comparator_output"],
                                "description": jar.lang[song["description"]["translate"]],
                                "nowPlaying": jar.lang["record.nowPlaying"]}
    # Jaje za stvaranje (SpawnEggItem): samo vrsta stvorenja; dimenzije i kategorija su u Generated/Entities.json
    if "spawnEgg" in item:
        entry["spawnEgg"] = {"entity": item["spawnEgg"]["entity"].split(":")[-1]}
    if short in SHOWCASE_ITEMS:
        entry["showcase"] = True
    entry["displayName"] = jar.lang.get("block.minecraft." + short) or jar.lang.get("item.minecraft." + short, name)
    if display_block:
        entry["material"] = MATERIAL.format(display_block)
        entry["display"] = {"type": "block", "block": display_block}
    else:
        entry["display"] = {"type": "sprite", "texture": name}
    return entry


def resolve_ingredient(jar, ingredient, known):
    """Sastojak iz jara -> popis predmeta igre (prazno = igra ga nema)."""
    options = ingredient if isinstance(ingredient, list) else [ingredient]
    result = []
    for option in options:
        if isinstance(option, dict):
            option = option.get("item") or ("#" + option["tag"])
        ids = jar.item_tag(option[1:].split(":")[-1]) if option.startswith("#") else [option.split(":")[-1]]
        result += [camel(i) for i in ids if camel(i) in known and camel(i) not in result]
    return result


def translate_recipe(jar, recipe_id, recipe, known):
    """Recept iz jara u formatu igre ili None (nepodrzana vrsta ili sastojak kojeg igra nema)."""
    kind = recipe["type"].split(":")[-1]
    result = recipe.get("result", {})
    result_item = camel(result.get("id", ""))
    if result_item not in known:
        return None
    out_result = {"item": result_item, "count": result.get("count", 1)}

    def ingredient(value):
        items = resolve_ingredient(jar, value, known)
        if not items:
            return None
        return {"item": items[0]} if len(items) == 1 else {"items": items}

    if kind == "crafting_shaped":
        key = {}
        for symbol, value in recipe["key"].items():
            key[symbol] = ingredient(value)
            if key[symbol] is None:
                return None
        pattern = recipe["pattern"]
        size = 2 if len(pattern) <= 2 and all(len(row) <= 2 for row in pattern) else 3
        return {"id": recipe_id, "type": "shaped", "pattern": pattern, "key": key, "result": out_result, "gridSize": size}
    if kind == "crafting_shapeless":
        ingredients = []
        for value in recipe["ingredients"]:
            item = ingredient(value)
            if item is None:
                return None
            ingredients.append(item)
        return {"id": recipe_id, "type": "shapeless", "ingredients": ingredients, "result": out_result,
                "gridSize": 2 if len(ingredients) <= 4 else 3}
    # Taljenje u peci, visokoj peci i dimilici (AbstractCookingRecipe); svi recepti u jaru navode cookingtime
    if kind in ("smelting", "blasting", "smoking"):
        item = ingredient(recipe["ingredient"])
        if item is None:
            return None
        return {"id": recipe_id, "type": kind, "ingredient": item, "result": out_result,
                "cookingTime": recipe.get("cookingtime", 200 if kind == "smelting" else 100)}
    # Rezac kamena (StonecutterRecipe): jedan predmet ulazi, rezultat s brojem komada
    if kind == "stonecutting":
        item = ingredient(recipe["ingredient"])
        if item is None:
            return None
        return {"id": recipe_id, "type": kind, "ingredient": item, "result": out_result}
    return None


def sound_events(events):
    """{dogadaj: [{"asset", "source", "volume", "pitch"}]} iz Minecraftovog sounds.json (assets index)."""
    assets_dir = os.path.join(minecraft_data.MINECRAFT_DIR, "assets")
    index_dir = os.path.join(assets_dir, "indexes")
    index = max((os.path.join(index_dir, f) for f in os.listdir(index_dir) if f.endswith(".json")), key=os.path.getmtime)
    with open(index, encoding="utf-8") as f:
        objects = json.load(f)["objects"]
    digest = objects["minecraft/sounds.json"]["hash"]
    with open(os.path.join(assets_dir, "objects", digest[:2], digest), encoding="utf-8") as f:
        sounds = json.load(f)

    def resolve(event, depth=0):
        entries = []
        for entry in sounds.get(event, {}).get("sounds", []) if depth < 4 else []:
            entry = {"name": entry} if isinstance(entry, str) else entry
            if entry.get("type") == "event":
                entries += resolve(entry["name"], depth + 1)
            else:
                entries.append({"source": entry["name"].split(":")[-1] + ".ogg",
                                "volume": entry.get("volume", 1.0), "pitch": entry.get("pitch", 1.0)})
        return entries

    result = {}
    for event in events:
        folder = "/Game/Audio/Events/" + event.replace(".", "_")
        result[event] = [dict(entry, asset="%s/S_%d" % (folder, i)) for i, entry in enumerate(resolve(event), start=1)]
    return result


def sound_sources(registry, sound_type):
    """{"hit": [...], "break": [...], "place": [...]} datoteke iz manifest.csv (extract_minecraft_sounds.py)."""
    events = registry["soundTypes"][sound_type]
    by_event = {}
    with open(SOUND_MANIFEST, encoding="utf-8") as f:
        for row in csv.reader(f):
            by_event.setdefault(row[0], []).append(row[1])
    return {kind: by_event.get(events[kind].split(":")[-1], []) for kind in ("hit", "break", "place")}


def main():
    steps = {step for step, _classes in STEPS}
    if not os.path.isfile(SOUND_MANIFEST):
        sys.exit("Nema %s - prvo python Scripts/extract_minecraft_sounds.py" % SOUND_MANIFEST)

    registry = minecraft_data.load_registry()
    jar = Jar()
    jar.registry_blocks = registry["blocks"]
    jar.registry_items = registry["items"]
    jar.entity_models = registry["entityModels"]
    jar.sign_gui_textures = {}
    jar.dye_text_colors = minecraft_data.dye_text_colors()
    fuel = minecraft_data.fuel_values()
    hand_blocks = {e["blockType"] for e in load_json(os.path.join(DATA_DIR, "Blocks.json"), [])}
    hand_items = {e["itemType"] for e in load_json(os.path.join(DATA_DIR, "Items.json"), [])}
    hand_groups = {e["group"] for e in load_json(os.path.join(DATA_DIR, "BlockSounds.json"), [])}

    def selected(block_id, block):
        group = audit.classify(block_id, block, hand_blocks)
        return any(group == step and (classes is None or (classes(block_id.split(":")[-1], block) if callable(classes)
                                                          else base_class(block) in classes))
                   for step, classes in STEPS)

    chosen = sorted(block_id for block_id, block in registry["blocks"].items() if selected(block_id, block))

    blocks, items, textures, sound_types = [], [], {}, {}
    skipped = []
    for block_id in chosen:
        block = registry["blocks"][block_id]
        cube = None
        if base_class(block) not in MODEL_BEHAVIORS:
            cube = cube_textures(jar, block_id.split(":")[-1])
            if not cube:
                skipped.append(block_id.split(":")[-1] + " (nije kocka)")
                continue
        # DecoratedPotBlock.getSoundType: zvuk ovisi o stanju (cracked), polje bloka je zadani STONE
        sound = POT_SOUND if base_class(block) == "DecoratedPotBlock" else block["sound"]
        group = snake_of_sound(sound)
        sound_types[group] = sound
        if base_class(block) == "DecoratedPotBlock":
            sound_types[snake_of_sound(POT_CRACKED_SOUND)] = POT_CRACKED_SOUND
        item_id = block["item"]
        entry = block_entry(jar, block_id, block, camel(item_id), group)
        center = center_support(block, entry.get("properties", {}))
        if center:
            entry["centerSupport"] = center
        if cube and "front" in cube:
            entry["frontFace"] = True
        # Model: teksture slozene u jednu (T_<Blok>), u istom popisu kao kocke. Predmet koji se zove drukcije od
        # bloka (kakao iz zrna, vrijeze iz bobica) crta se kao slika predmeta, a ne kao model bloka
        if not cube:
            atlas = entry.pop("atlas")
            if item_id == "minecraft:air" or item_id.split(":")[-1] != block_id.split(":")[-1]:
                atlas["icon"] = None
            if item_id != "minecraft:air":
                atlas["item"] = camel(item_id)
        textures[camel(block_id)] = cube or atlas
        blocks.append(entry)
        # Blok bez predmeta nema sto dodati; stojeci i zidni znak dijele predmet: dodaje se jednom
        if item_id != "minecraft:air" and camel(item_id) not in hand_items and all(e["itemType"] != camel(item_id) for e in items):
            # Kocka: ikonu slaze generate_item_sprites.py; model: import_block_textures.py iz modela ikone
            items.append(item_entry(jar, item_id, fuel, display_block=camel(block_id) if cube else None))

    # Rucno pisane kocke kojima tekstura jos nije uvezena (BirchPlanks): ista pravila iz jara
    texture_dir = os.path.join(PROJECT_DIR, "Content", "Blocks", "Textures")
    by_name = {camel(block_id): block_id for block_id in registry["blocks"]}
    for entry in load_json(os.path.join(DATA_DIR, "Blocks.json"), []):
        name = entry["blockType"]
        if (name in by_name and not any(k in entry for k in ("model", "models", "multipart", "frontFace"))
                and not os.path.isfile(os.path.join(texture_dir, "T_%s_Top.uasset" % name))):
            cube = cube_textures(jar, by_name[name].split(":")[-1])
            if cube:
                textures[name] = cube
        # Rucno pisan blok s modelom (hrastova ograda): tekstura i ikona kao generiranom
        if (name in by_name and any(k in entry for k in ("models", "multipart"))
                and not os.path.isfile(os.path.join(texture_dir, "T_%s.uasset" % name))):
            _models, atlas = translate_models(jar, by_name[name].split(":")[-1])
            if len(atlas["atlas"]) == 1:
                textures[name] = dict(atlas, item=entry.get("placeableFromItem", name))

    for step in steps:
        for item_id in EXTRA_ITEMS.get(step, []):
            if camel(item_id) not in hand_items:
                items.append(item_entry(jar, "minecraft:" + item_id, fuel))
    # Ploce za gramofon (dio 7e): svaki predmet s pjesmom; nemaju izvor u igri, pa leze samo u izlozbi
    if "step7" in steps:
        for item_id, item in sorted(registry["items"].items()):
            if "jukeboxSong" in item and camel(item_id) not in hand_items:
                items.append(item_entry(jar, item_id, fuel))

    # Alati koji razbiju ukrasnu posudu: samo predmeti koje igra ima
    known_now = hand_items | {e["itemType"] for e in items}
    for entry in blocks:
        if "shatterTools" in entry:
            entry["shatterTools"] = sorted(camel(i) for i in entry["shatterTools"] if camel(i) in known_now)

    # Recepti: rezultat i sastojci su predmeti koje igra ima (stari i novi)
    known_items = hand_items | {e["itemType"] for e in items}
    new_items = {e["itemType"] for e in items}
    recipes = {}
    for recipe_id in minecraft_data.list_names(jar.jar, "data/minecraft/recipe"):
        recipe = jar.json("data/minecraft/recipe/%s.json" % recipe_id)
        if SKIP_RECIPE.search(recipe_id):
            continue
        translated = translate_recipe(jar, recipe_id, recipe, known_items)
        if translated:
            prefix = translated["type"] + "_" if translated["type"] in ("smelting", "blasting", "smoking", "stonecutting") else "recipe_"
            recipes[prefix + recipe_id] = translated
    recipes.update(GAME_RECIPES)

    # Zvucne grupe koje igra jos nema
    groups = []
    for group, sound_type in sorted(sound_types.items()):
        if group in hand_groups:
            continue
        sources = sound_sources(registry, sound_type)
        groups.append({
            "group": group,
            "hit": ["/Game/Audio/Blocks/%s/Hit_%d" % (group, i) for i in range(1, len(sources["hit"]) + 1)],
            "break": ["/Game/Audio/Blocks/%s/Break_%d" % (group, i) for i in range(1, len(sources["break"]) + 1)],
            "place": ["/Game/Audio/Blocks/%s/Place_%d" % (group, i) for i in range(1, len(sources["place"]) + 1)],
            "sources": sources,
        })

    added_blocks = append_enum("Blocks/BlockType.h", "EBlockType", [e["blockType"] for e in blocks],
                               "// Generirano: Scripts/build_block_data.py (Docs/PLAN_AllBlocks.md)")
    added_items = append_enum("Items/ItemType.h", "EItemType", [e["itemType"] for e in items],
                              "// Generirano: Scripts/build_block_data.py (Docs/PLAN_AllBlocks.md)")
    added_groups = append_enum("Blocks/BlockSoundTypes.h", "EBlockSoundGroup", [g["group"] for g in groups],
                               "// Generirano: Scripts/build_block_data.py (zvuk po Minecraftovom SoundType)")

    write_json(os.path.join(GENERATED_DIR, "Blocks.json"), blocks)
    write_json(os.path.join(GENERATED_DIR, "Items.json"), items)
    write_json(os.path.join(GENERATED_DIR, "BlockSounds.json"), groups)

    # Oznake: samo blokovi koje igra ima (rucno pisani i generirani)
    game_blocks = hand_blocks | {e["blockType"] for e in blocks}
    tags = {}
    for tag in GAME_TAGS:
        tags[tag] = sorted(camel(b) for b in minecraft_data.read_tag(jar.jar, "block", tag) if camel(b) in game_blocks)
    exceptions = [block_id.split(":")[-1] for block_id, block in registry["blocks"].items()
                  if "LeavesBlock" in block["class"] or block_id.split(":")[-1] in CONNECTION_EXCEPTIONS]
    exceptions += minecraft_data.read_tag(jar.jar, "block", "shulker_boxes")
    tags["connection_exception"] = sorted(camel(b) for b in exceptions if camel(b) in game_blocks)
    # Svojstva zadanog stanja iz dumpa koja pravila trebaju, za sve blokove igre (i rucno pisane):
    # isSolid (oslonac stojeceg i zidnog znaka) i SupportType.CENTER donje stranice (stropni znak)
    defaults = {camel(block_id): next((s for s in block["states"] if s.get("default")), block["states"][0])
                for block_id, block in registry["blocks"].items()}
    tags["legacy_solid"] = sorted(b for b in game_blocks if b in defaults and defaults[b]["solid"])
    tags["center_support_down"] = sorted(b for b in game_blocks if b in defaults and defaults[b]["center"][0] == "1")
    # isRedstoneConductor zadanog stanja: skrinja se ne otvara ispod takvog bloka (ChestBlock.isChestBlockedAt)
    tags["redstone_conductor"] = sorted(b for b in game_blocks if b in defaults and defaults[b]["conductor"])
    tags["shovel_flattenable"] = sorted(camel(b) for b in FLATTENABLES if camel(b) in game_blocks)
    for tag in TOOL_RULE_TAGS:
        tags[tag] = sorted(b for b in game_tag(jar.jar, tag) if b in game_blocks)
    write_json(os.path.join(GENERATED_DIR, "BlockTags.json"), tags)
    # Oznake predmeta (tablice plijena): samo predmeti koje igra ima
    known_items_now = hand_items | {e["itemType"] for e in items}
    write_json(os.path.join(GENERATED_DIR, "ItemTags.json"),
               {tag: sorted(camel(i) for i in jar.item_tag(tag) if camel(i) in known_items_now) for tag in GAME_ITEM_TAGS})
    # Komponente alata i oruzja (DataComponents.TOOL, WEAPON, ATTRIBUTE_MODIFIERS) za sve predmete igre, i rucno pisane
    components = {}
    for item_id, item in sorted(registry["items"].items()):
        if camel(item_id) in known_items_now:
            found = item_components(item, game_blocks)
            if found:
                components[camel(item_id)] = found
    for name, override in GAME_ITEM_COMPONENTS.items():
        components[name] = dict(components.get(name, {}), **override)
    write_json(os.path.join(GENERATED_DIR, "ItemComponents.json"), dict(sorted(components.items())))
    # Vrste stvorenja (EntityType) cija jaja igra ima: dimenzije (getWidth/getHeight) i MobCategory.isFriendly
    entities = {}
    for item_id, item in sorted(registry["items"].items()):
        if camel(item_id) in known_items_now and "spawnEgg" in item:
            egg = item["spawnEgg"]
            entity = egg["entity"].split(":")[-1]
            entities[entity] = {"id": entity, "width": egg["width"], "height": egg["height"], "friendly": egg["friendly"]}
    write_json(os.path.join(GENERATED_DIR, "Entities.json"), [entities[e] for e in sorted(entities)])
    # ComposterBlock.COMPOSTABLES: vjerojatnost da predmet podigne razinu kompostista, za sve predmete igre
    game_items = hand_items | {e["itemType"] for e in items}
    write_json(os.path.join(GENERATED_DIR, "Compostables.json"),
               {camel(item_id): item["compost"] for item_id, item in sorted(registry["items"].items())
                if "compost" in item and camel(item_id) in game_items})

    # Zvuk desnog klika svakog bloka igre (i rucno pisanih: kameni gumb, poluga) i sampleovi
    # dogadaja iz Minecraftovog sounds.json, s glasnocom i visinom koje sounds.json zadaje po sampleu
    by_our_name = {camel(block_id): block for block_id, block in registry["blocks"].items()}
    clicks = {}
    for name in sorted(game_blocks):
        sounds = use_sounds(by_our_name[name]) if name in by_our_name else None
        if sounds:
            clicks[name] = {"on": sounds[0].split(":")[-1], "off": sounds[1].split(":")[-1]}
    write_json(os.path.join(GENERATED_DIR, "BlockUseSounds.json"), clicks)
    events = sorted({event for pair in clicks.values() for event in pair.values()}
                    | {"item.dye.use", "item.shovel.flatten",   # DyeItem.tryApplyToSign, ShovelItem.useOn
                       "item.bone_meal.use",   # LevelEventHandler, dogadaj 1505 (BoneMealItem.useOn)
                       # AxeItem.evaluateNewBlockState (guljenje, struganje oksidacije, skidanje voska), dogadaj 3003 (sace)
                       "item.axe.strip", "item.axe.scrape", "item.axe.wax_off", "item.honeycomb.wax_on",
                       "block.pumpkin.carve",   # PumpkinBlock.useItemOn (skare)
                       "block.pale_hanging_moss.idle",
                       "block.blastfurnace.fire_crackle", "block.smoker.smoke",   # BlastFurnaceBlock i SmokerBlock.animateTick   # HangingMossBlock.animateTick ispod blijedog hrasta
                       "block.cave_vines.pick_berries",   # CaveVines.use
                       # ComposterBlock: punjenje (handleFill), puno (tick), praznjenje (extractProduce)
                       "block.composter.fill", "block.composter.fill_success", "block.composter.ready", "block.composter.empty",
                       "block.big_dripleaf.tilt_down", "block.big_dripleaf.tilt_up",   # BigDripleafBlock.setTiltAndScheduleTick, resetTilt
                       # ShelfBlock.useItemOn (polica bez struje), DecoratedPotBlock.useItemOn i useWithoutItem
                       "block.shelf.take_item", "block.shelf.single_swap", "block.shelf.place_item",
                       "block.decorated_pot.insert", "block.decorated_pot.insert_fail",
                       "block.bell.use",   # BellBlock.attemptToRing
                       # BowItem.releaseUsing (hitac) i AbstractArrow.onHitBlock (zabijanje); Docs/PLAN_Bow.md
                       "entity.arrow.shoot", "entity.arrow.hit",
                       # StonecutterScreen.mouseClicked (odabir recepta), StonecutterMenu rezultat (uzimanje)
                       "ui.stonecutter.select_recipe", "ui.stonecutter.take_result",
                       # EyeblossomBlock.Type: randomTick svira dugi zvuk, odgodeni tick (val prema susjedima) kratki
                       "block.eyeblossom.open_long", "block.eyeblossom.open", "block.eyeblossom.close_long", "block.eyeblossom.close"}
                    # Pjesme ploca (JukeboxSongPlayer.play, LevelEventHandler dogadaj 1010)
                    | {e["jukeboxSong"]["soundEvent"] for e in items if "jukeboxSong" in e})
    write_json(os.path.join(GENERATED_DIR, "SoundEvents.json"), sound_events(events))
    recipe_dir = os.path.join(DATA_DIR, "Recipes")
    os.makedirs(recipe_dir, exist_ok=True)
    for old in os.listdir(recipe_dir):
        if old.endswith(".json"):
            os.remove(os.path.join(recipe_dir, old))
    for name, recipe in sorted(recipes.items()):
        write_json(os.path.join(recipe_dir, name + ".json"), recipe)
    write_json(TEXTURES_PATH, textures)
    # Slike sucelja za prozor znaka: atlas fonta, gumb (widget/button, 200 x 20) i pozadina visecih znakova
    ui = {"T_FontAtlas": {"stack": build_font(jar)["sheets"]},
          "T_Button": "gui/sprites/widget/button", "T_ButtonHighlighted": "gui/sprites/widget/button_highlighted"}
    ui.update(jar.sign_gui_textures)
    write_json(UI_TEXTURES_PATH, ui)
    # Slika predmeta koji se crta kao ravna slika (boje, lanac, staklena ploca)
    # Id predmeta iz registra: ime igre se ne moze vratiti u id pravilom (music_disc_13 -> MusicDisc13)
    item_ids = {camel(item_id): item_id for item_id in registry["items"]}
    write_json(os.path.join(minecraft_data.CACHE_DIR, "item_textures.json"),
               {e["itemType"]: item_texture(jar, item_ids[e["itemType"]])
                for e in items if e["display"]["type"] == "sprite"})

    print("Blokova %d (novih u enumu %d), predmeta %d (novih %d), recepata %d, zvucnih grupa %d (novih %d)" % (
        len(blocks), len(added_blocks), len(items), len(added_items), len(recipes), len(groups), len(added_groups)))
    if skipped:
        print("Preskoceno: " + ", ".join(skipped))
    without_recipe = sorted(new_items - {r["result"]["item"] for r in recipes.values()})
    print("Bez recepta (%d): %s" % (len(without_recipe), ", ".join(without_recipe)))


if __name__ == "__main__":
    main()
