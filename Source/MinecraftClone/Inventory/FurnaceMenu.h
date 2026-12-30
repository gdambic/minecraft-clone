// Prozor peci, visoke peci i dimilice (Minecraftov AbstractFurnaceMenu; Docs/PLAN_Furnace.md): tri polja sadrzaja
// bloka (ulaz, gorivo, rezultat) i igracev inventar. Sadrzaj pripada bloku, prozor ga samo prikazuje.

#pragma once

#include "CoreMinimal.h"
#include "ContainerMenu.h"

struct FFurnaceBlockEntity;

class MINECRAFTCLONE_API FFurnaceMenu : public FContainerMenu
{
public:
	static constexpr int32 FurnaceSlotStartIndex = ContainerSlotStartIndex;
	static constexpr int32 FurnaceInputIndex = 46;   // ono sto se tali
	static constexpr int32 FurnaceFuelIndex = 47;    // gorivo
	static constexpr int32 FurnaceResultIndex = 48;  // rezultat

	FFurnaceMenu(UInventoryComponent& InInventory, const FIntVector& InPos);

	static constexpr EMenuType MenuType = EMenuType::Furnace;
	virtual EMenuType GetType() const override { return MenuType; }

	/** Sadrzaj peci (nullptr ako je blok razbijen) */
	FFurnaceBlockEntity* GetFurnace() const;

	const FIntVector& GetPosition() const { return Pos; }

	virtual bool CanPlaceInSlot(int32 SlotIndex, EItemType ItemType) const override;

protected:
	virtual FInventorySlot* FindMenuSlot(int32 SlotIndex) const override;
	virtual TOptional<bool> ClickResultSlot(int32 SlotIndex, EResultClick Click) override;
	virtual bool QuickMoveStack(int32 SlotIndex) override;
	virtual void OnMenuSlotChanged(int32 SlotIndex) override;

private:
	FIntVector Pos;

	/** Vrsta predmeta koja je zadnji put videna na ulazu - po njoj se prepoznaje zamjena predmeta */
	EItemType InputShadow = EItemType::None;

	/** FurnaceResultSlot: klik punom rukom uzima rezultat ako je ista vrsta i stane (u polje se nista ne stavlja) */
	bool TakeFurnaceResult();
};
