// Ametist i ukrasni blokovi (Docs/PLAN_AllBlocks.md, korak 9, dio 9c). Pupajuci ametist u nasumicnom ticku stvara
// pupoljke na susjednim stranicama (BuddingAmethystBlock); pupoljak i grozd stoje na cvrstoj stranici bloka iza sebe
// (pravila su u CanBlockSurvive i PlaceItemInCell). Smola, kapljicnjak i teska jezgra nemaju vlastitih pravila: grumen
// smole je MultifaceBlock kao lisaj. Test je u Tests/AmethystTest.cpp.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"

using namespace VoxelGrid;

namespace
{
	// Direction.values() redom (BuddingAmethystBlock.DIRECTIONS): down, up, north, south, west, east
	const FIntVector GAmethystDirections[6] = {
		FIntVector(0, 0, -1), FIntVector(0, 0, 1), FIntVector(0, -1, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0), FIntVector(1, 0, 0)
	};

	// BuddingAmethystBlock.GROWTH_CHANCE: tick uspije kad je nextInt(5) == 0
	constexpr int32 GAmethystGrowthChance = 5;
}

void AVoxelWorld::TickBuddingAmethyst(const FIntVector& Pos)
{
	// BuddingAmethystBlock.randomTick: s 1/5 odabere jedan od sest smjerova. U zrak (canClusterGrowAtState; vode u
	// celijama igra nema) dode mali pupoljak, a pupoljak koji gleda u taj smjer naraste za stupanj: mali -> srednji ->
	// veliki -> grozd. Novi blok gleda u odabrani smjer (setBlockAndUpdate)
	if (BlockTickRandom.RandHelper(GAmethystGrowthChance) != 0)
	{
		return;
	}
	const FIntVector Direction = GAmethystDirections[BlockTickRandom.RandHelper(6)];
	const FIntVector Target = Pos + Direction;
	if (!IsValidZ(Target.Z))
	{
		return;
	}
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Registry)
	{
		return;
	}
	const EBlockType Current = GetBlockTypeAt(Target);
	EBlockType Grown = EBlockType::Air;
	if (Current == EBlockType::Air)
	{
		Grown = EBlockType::SmallAmethystBud;
	}
	else if (Current == EBlockType::SmallAmethystBud || Current == EBlockType::MediumAmethystBud || Current == EBlockType::LargeAmethystBud)
	{
		const FBlockDefinition* CurrentDef = Registry->GetBlockDefinition(Current);
		if (CurrentDef && CurrentDef->GetFacing(GetBlockStateAt(Target)) == Direction)
		{
			Grown = Current == EBlockType::SmallAmethystBud ? EBlockType::MediumAmethystBud
				: Current == EBlockType::MediumAmethystBud ? EBlockType::LargeAmethystBud
				: EBlockType::AmethystCluster;
		}
	}
	const FBlockDefinition* GrownDef = Grown != EBlockType::Air ? Registry->GetBlockDefinition(Grown) : nullptr;
	if (GrownDef)
	{
		SetBlockType(Target.X, Target.Y, Target.Z, Grown,
			GrownDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Direction)));
	}
}
