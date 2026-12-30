#pragma once

#include "CoreMinimal.h"
#include "BlockType.h"

class FLootTable;

/**
 * Katalog tablica plijena iz Content/Data/LootTables (Minecraftov ReloadableServerRegistries za loot_table):
 * tablice loma po bloku, tablice branja (harvest/<ime>) i tablice stvorenja (entities/<put>).
 * Puni ga UBlockRegistry pri ucitavanju.
 */
struct MINECRAFTCLONE_API FLootTableCatalog
{
	friend class UBlockRegistry;

	/** Tablica loma bloka; nullptr = blok je nema */
	const FLootTable* GetBlockTable(EBlockType Type) const;

	/** Tablica desnog klika (harvest/<ime>, npr. cave_vine); nullptr = nema je */
	const FLootTable* GetHarvestTable(const FString& Name) const;

	/** Tablica stvorenja po id-u bez "minecraft:" ("entities/pig", "entities/sheep/white"); nullptr = nema je */
	const FLootTable* GetEntityTable(const FString& TableId) const;

	int32 GetBlockTableCount() const { return BlockTables.Num(); }

private:
	TMap<EBlockType, TSharedPtr<FLootTable>> BlockTables;
	TMap<FString, TSharedPtr<FLootTable>> HarvestTables;
	TMap<FString, TSharedPtr<FLootTable>> EntityTables;
};
