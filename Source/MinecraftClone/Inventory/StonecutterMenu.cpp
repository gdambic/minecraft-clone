#include "StonecutterMenu.h"
#include "CraftingRecipeRegistry.h"
#include "InventoryComponent.h"
#include "VoxelLevel.h"
#include "Algo/Reverse.h"

FStonecutterMenu::FStonecutterMenu(UInventoryComponent& InInventory, const FIntVector& InPos)
	: FContainerMenu(InInventory)
	, Pos(InPos)
{
	CutterSlots.SetNum(2);
	SetBlockAccess({ Pos }, EBlockType::Stonecutter);
}

FInventorySlot* FStonecutterMenu::FindMenuSlot(int32 SlotIndex) const
{
	const int32 Local = SlotIndex - StonecutterInputIndex;
	return CutterSlots.IsValidIndex(Local) ? &CutterSlots[Local] : nullptr;
}

void FStonecutterMenu::GetRecipes(TArray<const FStonecutterRecipe*>& Out) const
{
	Out.Reset();
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(Inventory.GetOwner());
	if (Recipes && !CutterSlots[0].IsEmpty())
	{
		Recipes->GetStonecutterRecipes(CutterSlots[0].ItemType, Out);
	}
}

bool FStonecutterMenu::ClickMenuButton(int32 RecipeIndex)
{
	if (RecipeIndex == SelectedRecipe)
	{
		return false;
	}
	TArray<const FStonecutterRecipe*> Recipes;
	GetRecipes(Recipes);
	if (Recipes.IsValidIndex(RecipeIndex))
	{
		SelectedRecipe = RecipeIndex;
		SetupResult();
	}
	return true;
}

void FStonecutterMenu::OnMenuSlotChanged(int32 SlotIndex)
{
	// StonecutterMenu.slotsChanged: druga vrsta u ulazu brise odabrani recept i rezultat; promjena kolicine iste vrste
	// ne dira ni odabir ni rezultat
	if (SlotIndex != StonecutterInputIndex)
	{
		return;
	}
	const EItemType Now = CutterSlots[0].IsEmpty() ? EItemType::None : CutterSlots[0].ItemType;
	if (Now == InputShadow)
	{
		return;
	}
	InputShadow = Now;
	SelectedRecipe = -1;
	CutterSlots[1].Clear();
	SlotChanged(StonecutterResultIndex);
}

void FStonecutterMenu::SetupResult()
{
	TArray<const FStonecutterRecipe*> Recipes;
	GetRecipes(Recipes);
	FInventorySlot& Result = CutterSlots[1];
	if (Recipes.IsValidIndex(SelectedRecipe))
	{
		Result.ItemType = Recipes[SelectedRecipe]->Result.ItemType;
		Result.Quantity = Recipes[SelectedRecipe]->Result.Count;
	}
	else
	{
		Result.Clear();
	}
	SlotChanged(StonecutterResultIndex);
}

TOptional<bool> FStonecutterMenu::ClickResultSlot(int32 SlotIndex, EResultClick Click)
{
	if (SlotIndex != StonecutterResultIndex)
	{
		return {};
	}
	// Rezultat rezaca nije rezultat izrade: desni klik praznom rukom uzme polovicu, a rezanje svejedno trosi jedan
	// predmet; puna ruka objema tipkama uzima cijeli rezultat ako stane
	return TakeResult(Click == EResultClick::PickUpHalf);
}

bool FStonecutterMenu::TakeResult(bool bHalf)
{
	FInventorySlot& Result = CutterSlots[1];
	if (Result.IsEmpty())
	{
		return false;
	}

	// Slot.tryRemove: polje u koje se ne moze stavljati (allowModification false) punoj ruci daje samo cijeli rezultat
	int32 Take = Result.Quantity;
	if (HeldItem.IsEmpty())
	{
		Take = bHalf ? (Result.Quantity + 1) / 2 : Result.Quantity;
		HeldItem.ItemType = Result.ItemType;
		HeldItem.Quantity = Take;
		HeldItemSlotIndex = StonecutterResultIndex;
	}
	else
	{
		if (HeldItem.ItemType != Result.ItemType || GetMaxStackSize(HeldItem.ItemType) - HeldItem.Quantity < Result.Quantity)
		{
			return false;
		}
		HeldItem.Quantity += Take;
	}
	Result.Shrink(Take);
	SlotChanged(StonecutterResultIndex);
	FinishTake();
	return true;
}

void FStonecutterMenu::FinishTake()
{
	// inputSlot.remove(1); ako u ulazu jos ima predmeta, rezultat se postavi iznova (i preko ostatka u polju)
	FInventorySlot& Input = CutterSlots[0];
	if (!Input.IsEmpty())
	{
		Input.Shrink(1);
		SlotChanged(StonecutterInputIndex);
		SetupResult();
	}

	// Zvuk rezanja na bloku, najvise jednom po ticku
	IVoxelLevelAccessor* Level = GetLevel();
	if (Level && Level->GetGameTime() != LastSoundTick)
	{
		LastSoundTick = Level->GetGameTime();
		Level->PlayEventSoundAt(Pos, TEXT("ui.stonecutter.take_result"));
	}
}

bool FStonecutterMenu::QuickMoveStack(int32 SlotIndex)
{
	// Indeksi izbornika: 0 ulaz, 1 rezultat, 2-28 glavni inventar (nasi 0-26), 29-37 traka (nasi 27-35)
	const auto Range = [](int32 Start, int32 End, bool bReverse)
	{
		TArray<int32> Out;
		for (int32 Index = Start; Index < End; Index++)
		{
			Out.Add(Index);
		}
		if (bReverse)
		{
			Algo::Reverse(Out);
		}
		return Out;
	};

	// Rezultat: reze dok ima ulaza i dok rezultat stane, u inventar od kraja (traka prva);
	// ostatak koji ne stane padne kraj igraca (quickMoveStack: player.drop za indeks 1)
	if (SlotIndex == StonecutterResultIndex)
	{
		FInventorySlot& Result = CutterSlots[1];
		const TArray<int32> Targets = Range(0, UInventoryComponent::TotalSlots, /*bReverse=*/true);
		int32 Cuts = 0;
		while (!Result.IsEmpty() && Cuts < 64 * UInventoryComponent::TotalSlots)
		{
			const EItemType Type = Result.ItemType;
			const int32 Before = Result.Quantity;
			MoveItemStackTo(Result, Targets);
			const int32 Left = Result.IsEmpty() ? 0 : Result.Quantity;
			if (Left == Before)
			{
				break;
			}
			Result.Clear();
			SlotChanged(StonecutterResultIndex);
			FinishTake();
			DropAtPlayer(Type, Left);
			Cuts++;
			if (Result.ItemType != Type)
			{
				break;
			}
		}
		return Cuts > 0;
	}

	FInventorySlot* Source = FindSlot(SlotIndex);
	if (!Source || Source->IsEmpty())
	{
		return false;
	}

	// Ulaz: u inventar od pocetka (glavni dio, pa traka). Iz inventara predmet koji rezac
	// prima ide samo u ulaz, a ostalo izmedu glavnog dijela i trake
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(Inventory.GetOwner());
	TArray<int32> Targets;
	if (SlotIndex == StonecutterInputIndex)
	{
		Targets = Range(0, UInventoryComponent::TotalSlots, false);
	}
	else if (Recipes && Recipes->IsStonecutterInput(Source->ItemType))
	{
		Targets = { StonecutterInputIndex };
	}
	else
	{
		Targets = SlotIndex < UInventoryComponent::HotbarStartIndex
			? Range(UInventoryComponent::HotbarStartIndex, UInventoryComponent::TotalSlots, false)
			: Range(0, UInventoryComponent::HotbarStartIndex, false);
	}
	if (!MoveItemStackTo(*Source, Targets))
	{
		return false;
	}
	SlotChanged(SlotIndex);
	return true;
}

void FStonecutterMenu::OnRemoved()
{
	// StonecutterMenu.removed: rezultat nestaje, ulaz se vraca igracu (clearContainer), a ono sto ne stane padne kraj njega
	const FInventorySlot Input = CutterSlots[0];
	CutterSlots[0].Clear();
	CutterSlots[1].Clear();
	SelectedRecipe = -1;
	InputShadow = EItemType::None;
	if (!Input.IsEmpty())
	{
		DropAtPlayer(Input.ItemType, Inventory.AddItem(Input.ItemType, Input.Quantity));
	}
}
