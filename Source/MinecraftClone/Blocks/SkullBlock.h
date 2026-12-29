// Glave mobova po Minecraftovim SkullBlock i WallSkullBlock (Docs/PLAN_AllBlocks.md, korak 9, dio 9f): postavljanje.
// Nemaju uvjet opstanka. Test je Tests/SkullTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** SkullBlock: rotation (16 smjerova) prema igracu */
class FSkullBlock : public FBlockBehavior
{
public:
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};

/** WallSkullBlock: facing od prvog vodoravnog susjeda koji nije zamjenjiv; ne otpada kad ga nestane */
class FWallSkullBlock : public FBlockBehavior
{
public:
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};
