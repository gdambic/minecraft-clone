// Ametist po Minecraftovim AmethystClusterBlock (pupoljci i grozd) i BuddingAmethystBlock (Docs/PLAN_AllBlocks.md,
// korak 9, dio 9c). Smola, kapljicnjak i teska jezgra nemaju vlastitih pravila: grumen smole je MultifaceBlock kao
// lisaj. Test je Tests/AmethystTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** AmethystClusterBlock: facing = kliknuta stranica, na cvrstoj stranici bloka iza sebe */
class FAmethystClusterBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};

/** BuddingAmethystBlock: u nasumicnom ticku na susjednoj stranici nastane ili naraste pupoljak */
class FBuddingAmethystBlock : public FBlockBehavior
{
public:
	virtual void RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const override;

	/** BuddingAmethystBlock.GROWTH_CHANCE: tick uspije kad je nextInt(5) == 0 */
	static constexpr int32 GrowthChance = 5;
};
