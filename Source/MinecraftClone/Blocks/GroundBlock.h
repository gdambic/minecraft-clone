// Blokovi tla po Minecraftovim FallingBlock (pijesak, sljunak), SnowLayerBlock i DirtPathBlock (Docs/PLAN_AllBlocks.md,
// korak 5) te skela po ScaffoldingBlock (dio 4e2). Testovi su Tests/GroundTest.cpp, TickTest.cpp i ScaffoldTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** FallingBlock: bez oslonca ispod sebe pada nakon 2 ticka */
class FFallingBlock : public FBlockBehavior
{
public:
	virtual void OnPlace(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;
	virtual void OnNeighborChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FIntVector& From) const override;
	virtual void Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;

	/** FallingBlock.getDelayAfterPlace */
	static constexpr int32 DelayAfterPlace = 2;
};

/** SnowLayerBlock: layers 1-8, topi se uz svjetlo blokova iznad 11 */
class FSnowLayerBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;

	virtual bool CanBeReplaced(uint16 State, const FBlockReplaceContext& Context) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;

	virtual void RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const override;
};

/** DirtPathBlock: nastaje lopatom; pod cvrstom tvari postane zemlja */
class FDirtPathBlock : public FBlockBehavior
{
public:
	virtual TOptional<FBlockCellState> GetBlockForPlacement(const FBlockPlaceContext& Context) const override;
	virtual void OnNeighborChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FIntVector& From) const override;
	virtual void Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;

	/**
	 * DirtPathBlock.canSurvive: iznad nije cvrsta tvar (isSolid), ili su iznad vrata ograde. Put se ne razbije kad to
	 * ne vrijedi, nego postane zemlja, pa ovo nije CanSurvive
	 */
	static bool IsUncovered(const IVoxelLevelReader& Level, const FIntVector& Pos);
};

/** ScaffoldingBlock: distance do oslonca (0-7) i bottom; na 7 pada ili se lomi */
class FScaffoldingBlock : public FBlockBehavior
{
public:
	virtual void OnPlace(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;
	virtual void OnNeighborChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FIntVector& From) const override;
	virtual void Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;

	/** ScaffoldingBlock.getDistance: skela ispod daje svoju udaljenost, puna gornja stranica ispod 0, susjedna skela + 1 */
	static int32 GetDistance(const IVoxelLevelReader& Level, const FIntVector& Pos);

	/** ScaffoldingBlock.isBottom: distance > 0 i blok ispod nije skela */
	static bool IsBottom(const IVoxelLevelReader& Level, const FIntVector& Pos, int32 Distance);

	/** ScaffoldingBlock: udaljenost 7 znaci bez oslonca */
	static constexpr int32 MaxDistance = 7;
};
