// Prozor skrinje i bacve (Minecraftov ChestMenu): polja sadrzaja jednog ili dva bloka redom (dvostruka skrinja: prvo
// desna polovica, pa lijeva, kao CompoundContainer) i igracev inventar. Dok je prozor otvoren, spremnik se drzi
// otvorenim (startOpen u konstruktoru, stopOpen pri zatvaranju): zvuk, poklopac skrinje, svojstvo open bacve.

#pragma once

#include "CoreMinimal.h"
#include "ContainerMenu.h"


class MINECRAFTCLONE_API FChestMenu : public FContainerMenu
{
public:
	FChestMenu(UInventoryComponent& InInventory, const TArray<FIntVector>& InPositions);

	static constexpr EMenuType MenuType = EMenuType::Chest;
	virtual EMenuType GetType() const override { return MenuType; }

	/** Blokovi spremnika, redom kojim slijede njihova polja */
	const TArray<FIntVector>& GetPositions() const { return Positions; }

protected:
	virtual FInventorySlot* FindMenuSlot(int32 SlotIndex) const override;
	virtual bool QuickMoveStack(int32 SlotIndex) override;
	virtual void OnRemoved() override;

private:
	TArray<FIntVector> Positions;
};
