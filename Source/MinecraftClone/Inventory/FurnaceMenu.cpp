#include "FurnaceMenu.h"
#include "InventoryComponent.h"
#include "BlockEntity.h"
#include "BlockRegistry.h"
#include "CraftingRecipeRegistry.h"
#include "VoxelLevel.h"

FFurnaceMenu::FFurnaceMenu(UInventoryComponent& InInventory, const FIntVector& InPos)
	: FContainerMenu(InInventory)
	, Pos(InPos)
{
	const IVoxelLevelAccessor* Level = GetLevel();
	SetBlockAccess({ Pos }, Level ? Level->GetBlockTypeAt(Pos) : EBlockType::Air);
	const FFurnaceBlockEntity* Furnace = GetFurnace();
	InputShadow = Furnace && !Furnace->Slots[FFurnaceBlockEntity::SlotInput].IsEmpty()
		? Furnace->Slots[FFurnaceBlockEntity::SlotInput].ItemType : EItemType::None;
}

FFurnaceBlockEntity* FFurnaceMenu::GetFurnace() const
{
	IVoxelLevelAccessor* Level = GetLevel();
	return Level ? CastBlockEntity<FFurnaceBlockEntity>(Level->GetBlockEntity(Pos)) : nullptr;
}

FInventorySlot* FFurnaceMenu::FindMenuSlot(int32 SlotIndex) const
{
	FFurnaceBlockEntity* Furnace = GetFurnace();
	const int32 Local = SlotIndex - FurnaceSlotStartIndex;
	return Furnace && Furnace->Slots.IsValidIndex(Local) ? &Furnace->Slots[Local] : nullptr;
}

bool FFurnaceMenu::CanPlaceInSlot(int32 SlotIndex, EItemType ItemType) const
{
	if (SlotIndex == FurnaceResultIndex)
	{
		return false;
	}
	if (SlotIndex == FurnaceFuelIndex)
	{
		// FurnaceFuelSlot.mayPlace: samo ono sto gori
		const IVoxelLevelAccessor* Level = GetLevel();
		return Level && FFurnaceBlockEntity::GetFuelBurnTime(*Level, ItemType) > 0;
	}
	return true;
}

TOptional<bool> FFurnaceMenu::ClickResultSlot(int32 SlotIndex, EResultClick Click)
{
	if (SlotIndex == FurnaceResultIndex && Click == EResultClick::Place && GetFurnace())
	{
		return TakeFurnaceResult();
	}
	return {};
}

bool FFurnaceMenu::TakeFurnaceResult()
{
	FInventorySlot* Result = FindSlot(FurnaceResultIndex);
	if (!Result || Result->IsEmpty() || HeldItem.IsEmpty() || HeldItem.ItemType != Result->ItemType
		|| HeldItem.Quantity + Result->Quantity > GetMaxStackSize(HeldItem.ItemType))
	{
		return false;
	}
	HeldItem.Quantity += Result->Quantity;
	Result->Clear();
	SlotChanged(FurnaceResultIndex);
	return true;
}

void FFurnaceMenu::OnMenuSlotChanged(int32 SlotIndex)
{
	// AbstractFurnaceBlockEntity.setItem: kad igrac uzme predmet s ulaza ili ga zamijeni drugom vrstom,
	// taljenje krece ispocetka. Promjena kolicine iste vrste nista ne dira.
	FFurnaceBlockEntity* Furnace = SlotIndex == FurnaceInputIndex ? GetFurnace() : nullptr;
	const IVoxelLevelAccessor* Level = GetLevel();
	if (!Furnace || !Level)
	{
		return;
	}
	const FInventorySlot& Input = Furnace->Slots[FFurnaceBlockEntity::SlotInput];
	const EItemType Now = Input.IsEmpty() ? EItemType::None : Input.ItemType;
	if (Now == EItemType::None || Now != InputShadow)
	{
		Furnace->ResetCooking(*Level, Pos);
	}
	InputShadow = Now;
}

bool FFurnaceMenu::QuickMoveStack(int32 SlotIndex)
{
	FFurnaceBlockEntity* Furnace = GetFurnace();
	const IVoxelLevelAccessor* Level = GetLevel();

	// Polje peci: predmet ide u inventar
	if (IsContainerSlotIndex(SlotIndex))
	{
		FInventorySlot* Source = FindSlot(SlotIndex);
		if (!Source || Source->IsEmpty() || Inventory.AddItem(Source->ItemType, Source->Quantity) > 0)
		{
			return false;
		}
		Source->Clear();
		SlotChanged(SlotIndex);
		return true;
	}

	// AbstractFurnaceMenu.quickMoveStack: predmet koji se moze taliti ide na ulaz, inace gorivo ide u polje goriva.
	// Ako u tom polju lezi druga vrsta ili je puno, predmet ostaje gdje je.
	FInventorySlot* Source = FindSlot(SlotIndex);
	if (Furnace && Level && Source && !Source->IsEmpty())
	{
		const EItemType Type = Source->ItemType;
		// AbstractFurnaceMenu.canSmelt: samo recepti vrste te peci (visoka pec blasting, dimilica smoking)
		const UCraftingRecipeRegistry* Recipes = Level->GetRecipes();
		const bool bSmelts = Recipes && Recipes->FindSmeltingRecipe(Type, FFurnaceBlockEntity::GetRecipeType(*Level, Pos)) != nullptr;
		const int32 TargetIndex = bSmelts ? FurnaceInputIndex : FFurnaceBlockEntity::GetFuelBurnTime(*Level, Type) > 0 ? FurnaceFuelIndex : INDEX_NONE;
		if (TargetIndex != INDEX_NONE)
		{
			FInventorySlot& Target = Furnace->Slots[TargetIndex - FurnaceSlotStartIndex];
			const int32 Present = Target.IsEmpty() ? 0 : Target.Quantity;
			const int32 Move = FMath::Min(GetMaxStackSize(Type) - Present, Source->Quantity);
			if ((Present > 0 && Target.ItemType != Type) || Move <= 0)
			{
				return false;
			}
			Target.ItemType = Type;
			Target.Quantity = Present + Move;
			Source->Shrink(Move);
			SlotChanged(SlotIndex);
			SlotChanged(TargetIndex);
			return true;
		}
	}

	return FContainerMenu::QuickMoveStack(SlotIndex);
}
