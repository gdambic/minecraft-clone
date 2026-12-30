#include "CraftingMenu.h"
#include "CraftingRecipe.h"
#include "CraftingRecipeRegistry.h"
#include "InventoryComponent.h"
#include "MinecraftClone.h"

FAbstractCraftingMenu::FAbstractCraftingMenu(UInventoryComponent& InInventory, int32 InGridSize)
	: FContainerMenu(InInventory)
	, GridSize(FMath::Clamp(InGridSize, 2, MaxCraftingGridSize))
{
	GridSlots.SetNum(GridSize * GridSize);
}

FInventorySlot* FAbstractCraftingMenu::FindMenuSlot(int32 SlotIndex) const
{
	if (SlotIndex == CraftingOutputIndex)
	{
		return &ResultSlot;
	}
	return IsCraftingInputSlot(SlotIndex) ? &GridSlots[SlotIndex - CraftingInputStartIndex] : nullptr;
}

void FAbstractCraftingMenu::OnSlotEdited(int32 SlotIndex)
{
	if (IsCraftingInputSlot(SlotIndex))
	{
		UpdateCraftingOutput();
	}
}

void FAbstractCraftingMenu::UpdateCraftingOutput()
{
	UCraftingRecipeRegistry* RecipeRegistry = UCraftingRecipeRegistry::Get(Inventory.GetOwner());
	if (!RecipeRegistry)
	{
		UE_LOG(LogVoxelInventory, Warning, TEXT("UpdateCraftingOutput: No recipe registry available"));
		CurrentRecipe = nullptr;
		ResultSlot.Clear();
		return;
	}

	TArray<EItemType> Grid;
	Grid.Reserve(GridSlots.Num());
	for (const FInventorySlot& Slot : GridSlots)
	{
		Grid.Add(Slot.ItemType);
	}

	CurrentRecipe = RecipeRegistry->FindMatchingRecipe(Grid, GridSize);
	if (CurrentRecipe)
	{
		ResultSlot.ItemType = CurrentRecipe->Result.ItemType;
		ResultSlot.Quantity = CurrentRecipe->Result.Count;
		UE_LOG(LogVoxelInventory, Log, TEXT("UpdateCraftingOutput: Matched recipe '%s', output: %d x %d"),
			*CurrentRecipe->RecipeId, (int32)ResultSlot.ItemType, ResultSlot.Quantity);
	}
	else if (!ResultSlot.IsEmpty())
	{
		ResultSlot.Clear();
		UE_LOG(LogVoxelInventory, Log, TEXT("UpdateCraftingOutput: No matching recipe, cleared output"));
	}
}

void FAbstractCraftingMenu::ConsumeRecipeIngredients()
{
	if (!CurrentRecipe)
	{
		return;
	}
	// Po jedan predmet iz svakog zauzetog polja, i kod recepta bez oblika (svako polje je jedan sastojak)
	for (FInventorySlot& Slot : GridSlots)
	{
		if (!Slot.IsEmpty())
		{
			Slot.Shrink(1);
		}
	}
}

TOptional<bool> FAbstractCraftingMenu::ClickResultSlot(int32 SlotIndex, EResultClick Click)
{
	if (SlotIndex != CraftingOutputIndex)
	{
		return {};
	}
	// Svaki klik na rezultat izradi jednom (desni klik praznom rukom isto kao lijevi)
	return TakeCraftingOutput();
}

bool FAbstractCraftingMenu::TakeCraftingOutput()
{
	if (ResultSlot.IsEmpty())
	{
		return false;
	}

	if (HeldItem.IsEmpty())
	{
		HeldItem = ResultSlot;
		HeldItemSlotIndex = CraftingOutputIndex;
	}
	else
	{
		// Ruka s predmetom: nadopuni samo istu vrstu i samo ako cijeli rezultat stane
		if (HeldItem.ItemType != ResultSlot.ItemType || HeldItem.Quantity + ResultSlot.Quantity > GetMaxStackSize(HeldItem.ItemType))
		{
			return false;
		}
		HeldItem.Quantity += ResultSlot.Quantity;
	}

	ResultSlot.Clear();
	ConsumeRecipeIngredients();
	UpdateCraftingOutput();

	UE_LOG(LogVoxelInventory, Log, TEXT("TakeCraftingOutput SUCCESS: %d u ruci"), HeldItem.Quantity);
	return true;
}

bool FAbstractCraftingMenu::QuickMoveStack(int32 SlotIndex)
{
	// Rezultat: izradi koliko god sastojci i mjesto u inventaru dopustaju
	if (SlotIndex == CraftingOutputIndex)
	{
		int32 CraftCount = 0;

		// Granica petlje stiti od recepta koji ne trosi sastojke
		constexpr int32 MaxCrafts = 64 * 9;
		while (!ResultSlot.IsEmpty() && CraftCount < MaxCrafts)
		{
			// AddItem je atomaran (dopuna uzima sve, inace prazno polje ili nista) - ako nista nije stalo, ne trosi sastojke
			if (Inventory.AddItem(ResultSlot.ItemType, ResultSlot.Quantity) > 0)
			{
				break;
			}
			ResultSlot.Clear();
			ConsumeRecipeIngredients();
			UpdateCraftingOutput();
			++CraftCount;
		}
		return CraftCount > 0;
	}

	// Mreza: natrag u inventar (traka prva, kao AddItem)
	if (IsCraftingInputSlot(SlotIndex))
	{
		FInventorySlot& Source = GridSlots[SlotIndex - CraftingInputStartIndex];
		if (Source.IsEmpty() || Inventory.AddItem(Source.ItemType, Source.Quantity) > 0)
		{
			return false;
		}
		Source.Clear();
		UpdateCraftingOutput();
		return true;
	}

	return FContainerMenu::QuickMoveStack(SlotIndex);
}

void FAbstractCraftingMenu::OnRemoved()
{
	// AbstractCraftingMenu.removed (clearContainer): predmeti iz mreze natrag u inventar, visak padne kraj igraca
	for (FInventorySlot& Slot : GridSlots)
	{
		if (!Slot.IsEmpty())
		{
			if (Inventory.AddItem(Slot.ItemType, Slot.Quantity) > 0)
			{
				DropAtPlayer(Slot.ItemType, 1);
			}
			Slot.Clear();
		}
	}
	ResultSlot.Clear();
	CurrentRecipe = nullptr;
}

FCraftingMenu::FCraftingMenu(UInventoryComponent& InInventory, const FIntVector& InPos)
	: FAbstractCraftingMenu(InInventory, 3)
{
	SetBlockAccess({ InPos }, EBlockType::CraftingTable);
}
