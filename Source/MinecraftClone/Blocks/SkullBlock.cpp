#include "SkullBlock.h"
#include "SignBlock.h"

namespace BSP = BlockStateProperties;

TOptional<uint16> FSkullBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// SkullBlock.getStateForPlacement: RotationSegment.convertToSegment(yRot), bez +180 kao kod znaka; lice modela gleda
	// na sjever pri rotation 0, dakle prema igracu
	return GetDefinition().SetValue(0, BSP::Rotation, SignBlock::RotationSegment(Context.GetRotation()));
}

TOptional<uint16> FWallSkullBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// WallSkullBlock.getStateForPlacement: prvi vodoravni smjer s popisa u kojem susjed nije zamjenjiv (canBeReplaced,
	// zrak jest); glava gleda od njega i ne treba mu cvrstu stranicu
	for (const FIntVector& Direction : Context.NearestLookingDirections)
	{
		if (Direction.Z != 0)
		{
			continue;
		}
		const FIntVector Neighbor = Context.Pos + Direction;
		if (Context.Level.GetBlockTypeAt(Neighbor) == EBlockType::Air || Context.Level.IsReplaceableFor(Neighbor, Context.Item))
		{
			continue;
		}
		return GetDefinition().SetValue(0, BSP::Facing, Direction * -1);
	}
	return {};
}
