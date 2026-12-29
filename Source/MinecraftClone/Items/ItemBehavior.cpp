#include "ItemBehavior.h"
#include "BlockItem.h"
#include "BoneMealItem.h"
#include "SpawnEggItem.h"
#include "ToolItems.h"
#include "WeaponItems.h"
#include "MinecraftClone.h"

TSharedRef<FItemBehavior> FItemBehavior::Create(FName Behavior, bool bBlockItem)
{
	// Imena su Minecraftove klase predmeta bez "Item" (build_block_data.py, ITEM_BEHAVIORS)
	if (Behavior == TEXT("Axe"))
	{
		return MakeShared<FAxeItem>();
	}
	if (Behavior == TEXT("Shovel"))
	{
		return MakeShared<FShovelItem>();
	}
	if (Behavior == TEXT("BoneMeal"))
	{
		return MakeShared<FBoneMealItem>();
	}
	if (Behavior == TEXT("Honeycomb"))
	{
		return MakeShared<FHoneycombItem>();
	}
	if (Behavior == TEXT("SpawnEgg"))
	{
		return MakeShared<FSpawnEggItem>();
	}
	if (Behavior == TEXT("Bow"))
	{
		return MakeShared<FBowItem>();
	}
	if (Behavior == TEXT("Mace"))
	{
		return MakeShared<FMaceItem>();
	}
	if (!Behavior.IsNone())
	{
		UE_LOG(LogVoxelData, Error, TEXT("ItemBehavior: nepoznato ponasanje predmeta '%s' - koristim osnovu"), *Behavior.ToString());
	}
	if (bBlockItem)
	{
		return MakeShared<FBlockItem>();
	}
	return MakeShared<FItemBehavior>();
}
