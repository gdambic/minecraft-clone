#include "GroundBlock.h"
#include "BlockRegistry.h"
#include "VoxelChunk.h"

namespace BSP = BlockStateProperties;

namespace
{
	EBlockBehavior BehaviorAt(const IVoxelLevelReader& Level, const FIntVector& Pos)
	{
		const EBlockType Type = Level.GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = Type != EBlockType::Air ? Level.GetRegistry()->GetBlockDefinition(Type) : nullptr;
		return Def ? Def->Behavior : EBlockBehavior::None;
	}
}

// === PIJESAK I SLJUNAK ===

void FFallingBlock::OnPlace(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	// FallingBlock.onPlace
	Level.ScheduleBlockTick(Pos, DelayAfterPlace);
}

void FFallingBlock::OnNeighborChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FIntVector& From) const
{
	// FallingBlock.updateShape: promjena bilo kojeg susjeda
	Level.ScheduleBlockTick(Pos, DelayAfterPlace);
}

void FFallingBlock::Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	// FallingBlock.tick: pada ako je celija ispod slobodna i blok nije na dnu svijeta. FallingBlock.isFree: zrak, vatra,
	// tekucina ili blok koji se smije zamijeniti; more nije blok nego ploha, pa je celija mora u podacima zrak.
	if (Pos.Z > VoxelGrid::WorldMinZ && Level.GetBlockTypeAt(Pos + FIntVector(0, 0, -1)) == EBlockType::Air)
	{
		Level.StartFalling(Pos);
	}
}

// === SNIJEG ===

bool FSnowLayerBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// SnowLayerBlock.canSurvive: ne na ledu (oznaka snow_layer_cannot_survive_on), uvijek na blatu i medu
	// (snow_layer_can_survive_on), inace na punoj gornjoj stranici kolizije bloka ispod ili na punom snijegu (8 slojeva)
	const UBlockRegistry* Registry = Level.GetRegistry();
	const FIntVector Below = Pos + FIntVector(0, 0, -1);
	const EBlockType BelowType = Level.GetBlockTypeAt(Below);
	if (!Registry || Registry->HasBlockTag(BelowType, TEXT("snow_layer_cannot_survive_on")))
	{
		return false;
	}
	if (Registry->HasBlockTag(BelowType, TEXT("snow_layer_can_survive_on")))
	{
		return true;
	}
	if (BehaviorAt(Level, Below) == EBlockBehavior::SnowLayer)
	{
		return Registry->GetBlockDefinition(BelowType)->GetValue(Level.GetBlockStateAt(Below), BSP::Layers) == 8;
	}
	return Level.IsCollisionFaceFull(Below, FIntVector(0, 0, 1));
}

bool FSnowLayerBlock::CanBeReplaced(uint16 State, const FBlockReplaceContext& Context) const
{
	// SnowLayerBlock.canBeReplaced: drugi predmet (ili puni snijeg) zamijeni samo jedan sloj; snijeg na snijegu dodaje
	// sloj, a na kliknutom snijegu samo klikom na gornju stranicu
	const int32 Layers = GetDefinition().GetValue(State, BSP::Layers);
	if (GetDefinition().PlaceableFromItem != Context.Item || Layers >= 8)
	{
		return Layers == 1;
	}
	return !Context.bReplacingClicked || Context.ClickedFace.Z > 0;
}

TOptional<uint16> FSnowLayerBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// SnowLayerBlock.getStateForPlacement: snijeg na mjestu snijega dobiva sloj vise (najvise 8)
	if (Context.Level.GetBlockTypeAt(Context.Pos) == GetDefinition().BlockType)
	{
		const uint16 Existing = Context.Level.GetBlockStateAt(Context.Pos);
		return GetDefinition().SetValue(Existing, BSP::Layers, FMath::Min(8, GetDefinition().GetValue(Existing, BSP::Layers) + 1));
	}
	return FBlockBehavior::GetStateForPlacement(Context);
}

void FSnowLayerBlock::RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const
{
	// SnowLayerBlock.randomTick: uz svjetlo blokova iznad 11 snijeg se otopi (dropResources bez alata, pa removeBlock)
	if (Level.GetBlockLightAt(Pos) > 11)
	{
		Level.DestroyBlockAt(Pos, /*bDropItems=*/true);
	}
}

// === ZEMLJANI PUT ===

TOptional<FBlockCellState> FDirtPathBlock::GetBlockForPlacement(const FBlockPlaceContext& Context) const
{
	// DirtPathBlock.getStateForPlacement: pod cvrstom tvari se postavi zemlja
	if (!IsUncovered(Context.Level, Context.Pos))
	{
		return FBlockCellState{ EBlockType::Dirt, 0 };
	}
	return FBlockBehavior::GetBlockForPlacement(Context);
}

void FDirtPathBlock::OnNeighborChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FIntVector& From) const
{
	// DirtPathBlock.updateShape: blok iznad je postao cvrst - za jedan tick postane zemlja
	if (!IsUncovered(Level, Pos))
	{
		Level.ScheduleBlockTick(Pos, 1);
	}
}

void FDirtPathBlock::Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	// DirtPathBlock.tick -> FarmBlock.turnToDirt: postane zemlja (bez guranja entiteta prema gore)
	if (!IsUncovered(Level, Pos))
	{
		Level.SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Dirt);
	}
}

bool FDirtPathBlock::IsUncovered(const IVoxelLevelReader& Level, const FIntVector& Pos)
{
	const FIntVector Above = Pos + FIntVector(0, 0, 1);
	const UBlockRegistry* Registry = Level.GetRegistry();
	return !Registry || !Registry->HasBlockTag(Level.GetBlockTypeAt(Above), TEXT("legacy_solid"))
		|| BehaviorAt(Level, Above) == EBlockBehavior::FenceGate;
}

// === SKELA ===

void FScaffoldingBlock::OnPlace(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	// ScaffoldingBlock.onPlace: tick za jedan tick
	Level.ScheduleBlockTick(Pos, 1);
}

void FScaffoldingBlock::OnNeighborChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FIntVector& From) const
{
	// ScaffoldingBlock.updateShape: tick za jedan tick
	Level.ScheduleBlockTick(Pos, 1);
}

void FScaffoldingBlock::Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	// ScaffoldingBlock.tick: nova udaljenost i bottom. Na 7 skela koja je vec bila na 7 postane blok koji pada
	// (FallingBlockEntity.fall), a ostala se razbije s plijenom (destroyBlock(pos, true))
	const FBlockDefinition& Def = GetDefinition();
	const int32 Distance = GetDistance(Level, Pos);
	uint16 NewState = Def.SetValue(State, BSP::Distance, Distance);
	NewState = Def.SetValue(NewState, BSP::Bottom, IsBottom(Level, Pos, Distance));
	if (Distance == MaxDistance)
	{
		if (Def.GetValue(State, BSP::Distance) == MaxDistance)
		{
			Level.SetBlockStateAt(Pos, NewState);
			Level.StartFalling(Pos);
		}
		else
		{
			Level.DestroyBlockAt(Pos, /*bDropItems=*/true);
		}
		return;
	}
	if (NewState != State)
	{
		// setBlock s obavijesti susjedima: njihov updateShape im zakaze tick
		Level.SetBlockStateAt(Pos, NewState);
		Level.NotifyNeighborsChanged(Pos);
	}
}

int32 FScaffoldingBlock::GetDistance(const IVoxelLevelReader& Level, const FIntVector& Pos)
{
	const UBlockRegistry* Registry = Level.GetRegistry();
	const auto DistanceOf = [&Level, Registry](const FIntVector& At)
	{
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Level.GetBlockTypeAt(At)) : nullptr;
		return Def ? Def->GetValue(Level.GetBlockStateAt(At), BSP::Distance) : MaxDistance;
	};

	// Skela ispod daje svoju udaljenost; puna gornja stranica bloka ispod daje 0
	const FIntVector Below = Pos + FIntVector(0, 0, -1);
	int32 Distance = MaxDistance;
	if (BehaviorAt(Level, Below) == EBlockBehavior::Scaffolding)
	{
		Distance = DistanceOf(Below);
	}
	else if (Level.IsFaceSturdy(Below, FIntVector(0, 0, 1)))
	{
		return 0;
	}

	// Vodoravni susjedi redom (Direction.Plane.HORIZONTAL): susjedna skela + 1; 1 je najmanje sto moze biti
	static const FIntVector Horizontal[4] = { FIntVector(0, -1, 0), FIntVector(1, 0, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0) };
	for (const FIntVector& Direction : Horizontal)
	{
		const FIntVector Neighbor = Pos + Direction;
		if (BehaviorAt(Level, Neighbor) != EBlockBehavior::Scaffolding)
		{
			continue;
		}
		Distance = FMath::Min(Distance, DistanceOf(Neighbor) + 1);
		if (Distance == 1)
		{
			break;
		}
	}
	return Distance;
}

bool FScaffoldingBlock::IsBottom(const IVoxelLevelReader& Level, const FIntVector& Pos, int32 Distance)
{
	return Distance > 0 && BehaviorAt(Level, Pos + FIntVector(0, 0, -1)) != EBlockBehavior::Scaffolding;
}
