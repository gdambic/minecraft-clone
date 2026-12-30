#include "ChestMenu.h"
#include "InventoryComponent.h"
#include "BlockEntity.h"
#include "VoxelLevel.h"

FChestMenu::FChestMenu(UInventoryComponent& InInventory, const TArray<FIntVector>& InPositions)
	: FContainerMenu(InInventory)
{
	IVoxelLevelAccessor* Level = GetLevel();
	if (!Level || InPositions.IsEmpty())
	{
		return;
	}
	Positions = InPositions;
	SetBlockAccess(Positions, Level->GetBlockTypeAt(Positions[0]));
	for (const FIntVector& Pos : Positions)
	{
		if (FContainerBlockEntity* Container = CastBlockEntity<FContainerBlockEntity>(Level->GetBlockEntity(Pos)))
		{
			Container->StartOpen(*Level, Pos);
		}
	}
}

void FChestMenu::OnRemoved()
{
	IVoxelLevelAccessor* Level = GetLevel();
	if (!Level)
	{
		return;
	}
	for (const FIntVector& Pos : Positions)
	{
		if (FContainerBlockEntity* Container = CastBlockEntity<FContainerBlockEntity>(Level->GetBlockEntity(Pos, /*bCreate=*/false)))
		{
			Container->StopOpen(*Level, Pos);
		}
	}
}

FInventorySlot* FChestMenu::FindMenuSlot(int32 SlotIndex) const
{
	IVoxelLevelAccessor* Level = GetLevel();
	int32 Local = SlotIndex - ContainerSlotStartIndex;
	if (!Level || Local < 0)
	{
		return nullptr;
	}
	for (const FIntVector& Pos : Positions)
	{
		FContainerBlockEntity* Entity = CastBlockEntity<FContainerBlockEntity>(Level->GetBlockEntity(Pos));
		if (!Entity)
		{
			return nullptr;
		}
		if (Local < Entity->Slots.Num())
		{
			return &Entity->Slots[Local];
		}
		Local -= Entity->Slots.Num();
	}
	return nullptr;
}

bool FChestMenu::QuickMoveStack(int32 SlotIndex)
{
	// Bez polja (blok razbijen) inventar ostaje obican: glavni dio <-> traka
	if (GetContainerSlotCount() == 0)
	{
		return FContainerMenu::QuickMoveStack(SlotIndex);
	}
	FInventorySlot* Source = FindSlot(SlotIndex);
	if (!Source || Source->IsEmpty())
	{
		return false;
	}

	// ChestMenu.quickMoveStack: iz spremnika u igracev inventar od kraja (traka prva), iz inventara u polja spremnika redom
	TArray<int32> Targets;
	if (IsContainerSlotIndex(SlotIndex))
	{
		for (int32 Index = UInventoryComponent::TotalSlots - 1; Index >= 0; --Index)
		{
			Targets.Add(Index);
		}
	}
	else
	{
		for (int32 Index = ContainerSlotStartIndex; IsContainerSlotIndex(Index); ++Index)
		{
			Targets.Add(Index);
		}
	}
	if (!MoveItemStackTo(*Source, Targets))
	{
		return false;
	}
	SlotChanged(SlotIndex);
	return true;
}
