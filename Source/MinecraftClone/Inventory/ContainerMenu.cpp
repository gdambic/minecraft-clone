#include "ContainerMenu.h"
#include "InventoryComponent.h"
#include "ItemDrop.h"
#include "VoxelLevel.h"
#include "VoxelWorldSubsystem.h"

FContainerMenu::FContainerMenu(UInventoryComponent& InInventory)
	: Inventory(InInventory)
{
}

// ==================== Polja ====================

FInventorySlot* FContainerMenu::FindSlot(int32 SlotIndex) const
{
	if (SlotIndex >= 0 && SlotIndex < UInventoryComponent::TotalSlots)
	{
		return Inventory.FindSlot(SlotIndex);
	}
	return SlotIndex >= 0 ? FindMenuSlot(SlotIndex) : nullptr;
}

FInventorySlot FContainerMenu::GetSlot(int32 SlotIndex) const
{
	const FInventorySlot* Slot = FindSlot(SlotIndex);
	return Slot ? *Slot : FInventorySlot();
}

void FContainerMenu::SetSlot(int32 SlotIndex, EItemType Type, int32 Quantity)
{
	FInventorySlot* Slot = FindSlot(SlotIndex);
	if (!Slot)
	{
		return;
	}
	if (Type == EItemType::None || Quantity <= 0)
	{
		Slot->Clear();
	}
	else
	{
		Slot->ItemType = Type;
		Slot->Quantity = Quantity;
	}
	SlotChanged(SlotIndex);
}

int32 FContainerMenu::GetContainerSlotCount() const
{
	int32 Count = 0;
	while (Count < MaxContainerSlots && FindMenuSlot(ContainerSlotStartIndex + Count))
	{
		Count++;
	}
	return Count;
}

void FContainerMenu::SetBlockAccess(const TArray<FIntVector>& Positions, EBlockType Type)
{
	AccessPositions = Positions;
	AccessType = Type;
}

bool FContainerMenu::StillValid() const
{
	if (AccessPositions.IsEmpty())
	{
		return true;
	}
	const IVoxelLevelAccessor* Level = GetLevel();
	if (!Level)
	{
		return false;
	}
	for (const FIntVector& Pos : AccessPositions)
	{
		if (Level->GetBlockTypeAt(Pos) != AccessType)
		{
			return false;
		}
	}
	return true;
}

IVoxelLevelAccessor* FContainerMenu::GetLevel() const
{
	return UVoxelWorldSubsystem::GetLevel(Inventory.GetOwner());
}

void FContainerMenu::SlotChanged(int32 SlotIndex)
{
	if (SlotIndex >= 0 && SlotIndex < UInventoryComponent::TotalSlots)
	{
		Inventory.SetChanged(SlotIndex);
	}
	else
	{
		OnMenuSlotChanged(SlotIndex);
	}
}

int32 FContainerMenu::GetMaxStackSize(EItemType ItemType) const
{
	return Inventory.GetMaxStackSize(ItemType);
}

void FContainerMenu::DropAtPlayer(EItemType ItemType, int32 Count) const
{
	if (AActor* Owner = Inventory.GetOwner())
	{
		for (int32 i = 0; i < Count; i++)
		{
			AItemDrop::SpawnItemDrop(Owner, ItemType, Owner->GetActorLocation());
		}
	}
}

// ==================== Klik ====================

void FContainerMenu::Click(int32 SlotIndex, bool bRight)
{
	if (bRight)
	{
		if (IsHoldingItem())
		{
			PlaceOne(SlotIndex);
		}
		else
		{
			PickUpHalf(SlotIndex);
		}
	}
	else if (IsHoldingItem())
	{
		PlaceItem(SlotIndex);
	}
	else
	{
		PickUpItem(SlotIndex);
	}
}

bool FContainerMenu::PickUpItem(int32 SlotIndex)
{
	// Rezultat izrade i rezaca uzima se po svom pravilu (izrada radi i kad ruka vec drzi isti predmet)
	if (const TOptional<bool> Taken = ClickResultSlot(SlotIndex, EResultClick::PickUp); Taken.IsSet())
	{
		return Taken.GetValue();
	}
	if (!HeldItem.IsEmpty())
	{
		return false;
	}
	FInventorySlot* Target = FindSlot(SlotIndex);
	if (!Target || Target->IsEmpty())
	{
		return false;
	}

	HeldItem = *Target;
	HeldItemSlotIndex = SlotIndex;
	Target->Clear();
	SlotChanged(SlotIndex);
	OnSlotEdited(SlotIndex);
	return true;
}

bool FContainerMenu::PlaceItem(int32 SlotIndex)
{
	if (HeldItem.IsEmpty() || !IsValidSlotIndex(SlotIndex))
	{
		return false;
	}
	// Rezultat ne prima predmete: klik punom rukom ga uzima (izrada, pec i rezac kad stane u ruku)
	if (const TOptional<bool> Taken = ClickResultSlot(SlotIndex, EResultClick::Place); Taken.IsSet())
	{
		return Taken.GetValue();
	}
	if (!CanPlaceInSlot(SlotIndex, HeldItem.ItemType))
	{
		return false;
	}

	FInventorySlot* Target = FindSlot(SlotIndex);

	// Zauzeto polje ISTE vrste: dopuni do najvece hrpe, ostatak ostaje u ruci
	if (!Target->IsEmpty() && Target->ItemType == HeldItem.ItemType)
	{
		const int32 Space = GetMaxStackSize(HeldItem.ItemType) - Target->Quantity;
		if (Space <= 0)
		{
			return false;
		}
		const int32 Move = FMath::Min(Space, HeldItem.Quantity);
		Target->Quantity += Move;
		SlotChanged(SlotIndex);
		HeldItem.Quantity -= Move;
		if (HeldItem.Quantity <= 0)
		{
			HeldItem.Clear();
			HeldItemSlotIndex = -1;
		}
		OnSlotEdited(SlotIndex);
		return true;
	}

	// Zauzeto polje DRUGE vrste: nista (zamjena ne postoji)
	if (!Target->IsEmpty())
	{
		return false;
	}

	*Target = HeldItem;
	SlotChanged(SlotIndex);
	HeldItem.Clear();
	HeldItemSlotIndex = -1;
	OnSlotEdited(SlotIndex);
	return true;
}

bool FContainerMenu::PickUpHalf(int32 SlotIndex)
{
	if (!HeldItem.IsEmpty() || !IsValidSlotIndex(SlotIndex))
	{
		return false;
	}
	if (const TOptional<bool> Taken = ClickResultSlot(SlotIndex, EResultClick::PickUpHalf); Taken.IsSet())
	{
		return Taken.GetValue();
	}

	FInventorySlot* Target = FindSlot(SlotIndex);
	if (Target->IsEmpty())
	{
		return false;
	}

	// Veca polovica (zaokruzeno navise), ostatak ostaje u polju
	const int32 Take = (Target->Quantity + 1) / 2;
	HeldItem.ItemType = Target->ItemType;
	HeldItem.Quantity = Take;
	HeldItemSlotIndex = SlotIndex;
	Target->Shrink(Take);
	SlotChanged(SlotIndex);
	OnSlotEdited(SlotIndex);
	return true;
}

bool FContainerMenu::PlaceOne(int32 SlotIndex)
{
	if (const TOptional<bool> Taken = ClickResultSlot(SlotIndex, EResultClick::PlaceOne); Taken.IsSet())
	{
		return Taken.GetValue();
	}
	return PlaceAmount(SlotIndex, 1);
}

bool FContainerMenu::PlaceAmount(int32 SlotIndex, int32 Amount)
{
	if (HeldItem.IsEmpty() || Amount <= 0 || !IsValidSlotIndex(SlotIndex) || !CanPlaceInSlot(SlotIndex, HeldItem.ItemType))
	{
		return false;
	}

	FInventorySlot* Target = FindSlot(SlotIndex);
	if (!Target->IsEmpty() && Target->ItemType != HeldItem.ItemType)
	{
		return false;
	}

	const int32 Space = GetMaxStackSize(HeldItem.ItemType) - (Target->IsEmpty() ? 0 : Target->Quantity);
	const int32 Move = FMath::Min3(Amount, HeldItem.Quantity, Space);
	if (Move <= 0)
	{
		return false;
	}
	if (Target->IsEmpty())
	{
		Target->ItemType = HeldItem.ItemType;
		Target->Quantity = 0;
	}
	Target->Quantity += Move;
	SlotChanged(SlotIndex);

	HeldItem.Quantity -= Move;
	if (HeldItem.Quantity <= 0)
	{
		HeldItem.Clear();
		HeldItemSlotIndex = -1;
	}
	OnSlotEdited(SlotIndex);
	return true;
}

int32 FContainerMenu::CollectAll()
{
	if (HeldItem.IsEmpty())
	{
		return 0;
	}

	const int32 MaxStack = GetMaxStackSize(HeldItem.ItemType);

	// Redoslijed kao Minecraftov izbornik: spremnik, mreza za izradu, inventar (rezultati se preskacu)
	TArray<int32> Order;
	for (int32 Index = ContainerSlotStartIndex; IsContainerSlotIndex(Index); ++Index)
	{
		if (CanTakeItemForPickAll(Index))
		{
			Order.Add(Index);
		}
	}
	for (int32 Index = CraftingInputStartIndex; Index < CraftingOutputIndex; ++Index)
	{
		if (IsValidSlotIndex(Index))
		{
			Order.Add(Index);
		}
	}
	for (int32 Index = 0; Index < UInventoryComponent::TotalSlots; ++Index)
	{
		Order.Add(Index);
	}

	int32 Collected = 0;
	TArray<int32> Edited;

	// Prolaz 0 preskace pune hrpe, prolaz 1 uzima i njih
	for (int32 Pass = 0; Pass < 2 && HeldItem.Quantity < MaxStack; ++Pass)
	{
		for (const int32 Index : Order)
		{
			if (HeldItem.Quantity >= MaxStack)
			{
				break;
			}
			FInventorySlot& Source = *FindSlot(Index);
			if (Source.IsEmpty() || Source.ItemType != HeldItem.ItemType || (Pass == 0 && Source.Quantity >= MaxStack))
			{
				continue;
			}
			const int32 Take = FMath::Min(MaxStack - HeldItem.Quantity, Source.Quantity);
			Source.Shrink(Take);
			HeldItem.Quantity += Take;
			Collected += Take;
			SlotChanged(Index);
			Edited.AddUnique(Index);
		}
	}

	for (const int32 Index : Edited)
	{
		OnSlotEdited(Index);
	}
	return Collected;
}

bool FContainerMenu::QuickMove(int32 SlotIndex)
{
	if (IsHoldingItem() || !IsValidSlotIndex(SlotIndex))
	{
		return false;
	}
	return QuickMoveStack(SlotIndex);
}

bool FContainerMenu::QuickMoveStack(int32 SlotIndex)
{
	FInventorySlot* Source = SlotIndex < UInventoryComponent::TotalSlots ? FindSlot(SlotIndex) : nullptr;
	if (!Source || Source->IsEmpty())
	{
		return false;
	}

	// Glavni dio inventara <-> traka
	const bool bFromMain = SlotIndex < UInventoryComponent::HotbarStartIndex;
	const int32 RangeStart = bFromMain ? UInventoryComponent::HotbarStartIndex : 0;
	const int32 RangeEnd = bFromMain ? UInventoryComponent::TotalSlots : UInventoryComponent::HotbarStartIndex;
	if (Inventory.AddItemInRange(Source->ItemType, Source->Quantity, RangeStart, RangeEnd) > 0)
	{
		// Ciljni dio pun drugih vrsta - predmet ostaje gdje je
		return false;
	}
	Source->Clear();
	SlotChanged(SlotIndex);
	return true;
}

bool FContainerMenu::MoveItemStackTo(FInventorySlot& Source, const TArray<int32>& Targets)
{
	// Hrpa koja se slaze prvo dopunjuje polja iste vrste, pa ostatak ide cijeli u prvo prazno polje (najvise jedna hrpa)
	const int32 MaxStack = GetMaxStackSize(Source.ItemType);
	bool bMoved = false;
	if (MaxStack > 1)
	{
		for (const int32 Index : Targets)
		{
			FInventorySlot* Target = FindSlot(Index);
			if (Source.IsEmpty())
			{
				break;
			}
			if (!Target || Target->IsEmpty() || Target->ItemType != Source.ItemType || Target->Quantity >= MaxStack)
			{
				continue;
			}
			const int32 Move = FMath::Min(MaxStack - Target->Quantity, Source.Quantity);
			Target->Quantity += Move;
			Source.Quantity -= Move;
			bMoved = true;
			SlotChanged(Index);
		}
	}
	if (!Source.IsEmpty())
	{
		for (const int32 Index : Targets)
		{
			FInventorySlot* Target = FindSlot(Index);
			if (Target && Target->IsEmpty() && CanPlaceInSlot(Index, Source.ItemType))
			{
				const int32 Move = FMath::Min(MaxStack, Source.Quantity);
				Target->ItemType = Source.ItemType;
				Target->Quantity = Move;
				Source.Quantity -= Move;
				bMoved = true;
				SlotChanged(Index);
				break;
			}
		}
	}
	if (Source.Quantity <= 0)
	{
		Source.Clear();
	}
	return bMoved;
}

// ==================== Povlacenje ====================

bool FContainerMenu::CanDragInto(int32 SlotIndex) const
{
	if (!IsHoldingItem() || !IsValidSlotIndex(SlotIndex) || !CanPlaceInSlot(SlotIndex, HeldItem.ItemType))
	{
		return false;
	}
	const FInventorySlot Target = GetSlot(SlotIndex);
	return Target.IsEmpty() || (Target.ItemType == HeldItem.ItemType && Target.Quantity < GetMaxStackSize(HeldItem.ItemType));
}

void FContainerMenu::StartDrag(int32 PressSlot, bool bRight)
{
	bDragActive = true;
	bDragRight = bRight;
	DragPressSlot = PressSlot;
	DragSlots.Reset();
	if (CanDragInto(PressSlot))
	{
		DragSlots.Add(PressSlot);
	}
}

bool FContainerMenu::AddDragSlot(int32 SlotIndex)
{
	if (!bDragActive || DragSlots.Contains(SlotIndex) || !CanDragInto(SlotIndex) || DragSlots.Num() >= HeldItem.Quantity)
	{
		return false;
	}
	DragSlots.Add(SlotIndex);
	return true;
}

void FContainerMenu::ComputeDragAmounts(TArray<int32>& OutAmounts, int32& OutRemaining) const
{
	const int32 MaxStack = GetMaxStackSize(HeldItem.ItemType);

	// Desna tipka: po jedan; lijeva: jednaki dio, ostatak dijeljenja ostaje u ruci
	const int32 PerSlot = bDragRight ? 1 : (DragSlots.Num() > 0 ? HeldItem.Quantity / DragSlots.Num() : 0);

	OutRemaining = HeldItem.Quantity;
	OutAmounts.Reset(DragSlots.Num());
	for (const int32 SlotIndex : DragSlots)
	{
		const FInventorySlot Target = GetSlot(SlotIndex);
		const int32 Space = MaxStack - (Target.IsEmpty() ? 0 : Target.Quantity);
		const int32 Amount = FMath::Max(0, FMath::Min3(PerSlot, Space, OutRemaining));
		OutAmounts.Add(Amount);
		OutRemaining -= Amount;
	}
}

void FContainerMenu::FinishDrag()
{
	bDragActive = false;
	if (IsHoldingItem())
	{
		if (DragSlots.Num() >= 2)
		{
			TArray<int32> Amounts;
			int32 Remaining = 0;
			ComputeDragAmounts(Amounts, Remaining);
			for (int32 i = 0; i < DragSlots.Num(); ++i)
			{
				PlaceAmount(DragSlots[i], Amounts[i]);
			}
		}
		else
		{
			// Jedno polje (ili nijedno valjano) = obican klik
			Click(DragSlots.Num() == 1 ? DragSlots[0] : DragPressSlot, bDragRight);
		}
	}
	DragSlots.Reset();
	DragPressSlot = -1;
}

// ==================== Zatvaranje ====================

void FContainerMenu::Removed()
{
	bDragActive = false;
	DragSlots.Reset();
	ReturnHeldItem();
	OnRemoved();
}

void FContainerMenu::ReturnHeldItem()
{
	if (HeldItem.IsEmpty())
	{
		return;
	}

	// Predmet uzet iz spremnika ide u inventar, kao u Minecraftu pri zatvaranju prozora:
	// polje iz kojeg je uzet se u meduvremenu moglo napuniti
	if (HeldItemSlotIndex >= ContainerSlotStartIndex)
	{
		DropAtPlayer(HeldItem.ItemType, Inventory.AddItem(HeldItem.ItemType, HeldItem.Quantity));
	}
	else if (FInventorySlot* Original = FindSlot(HeldItemSlotIndex))
	{
		if (!Original->IsEmpty() && Original->ItemType == HeldItem.ItemType)
		{
			// Polje iste vrste (npr. nakon uzimanja polovice): spoji natrag
			Original->Quantity += HeldItem.Quantity;
			SlotChanged(HeldItemSlotIndex);
		}
		else if (!Original->IsEmpty())
		{
			// Polje je sada zauzeto drugom vrstom: zamjena, a ono sto je bilo u polju ide u prvo prazno polje inventara
			const FInventorySlot Swapped = *Original;
			*Original = HeldItem;
			SlotChanged(HeldItemSlotIndex);
			const int32 EmptySlot = Inventory.FindFirstEmptySlot();
			if (EmptySlot != -1)
			{
				*Inventory.FindSlot(EmptySlot) = Swapped;
				Inventory.SetChanged(EmptySlot);
			}
		}
		else
		{
			*Original = HeldItem;
			SlotChanged(HeldItemSlotIndex);
		}
	}
	else
	{
		const int32 EmptySlot = Inventory.FindFirstEmptySlot();
		if (EmptySlot != -1)
		{
			*Inventory.FindSlot(EmptySlot) = HeldItem;
			Inventory.SetChanged(EmptySlot);
		}
	}

	HeldItem.Clear();
	HeldItemSlotIndex = -1;
}
