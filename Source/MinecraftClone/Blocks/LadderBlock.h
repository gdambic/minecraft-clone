// Ljestve i tepih po Minecraftovim LadderBlock i CarpetBlock. Testovi su Tests/ClimbTest.cpp i Tests/ShapeTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** LadderBlock: na cvrstoj stranici bloka iza sebe; penjalica (oznaka climbable) */
class FLadderBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};

/** CarpetBlock: opstaje dok ispod nije zrak */
class FCarpetBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
};
