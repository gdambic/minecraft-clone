// Predmet koji postavlja blok (Minecraftov BlockItem i podklase: StandingAndWallBlockItem, SignItem,
// ScaffoldingBlockItem, DoubleHighBlockItem). Koji blok i u kojem stanju odlucuje postavljanje u svijetu
// (AVoxelWorld::PlaceItemAt, BlockPlaceContext i getStateForPlacement bloka).

#pragma once

#include "ItemBehavior.h"

class FBlockItem : public FItemBehavior
{
public:
	/** BlockItem.useOn -> place: blok na kliknutoj celiji (ako je zamjenjiva) ili do kliknute stranice; uspjeh trosi jedan */
	virtual EBlockUseResult UseOn(IVoxelLevelAccessor& Level, const FItemUseOnContext& Context, FInventorySlot& Held) const override;
};
