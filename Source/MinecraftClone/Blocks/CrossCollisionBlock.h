// Ograda, resetke i staklena ploca po Minecraftovim CrossCollisionBlock, FenceBlock i IronBarsBlock, i zid po
// WallBlock (Docs/PLAN_AllBlocks.md, korak 4b): stanje po susjedima (updateShape). Pravila su prepisana iz bytecodea
// FenceBlock.connectsTo, IronBarsBlock.attachsTo i WallBlock (connectsTo, updateShape, makeWallState, shouldRaisePost,
// isCovered). Test je Tests/ConnectTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** Je li susjed na strani spojiv i zasto (zajednicko ogradi, resetkama i zidu) */
struct FSideNeighbor
{
	EBlockType Type = EBlockType::Air;
	EBlockBehavior Behavior = EBlockBehavior::None;

	/** isFaceSturdy stranice susjeda okrenute prema bloku (bez oznake connection_exception) */
	bool bSolid = false;

	/** FenceGateBlock.connectsToDirection: vrata ograde okrenuta okomito na smjer spoja */
	bool bGate = false;
};

/** CrossCollisionBlock: svojstva north/east/south/west po susjedima */
class FCrossCollisionBlock : public FBlockBehavior
{
public:
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;

	/** Susjed bloka na poziciji u smjeru Direction */
	static FSideNeighbor GetSideNeighbor(const IVoxelLevelReader& Level, const FIntVector& Pos, const FIntVector& Direction);

protected:
	/** connectsTo / attachsTo */
	virtual bool ConnectsTo(const UBlockRegistry& Registry, const FSideNeighbor& Neighbor) const = 0;
};

/** FenceBlock */
class FFenceBlock : public FCrossCollisionBlock
{
protected:
	virtual bool ConnectsTo(const UBlockRegistry& Registry, const FSideNeighbor& Neighbor) const override;
};

/** IronBarsBlock (resetke i staklena ploca) */
class FIronBarsBlock : public FCrossCollisionBlock
{
protected:
	virtual bool ConnectsTo(const UBlockRegistry& Registry, const FSideNeighbor& Neighbor) const override;
};

/** WallBlock: strane none/low/tall i stup up po susjedima i bloku iznad */
class FWallBlock : public FBlockBehavior
{
public:
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;

private:
	/**
	 * WallBlock.isCovered(above.getCollisionShape().getFaceShape(DOWN), test): tlocrt donje stranice bloka na
	 * poziciji pokriva cijeli pravokutnik Rect (x1, z1, x2, z2 u Minecraftovim pikselima)
	 */
	static bool IsBottomFaceCovering(const IVoxelLevelReader& Level, const FIntVector& Pos, const float Rect[4]);
};
