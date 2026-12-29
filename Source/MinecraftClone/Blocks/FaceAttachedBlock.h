// Gumb i poluga po Minecraftovim FaceAttachedHorizontalDirectionalBlock, LeverBlock i ButtonBlock
// (Docs/PLAN_Structures.md). Test je Tests/UseTest.cpp, drveni gumb Tests/ShapeTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** FaceAttachedHorizontalDirectionalBlock: svojstva face (floor/wall/ceiling) i facing, na cvrstoj stranici susjeda */
class FFaceAttachedBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};

/** LeverBlock: desni klik prebacuje svojstvo powered */
class FLeverBlock : public FFaceAttachedBlock
{
public:
	virtual bool UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const override;
};

/** ButtonBlock: desni klik ga pritisne, a vraca se sam nakon PressTicks tickova */
class FButtonBlock : public FFaceAttachedBlock
{
public:
	explicit FButtonBlock(const TSharedPtr<FJsonObject>& Entry);

	virtual bool UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const override;
	virtual void Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;

	/** Koliko tickova gumb ostaje pritisnut (JSON "pressTicks", ButtonBlock.ticksToStayPressed; kameni 20, drveni 30) */
	int32 GetPressTicks() const { return PressTicks; }

private:
	int32 PressTicks = 20;
};
