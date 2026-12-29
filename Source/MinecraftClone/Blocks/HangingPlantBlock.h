// Visece biljke (Docs/PLAN_AllBlocks.md, korak 6, dio 6e), prepisano iz bytecodea 1.21.11: viseci korijen
// (HangingRootsBlock), blijeda viseca mahovina (HangingMossBlock) i cvijet spora (SporeBlossomBlock).
// Test je Tests/FlatPlantTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** HangingRootsBlock: visi s cvrste donje stranice bloka iznad */
class FHangingRootsBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
};

/** HangingMossBlock: visi s pune stranice bloka iznad ili s iste mahovine; tip na dnu niza */
class FHangingMossBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual bool BreaksOnScheduledTick() const override { return true; }
	virtual void OnNeighborChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FIntVector& From) const override;
	virtual void Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;
	virtual bool AnimateTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const override;

	/** HangingMossBlock.getTip: zadnja mahovina niza prema dolje */
	static FIntVector GetTip(const IVoxelLevelReader& Level, const FIntVector& Pos);
};

/** SporeBlossomBlock: visi sa sredine donje stranice bloka iznad; ispusta spore */
class FSporeBlossomBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual bool AnimateTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const override;
};
