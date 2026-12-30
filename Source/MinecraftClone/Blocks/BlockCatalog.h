#pragma once

#include "CoreMinimal.h"
#include "BlockDefinition.h"
#include "BlockCatalog.generated.h"

/**
 * Katalog blokova (Minecraftov BuiltInRegistries.BLOCK s oznakama): definicije po vrsti, oznake iz
 * Generated/BlockTags.json i veze s predmetima. Puni ga UBlockRegistry pri ucitavanju, ostali ga samo citaju.
 */
USTRUCT()
struct MINECRAFTCLONE_API FBlockCatalog
{
	GENERATED_BODY()

	friend class UBlockRegistry;

	/** Definicija bloka; nullptr ako je nema (Air) */
	const FBlockDefinition* Find(EBlockType Type) const { return Definitions.Find(Type); }

	/** Sve definicije po vrsti; redoslijed nije redoslijed enuma */
	const TMap<EBlockType, FBlockDefinition>& GetAll() const { return Definitions; }

	/** Blok koji predmet postavlja; nullptr ako predmet ne postavlja blok */
	const FBlockDefinition* FindForItem(EItemType Item) const;
	EBlockType GetBlockTypeForItem(EItemType Item) const;
	bool CanItemBePlaced(EItemType Item) const { return ItemToBlock.Contains(Item); }

	/** Predmet koji blok daje kad nema tablicu plijena; None ako ga nema */
	EItemType GetItemTypeForBlock(EBlockType Type) const;

	/** Ima li blok Minecraftovu oznaku (walls, fences, wall_post_override...) */
	bool HasTag(EBlockType Type, FName Tag) const;

	/** Blokovi oznake; nullptr ako je igra nema */
	const TSet<EBlockType>* GetTagMembers(FName Tag) const { return Tags.Find(Tag); }

	/** Tegla s biljkom za blok biljke (FlowerPotBlock.POTTED_BY_CONTENT); Air = biljka ne ide u teglu */
	EBlockType GetPottedBlock(EBlockType Plant) const;

	/** WeatheringCopper.getAge: stupanj oksidacije bakrenog bloka (s voskom po inacici bez voska); -1 = nije bakar */
	int32 GetCopperAge(EBlockType Type) const;

private:
	UPROPERTY()
	TMap<EBlockType, FBlockDefinition> Definitions;

	/** Oznake blokova: ime oznake -> vrste */
	TMap<FName, TSet<EBlockType>> Tags;

	/** Tegla s biljkom po bloku biljke (obrat FlowerPotBlock.POTTED_BY_CONTENT) */
	TMap<EBlockType, EBlockType> PottedByContent;

	UPROPERTY()
	TMap<EItemType, EBlockType> ItemToBlock;

	UPROPERTY()
	TMap<EBlockType, EItemType> BlockToItem;
};
