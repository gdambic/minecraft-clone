// Stepenice po Minecraftovom StairBlock: facing po pogledu, half po kliku, shape po susjednim stepenicama.
// Test je Tests/StairTest.cpp.

#pragma once

#include "BlockBehavior.h"

class FStairBlock : public FBlockBehavior
{
public:
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;

private:
	/** StairBlock.getStairsShape */
	EStairsShape GetStairsShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const;
};
