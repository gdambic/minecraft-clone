// Alati s desnim klikom na blok: sjekira (Minecraftov AxeItem) i lopata (ShovelItem).

#pragma once

#include "ItemBehavior.h"

/** AxeItem: guli deblo i drvo, struze oksidaciju i skida vosak s bakra */
class FAxeItem : public FItemBehavior
{
public:
	virtual EBlockUseResult UseOn(IVoxelLevelAccessor& Level, const FItemUseOnContext& Context, FInventorySlot& Held) const override;
};

/** ShovelItem: od trave, zemlje i slicnog (oznaka shovel_flattenable) pravi zemljani put */
class FShovelItem : public FItemBehavior
{
public:
	virtual EBlockUseResult UseOn(IVoxelLevelAccessor& Level, const FItemUseOnContext& Context, FInventorySlot& Held) const override;
};
