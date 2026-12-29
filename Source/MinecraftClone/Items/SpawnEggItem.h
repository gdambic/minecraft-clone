// Jaje za stvaranje (Minecraftov SpawnEggItem, Docs/PLAN_AllBlocks.md, dio 7f).

#pragma once

#include "ItemBehavior.h"

/** SpawnEggItem: stvaratelju zada vrstu, drugdje stvori stvorenje na kliknutom bloku ili do njega */
class FSpawnEggItem : public FItemBehavior
{
public:
	virtual EBlockUseResult UseOn(IVoxelLevelAccessor& Level, const FItemUseOnContext& Context, FInventorySlot& Held) const override;
};
