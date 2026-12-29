#include "StairBlock.h"
#include "BlockRegistry.h"

using BlockFacing::CounterClockWise;
namespace BSP = BlockStateProperties;

TOptional<uint16> FStairBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// StairBlock.getStateForPlacement: facing = vodoravni smjer pogleda; half = TOP za klik na donju stranicu ili u
	// gornju polovicu bocne; shape po susjedima (UpdateShape nakon postavljanja)
	const bool bTop = Context.ClickedFace.Z < 0 || (Context.ClickedFace.Z == 0 && Context.bClickUpperHalf);
	const uint16 State = GetDefinition().SetValue(0, BSP::Facing, Context.HorizontalDirection);
	return GetDefinition().SetValue(State, BSP::Half, bTop ? EHalf::Top : EHalf::Bottom);
}

FBlockCellState FStairBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	return { GetDefinition().BlockType, GetDefinition().SetValue(State, BSP::StairsShape, GetStairsShape(Level, Pos, State)) };
}

EStairsShape FStairBlock::GetStairsShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// StairBlock.getStairsShape (provjereno u bytecodeu): stepenica ispred s istom polovicom i
	// okomitim smjerom daje vanjski kut, stepenica iza unutarnji; canTakeShape: susjed s druge
	// strane nije stepenica istog smjera i polovice
	const FBlockDefinition& Def = GetDefinition();
	const UBlockRegistry& Registry = *Level.GetRegistry();
	const FIntVector Facing = Def.GetValue(State, BSP::Facing);
	const EHalf Half = Def.GetValue(State, BSP::Half);
	const auto StairAt = [&Level, &Registry](const FIntVector& At, FIntVector& OutFacing, EHalf& OutHalf)
	{
		const EBlockType Type = Level.GetBlockTypeAt(At);
		const FBlockDefinition* Other = Type != EBlockType::Air ? Registry.GetBlockDefinition(Type) : nullptr;
		if (!Other || Other->Behavior != EBlockBehavior::Stairs)
		{
			return false;
		}
		const uint16 OtherState = Level.GetBlockStateAt(At);
		OutFacing = Other->GetValue(OtherState, BSP::Facing);
		OutHalf = Other->GetValue(OtherState, BSP::Half);
		return true;
	};
	const auto CanTakeShape = [&](const FIntVector& Side)
	{
		FIntVector OtherFacing;
		EHalf OtherHalf;
		return !StairAt(Pos + Side, OtherFacing, OtherHalf) || OtherFacing != Facing || OtherHalf != Half;
	};
	const auto IsPerpendicular = [](const FIntVector& A, const FIntVector& B) { return (A.X == 0) != (B.X == 0); };

	FIntVector FrontFacing;
	EHalf FrontHalf;
	if (StairAt(Pos + Facing, FrontFacing, FrontHalf) && FrontHalf == Half
		&& IsPerpendicular(FrontFacing, Facing) && CanTakeShape(FrontFacing * -1))
	{
		return FrontFacing == CounterClockWise(Facing) ? EStairsShape::OuterLeft : EStairsShape::OuterRight;
	}
	FIntVector BackFacing;
	EHalf BackHalf;
	if (StairAt(Pos - Facing, BackFacing, BackHalf) && BackHalf == Half
		&& IsPerpendicular(BackFacing, Facing) && CanTakeShape(BackFacing))
	{
		return BackFacing == CounterClockWise(Facing) ? EStairsShape::InnerLeft : EStairsShape::InnerRight;
	}
	return EStairsShape::Straight;
}
