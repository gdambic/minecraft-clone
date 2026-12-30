#pragma once

#include "CoreMinimal.h"
#include "EntityType.generated.h"

class ACreatureBase;

/**
 * Vrsta stvorenja po Minecraftovom EntityType: dimenzije (getWidth, getHeight), kategorija (MobCategory.isFriendly)
 * i tablica plijena (getDefaultLootTable, "entities/<id>"). Podatke iz jara pise Scripts/build_block_data.py u
 * Generated/Entities.json, a Content/Data/Entities.json dodaje klasu stvorenja u igri (Blueprint s modelom).
 */
USTRUCT()
struct MINECRAFTCLONE_API FEntityTypeDefinition
{
	GENERATED_BODY()

	/** Minecraftov id bez "minecraft:" (sheep, zombie) */
	UPROPERTY()
	FName Id;

	/** Stvorenje u igri; prazno = igra ga jos ne moze stvoriti (svinja nema model) */
	UPROPERTY()
	TSoftClassPtr<ACreatureBase> Class;

	/** Sirina i visina kutije u blokovima */
	UPROPERTY()
	float Width = 0.f;

	UPROPERTY()
	float Height = 0.f;

	/** Tablica plijena iz Content/Data/LootTables/Entities ("entities/sheep") */
	UPROPERTY()
	FString LootTable;

	/** MobCategory.isFriendly: sve osim cudovista */
	UPROPERTY()
	bool bFriendly = true;
};

/** Katalog vrsta stvorenja (BuiltInRegistries.ENTITY_TYPE); puni ga UBlockRegistry pri ucitavanju */
USTRUCT()
struct MINECRAFTCLONE_API FEntityTypeCatalog
{
	GENERATED_BODY()

	friend class UBlockRegistry;

	/** Vrsta po id-u; nullptr = igra je ne poznaje */
	const FEntityTypeDefinition* Find(FName Id) const { return Types.Find(Id); }

	/** Klasa stvorenja vrste (EntityType.create); nullptr = vrste nema ili nema klasu */
	TSubclassOf<ACreatureBase> GetCreatureClass(FName Id) const;

private:
	UPROPERTY()
	TMap<FName, FEntityTypeDefinition> Types;
};
