#include "InventoryComponent.h"
#include "BlockRegistry.h"
#include "MinecraftClone.h"

UInventoryComponent::UInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// Inicijaliziraj 36 praznih slotova
	Slots.SetNum(TotalSlots);
}

void UInventoryComponent::BeginPlay()
{
	Super::BeginPlay();
}

// ==================== Slot-based API ====================

FInventorySlot UInventoryComponent::GetSlot(int32 SlotIndex) const
{
	if (SlotIndex >= 0 && SlotIndex < TotalSlots)
	{
		return Slots[SlotIndex];
	}
	return FInventorySlot();
}

void UInventoryComponent::SetSlot(int32 SlotIndex, EItemType Type, int32 Quantity)
{
	if (!IsValidSlotIndex(SlotIndex))
	{
		return;
	}

	// Dohvati referencu na odgovarajući slot
	FInventorySlot* TargetSlot = &Slots[SlotIndex];

	if (Type == EItemType::None || Quantity <= 0)
	{
		TargetSlot->Clear();
	}
	else
	{
		TargetSlot->ItemType = Type;
		TargetSlot->Quantity = Quantity;
	}

	BroadcastSlotChanged(SlotIndex);
}

bool UInventoryComponent::IsValidSlotIndex(int32 SlotIndex) const
{
	return SlotIndex >= 0 && SlotIndex < TotalSlots;
}

int32 UInventoryComponent::FindFirstEmptySlot() const
{
	// Prvo traži prazan slot u hotbaru (27-35) - Minecraft stil
	for (int32 i = HotbarStartIndex; i < TotalSlots; ++i)
	{
		if (Slots[i].IsEmpty())
		{
			return i;
		}
	}

	// Zatim traži u main inventory (0-26)
	for (int32 i = 0; i < HotbarStartIndex; ++i)
	{
		if (Slots[i].IsEmpty())
		{
			return i;
		}
	}

	return -1;
}

int32 UInventoryComponent::FindSlotWithItem(EItemType Type) const
{
	// Prvo traži u hotbaru (27-35)
	for (int32 i = HotbarStartIndex; i < TotalSlots; ++i)
	{
		if (Slots[i].ItemType == Type && Slots[i].Quantity > 0)
		{
			return i;
		}
	}

	// Zatim traži u main inventory (0-26)
	for (int32 i = 0; i < HotbarStartIndex; ++i)
	{
		if (Slots[i].ItemType == Type && Slots[i].Quantity > 0)
		{
			return i;
		}
	}

	return -1;
}

void UInventoryComponent::BroadcastSlotChanged(int32 SlotIndex)
{
	if (IsValidSlotIndex(SlotIndex))
	{
		OnSlotChanged.Broadcast(SlotIndex, GetSlot(SlotIndex));
	}
}

int32 UInventoryComponent::AddItem(EItemType Type, int32 Amount)
{
	if (Type == EItemType::None || Amount <= 0)
	{
		return 0;
	}

	int32 RemainingAmount = Amount;

	// Prvo probaj stackati na postojeće slotove s istim itemom
	// Prioritet: hotbar (27-35) pa main inventory (0-26)
	for (int32 i = HotbarStartIndex; i < TotalSlots && RemainingAmount > 0; ++i)
	{
		if (Slots[i].ItemType == Type)
		{
			Slots[i].Quantity += RemainingAmount;
			RemainingAmount = 0;
			BroadcastSlotChanged(i);
			break;
		}
	}

	// Ako nema u hotbaru, traži u main inventory
	for (int32 i = 0; i < HotbarStartIndex && RemainingAmount > 0; ++i)
	{
		if (Slots[i].ItemType == Type)
		{
			Slots[i].Quantity += RemainingAmount;
			RemainingAmount = 0;
			BroadcastSlotChanged(i);
			break;
		}
	}

	// Ako još ima ostatka, pronađi prazan slot (hotbar first)
	while (RemainingAmount > 0)
	{
		int32 EmptySlot = FindFirstEmptySlot();
		if (EmptySlot == -1)
		{
			// Nema više mjesta u inventoryu
			break;
		}

		Slots[EmptySlot].ItemType = Type;
		Slots[EmptySlot].Quantity = RemainingAmount;
		RemainingAmount = 0;
		BroadcastSlotChanged(EmptySlot);
	}

	return RemainingAmount;
}

int32 UInventoryComponent::AddItemInRange(EItemType Type, int32 Amount, int32 RangeStart, int32 RangeEndExclusive)
{
	if (Type == EItemType::None || Amount <= 0)
	{
		return 0;
	}

	// Merge u prvi slot istog tipa u rasponu (stack nije limitiran pa stane sve)
	for (int32 i = RangeStart; i < RangeEndExclusive; ++i)
	{
		if (Slots[i].ItemType == Type && Slots[i].Quantity > 0)
		{
			Slots[i].Quantity += Amount;
			BroadcastSlotChanged(i);
			return 0;
		}
	}

	// Inace prvi prazan slot u rasponu
	for (int32 i = RangeStart; i < RangeEndExclusive; ++i)
	{
		if (Slots[i].IsEmpty())
		{
			Slots[i].ItemType = Type;
			Slots[i].Quantity = Amount;
			BroadcastSlotChanged(i);
			return 0;
		}
	}

	// Nista nije stalo - nista nije ni mutirano
	return Amount;
}

int32 UInventoryComponent::RemoveItem(EItemType Type, int32 Amount)
{
	if (Type == EItemType::None || Amount <= 0)
	{
		return 0;
	}

	int32 TotalCount = GetItemCount(Type);
	if (TotalCount == 0)
	{
		return 0;
	}

	int32 AmountToRemove = FMath::Min(Amount, TotalCount);
	int32 RemainingToRemove = AmountToRemove;

	// Ukloni iz slotova koji sadrže ovaj item
	for (int32 i = 0; i < TotalSlots && RemainingToRemove > 0; ++i)
	{
		if (Slots[i].ItemType == Type)
		{
			int32 RemoveFromSlot = FMath::Min(RemainingToRemove, Slots[i].Quantity);
			Slots[i].Quantity -= RemoveFromSlot;
			RemainingToRemove -= RemoveFromSlot;

			if (Slots[i].Quantity <= 0)
			{
				Slots[i].Clear();
			}

			BroadcastSlotChanged(i);
		}
	}

	return AmountToRemove;
}

int32 UInventoryComponent::GetItemCount(EItemType Type) const
{
	if (Type == EItemType::None)
	{
		return 0;
	}

	int32 TotalCount = 0;
	for (const FInventorySlot& Slot : Slots)
	{
		if (Slot.ItemType == Type)
		{
			TotalCount += Slot.Quantity;
		}
	}
	return TotalCount;
}

bool UInventoryComponent::HasItem(EItemType Type, int32 Amount) const
{
	return GetItemCount(Type) >= Amount;
}

int32 UInventoryComponent::GetMaxStackSize(EItemType ItemType) const
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(GetOwner());
	if (const FItemDefinition* Def = Registry ? Registry->GetItemDefinition(ItemType) : nullptr)
	{
		return Def->MaxStackSize;
	}

	// Fallback ako registry nije dostupan
	return 64;
}
