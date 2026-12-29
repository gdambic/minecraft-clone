// Predmeti koji se trose na bloku: kostano brasno (Minecraftov BoneMealItem) i sace (HoneycombItem).

#pragma once

#include "ItemBehavior.h"

/** BoneMealItem: blok s pravilom "bonemeal" naraste i brasno se potrosi */
class FBoneMealItem : public FItemBehavior
{
public:
	virtual EBlockUseResult UseOn(IVoxelLevelAccessor& Level, const FItemUseOnContext& Context, FInventorySlot& Held) const override;
};

/** HoneycombItem: bakar dobije vosak (WAXABLES) i sace se potrosi */
class FHoneycombItem : public FItemBehavior
{
public:
	virtual EBlockUseResult UseOn(IVoxelLevelAccessor& Level, const FItemUseOnContext& Context, FInventorySlot& Held) const override;
};
