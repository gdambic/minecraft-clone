#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ItemType.h"
#include "BlockType.h"
#include "ItemData.h"
#include "InventoryComponent.generated.h"

class UDataTable;
class AVoxelWorld;
struct FCraftingRecipe;
struct FStonecutterRecipe;
struct FBlockEntity;

/** Struktura za pojedinačni slot inventara */
USTRUCT(BlueprintType)
struct FInventorySlot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Inventory")
	EItemType ItemType = EItemType::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
	int32 Quantity = 0;

	bool IsEmpty() const { return ItemType == EItemType::None || Quantity <= 0; }

	void Clear()
	{
		ItemType = EItemType::None;
		Quantity = 0;
	}
};

/** Delegate za promjenu pojedinačnog slota */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSlotChanged, int32, SlotIndex, FInventorySlot, NewSlot);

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

	/**
	 * Konstante za crafting slotove. Storage je uvijek max 3x3; aktivna
	 * velicina grida (2 = osobni inventar, 3 = crafting table) je runtime
	 * stanje (ActiveCraftingGridSize). Aktivni grid je kompaktan row-major
	 * po aktivnoj sirini (2x2 koristi array indekse 0-3, 3x3 indekse 0-8).
	 */
	static constexpr int32 MaxCraftingGridSize = 3;
	static constexpr int32 MaxCraftingInputSize = 9;      // 3x3
	static constexpr int32 CraftingInputStartIndex = 36;  // 36..44
	static constexpr int32 CraftingOutputIndex = 45;
	static constexpr int32 TotalCraftingSlots = 10;       // 9 input + 1 output

	/**
	 * Polja otvorenog spremnika (peci, skrinje, bacve): sadrzaj ne pripada igracu nego
	 * bloku u svijetu; indeksi vrijede samo dok je prozor otvoren (OpenContainer).
	 * Dvostruka skrinja ima 54 polja: prvo desna polovica, pa lijeva (CompoundContainer).
	 */
	static constexpr int32 ContainerSlotStartIndex = 46;
	static constexpr int32 MaxContainerSlots = 54;

	/**
	 * Polja peci (Docs/PLAN_Furnace.md): prva tri polja spremnika dok je otvorena pec.
	 */
	static constexpr int32 FurnaceSlotStartIndex = ContainerSlotStartIndex;
	static constexpr int32 FurnaceInputIndex = 46;        // ono sto se tali
	static constexpr int32 FurnaceFuelIndex = 47;         // gorivo
	static constexpr int32 FurnaceResultIndex = 48;       // rezultat

	/**
	 * Polja rezaca kamena (Docs/PLAN_AllBlocks.md, dio 7c): ulaz i rezultat dok je otvoren njegov
	 * prozor. Kao u Minecraftovom StonecutterMenu pripadaju prozoru, a ne bloku: pri zatvaranju
	 * se rezultat brise, a ulaz vraca igracu.
	 */
	static constexpr int32 StonecutterInputIndex = 46;
	static constexpr int32 StonecutterResultIndex = 47;

	UInventoryComponent();

	// ==================== Slot-based API ====================

	/** Dohvati slot po indexu */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	FInventorySlot GetSlot(int32 SlotIndex) const;

	/** Postavi slot na određeni tip i količinu */
	UFUNCTION(Category = "Inventory")
	void SetSlot(int32 SlotIndex, EItemType Type, int32 Quantity);

	/** Premjesti item iz jednog slota u drugi (swap ako je destinacija zauzeta) */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool MoveItem(int32 FromSlot, int32 ToSlot);

	/** Zamijeni dva slota */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool SwapSlots(int32 SlotA, int32 SlotB);

	/** Dohvati sve slotove */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	const TArray<FInventorySlot>& GetAllSlots() const { return Slots; }

	/** Provjeri je li slot index validan (uključuje i crafting slotove) */
	UFUNCTION(BlueprintPure, Category = "Inventory")
	bool IsValidSlotIndex(int32 SlotIndex) const;

	/** Provjeri je li slot index crafting slot */
	UFUNCTION(BlueprintPure, Category = "Inventory")
	bool IsCraftingSlotIndex(int32 SlotIndex) const;

	/** Provjeri je li slot index AKTIVAN crafting input slot (ovisi o aktivnoj velicini grida) */
	UFUNCTION(BlueprintPure, Category = "Inventory")
	bool IsCraftingInputSlot(int32 SlotIndex) const;

	/** Provjeri je li slot index crafting output slot (45) */
	UFUNCTION(BlueprintPure, Category = "Inventory")
	bool IsCraftingOutputSlot(int32 SlotIndex) const;

	/** Je li index jedno od tri polja otvorene peci (46-48) */
	UFUNCTION(BlueprintPure, Category = "Inventory|Furnace")
	bool IsFurnaceSlotIndex(int32 SlotIndex) const
	{
		return SlotIndex >= FurnaceSlotStartIndex && SlotIndex <= FurnaceResultIndex && GetOpenFurnace() != nullptr;
	}

	/** Je li index polje otvorenog spremnika (46 .. 46 + broj polja - 1) */
	bool IsContainerSlotIndex(int32 SlotIndex) const
	{
		return SlotIndex >= ContainerSlotStartIndex && SlotIndex < ContainerSlotStartIndex + GetOpenContainerSlotCount();
	}

	/**
	 * Poveze polja od 46 nadalje sa sadrzajem blokova na Positions, redom (prozor spremnika se otvara).
	 * Svaki blok mora imati sadrzaj (containerSize); polja idu jedno za drugim.
	 */
	void OpenContainer(AVoxelWorld* World, const TArray<FIntVector>& Positions);

	/** Prozor spremnika je zatvoren: polja od 46 nadalje vise ne postoje */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void CloseContainer();

	/** Broj polja otvorenog spremnika (0 = nijedan nije otvoren ili je razbijen) */
	int32 GetOpenContainerSlotCount() const;

	/** Blokovi otvorenog spremnika, redom kojim slijede njihova polja */
	const TArray<FIntVector>& GetOpenContainerPositions() const { return ContainerPositions; }

	/** Poveze polja 46-48 s peci na Pos (prozor peci se otvara) */
	void OpenFurnace(AVoxelWorld* World, FIntVector GridPosition);

	/** Prozor peci je zatvoren: polja 46-48 vise ne postoje (isto sto CloseContainer) */
	UFUNCTION(BlueprintCallable, Category = "Inventory|Furnace")
	void CloseFurnace() { CloseContainer(); }

	/** Sadrzaj otvorene peci (nullptr ako nijedna nije otvorena ili je razbijena) */
	FBlockEntity* GetOpenFurnace() const;

	/** Otvori polja rezaca kamena na Pos (prozor rezaca se otvara); zatvara ih CloseContainer */
	void OpenStonecutter(AVoxelWorld* World, FIntVector GridPosition);

	bool IsStonecutterOpen() const { return bStonecutterOpen; }

	/** Recepti za predmet u ulazu rezaca, redom kojim ih prozor prikazuje */
	void GetStonecutterRecipes(TArray<const FStonecutterRecipe*>& Out) const;

	/** Odabrani recept rezaca (-1 = nijedan); brise se kad se u ulazu promijeni vrsta predmeta */
	int32 GetSelectedStonecutterRecipe() const { return SelectedStonecutterRecipe; }

	/**
	 * StonecutterMenu.clickMenuButton: odaberi recept i postavi rezultat. Vraca false kad je
	 * recept vec odabran (prozor tada ne svira klik).
	 */
	bool SelectStonecutterRecipe(int32 RecipeIndex);

	/**
	 * Smije li se predmet staviti u polje (Minecraftov Slot.mayPlace): polje
	 * rezultata ne prima nista, polje goriva samo gorivo; sva ostala primaju sve.
	 */
	bool CanPlaceInSlot(int32 SlotIndex, EItemType ItemType) const;

	/** Ažuriraj crafting output na temelju inputa (kopira prvi pronađeni item) */
	UFUNCTION(BlueprintCallable, Category = "Inventory|Crafting")
	void UpdateCraftingOutput();

	/** Trenutno aktivna velicina crafting grida (2 ili 3) */
	UFUNCTION(BlueprintPure, Category = "Inventory|Crafting")
	int32 GetActiveCraftingGridSize() const { return ActiveCraftingGridSize; }

	/** Broj aktivnih crafting input slotova (4 ili 9) */
	UFUNCTION(BlueprintPure, Category = "Inventory|Crafting")
	int32 GetActiveCraftingInputCount() const { return ActiveCraftingGridSize * ActiveCraftingGridSize; }

	/** Postavi aktivnu velicinu grida (2 ili 3). Prije promjene vraca iteme iz grida u inventar. */
	UFUNCTION(BlueprintCallable, Category = "Inventory|Crafting")
	void SetActiveCraftingGridSize(int32 NewSize);

	/** Vrati sve iteme iz crafting inputa u inventar (visak dropa kod igraca) i ocisti output. */
	UFUNCTION(BlueprintCallable, Category = "Inventory|Crafting")
	void ReturnCraftingInputToInventory();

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

	/** Konvertira EItemType u EBlockType (vraća Air ako nije moguće postaviti) */
	UFUNCTION(Category = "Inventory")
	static EBlockType ItemTypeToBlockType(EItemType ItemType);

	/** Konvertira EBlockType u EItemType (vraća None ako nema odgovarajući item) */
	UFUNCTION(Category = "Inventory")
	static EItemType BlockTypeToItemType(EBlockType BlockType);

	/** Provjerava može li se ItemType postaviti kao blok */
	UFUNCTION(Category = "Inventory")
	static bool CanItemBePlaced(EItemType ItemType);

	/** Maksimalna velicina stacka za item (iz Items.json preko BlockRegistry-ja; fallback 64) */
	UFUNCTION(Category = "Inventory")
	int32 GetMaxStackSize(EItemType ItemType) const;

	/** Dohvati podatke o itemu iz Data Table */
	UFUNCTION(Category = "Inventory")
	static FItemData GetItemData(EItemType ItemType, UDataTable* ItemDataTable);

	/** Event kada se pojedinačni slot promijeni */
	UPROPERTY(BlueprintAssignable, Category = "Inventory")
	FOnSlotChanged OnSlotChanged;

	// ==================== Held Item API (za UI drag & drop) ====================

	/** Uzmi item iz slota u "ruku". Vraća true ako uspješno. */
	UFUNCTION(BlueprintCallable, Category = "Inventory|HeldItem")
	bool PickUpItem(int32 SlotIndex);

	/** Spusti item iz "ruke" u slot. Vraća true ako uspješno. */
	UFUNCTION(BlueprintCallable, Category = "Inventory|HeldItem")
	bool PlaceItem(int32 SlotIndex);

	/** Uzmi POLOVICU stacka (ceil) u "ruku"; ostatak ostaje u slotu. Desni klik praznom rukom. */
	UFUNCTION(BlueprintCallable, Category = "Inventory|HeldItem")
	bool PickUpHalf(int32 SlotIndex);

	/** Spusti JEDAN item iz "ruke" u slot (prazan ili istog tipa); ostatak ostaje u ruci. Desni klik punom rukom. */
	UFUNCTION(BlueprintCallable, Category = "Inventory|HeldItem")
	bool PlaceOne(int32 SlotIndex);

	/** Spusti do Amount itema iz "ruke" u slot (prazan ili istog tipa, postuje max stack). Drag-split u UI-ju. */
	UFUNCTION(BlueprintCallable, Category = "Inventory|HeldItem")
	bool PlaceAmount(int32 SlotIndex, int32 Amount);

	/**
	 * Dvostruki klik s itemom u ruci: skupi u ruku sve iteme istog tipa do max stacka.
	 * Prvo nepuni stackovi, pa puni; redom crafting grid, main, hotbar; output se preskace.
	 * Vraca broj skupljenih itema.
	 */
	UFUNCTION(BlueprintCallable, Category = "Inventory|HeldItem")
	int32 CollectAll();

	/** Quick-move (shift+klik): main<->hotbar; crafting input/output ide u inventar. */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool QuickMove(int32 SlotIndex);

	/** Dohvati item koji je trenutno u "ruci" */
	UFUNCTION(BlueprintPure, Category = "Inventory|HeldItem")
	FInventorySlot GetHeldItem() const { return HeldItem; }

	/** Provjeri drži li igrač item */
	UFUNCTION(BlueprintPure, Category = "Inventory|HeldItem")
	bool IsHoldingItem() const { return !HeldItem.IsEmpty(); }

	/** Dohvati index slota iz kojeg je item uzet (-1 ako ništa ne drži) */
	UFUNCTION(BlueprintPure, Category = "Inventory|HeldItem")
	int32 GetHeldItemSlotIndex() const { return HeldItemSlotIndex; }

	/** Vrati held item nazad u originalni slot (koristi se kad se zatvori inventory) */
	UFUNCTION(BlueprintCallable, Category = "Inventory|HeldItem")
	void ReturnHeldItem();

protected:
	virtual void BeginPlay() override;

private:
	/** Array od 36 slotova: 0-26 = main inventory, 27-35 = hotbar */
	UPROPERTY(VisibleAnywhere, Category = "Inventory")
	TArray<FInventorySlot> Slots;

	/** Array od 10 crafting slotova: 0-8 = input (max 3x3), 9 = output */
	UPROPERTY(VisibleAnywhere, Category = "Inventory")
	TArray<FInventorySlot> CraftingSlots;

	/** Aktivna velicina crafting grida: 2 (osobni inventar) ili 3 (crafting table) */
	UPROPERTY(VisibleAnywhere, Category = "Inventory")
	int32 ActiveCraftingGridSize = 2;

	/** Pretvori crafting slot index (36-45) u array index (0-9) */
	int32 CraftingSlotToArrayIndex(int32 SlotIndex) const;

	/** Slot po indexu, gdje god bio spremljen: inventar, crafting grid ili otvorena pec. nullptr = index ne vrijedi. */
	FInventorySlot* FindSlotPtr(int32 SlotIndex);

	/** Svijet i blokovi spremnika ciji je prozor otvoren (pec: jedan blok) */
	TWeakObjectPtr<AVoxelWorld> FurnaceWorld;
	TArray<FIntVector> ContainerPositions;

	/** Polje otvorenog spremnika po indeksu (46 nadalje); nullptr ako ga nema */
	FInventorySlot* FindContainerSlot(int32 SlotIndex) const;

	/**
	 * AbstractContainerMenu.moveItemStackTo: predmet iz Source u polja [Start, End) redom (ili od kraja):
	 * prvo dopuna hrpa iste vrste, pa prvo prazno polje. Vraca je li se ista premjestilo.
	 */
	bool MoveItemStackTo(FInventorySlot& Source, const TArray<int32>& Targets);

	/** Vrsta predmeta koja je zadnji put videna na ulazu peci - po njoj se prepoznaje zamjena predmeta */
	EItemType FurnaceInputShadow = EItemType::None;

	/** Klik na polje rezultata punom rukom: isti predmet prelazi u ruku ako stane (u polje se nista ne stavlja) */
	bool TakeFurnaceResult();

	/** Otvoren prozor rezaca kamena: polja 46 i 47 su StonecutterSlots */
	bool bStonecutterOpen = false;
	FIntVector StonecutterPosition = FIntVector::ZeroValue;

	/** Ulaz i rezultat rezaca; mutable jer FindContainerSlot (const) vraca polje za izmjenu kao i kod blokova */
	mutable TArray<FInventorySlot> StonecutterSlots;

	int32 SelectedStonecutterRecipe = -1;

	/** Vrsta predmeta zadnji put videna u ulazu (StonecutterMenu.input): po njoj se prepoznaje promjena */
	EItemType StonecutterInputShadow = EItemType::None;

	/** Tick zadnjeg zvuka rezanja: zvuk svira najvise jednom po ticku (StonecutterMenu.lastSoundTime) */
	int64 LastStonecutterSoundTick = -1;

	bool IsStonecutterResultSlot(int32 SlotIndex) const { return bStonecutterOpen && SlotIndex == StonecutterResultIndex; }

	/** StonecutterMenu.slotsChanged: druga vrsta u ulazu brise odabrani recept i rezultat */
	void OnStonecutterInputChanged();

	/** StonecutterMenu.setupResultSlot: rezultat odabranog recepta (prazno ako ga nema) */
	void SetupStonecutterResult();

	/**
	 * Klik na rezultat rezaca (AbstractContainerMenu.doClick, ClickType.PICKUP): prazna ruka uzima
	 * sve ili lijevom, a desnom polovicu (zaokruzeno navise); puna ruka istog predmeta uzima sve ako stane.
	 */
	bool TakeStonecutterResult(bool bHalf);

	/** Rezultat je uzet (StonecutterMenu$2.onTake): ulaz gubi jedan predmet, rezultat se postavlja iznova, zvuk */
	void FinishStonecutterTake();

	/** StonecutterMenu.quickMoveStack za polja rezaca i za inventar dok je rezac otvoren */
	bool QuickMoveStonecutter(int32 SlotIndex);

	/** Item koji igrač trenutno drži (za UI drag & drop) */
	UPROPERTY(VisibleAnywhere, Category = "Inventory")
	FInventorySlot HeldItem;

	/** Index slota iz kojeg je HeldItem uzet (-1 ako ništa ne drži) */
	UPROPERTY(VisibleAnywhere, Category = "Inventory")
	int32 HeldItemSlotIndex = -1;

	/** Trenutni aktivni recept (nullptr ako nema matcha) */
	const FCraftingRecipe* CurrentRecipe = nullptr;

	/** Emitira OnSlotChanged delegate */
	void BroadcastSlotChanged(int32 SlotIndex);

	/**
	 * Klik na output (lijevi ili desni): craftaj jednom u "ruku". Prazna ruka
	 * uzima rezultat; ruka s istim itemom ga nadopunjuje ako stane u max stack.
	 * Inace nista (Minecraft ponasanje).
	 */
	bool TakeCraftingOutput();

	/**
	 * Dodaj item samo u raspon slotova [RangeStart, RangeEndExclusive):
	 * merge u prvi slot istog tipa, inace prvi prazan. Vraca visak (0 ili Amount - atomarno).
	 */
	int32 AddItemInRange(EItemType Type, int32 Amount, int32 RangeStart, int32 RangeEndExclusive);

	/** Dohvati crafting grid kao array EItemType vrijednosti */
	TArray<EItemType> GetCraftingGridAsArray() const;

	/** Potroši ingredijente prema trenutnom receptu */
	void ConsumeRecipeIngredients();
};
