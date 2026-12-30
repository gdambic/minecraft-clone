#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ItemType.h"
#include "BlockType.h"
#include "ItemStack.h"
#include "InventoryComponent.generated.h"

/** Delegate za promjenu pojedinačnog slota */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSlotChanged, int32, SlotIndex, FInventorySlot, NewSlot);

/**
 * 36 polja igraca (Minecraftov Inventory): 0-26 glavni dio, 27-35 traka. Polja prozora (izrada, pec, skrinja,
 * rezac kamena) i predmet koji igrac drzi misem pripadaju menuu otvorenog prozora (FContainerMenu).
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class MINECRAFTCLONE_API UInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Konstante za veličinu inventara */
	static constexpr int32 MainInventorySize = 27;
	static constexpr int32 HotbarSize = 9;
	static constexpr int32 TotalSlots = 36;
	static constexpr int32 HotbarStartIndex = 27;

	UInventoryComponent();

	// ==================== Slot-based API ====================

	/** Dohvati slot po indexu */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	FInventorySlot GetSlot(int32 SlotIndex) const;

	/** Postavi slot na određeni tip i količinu */
	UFUNCTION(Category = "Inventory")
	void SetSlot(int32 SlotIndex, EItemType Type, int32 Quantity);

	/** Dohvati sve slotove */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	const TArray<FInventorySlot>& GetAllSlots() const { return Slots; }

	/** Je li index jedno od 36 polja igraca */
	UFUNCTION(BlueprintPure, Category = "Inventory")
	bool IsValidSlotIndex(int32 SlotIndex) const;

	/** Pronađi prvi prazan slot (vraća -1 ako nema) */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 FindFirstEmptySlot() const;

	/** Pronađi slot s određenim itemom (vraća -1 ako nema) */
	UFUNCTION(Category = "Inventory")
	int32 FindSlotWithItem(EItemType Type) const;

	// ==================== Utility Functions ====================

	/** Dodaj item u inventar (pronalazi slobodan slot ili stacka). Vraca visak koji nije stao (0 = sve stalo). */
	UFUNCTION(Category = "Inventory")
	int32 AddItem(EItemType Type, int32 Amount = 1);

	/** Makni item iz inventara, vraća koliko je stvarno maknuto */
	UFUNCTION(Category = "Inventory")
	int32 RemoveItem(EItemType Type, int32 Amount = 1);

	/** Dohvati ukupnu količinu itema u svim slotovima */
	UFUNCTION(Category = "Inventory")
	int32 GetItemCount(EItemType Type) const;

	/** Provjeri ima li dovoljno itema */
	UFUNCTION(Category = "Inventory")
	bool HasItem(EItemType Type, int32 Amount = 1) const;

	/** Maksimalna velicina stacka za item (iz Items.json preko BlockRegistry-ja; fallback 64) */
	UFUNCTION(Category = "Inventory")
	int32 GetMaxStackSize(EItemType ItemType) const;

	/** Polje za izmjenu (menu prozora); nullptr ako index ne vrijedi. Nakon izmjene treba SetChanged. */
	FInventorySlot* FindSlot(int32 SlotIndex) { return Slots.IsValidIndex(SlotIndex) ? &Slots[SlotIndex] : nullptr; }

	/** Javi promjenu polja (OnSlotChanged) */
	void SetChanged(int32 SlotIndex) { BroadcastSlotChanged(SlotIndex); }

	/**
	 * Dodaj item samo u raspon slotova [RangeStart, RangeEndExclusive):
	 * merge u prvi slot istog tipa, inace prvi prazan. Vraca visak (0 ili Amount - atomarno).
	 */
	int32 AddItemInRange(EItemType Type, int32 Amount, int32 RangeStart, int32 RangeEndExclusive);

	/** Event kada se pojedinačni slot promijeni */
	UPROPERTY(BlueprintAssignable, Category = "Inventory")
	FOnSlotChanged OnSlotChanged;

protected:
	virtual void BeginPlay() override;

private:
	/** Array od 36 slotova: 0-26 = main inventory, 27-35 = hotbar */
	UPROPERTY(VisibleAnywhere, Category = "Inventory")
	TArray<FInventorySlot> Slots;

	/** Emitira OnSlotChanged delegate */
	void BroadcastSlotChanged(int32 SlotIndex);
};
