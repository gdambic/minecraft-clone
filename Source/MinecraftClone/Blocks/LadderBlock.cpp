#include "LadderBlock.h"

namespace BSP = BlockStateProperties;

bool FLadderBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// LadderBlock.canSurvive: cvrsta stranica bloka iza ljestava, okrenuta prema njima
	const FIntVector Facing = GetDefinition().GetFacing(State);
	return Facing != FIntVector::ZeroValue && Level.IsFaceSturdy(Pos - Facing, Facing);
}

TOptional<uint16> FLadderBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// LadderBlock.getStateForPlacement: prvi vodoravni smjer s popisa (najblizi pogledu, kliknuta stranica prva)
	// uz ciji blok ljestve mogu stajati; gledaju od njega
	for (const FIntVector& Direction : Context.NearestLookingDirections)
	{
		if (Direction.Z != 0)
		{
			continue;
		}
		const uint16 Candidate = GetDefinition().SetValue(0, BSP::Facing, Direction * -1);
		if (CanSurvive(Context.Level, Context.Pos, Candidate))
		{
			return Candidate;
		}
	}
	return {};
}

bool FCarpetBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// CarpetBlock.canSurvive: !level.isEmptyBlock(pos.below())
	return Level.GetBlockTypeAt(Pos + FIntVector(0, 0, -1)) != EBlockType::Air;
}
