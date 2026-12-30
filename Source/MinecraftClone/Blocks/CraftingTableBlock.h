// Blokovi ciji desni klik otvara prozor bez sadrzaja bloka, po Minecraftovim CraftingTableBlock i StonecutterBlock
// (Docs/PLAN_Refactoring.md, korak 10): blok vrati menu (getMenuProvider), a otvara ga igrac (Player.openMenu).
// Testovi su Tests/StonecutterTest.cpp i rucni test radnog stola u editoru.

#pragma once

#include "BlockBehavior.h"
#include "RotatedBlock.h"

/** CraftingTableBlock: prozor izrade 3x3 (CraftingMenu) */
class FCraftingTableBlock : public FBlockBehavior
{
public:
	virtual bool UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const override;
};

/** StonecutterBlock: facing suprotno od pogleda (kao glazirana terakota); prozor rezaca (StonecutterMenu) */
class FStonecutterBlock : public FGlazedTerracottaBlock
{
public:
	virtual bool UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const override;
};
