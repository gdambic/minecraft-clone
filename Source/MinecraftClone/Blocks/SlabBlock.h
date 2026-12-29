// Ploca po Minecraftovom SlabBlock: donja, gornja ili dvostruka (svojstvo type). Testovi su Tests/ShapeTest.cpp i
// Tests/UseTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** SlabBlock: svojstvo type (bottom/top/double); ista ploca na polovici daje dvostruku */
class FSlabBlock : public FBlockBehavior
{
public:
	virtual bool CanBeReplaced(uint16 State, const FBlockReplaceContext& Context) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};
