// Zvono po Minecraftovom BellBlock (Docs/PLAN_AllBlocks.md, korak 9, dio 9e): oslonac, postavljanje i prijelaz izmedu
// jednog i dva zida. Zvonjava i ljuljanje tijela (BellBlockEntity) su u VoxelWorldBell.cpp. Test je Tests/BellTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** BellBlock: pod, strop, jedan ili dva zida (attachment) */
class FBellBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
};
