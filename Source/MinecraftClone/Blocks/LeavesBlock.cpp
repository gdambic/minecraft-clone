#include "LeavesBlock.h"
#include "BlockRegistry.h"

namespace BSP = BlockStateProperties;

namespace
{
	/** LeavesBlock.DECAY_DISTANCE: lisce na toj udaljenosti nema debla u dosegu */
	constexpr int32 GLeafDecayDistance = 7;

	/** Direction.values(): dolje, gore, sjever, jug, zapad, istok (Minecraftov y je nas Z, sjever -Y) */
	const FIntVector GNeighborDirections[6] = {
		FIntVector(0, 0, -1), FIntVector(0, 0, 1), FIntVector(0, -1, 0),
		FIntVector(0, 1, 0), FIntVector(-1, 0, 0), FIntVector(1, 0, 0)
	};
}

TOptional<uint16> FLeavesBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// LeavesBlock.getStateForPlacement: persistent, udaljenost po susjedima (updateDistance)
	const uint16 State = GetDefinition().SetValue(0, BSP::Persistent, true);
	return GetDefinition().SetValue(State, BSP::Distance, ComputeDistance(Context.Level, Context.Pos));
}

void FLeavesBlock::OnNeighborChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FIntVector& From) const
{
	// LeavesBlock.updateShape: tick za jedan tick ako susjed nije deblo ili udaljenost ne odgovara
	const int32 Distance = GetDistanceAt(Level, From) + 1;
	if (Distance != 1 || GetDefinition().GetValue(State, BSP::Distance) != Distance)
	{
		Level.ScheduleBlockTick(Pos, 1);
	}
}

void FLeavesBlock::Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	// LeavesBlock.tick: setBlock(updateDistance(state), 3); isto stanje ne mijenja nista
	const uint16 NewState = GetDefinition().SetValue(State, BSP::Distance, ComputeDistance(Level, Pos));
	if (NewState != State)
	{
		Level.SetBlockStateAt(Pos, NewState);
		Level.NotifyNeighborsChanged(Pos);
	}
}

void FLeavesBlock::RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const
{
	// LeavesBlock.randomTick: lisce koje trune ispusti plijen (dropResources bez alata) i nestane
	if (IsDecaying(State))
	{
		Level.DestroyBlockAt(Pos, /*bDropItems=*/true);
	}
}

bool FLeavesBlock::IsDecaying(uint16 State) const
{
	return !GetDefinition().GetOptionalValue(State, BSP::Persistent).Get(false)
		&& GetDefinition().GetOptionalValue(State, BSP::Distance).Get(0) == GLeafDecayDistance;
}

int32 FLeavesBlock::ComputeDistance(const IVoxelLevelReader& Level, const FIntVector& Pos)
{
	// LeavesBlock.updateDistance: susjedi redom Direction.values(), staje kad nade deblo
	int32 Distance = GLeafDecayDistance;
	for (const FIntVector& Direction : GNeighborDirections)
	{
		Distance = FMath::Min(Distance, GetDistanceAt(Level, Pos + Direction) + 1);
		if (Distance == 1)
		{
			break;
		}
	}
	return Distance;
}

int32 FLeavesBlock::GetDistanceAt(const IVoxelLevelReader& Level, const FIntVector& Pos)
{
	// LeavesBlock.getOptionalDistanceAt: oznaka logs daje 0, blok sa svojstvom distance (lisce, ali i
	// skela) svoju vrijednost; getDistanceAt sve ostalo broji kao 7
	const UBlockRegistry* Registry = Level.GetRegistry();
	const EBlockType Type = Level.GetBlockTypeAt(Pos);
	if (!Registry || Type == EBlockType::Air)
	{
		return GLeafDecayDistance;
	}
	if (Registry->HasBlockTag(Type, TEXT("logs")))
	{
		return 0;
	}
	const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
	const TOptional<int32> Value = Def ? Def->GetOptionalValue(Level.GetBlockStateAt(Pos), BSP::Distance) : TOptional<int32>();
	return Value.Get(GLeafDecayDistance);
}

FBlockCellState FHugeMushroomBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// HugeMushroomBlock.updateShape: stranica do istog bloka postaje false i takva ostaje kad susjed ode.
	// Postavljen blok ima sve stranice true, pa ovo daje i getStateForPlacement (!susjed.is(this)).
	const FBlockDefinition& Def = GetDefinition();
	uint16 Result = State;
	for (const FIntVector& Direction : GNeighborDirections)
	{
		if (Level.GetBlockTypeAt(Pos + Direction) == Def.BlockType)
		{
			Result = Def.SetValue(Result, *BSP::BySide(Direction), false);
		}
	}
	return { Def.BlockType, Result };
}

FBlockCellState FMangroveRootsBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// Ploha s cullface se ne crta (Block.shouldRenderFace) uz isti blok (MangroveRootsBlock.skipRendering)
	// ili uz punu kocku koja zaklanja (canOcclude: lisce i staklo ne zaklanjaju; lisce kod nas ne zaustavlja svjetlo)
	const FBlockDefinition& Def = GetDefinition();
	const UBlockRegistry& Registry = *Level.GetRegistry();
	uint16 Result = State;
	for (const FIntVector& Direction : GNeighborDirections)
	{
		const EBlockType Other = Level.GetBlockTypeAt(Pos + Direction);
		const FBlockDefinition* OtherDef = Other != EBlockType::Air ? Registry.GetBlockDefinition(Other) : nullptr;
		const bool bCulled = Other == Def.BlockType || (OtherDef && OtherDef->bFullCube && OtherDef->bBlocksLight);
		Result = Def.SetValue(Result, *BSP::BySide(Direction), !bCulled);
	}
	return { Def.BlockType, Result };
}
