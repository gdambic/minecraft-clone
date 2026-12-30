// Prozori s mrezom za izradu (Minecraftovi AbstractCraftingMenu, InventoryMenu i CraftingMenu): mreza 2x2 u
// inventaru ili 3x3 na radnom stolu i polje rezultata. Mreza pripada prozoru: pri zatvaranju se predmeti vracaju
// igracu.

#pragma once

#include "CoreMinimal.h"
#include "ContainerMenu.h"

struct FCraftingRecipe;

class MINECRAFTCLONE_API FAbstractCraftingMenu : public FContainerMenu
{
public:
	FAbstractCraftingMenu(UInventoryComponent& InInventory, int32 InGridSize);

	/** Sirina mreze (2 ili 3) */
	int32 GetGridSize() const { return GridSize; }

	/** Je li index polje mreze (aktivni dio, 36 .. 36 + sirina^2 - 1) */
	bool IsCraftingInputSlot(int32 SlotIndex) const
	{
		return SlotIndex >= CraftingInputStartIndex && SlotIndex < CraftingInputStartIndex + GridSize * GridSize;
	}

	virtual bool IsCraftingResultSlot(int32 SlotIndex) const override { return SlotIndex == CraftingOutputIndex; }
	virtual bool CanPlaceInSlot(int32 SlotIndex, EItemType ItemType) const override { return SlotIndex != CraftingOutputIndex; }

	/** Rezultat prema predmetima u mrezi (CraftingMenu.slotChangedCraftingGrid) */
	void UpdateCraftingOutput();

protected:
	virtual FInventorySlot* FindMenuSlot(int32 SlotIndex) const override;
	virtual TOptional<bool> ClickResultSlot(int32 SlotIndex, EResultClick Click) override;
	virtual bool QuickMoveStack(int32 SlotIndex) override;
	virtual void OnSlotEdited(int32 SlotIndex) override;
	virtual void OnRemoved() override;

private:
	int32 GridSize;

	/** Mreza (kompaktna po sirini) i rezultat; mutable jer FindMenuSlot (const) vraca polje za izmjenu */
	mutable TArray<FInventorySlot> GridSlots;
	mutable FInventorySlot ResultSlot;

	/** Recept ciji je rezultat u polju rezultata (nullptr ako nema) */
	const FCraftingRecipe* CurrentRecipe = nullptr;

	/**
	 * Klik na rezultat (lijevi ili desni): izradi jednom u ruku. Prazna ruka uzima rezultat; ruka s istim
	 * predmetom ga nadopunjuje ako cijeli stane u najvecu hrpu. Inace nista.
	 */
	bool TakeCraftingOutput();

	/** ResultSlot.onTake: iz svakog zauzetog polja ode po jedan predmet */
	void ConsumeRecipeIngredients();
};

/** Mreza 2x2 u inventaru igraca (InventoryMenu) */
class MINECRAFTCLONE_API FInventoryMenu : public FAbstractCraftingMenu
{
public:
	explicit FInventoryMenu(UInventoryComponent& InInventory) : FAbstractCraftingMenu(InInventory, 2) {}

	static constexpr EMenuType MenuType = EMenuType::Inventory;
	virtual EMenuType GetType() const override { return MenuType; }
};

/** Radni stol: mreza 3x3 (CraftingMenu) */
class MINECRAFTCLONE_API FCraftingMenu : public FAbstractCraftingMenu
{
public:
	FCraftingMenu(UInventoryComponent& InInventory, const FIntVector& InPos);

	static constexpr EMenuType MenuType = EMenuType::Crafting;
	virtual EMenuType GetType() const override { return MenuType; }
};
