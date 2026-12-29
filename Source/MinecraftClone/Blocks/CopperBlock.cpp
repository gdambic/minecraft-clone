#include "CopperBlock.h"
#include "BlockEntity.h"
#include "BlockRegistry.h"
#include "ContainerBlock.h"

namespace
{
	/** ChangeOverTimeBlock.changeOverTime: vjerojatnost da blok u nasumicnom ticku uopce pogleda susjede */
	constexpr float WeatheringTickChance = 0.05688889f;

	/** ChangeOverTimeBlock.SCAN_DISTANCE: susjedi do te Manhattanove udaljenosti */
	constexpr int32 WeatheringScanDistance = 4;
}

void WeatheringCopper::ChangeOverTime(IVoxelLevelAccessor& Level, const FIntVector& Pos, const FBlockDefinition& Def, FRandomStream& Random)
{
	// ChangeOverTimeBlock.changeOverTime: s vjerojatnoscu 0.0569 getNextState, pa setBlockAndUpdate
	const UBlockRegistry* Registry = Level.GetRegistry();
	if (Def.WeatheringNext == EBlockType::Air || Random.FRand() >= WeatheringTickChance || !Registry)
	{
		return;
	}

	// getNextState: blokovi koji oksidiraju (ChangeOverTimeBlock istog enuma, s voskom nisu) do Manhattanove udaljenosti 4.
	// Manje oksidiran susjed zaustavlja promjenu; inace vjerojatnost raste s udjelom vise oksidiranih:
	// ((vise + 1) / (vise + isti + 1))^2 * getChanceModifier
	int32 Same = 0;
	int32 Older = 0;
	for (int32 DX = -WeatheringScanDistance; DX <= WeatheringScanDistance; DX++)
	{
		for (int32 DY = -WeatheringScanDistance; DY <= WeatheringScanDistance; DY++)
		{
			for (int32 DZ = -WeatheringScanDistance; DZ <= WeatheringScanDistance; DZ++)
			{
				const int32 Distance = FMath::Abs(DX) + FMath::Abs(DY) + FMath::Abs(DZ);
				if (Distance == 0 || Distance > WeatheringScanDistance)
				{
					continue;
				}
				const EBlockType Type = Level.GetBlockTypeAt(Pos + FIntVector(DX, DY, DZ));
				const FBlockDefinition* Near = Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
				if (!Near || Near->WeatheringAge < 0)
				{
					continue;
				}
				if (Near->WeatheringAge < Def.WeatheringAge)
				{
					return;
				}
				(Near->WeatheringAge > Def.WeatheringAge ? Older : Same)++;
			}
		}
	}
	const float Ratio = (Older + 1.f) / (Older + Same + 1.f);
	if (Random.FRand() < Ratio * Ratio * Def.WeatheringChance)
	{
		ChangeBlock(Level, Pos, Def, Def.WeatheringNext);
	}
}

void WeatheringCopper::ChangeBlock(IVoxelLevelAccessor& Level, const FIntVector& Pos, const FBlockDefinition& Def, EBlockType NewType)
{
	const UBlockRegistry* Registry = Level.GetRegistry();
	const FBlockDefinition* NewDef = Registry ? Registry->GetBlockDefinition(NewType) : nullptr;
	if (!NewDef)
	{
		return;
	}
	const uint16 State = Level.GetBlockStateAt(Pos);

	// Sadrzaj bakrene skrinje ostaje (CopperChestBlock.shouldChangedStateKeepBlockEntity: nova vrsta u copper_chests)
	if (Def.Behavior == EBlockBehavior::Chest && Registry->HasBlockTag(NewType, TEXT("copper_chests")))
	{
		if (FBlockEntity* Entity = Level.GetBlockEntity(Pos, /*bCreate=*/false))
		{
			Entity->Type = NewType;
		}
	}
	Level.SetBlockType(Pos.X, Pos.Y, Pos.Z, NewType, NewDef->WithPropertiesOf(Def, State));
	if (Def.Behavior == EBlockBehavior::Chest)
	{
		FChestBlock::SyncPartner(Level, Pos);
	}
}
