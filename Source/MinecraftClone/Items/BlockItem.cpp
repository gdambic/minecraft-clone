#include "BlockItem.h"
#include "ItemStack.h"

EBlockUseResult FBlockItem::UseOn(IVoxelLevelAccessor& Level, const FItemUseOnContext& Context, FInventorySlot& Held) const
{
	if (!Level.PlaceItem(Context.ClickedPos, Context.ClickedFace, Held.ItemType, Context.LookDirection, Context.ClickLocation,
		Context.bSecondaryUse))
	{
		return EBlockUseResult::Fail;
	}
	Held.Shrink();
	return EBlockUseResult::Success;
}
