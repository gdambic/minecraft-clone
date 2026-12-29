// Lisce po Minecraftovom LeavesBlock (Docs/PLAN_AllBlocks.md, dio 6a): udaljenost do debla (1-7) po susjedima,
// persistent kad ga postavi igrac, trulenje na udaljenosti 7. Blok gljive i korijenje mangrove po HugeMushroomBlock
// i MangroveRootsBlock (dio 6d). Testovi su Tests/LeafTest.cpp i Tests/PlantBlockTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** LeavesBlock */
class FLeavesBlock : public FBlockBehavior
{
public:
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
	virtual void OnNeighborChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FIntVector& From) const override;
	virtual void Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;
	virtual void RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const override;

	/** LeavesBlock.decaying: lisce koje nije postavio igrac na udaljenosti 7 */
	bool IsDecaying(uint16 State) const;

	/** LeavesBlock.updateDistance: najmanja udaljenost susjeda + 1, najvise 7 */
	static int32 ComputeDistance(const IVoxelLevelReader& Level, const FIntVector& Pos);

	/** LeavesBlock.getDistanceAt: deblo (oznaka logs) 0, blok sa svojstvom distance njegova vrijednost, inace 7 */
	static int32 GetDistanceAt(const IVoxelLevelReader& Level, const FIntVector& Pos);
};

/** HugeMushroomBlock: stranica (north ... down) postaje false kad je do nje isti blok i takva ostaje */
class FHugeMushroomBlock : public FBlockBehavior
{
public:
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
};

/** MangroveRootsBlock: ploha na rubu bloka se ne crta uz isti blok ili punu kocku (svojstva stranica) */
class FMangroveRootsBlock : public FBlockBehavior
{
public:
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
};
