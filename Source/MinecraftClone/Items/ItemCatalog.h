#pragma once

#include "CoreMinimal.h"
#include "BlockDefinition.h"
#include "ItemCatalog.generated.h"

/**
 * Katalog predmeta (Minecraftov BuiltInRegistries.ITEM s oznakama): definicije s komponentama, oznake iz
 * Generated/ItemTags.json i sanse kompostiranja. Puni ga UBlockRegistry pri ucitavanju.
 */
USTRUCT()
struct MINECRAFTCLONE_API FItemCatalog
{
	GENERATED_BODY()

	friend class UBlockRegistry;

	/** Definicija predmeta; nullptr ako je nema (None) */
	const FItemDefinition* Find(EItemType Type) const { return Definitions.Find(Type); }

	/** Sve definicije po vrsti; redoslijed nije redoslijed enuma */
	const TMap<EItemType, FItemDefinition>& GetAll() const { return Definitions; }

	/** Oznake predmeta po imenu bez "#" (match_tool u tablicama plijena) */
	const TMap<FString, TArray<EItemType>>& GetTags() const { return Tags; }

	/** Vjerojatnost da predmet podigne razinu kompostista (ComposterBlock.COMPOSTABLES); negativno = ne kompostira se */
	float GetCompostChance(EItemType Item) const;

private:
	UPROPERTY()
	TMap<EItemType, FItemDefinition> Definitions;

	TMap<FString, TArray<EItemType>> Tags;

	/** Vjerojatnost kompostiranja po predmetu (Generated/Compostables.json) */
	TMap<EItemType, float> CompostChances;
};
