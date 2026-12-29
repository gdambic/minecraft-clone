// Bundeva (Minecraftov PumpkinBlock, Docs/PLAN_AllBlocks.md, dio 6d): skare je izrezbare u blok "shearsCarve".

#pragma once

#include "BlockBehavior.h"

class FPumpkinBlock : public FBlockBehavior
{
public:
	/**
	 * PumpkinBlock.useItemOn: skare izrezbare bundevu prema kliknutoj stranici, a klik odozgo ili odozdo prema igracu
	 * (player.getDirection().getOpposite()); svira block.pumpkin.carve. Sjemenke iz tablice carve/pumpkin ne ispadnu,
	 * jer ih igra nema (cekaju oranicu, odluka 2).
	 */
	virtual EBlockUseResult UseItemOn(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FInventorySlot& InOutHeld,
		const FBlockUseContext& Context) const override;
};
