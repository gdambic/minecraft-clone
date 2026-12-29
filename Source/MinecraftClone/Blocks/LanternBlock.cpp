#include "LanternBlock.h"

namespace BSP = BlockStateProperties;

bool FLanternBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// LanternBlock.canSurvive: Block.canSupportCenter bloka u smjeru oslonca - viseci (hanging) donje stranice bloka
	// iznad, stojeci gornje stranice bloka ispod (puna stranica ili njezina sredina, npr. ograda i lanac)
	const bool bHanging = GetDefinition().GetValue(State, BSP::Hanging);
	return Level.CanSupportCenter(Pos + FIntVector(0, 0, bHanging ? 1 : -1), /*bTop=*/!bHanging);
}

TOptional<uint16> FLanternBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// LanternBlock.getStateForPlacement: prvi okomiti smjer s popisa u kojem fenjer opstaje; gore = viseci. Kliknuta
	// stranica bira samo poredak (BlockPlaceContext.getNearestLookingDirections)
	for (const FIntVector& Direction : Context.NearestLookingDirections)
	{
		const uint16 Candidate = GetDefinition().SetValue(0, BSP::Hanging, Direction.Z > 0);
		if (Direction.Z != 0 && CanSurvive(Context.Level, Context.Pos, Candidate))
		{
			return Candidate;
		}
	}
	return {};
}
