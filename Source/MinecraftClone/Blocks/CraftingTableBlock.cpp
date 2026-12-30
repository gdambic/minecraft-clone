#include "CraftingTableBlock.h"
#include "CraftingMenu.h"
#include "StonecutterMenu.h"
#include "MinecraftClone.h"

bool FCraftingTableBlock::UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const
{
	if (UInventoryComponent* Inventory = Context.MenuOpener ? Context.MenuOpener->GetMenuInventory() : nullptr)
	{
		// container.crafting (en_us)
		const TSharedRef<FCraftingMenu> Menu = MakeShared<FCraftingMenu>(*Inventory, Pos);
		Menu->SetTitle(FText::FromString(TEXT("Crafting")));
		Context.MenuOpener->OpenMenu(Menu);
		UE_LOG(LogMinecraftClone, Log, TEXT("Interact: CraftingTable na (%d,%d,%d)"), Pos.X, Pos.Y, Pos.Z);
	}
	return true;
}

bool FStonecutterBlock::UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const
{
	if (UInventoryComponent* Inventory = Context.MenuOpener ? Context.MenuOpener->GetMenuInventory() : nullptr)
	{
		const TSharedRef<FStonecutterMenu> Menu = MakeShared<FStonecutterMenu>(*Inventory, Pos);
		Menu->SetTitle(GetDefinition().DisplayName);
		Context.MenuOpener->OpenMenu(Menu);
		UE_LOG(LogMinecraftClone, Log, TEXT("Interact: rezac kamena na (%d,%d,%d)"), Pos.X, Pos.Y, Pos.Z);
	}
	return true;
}
