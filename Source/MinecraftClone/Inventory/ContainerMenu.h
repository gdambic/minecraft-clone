// Prozor s poljima (Minecraftov AbstractContainerMenu; Docs/PLAN_Refactoring.md, korak 10): polja igraca i polja
// prozora pod jednim indeksom, predmet koji igrac drzi misem i cijeli klik (uzimanje, spustanje, razdioba povlacenjem,
// skupljanje dvoklikom, Shift+klik). Podklasa daje svoja polja, pravila polja i QuickMoveStack. Widget prozora samo
// prikazuje menu i salje mu klikove.

#pragma once

#include "CoreMinimal.h"
#include "ItemStack.h"
#include "BlockType.h"

class UInventoryComponent;
class IVoxelLevelAccessor;
class FContainerMenu;

/** Vrsta menua (MenuType): po njoj se nade widget prozora */
enum class EMenuType : uint8
{
	Inventory,
	Crafting,
	Furnace,
	Chest,
	Stonecutter
};

/** Klik na polje rezultata (ResultSlot, FurnaceResultSlot): koja je radnja klika pogodila polje */
enum class EResultClick : uint8
{
	PickUp,      // lijevi klik praznom rukom
	Place,       // lijevi klik punom rukom
	PickUpHalf,  // desni klik praznom rukom
	PlaceOne     // desni klik punom rukom
};

/**
 * Igrac koji otvara prozore (Minecraftov Player.openMenu i openTextEdit). Ponasanje bloka ga dobiva u kontekstu
 * desnog klika; prozore otvara kontroler igraca.
 */
class IMenuOpener
{
public:
	virtual ~IMenuOpener() = default;

	/** Inventar igraca, za polja prozora */
	virtual UInventoryComponent* GetMenuInventory() const = 0;

	/** Otvori prozor menua (zatvara prethodni) */
	virtual void OpenMenu(const TSharedRef<FContainerMenu>& Menu) = 0;

	/** Prozor za upis teksta znaka (nema menu) */
	virtual void OpenTextEdit(const FIntVector& Pos, bool bFront) = 0;
};

class MINECRAFTCLONE_API FContainerMenu : public TSharedFromThis<FContainerMenu>
{
public:
	/**
	 * Indeksi polja: 0-35 su igraceva (UInventoryComponent), 36-44 mreza za izradu (aktivni dio je kompaktan
	 * po sirini mreze: 2x2 koristi 36-39, 3x3 36-44), 45 rezultat izrade, a od 46 nadalje polja spremnika
	 * (pec, skrinja, bacva, rezac kamena). Dvostruka skrinja ima 54 polja: prvo desna polovica, pa lijeva.
	 */
	static constexpr int32 MaxCraftingGridSize = 3;
	static constexpr int32 MaxCraftingInputSize = 9;
	static constexpr int32 CraftingInputStartIndex = 36;
	static constexpr int32 CraftingOutputIndex = 45;
	static constexpr int32 ContainerSlotStartIndex = 46;
	static constexpr int32 MaxContainerSlots = 54;

	explicit FContainerMenu(UInventoryComponent& InInventory);
	virtual ~FContainerMenu() = default;

	virtual EMenuType GetType() const = 0;

	/** Naslov prozora (MenuProvider.getDisplayName) */
	const FText& GetTitle() const { return Title; }
	void SetTitle(const FText& InTitle) { Title = InTitle; }

	UInventoryComponent& GetInventory() const { return Inventory; }

	// ==================== Polja ====================

	FInventorySlot GetSlot(int32 SlotIndex) const;

	/** Slot.set: postavi sadrzaj polja (igracevog ili prozora) i javi promjenu */
	void SetSlot(int32 SlotIndex, EItemType Type, int32 Quantity);

	/** Postoji li polje s tim indeksom u ovom prozoru */
	bool IsValidSlotIndex(int32 SlotIndex) const { return FindSlot(SlotIndex) != nullptr; }

	/** Je li index polje spremnika (46 nadalje) */
	bool IsContainerSlotIndex(int32 SlotIndex) const { return SlotIndex >= ContainerSlotStartIndex && IsValidSlotIndex(SlotIndex); }

	/** Broj polja spremnika (0 = prozor ih nema ili je blok razbijen) */
	int32 GetContainerSlotCount() const;

	/** Rezultat izrade (45): pritisak punom rukom odmah izradi, ne zapocinje povlacenje */
	virtual bool IsCraftingResultSlot(int32 SlotIndex) const { return false; }

	/** Slot.mayPlace: smije li se predmet staviti u polje (rezultat ne prima nista, gorivo samo gorivo) */
	virtual bool CanPlaceInSlot(int32 SlotIndex, EItemType ItemType) const { return true; }

	/** Je li polje rezultata koje dvoklik skupljanja preskace (canTakeItemForPickAll) */
	virtual bool CanTakeItemForPickAll(int32 SlotIndex) const { return true; }

	/**
	 * Prozor bloka (ContainerLevelAccess): blokovi na kojima je otvoren i vrsta koju moraju imati. Prozor bez
	 * bloka (inventar) ih nema.
	 */
	void SetBlockAccess(const TArray<FIntVector>& Positions, EBlockType Type);
	const TArray<FIntVector>& GetBlockPositions() const { return AccessPositions; }

	/** AbstractContainerMenu.stillValid: na svakom bloku prozora je jos ista vrsta (udaljenost provjerava kontroler) */
	bool StillValid() const;

	// ==================== Klik (doClick) ====================

	/** ClickType.PICKUP: lijevi ili desni klik na polje, praznom ili punom rukom */
	void Click(int32 SlotIndex, bool bRight);

	/** Uzmi cijelu hrpu iz polja u ruku */
	bool PickUpItem(int32 SlotIndex);

	/** Spusti hrpu iz ruke u polje (dopuna iste vrste do najvece hrpe) */
	bool PlaceItem(int32 SlotIndex);

	/** Uzmi vecu polovicu hrpe u ruku (desni klik praznom rukom) */
	bool PickUpHalf(int32 SlotIndex);

	/** Spusti jedan predmet iz ruke (desni klik punom rukom) */
	bool PlaceOne(int32 SlotIndex);

	/** Spusti do Amount predmeta iz ruke u polje (razdioba povlacenjem) */
	bool PlaceAmount(int32 SlotIndex, int32 Amount);

	/**
	 * ClickType.PICKUP_ALL (dvoklik s predmetom u ruci): skupi u ruku sve istog tipa do najvece hrpe; prvo
	 * nepune hrpe, pa pune; redom spremnik, mreza za izradu, inventar. Vraca broj skupljenih predmeta.
	 */
	int32 CollectAll();

	/** ClickType.QUICK_MOVE (Shift+klik) praznom rukom: QuickMoveStack podklase */
	bool QuickMove(int32 SlotIndex);

	FInventorySlot GetHeldItem() const { return HeldItem; }
	bool IsHoldingItem() const { return !HeldItem.IsEmpty(); }
	int32 GetHeldItemSlotIndex() const { return HeldItemSlotIndex; }

	// ==================== Razdioba povlacenjem (ClickType.QUICK_CRAFT) ====================
	// Pritisak s predmetom u ruci ne djeluje odmah: polja preko kojih mis prijede skupljaju se dok se tipka ne
	// otpusti. Desna = po jedan u svako, lijeva = hrpa ravnomjerno podijeljena. Jedno polje = obican klik.

	/** Pritisak punom rukom na polje zapocinje povlacenje */
	void StartDrag(int32 PressSlot, bool bRight);

	/** Mis je presao na polje; vraca je li ono dodano (svako najvise jednom, ne vise polja nego predmeta) */
	bool AddDragSlot(int32 SlotIndex);

	/** Tipka otpustena: rasporedi predmete (ili obican klik ako je polje samo jedno) */
	void FinishDrag();

	bool IsDragging() const { return bDragActive; }
	bool IsDragRight() const { return bDragRight; }
	const TArray<int32>& GetDragSlots() const { return DragSlots; }

	/** Koliko svako polje povlacenja dobiva (redom kao GetDragSlots) i koliko ostaje u ruci */
	void ComputeDragAmounts(TArray<int32>& OutAmounts, int32& OutRemaining) const;

	/**
	 * Prozor je zatvoren (removed): predmet iz ruke ide natrag u polje iz kojeg je uzet ili u inventar,
	 * a podklasa vraca svoja polja koja ne pripadaju bloku (mreza za izradu, ulaz rezaca).
	 */
	void Removed();

	/** Predmet iz ruke natrag u polje iz kojeg je uzet ili u inventar (Removed ga zove prije OnRemoved) */
	void ReturnHeldItem();

protected:
	/** Polje prozora (36 nadalje); nullptr ako ga ovaj prozor nema */
	virtual FInventorySlot* FindMenuSlot(int32 SlotIndex) const { return nullptr; }

	/** Polje po indeksu, igracevo ili prozora; nullptr = index ne vrijedi */
	FInventorySlot* FindSlot(int32 SlotIndex) const;

	/** Polje rezultata uzima umjesto obicnog pravila; prazno = obicno polje */
	virtual TOptional<bool> ClickResultSlot(int32 SlotIndex, EResultClick Click) { return {}; }

	/** QuickMoveStack podklase; osnova premjesta izmedu glavnog dijela inventara i trake */
	virtual bool QuickMoveStack(int32 SlotIndex);

	/** Promjena polja prozora (Container.setChanged): pec po njoj prepoznaje zamjenu ulaza, rezac promjenu vrste */
	virtual void OnMenuSlotChanged(int32 SlotIndex) {}

	/** Klik je izmijenio polje (slotsChanged): mreza za izradu racuna rezultat iznova */
	virtual void OnSlotEdited(int32 SlotIndex) {}

	/** Zatvaranje podklase, nakon povrata predmeta iz ruke */
	virtual void OnRemoved() {}

	/** Javi promjenu polja: igracevo polje inventaru, polje prozora podklasi */
	void SlotChanged(int32 SlotIndex);

	/**
	 * AbstractContainerMenu.moveItemStackTo: predmet iz Source u polja Targets redom: prvo dopuna hrpa iste
	 * vrste, pa prvo prazno polje. Vraca je li se ista premjestilo.
	 */
	bool MoveItemStackTo(FInventorySlot& Source, const TArray<int32>& Targets);

	/** Svijet u kojem je igrac (nullptr ako ga nema) */
	IVoxelLevelAccessor* GetLevel() const;

	/** Najveca hrpa predmeta */
	int32 GetMaxStackSize(EItemType ItemType) const;

	/** Predmet koji ne stane u inventar padne kraj igraca */
	void DropAtPlayer(EItemType ItemType, int32 Count) const;

	UInventoryComponent& Inventory;

	/** Predmet koji igrac drzi misem (carried) i polje iz kojeg je uzet (-1 = nista) */
	FInventorySlot HeldItem;
	int32 HeldItemSlotIndex = -1;

private:
	FText Title;

	TArray<FIntVector> AccessPositions;
	EBlockType AccessType = EBlockType::Air;

	bool bDragActive = false;
	bool bDragRight = false;
	int32 DragPressSlot = -1;
	TArray<int32> DragSlots;

	/** Polje moze primiti povlacenje: postoji, prima predmet, prazno ili ista vrsta koja nije puna */
	bool CanDragInto(int32 SlotIndex) const;
};

/** Podklasa menua po vrsti (nema RTTI): nullptr ako je menu druge vrste */
template<typename T>
T* CastMenu(FContainerMenu* Menu)
{
	return Menu && Menu->GetType() == T::MenuType ? static_cast<T*>(Menu) : nullptr;
}
