#include "BlockBehavior.h"
#include "BlockRegistry.h"
#include "CraftingTableBlock.h"
#include "AmethystBlock.h"
#include "BellBlock.h"
#include "CavePlantBlock.h"
#include "ContainerBlock.h"
#include "CopperBlock.h"
#include "CrossCollisionBlock.h"
#include "DoorBlock.h"
#include "FaceAttachedBlock.h"
#include "GroundBlock.h"
#include "HangingPlantBlock.h"
#include "LadderBlock.h"
#include "LanternBlock.h"
#include "LeavesBlock.h"
#include "MultifaceBlock.h"
#include "PumpkinBlock.h"
#include "RotatedBlock.h"
#include "SignBlock.h"
#include "SkullBlock.h"
#include "SlabBlock.h"
#include "StairBlock.h"
#include "TorchBlock.h"
#include "VegetationBlock.h"

EBlockBehavior GetBehaviorAt(const IVoxelLevelReader& Level, const FIntVector& Pos)
{
	const EBlockType Type = Level.GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Type != EBlockType::Air ? Level.GetRegistry()->GetBlockDefinition(Type) : nullptr;
	return Def ? Def->Behavior : EBlockBehavior::None;
}

TSharedRef<FBlockBehavior> FBlockBehavior::Create(EBlockBehavior Behavior, const TSharedPtr<FJsonObject>& Entry)
{
	// "behavior" iz Blocks.json bira klasu, kao sto Minecraftov registar blokova svakom bloku da instancu svoje klase.
	// Blokovi bez vlastitih pravila (i sluz, paucina, gramofon, cija pravila zive u kretanju lika i prozorima) dobivaju
	// osnovu.
	switch (Behavior)
	{
	case EBlockBehavior::Torch:             return MakeShared<FTorchBlock>(Entry);
	case EBlockBehavior::WallTorch:         return MakeShared<FWallTorchBlock>(Entry);
	case EBlockBehavior::RedstoneTorch:     return MakeShared<FRedstoneTorchBlock>();
	case EBlockBehavior::RedstoneWallTorch: return MakeShared<FRedstoneWallTorchBlock>();
	case EBlockBehavior::FaceAttached:      return MakeShared<FFaceAttachedBlock>();
	case EBlockBehavior::Lever:             return MakeShared<FLeverBlock>();
	case EBlockBehavior::Button:            return MakeShared<FButtonBlock>(Entry);
	case EBlockBehavior::Ladder:            return MakeShared<FLadderBlock>();
	case EBlockBehavior::Carpet:            return MakeShared<FCarpetBlock>();
	case EBlockBehavior::Fence:             return MakeShared<FFenceBlock>();
	case EBlockBehavior::Pane:              return MakeShared<FIronBarsBlock>();
	case EBlockBehavior::Wall:              return MakeShared<FWallBlock>();
	case EBlockBehavior::Stairs:            return MakeShared<FStairBlock>();
	case EBlockBehavior::Door:              return MakeShared<FDoorBlock>(Entry);
	case EBlockBehavior::Trapdoor:          return MakeShared<FTrapDoorBlock>(Entry);
	case EBlockBehavior::FenceGate:         return MakeShared<FFenceGateBlock>();
	case EBlockBehavior::Vegetation:        return MakeShared<FPlantBlock>();
	case EBlockBehavior::MangrovePropagule: return MakeShared<FMangrovePropaguleBlock>();
	case EBlockBehavior::DoublePlant:       return MakeShared<FDoublePlantBlock>();
	case EBlockBehavior::Eyeblossom:        return MakeShared<FEyeblossomBlock>();
	case EBlockBehavior::Leaves:            return MakeShared<FLeavesBlock>();
	case EBlockBehavior::HugeMushroom:      return MakeShared<FHugeMushroomBlock>();
	case EBlockBehavior::MangroveRoots:     return MakeShared<FMangroveRootsBlock>();
	case EBlockBehavior::FlowerBed:         return MakeShared<FFlowerBedBlock>();
	case EBlockBehavior::LeafLitter:        return MakeShared<FLeafLitterBlock>();
	case EBlockBehavior::Multiface:         return MakeShared<FMultifaceBlock>();
	case EBlockBehavior::Vine:              return MakeShared<FVineBlock>();
	case EBlockBehavior::MossyCarpet:       return MakeShared<FMossyCarpetBlock>();
	case EBlockBehavior::HangingRoots:      return MakeShared<FHangingRootsBlock>();
	case EBlockBehavior::HangingMoss:       return MakeShared<FHangingMossBlock>();
	case EBlockBehavior::SporeBlossom:      return MakeShared<FSporeBlossomBlock>();
	case EBlockBehavior::Cocoa:             return MakeShared<FCocoaBlock>();
	case EBlockBehavior::CaveVines:         return MakeShared<FCaveVinesBlock>();
	case EBlockBehavior::CaveVinesPlant:    return MakeShared<FCaveVinesPlantBlock>();
	case EBlockBehavior::Bamboo:            return MakeShared<FBambooStalkBlock>();
	case EBlockBehavior::BambooSapling:     return MakeShared<FBambooSaplingBlock>();
	case EBlockBehavior::BigDripleaf:       return MakeShared<FBigDripleafBlock>();
	case EBlockBehavior::BigDripleafStem:   return MakeShared<FBigDripleafStemBlock>();
	case EBlockBehavior::Furnace:           return MakeShared<FFurnaceBlock>();
	case EBlockBehavior::Chest:             return MakeShared<FChestBlock>();
	case EBlockBehavior::Barrel:            return MakeShared<FBarrelBlock>();
	case EBlockBehavior::Shelf:             return MakeShared<FShelfBlock>();
	case EBlockBehavior::DecoratedPot:      return MakeShared<FDecoratedPotBlock>();
	case EBlockBehavior::Composter:         return MakeShared<FComposterBlock>();
	case EBlockBehavior::Jukebox:           return MakeShared<FJukeboxBlock>();
	case EBlockBehavior::FlowerPot:         return MakeShared<FFlowerPotBlock>();
	case EBlockBehavior::Spawner:           return MakeShared<FSpawnerBlock>();
	case EBlockBehavior::Falling:           return MakeShared<FFallingBlock>();
	case EBlockBehavior::Scaffolding:       return MakeShared<FScaffoldingBlock>();
	case EBlockBehavior::SnowLayer:         return MakeShared<FSnowLayerBlock>();
	case EBlockBehavior::DirtPath:          return MakeShared<FDirtPathBlock>();
	case EBlockBehavior::Slab:              return MakeShared<FSlabBlock>();
	case EBlockBehavior::Pillar:            return MakeShared<FRotatedPillarBlock>();
	case EBlockBehavior::Facing:            return MakeShared<FGlazedTerracottaBlock>();
	case EBlockBehavior::Lantern:           return MakeShared<FLanternBlock>();
	case EBlockBehavior::AmethystCluster:   return MakeShared<FAmethystClusterBlock>();
	case EBlockBehavior::BuddingAmethyst:   return MakeShared<FBuddingAmethystBlock>();
	case EBlockBehavior::Pumpkin:           return MakeShared<FPumpkinBlock>();
	case EBlockBehavior::CraftingTable:     return MakeShared<FCraftingTableBlock>();
	case EBlockBehavior::Stonecutter:       return MakeShared<FStonecutterBlock>();
	case EBlockBehavior::Bell:              return MakeShared<FBellBlock>();
	case EBlockBehavior::StandingSign:      return MakeShared<FStandingSignBlock>();
	case EBlockBehavior::WallSign:          return MakeShared<FWallSignBlock>();
	case EBlockBehavior::CeilingHangingSign: return MakeShared<FCeilingHangingSignBlock>();
	case EBlockBehavior::WallHangingSign:   return MakeShared<FWallHangingSignBlock>();
	case EBlockBehavior::Skull:             return MakeShared<FSkullBlock>();
	case EBlockBehavior::WallSkull:         return MakeShared<FWallSkullBlock>();
	default:                                return MakeShared<FBlockBehavior>();
	}
}

bool FBlockBehavior::CanBeReplaced(uint16 State, const FBlockReplaceContext& Context) const
{
	// BlockBehaviour.canBeReplaced: canBeReplaced stanja i predmet u ruci nije predmet tog bloka
	return Definition && Definition->bReplaceable && Definition->PlaceableFromItem != Context.Item;
}

TOptional<FBlockCellState> FBlockBehavior::GetBlockForPlacement(const FBlockPlaceContext& Context) const
{
	const TOptional<uint16> State = GetStateForPlacement(Context);
	return State.IsSet() ? TOptional<FBlockCellState>(FBlockCellState{ Definition->BlockType, State.GetValue() }) : TOptional<FBlockCellState>();
}

void FBlockBehavior::ScheduleTickIfUnsupported(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	if (!CanSurvive(Level, Pos, State))
	{
		Level.ScheduleBlockTick(Pos, 1);
	}
}

void FBlockBehavior::DestroyIfUnsupported(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	if (!CanSurvive(Level, Pos, State))
	{
		Level.DestroyBlockAt(Pos, /*bDropItems=*/true);
	}
}

void FBlockBehavior::RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const
{
	// WeatheringCopper*.randomTick -> ChangeOverTimeBlock.changeOverTime
	if (Definition && Definition->WeatheringNext != EBlockType::Air && CanChangeOverTime(Level, Pos, State))
	{
		WeatheringCopper::ChangeOverTime(Level, Pos, *Definition, Random);
	}
}
