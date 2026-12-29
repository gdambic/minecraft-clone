// Blokovi kojima postavljanje zada smjer, po Minecraftovim RotatedPillarBlock (deblo, kost, lanac) i
// GlazedTerracottaBlock (i rezac kamena). Test je Tests/CubeTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** RotatedPillarBlock: svojstvo axis po osi kliknute stranice */
class FRotatedPillarBlock : public FBlockBehavior
{
public:
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};

/** GlazedTerracottaBlock: svojstvo facing suprotno od vodoravnog smjera pogleda igraca */
class FGlazedTerracottaBlock : public FBlockBehavior
{
public:
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};
