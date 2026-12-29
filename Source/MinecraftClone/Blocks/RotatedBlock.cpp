#include "RotatedBlock.h"

namespace BSP = BlockStateProperties;

TOptional<uint16> FRotatedPillarBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// RotatedPillarBlock.getStateForPlacement: os kliknute stranice. Minecraftova os y je nasa Z; east/west je os x
	// (nasa X), north/south os z (nasa Y)
	const FIntVector& Face = Context.ClickedFace;
	const EBlockAxis Axis = Face.Z != 0 || Face == FIntVector::ZeroValue ? EBlockAxis::Y : Face.X != 0 ? EBlockAxis::X : EBlockAxis::Z;
	return GetDefinition().SetValue(0, BSP::Axis, Axis);
}

TOptional<uint16> FGlazedTerracottaBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// GlazedTerracottaBlock.getStateForPlacement: facing = getHorizontalDirection().getOpposite()
	return GetDefinition().SetValue(0, BSP::Facing, Context.HorizontalDirection * -1);
}
