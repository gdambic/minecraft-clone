// Biljke na tlu po Minecraftovim VegetationBlock, MangrovePropaguleBlock, DoublePlantBlock i EyeblossomBlock
// (Docs/PLAN_AllBlocks.md, dijelovi 6a i 6b). Testovi su Tests/LeafTest.cpp i Tests/PlantTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** Minecraftov VegetationBlock (sadnica, trava, cvijet): stoji na bloku s oznakom dirt (ili PlaceOn, PlaceOnTag) */
class FPlantBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
};

/** MangrovePropaguleBlock: kao biljka (i na glini); viseca (hanging) treba lisce mangrove iznad */
class FMangrovePropaguleBlock : public FPlantBlock
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};

/** DoublePlantBlock: dvije polovice (half) koje nastaju i nestaju zajedno */
class FDoublePlantBlock : public FPlantBlock
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
	virtual void SetPlacedBy(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
};

/** EyeblossomBlock: cvijet koji se otvara i zatvara po dobu dana */
class FEyeblossomBlock : public FPlantBlock
{
public:
	virtual void Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;
	virtual void RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const override;

	/** EnvironmentAttributes.EYEBLOSSOM_OPEN u dobu dana DayTime */
	static bool IsOpenTime(int64 DayTime);

private:
	/** EyeblossomBlock.tryChangingState: dugi zvuk iz nasumicnog ticka, kratki iz odgodenog */
	void TryChangingState(IVoxelLevelAccessor& Level, const FIntVector& Pos, bool bLongSound) const;
};
