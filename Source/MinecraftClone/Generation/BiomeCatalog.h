#pragma once

#include "CoreMinimal.h"
#include "BiomeDefinition.h"
#include "BiomeCatalog.generated.h"

/**
 * Katalog bioma iz Biomes.json; indeks u popisu je identitet bioma (vraca ga FBiomeGenerator).
 * Popis nikad nije prazan: bez datoteke UBlockRegistry upise bijeli fallback biom.
 */
USTRUCT()
struct MINECRAFTCLONE_API FBiomeCatalog
{
	GENERATED_BODY()

	friend class UBlockRegistry;

	/** Biom po indeksu; indeks izvan raspona vraca prvi biom */
	const FBiomeDefinition& Get(int32 Index) const { return Biomes.IsValidIndex(Index) ? Biomes[Index] : Biomes[0]; }

	int32 Num() const { return Biomes.Num(); }

	/**
	 * Tint prvog bioma (ili fiksni tint vrste). Koriste ga prikazi predmeta izvan svijeta (drop, ruka, ikona):
	 * predmet je svugdje isti, tek blok u svijetu ima biom. Bijelo za None.
	 */
	FLinearColor GetDefaultTint(EBiomeTintType TintType) const;

private:
	UPROPERTY()
	TArray<FBiomeDefinition> Biomes;
};
