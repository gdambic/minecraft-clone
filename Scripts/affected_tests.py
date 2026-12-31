"""Koji headless testovi pokrivaju izmijenjene datoteke.

    python Scripts/affected_tests.py [git-ref]
    python Scripts/affected_tests.py --files <putanja>...   (provjera pravila bez gita)

Ispise imena testova (soak, torchtest, ...) odvojena razmakom, "all" za cijeli skup ili "none"
kad izmjene ne diraju igru, za run_headless_tests.sh:

    bash Scripts/run_headless_tests.sh dio1 $(python Scripts/affected_tests.py)

Izmijenjene datoteke su razlika radnog stabla prema git-refu (zadano HEAD) i nove datoteke koje git jos ne prati.
Pravila, redom:
  1. datoteka koja definira test (TEXT("voxel.<ime>test") u kodu) pokrece taj test;
  2. ručna tablica SHARED za sustave koje koristi vise testova;
  3. zajednicka zaglavlja, podaci igre, konfiguracija i svaka izvorna datoteka koju pravila ne pokrivaju
     pokrecu cijeli skup ("all");
  4. dokumentacija i skripte koje igra ne cita ne pokrecu nista.
Cijeli skup se ionako pokrece jednom prije commita.
"""
import fnmatch
import os
import re
import subprocess
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
SOURCE = 'Source/MinecraftClone'

# Datoteke koje uključuje gotovo sve ili kojima prolaze svi sustavi
ALL = [
    f'{SOURCE}/MinecraftClone.*', f'{SOURCE}/MinecraftClone.Build.cs',
    f'{SOURCE}/World/VoxelWorld.h', f'{SOURCE}/World/VoxelWorld.cpp', f'{SOURCE}/World/VoxelWorldTicks.cpp',
    f'{SOURCE}/World/GameClockSubsystem.*',
    f'{SOURCE}/World/VoxelConstants.h', f'{SOURCE}/World/VoxelChunk.*', f'{SOURCE}/Blocks/BlockDefinition.*',
    f'{SOURCE}/Blocks/BlockRegistry.*', f'{SOURCE}/Blocks/BlockType.h', f'{SOURCE}/Items/ItemType.h',
    # Katalozi registra (ukljucuje ih BlockRegistry.h) i postavke asseta
    f'{SOURCE}/Blocks/BlockCatalog.*', f'{SOURCE}/Items/ItemCatalog.*', f'{SOURCE}/Blocks/SoundCatalog.*',
    f'{SOURCE}/Generation/BiomeCatalog.*', f'{SOURCE}/Blocks/LootTableCatalog.*', f'{SOURCE}/Entities/EntityType.*',
    f'{SOURCE}/MinecraftCloneSettings.*',
    f'{SOURCE}/Blocks/Block.*', f'{SOURCE}/Blocks/BlockBehavior.*', f'{SOURCE}/Generation/ChunkGenerator.*',
    f'{SOURCE}/Tests/VoxelTest.*',
    'Content/Data/*', 'Config/*', '*.uproject', 'Content/*.umap', 'Content/ThirdPerson/*',
]

# Asseti koje koristi samo dio testova (puni put)
CONTENT = [
    # Mape drugih svjetova (Docs/PLAN_Stargate.md, Scripts/create_world_maps.py)
    (['Content/Worlds/*', 'Content/__ExternalActors__/Worlds/*'], ['traveltest', 'stargatetest']),
]

# Sto igra ne cita
NONE = ['Docs/*', '*.md', 'Scripts/*', 'Resources/*', '.gitignore', 'Intermediate/*', 'Saved/*']

CREATURES = ['zombietest', 'kbtest', 'mobwatertest', 'spawnertest', 'blasttest', 'macetest', 'bowtest', 'entitylighttest']
PLAYER = ['flytest', 'climbtest', 'slimetest', 'swimtest', 'scaffoldtest', 'stairtest', 'doortest', 'macetest',
          'bowtest', 'cracktest', 'pickuptest']
SCREENS = ['furnacetest', 'chesttest', 'stonecuttertest', 'blasttest', 'composttest', 'shelftest', 'pickaxetest',
           'tooltest', 'cubetest', 'bowtest']
GENERATION = ['soak', 'cavetest', 'deeptest', 'worldtest', 'leaftest', 'planttest', 'boundstest']
MODELS = ['modeltest', 'shapetest', 'connecttest', 'stairtest', 'doortest', 'signtest', 'buildtest', 'skulltest',
          'belltest', 'chesttest']

# Sustavi koje koristi vise testova (uz test u samoj datoteci); uzorci se usporeduju s imenom datoteke, bez mape
SHARED = [
    (['Zombie.*', 'EnemyBase.*', 'EnemyAIController.*', 'BTService_*', 'BTTask_*', 'CreatureBase.*', 'MobBase.*', 'Sheep.*',
      'MobAIController.*', 'VoxelNavigation.*', 'HeadLookComponent.*', 'Pig.*', 'ZombieAnimInstance.*'], CREATURES),
    (['FirstPersonCharacter.*', 'VoxelCharacterMovement.*', 'FirstPersonArmComponent.*', 'FirstPersonCameraManager.*',
      'FirstPersonGameMode.*', 'BlockInteractionComponent.*'], PLAYER),
    (['FirstPersonPlayerController.*'], PLAYER + ['chesttest', 'stonecuttertest', 'signtexttest']),
    (['VoxelWaterVolume.*'], ['swimtest', 'mobwatertest', 'flytest']),
    (['ItemMeshExtruder.*'], ['pickuptest', 'pickaxetest', 'tooltest', 'bowtest']),
    (['ShelfItemsActor.*'], ['shelftest']),
    (['SignEditState.*', 'SignTextActor.*', 'SignEditScreenWidget.*'], ['signtexttest', 'signtest']),
    (['SpawnerDisplayActor.*'], ['spawnertest']),
    (['BowComponent.*', 'ArrowProjectile.*'], ['bowtest']),
    (['CombatLibrary.*'], ['kbtest', 'macetest', 'bowtest', 'zombietest']),
    (['ItemDrop.*'], ['pickuptest', 'swimtest', 'loottest', 'furnacetest']),
    (['InventoryComponent.*', 'ItemStack.h', '*Widget.*', '*Panel.*', 'CraftingRecipe*', 'StonecutterRecipe*', '*Menu.*'], SCREENS),
    (['BlockMiningComponent.*', 'ItemComponents.*'], ['cracktest', 'pickaxetest', 'tooltest', 'loottest', 'slimetest', 'caveplanttest', 'planttest', 'kbtest', 'macetest']),
    (['LootTable.*'], ['loottest', 'blasttest', 'leaftest', 'planttest']),
    (['CaveGenerator.*', 'UndergroundGenerator.*', 'UndergroundConfig.*', 'VegetationGenerator.*', 'TreeGenerator.*',
      'Biome*', 'SimplexNoise*', 'TerrainGenerator.*', 'VoxelWorldUnderground.cpp'], GENERATION),
    (['BlockModel.*', 'BlockPartActor.*'], MODELS),
    (['VoxelWorldParticles.cpp'], ['particletest', 'furnacetest', 'blasttest', 'spawnertest', 'bonemealtest']),
    (['VoxelWorldLight.cpp', 'BlockLightReceiverComponent.*'],
     ['torchtest', 'entitylighttest', 'lanterntest', 'furnacetest', 'deeptest']),
    (['VoxelWorldBlockEntities.cpp', 'BlockEntity.*'], ['furnacetest', 'blasttest', 'spawnertest', 'chesttest', 'loottest',
      'shelftest', 'signtexttest', 'belltest', 'coppershapetest']),
    (['SpawnerBlockEntity.cpp'], ['spawnertest']),
    (['VoxelWorldBlockRules.cpp'], ['torchtest', 'pickaxetest', 'tooltest', 'cubetest', 'loottest', 'ticktest']),
    (['VoxelWorldPlants.cpp'], ['leaftest', 'planttest', 'bonemealtest', 'composttest', 'flatplanttest']),
    (['VoxelWorldConnections.cpp'], ['connecttest', 'stairtest', 'doortest']),
    (['VoxelWorldUse.cpp'], ['usetest', 'doortest', 'belltest', 'shelftest']),
    (['FallingBlock.*'], ['ticktest', 'groundtest']),
    (['DayNightCycle.*'], ['planttest', 'composttest']),
    (['BlockSoundLibrary.*', 'BlockOutlineComponent.*', 'BlockCrackComponent.*'], ['cracktest', 'doortest']),
    (['VoxelPerfRecorder.*', 'VoxelWorldPerfRecorder.cpp'], ['soak']),
    (['MinecraftFont.*', 'VoxelWorldSignText.cpp'], ['signtexttest', 'signtest']),
    # Sustavi izdvojeni iz AVoxelWorld (Docs/PLAN_Refactoring.md, korak 12)
    (['BlockParticleComponent.*'], ['particletest', 'furnacetest', 'blasttest', 'spawnertest', 'bonemealtest', 'flatplanttest',
      'composttest', 'coppertest', 'coppershapetest', 'shelftest', 'plantblocktest']),
    (['VoxelChunkMap.*', 'VoxelChunkStreamer.*'], ['soak', 'flytest', 'deeptest', 'ticktest', 'worldtest', 'cavetest', 'boundstest']),
    # Granice i JSON svijeta (Docs/PLAN_Stargate.md)
    (['WorldBounds.h', 'VoxelWorldConfig.cpp'], ['soak', 'boundstest', 'traveltest', 'stargatetest']),
    # Putovanje medu svjetovima i mape drugih svjetova (Docs/PLAN_Stargate.md)
    (['WorldTravelSubsystem.*'], ['traveltest', 'stargatetest']),
    # Vrata Stargatea
    (['StargateComponent.*', 'StargateEffectActor.*', 'build_stargate_materials.py', 'Content/Stargate/*'], ['stargatetest']),
    (['BlockLightEngine.*'], ['torchtest', 'entitylighttest', 'lanterntest', 'furnacetest', 'deeptest', 'cubetest', 'caveplanttest']),
    (['BlockTickScheduler.*'], ['ticktest', 'composttest', 'caveplanttest', 'flatplanttest', 'groundtest', 'scaffoldtest']),
    (['VoxelWaterComponent.*'], ['soak', 'swimtest', 'mobwatertest', 'flytest', 'bowtest', 'spawnertest']),
    (['VoxelChunkRenderer.*'], ['soak', 'deeptest', 'torchtest', 'modeltest', 'furnacetest', 'shelftest', 'flytest',
      'entitylighttest', 'buildtest', 'usetest', 'cracktest']),
    (['BlockEntityRenderers.*'], ['signtexttest', 'shelftest', 'spawnertest', 'chesttest', 'belltest', 'furnacetest']),
    # Datoteke cije su testove preselili u Tests/ (Docs/PLAN_Refactoring.md, korak 2)
    (['VoxelWorldPlants.cpp'], ['leaftest', 'planttest']),
    (['VoxelWorldBoneMeal.cpp'], ['bonemealtest']),
    (['VoxelWorldCavePlants.cpp'], ['caveplanttest']),
    (['VoxelWorldComposter.cpp'], ['composttest']),
    (['VoxelWorldScaffolding.cpp'], ['scaffoldtest']),
    (['VoxelWorldContainers.cpp'], ['chesttest']),
    (['VoxelWorldShelves.cpp'], ['shelftest']),
    (['VoxelWorldSpawner.cpp'], ['spawnertest']),
    (['VoxelWorldCopper.cpp'], ['coppertest', 'coppershapetest']),
    # Klase ponasanja blokova (Docs/PLAN_Refactoring.md, korak 7)
    (['TorchBlock.*'], ['torchtest', 'particletest', 'coppershapetest']),
    (['FaceAttachedBlock.*'], ['usetest', 'buildtest', 'shapetest']),
    (['LadderBlock.*'], ['climbtest', 'shapetest']),
    (['CrossCollisionBlock.*', 'StairBlock.*'], ['connecttest', 'stairtest', 'buildtest', 'modeltest']),
    (['DoorBlock.*'], ['doortest', 'coppershapetest']),
    (['VegetationBlock.*', 'LeavesBlock.*'], ['leaftest', 'planttest', 'plantblocktest', 'bonemealtest', 'worldtest']),
    (['MultifaceBlock.*', 'HangingPlantBlock.*'], ['flatplanttest', 'bonemealtest']),
    (['CavePlantBlock.*'], ['caveplanttest']),
    (['ContainerBlock.*'], ['furnacetest', 'chesttest', 'blasttest', 'composttest', 'shelftest', 'spawnertest', 'coppershapetest']),
    (['GroundBlock.*'], ['groundtest', 'ticktest', 'scaffoldtest']),
    (['CopperBlock.*'], ['coppertest', 'coppershapetest']),
    (['SlabBlock.*'], ['shapetest', 'usetest', 'buildtest', 'modeltest']),
    (['RotatedBlock.*'], ['cubetest', 'lanterntest']),
    (['AmethystBlock.*'], ['amethysttest']),
    (['PumpkinBlock.*'], ['plantblocktest']),
    (['ItemBehavior.*', 'BlockItem.*'], ['usetest', 'torchtest', 'signtest', 'plantblocktest', 'spawnertest', 'coppertest']),
    (['ToolItems.*'], ['coppertest', 'coppershapetest', 'cubetest', 'groundtest']),
    (['BoneMealItem.*'], ['bonemealtest', 'caveplanttest', 'flatplanttest', 'amethysttest', 'coppertest', 'coppershapetest']),
    (['SpawnEggItem.*'], ['spawnertest']),
    (['ItemRenderCache.*'], ['pickuptest', 'shelftest', 'bowtest', 'furnacetest', 'pickaxetest',
                              'tooltest', 'blasttest', 'stonecuttertest']),
    (['DamageSource.*'], CREATURES + PLAYER),
    (['WeaponItems.*'], ['bowtest', 'macetest']),
    (['LanternBlock.*'], ['lanterntest']),
    (['BellBlock.*'], ['belltest']),
    (['SignBlock.*'], ['signtest', 'signtexttest']),
    (['CraftingTableBlock.*'], ['stonecuttertest', 'cubetest']),
    (['SkullBlock.*'], ['skulltest']),
    (['VoxelWorldClimb.cpp'], ['climbtest']),
    (['VoxelWorldStructures.cpp', 'VoxelStructure.*'], ['buildtest']),
    (['MaceComponent.*'], ['macetest']),
    (['VoxelWorldConnections.cpp'], ['connecttest', 'stairtest']),
    (['VoxelWorldUse.cpp'], ['usetest']),
    (['VoxelWorldBlockEntities.cpp'], ['furnacetest']),
    (['VoxelWorldBlockRules.cpp'], ['pickaxetest', 'tooltest', 'torchtest']),
    (['VoxelWorldLight.cpp'], ['entitylighttest']),
    (['VoxelWorldParticles.cpp'], ['particletest']),
    (['VoxelWorldUnderground.cpp'], ['cavetest', 'deeptest']),
    (['Zombie.*'], ['zombietest']),
    (['ItemDrop.*'], ['pickuptest']),
    (['BlockMiningComponent.*'], ['cracktest']),
    (['CombatLibrary.*'], ['kbtest']),
    (['BlockSoundLibrary.*'], ['sndtest']),
]


def git(*args):
    return subprocess.run(['git', *args], cwd=ROOT, capture_output=True, text=True, check=True).stdout.split('\n')


def changed_files(ref):
    files = git('diff', '--name-only', ref) + git('ls-files', '--others', '--exclude-standard')
    return sorted({f.strip() for f in files if f.strip()})


def tests_by_file():
    """Datoteka -> testovi koje definira (TEXT("voxel.<ime>test"))."""
    result = {}
    pattern = re.compile(r'TEXT\("voxel\.([a-z]+test)"\)')
    for folder, _, names in os.walk(os.path.join(ROOT, SOURCE)):
        for name in names:
            path = os.path.join(folder, name)
            with open(path, encoding='utf-8', errors='replace') as f:
                found = pattern.findall(f.read())
            if found:
                result[os.path.relpath(path, ROOT).replace(os.sep, '/')] = found
    return result


def matches(path, patterns):
    return any(fnmatch.fnmatch(path, p) for p in patterns)


def main():
    if len(sys.argv) > 1 and sys.argv[1] == '--files':
        paths = sys.argv[2:]
    else:
        paths = changed_files(sys.argv[1] if len(sys.argv) > 1 else 'HEAD')
    own = tests_by_file()
    selected = set()
    for path in paths:
        if matches(path, NONE):
            continue
        content = [tests for patterns, tests in CONTENT if matches(path, patterns)]
        if content:
            # Prije ALL: fnmatchova * prelazi i preko /, pa bi Content/*.umap uhvatio i ove mape
            selected.update(*content)
            continue
        if matches(path, ALL):
            print('all')
            return
        rel = path.rsplit('/', 1)[1] if path.startswith(f'{SOURCE}/') and not path.startswith(f'{SOURCE}/Tests/') else None
        hit = False
        # Zaglavlje dijeli testove svoje .cpp datoteke
        source = re.sub(r'\.h$', '.cpp', path)
        if source in own:
            selected.update(own[source])
            hit = True
        if rel is not None:
            for patterns, tests in SHARED:
                if matches(rel, patterns):
                    selected.update(tests)
                    hit = True
        if not hit and path.startswith(('Source/', 'Content/')):
            # Izvorna datoteka ili asset bez pravila: sigurnije je pokrenuti sve
            print('all')
            return
    # "none" umjesto praznog retka: run_headless_tests.sh bez popisa pokrene cijeli skup
    print(' '.join(sorted(selected)) or 'none')


if __name__ == '__main__':
    main()
