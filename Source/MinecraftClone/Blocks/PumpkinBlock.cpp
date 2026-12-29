#include "PumpkinBlock.h"
#include "BlockRegistry.h"

namespace BSP = BlockStateProperties;

EBlockUseResult FPumpkinBlock::UseItemOn(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FInventorySlot& InOutHeld,
	const FBlockUseContext& Context) const
{
	const FBlockDefinition& Def = GetDefinition();
	if (InOutHeld.IsEmpty() || InOutHeld.ItemType != EItemType::Shears || Def.ShearsCarveBlock == EBlockType::Air)
	{
		return FBlockBehavior::UseItemOn(Level, Pos, State, InOutHeld, Context);
	}
	FIntVector Facing(FMath::RoundToInt(Context.HitNormal.X), FMath::RoundToInt(Context.HitNormal.Y), FMath::RoundToInt(Context.HitNormal.Z));
	if (Facing.Z != 0 || Facing == FIntVector::ZeroValue)
	{
		const FVector& Look = Context.LookDirection;
		Facing = FMath::Abs(Look.X) >= FMath::Abs(Look.Y)
			? FIntVector(Look.X >= 0. ? -1 : 1, 0, 0) : FIntVector(0, Look.Y >= 0. ? -1 : 1, 0);
	}
	const FBlockDefinition* CarvedDef = Level.GetRegistry()->GetBlockDefinition(Def.ShearsCarveBlock);
	const uint16 CarvedState = CarvedDef && CarvedDef->HasProperty(BSP::Facing) ? CarvedDef->SetValue(0, BSP::Facing, Facing) : 0;
	Level.PlayEventSoundAt(Pos, TEXT("block.pumpkin.carve"));
	Level.SetBlockType(Pos.X, Pos.Y, Pos.Z, Def.ShearsCarveBlock, CarvedState);
	return EBlockUseResult::Success;
}
