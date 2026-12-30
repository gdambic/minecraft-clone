// Prozor rezaca kamena (Minecraftov StonecutterMenu; Docs/PLAN_AllBlocks.md, dio 7c): ulaz i rezultat pripadaju
// prozoru, a ne bloku. Pri zatvaranju se rezultat brise, a ulaz vraca igracu.

#pragma once

#include "CoreMinimal.h"
#include "ContainerMenu.h"

struct FStonecutterRecipe;

class MINECRAFTCLONE_API FStonecutterMenu : public FContainerMenu
{
public:
	static constexpr int32 StonecutterInputIndex = 46;
	static constexpr int32 StonecutterResultIndex = 47;

	FStonecutterMenu(UInventoryComponent& InInventory, const FIntVector& InPos);

	static constexpr EMenuType MenuType = EMenuType::Stonecutter;
	virtual EMenuType GetType() const override { return MenuType; }

	/** Recepti za predmet u ulazu, redom kojim ih prozor prikazuje */
	void GetRecipes(TArray<const FStonecutterRecipe*>& Out) const;

	/** Odabrani recept (-1 = nijedan); brise se kad se u ulazu promijeni vrsta predmeta */
	int32 GetSelectedRecipe() const { return SelectedRecipe; }

	/**
	 * StonecutterMenu.clickMenuButton: odaberi recept i postavi rezultat. Vraca false kad je recept vec
	 * odabran (prozor tada ne svira klik).
	 */
	bool ClickMenuButton(int32 RecipeIndex);

	virtual bool CanPlaceInSlot(int32 SlotIndex, EItemType ItemType) const override { return SlotIndex != StonecutterResultIndex; }

	/** StonecutterMenu.canTakeItemForPickAll: iz rezultata se ne skuplja */
	virtual bool CanTakeItemForPickAll(int32 SlotIndex) const override { return SlotIndex != StonecutterResultIndex; }

protected:
	virtual FInventorySlot* FindMenuSlot(int32 SlotIndex) const override;
	virtual TOptional<bool> ClickResultSlot(int32 SlotIndex, EResultClick Click) override;
	virtual bool QuickMoveStack(int32 SlotIndex) override;
	virtual void OnMenuSlotChanged(int32 SlotIndex) override;
	virtual void OnRemoved() override;

private:
	FIntVector Pos;

	/** Ulaz i rezultat; mutable jer FindMenuSlot (const) vraca polje za izmjenu */
	mutable TArray<FInventorySlot> CutterSlots;

	int32 SelectedRecipe = -1;

	/** Vrsta predmeta zadnji put videna u ulazu (StonecutterMenu.input): po njoj se prepoznaje promjena */
	EItemType InputShadow = EItemType::None;

	/** Tick zadnjeg zvuka rezanja: zvuk svira najvise jednom po ticku (StonecutterMenu.lastSoundTime) */
	int64 LastSoundTick = -1;

	/** StonecutterMenu.setupResultSlot: rezultat odabranog recepta (prazno ako ga nema) */
	void SetupResult();

	/**
	 * Klik na rezultat (doClick, ClickType.PICKUP): prazna ruka uzima sve lijevom, a desnom polovicu
	 * (zaokruzeno navise); puna ruka istog predmeta uzima sve ako stane.
	 */
	bool TakeResult(bool bHalf);

	/** Rezultat je uzet (StonecutterMenu$2.onTake): ulaz gubi jedan predmet, rezultat se postavlja iznova, zvuk */
	void FinishTake();
};
