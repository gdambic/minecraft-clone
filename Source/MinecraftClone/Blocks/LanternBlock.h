// Fenjer po Minecraftovom LanternBlock (Docs/PLAN_AllBlocks.md, korak 8). Test je Tests/LanternTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** LanternBlock: stoji na sredini gornje stranice bloka ispod ili visi (hanging) sa sredine donje stranice bloka iznad */
class FLanternBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};
