#include "LootTableCatalog.h"
#include "LootTable.h"

const FLootTable* FLootTableCatalog::GetBlockTable(EBlockType Type) const
{
	const TSharedPtr<FLootTable>* Table = BlockTables.Find(Type);
	return Table ? Table->Get() : nullptr;
}

const FLootTable* FLootTableCatalog::GetHarvestTable(const FString& Name) const
{
	const TSharedPtr<FLootTable>* Table = HarvestTables.Find(Name);
	return Table ? Table->Get() : nullptr;
}

const FLootTable* FLootTableCatalog::GetEntityTable(const FString& TableId) const
{
	const TSharedPtr<FLootTable>* Table = EntityTables.Find(TableId);
	return Table ? Table->Get() : nullptr;
}
