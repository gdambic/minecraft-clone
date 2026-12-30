#pragma once

#include "CoreMinimal.h"
#include "InventoryScreenWidget.h"
#include "ContainerScreenWidget.generated.h"

class UCanvasPanel;
class USizeBox;
class UTextBlock;

/**
 * Prozor skrinje i bacve (Docs/PLAN_AllBlocks.md, dio 7a): polja otvorenog spremnika
 * (indeksi 46 nadalje) u redovima po devet i igracev inventar. Raspored je Minecraftov
 * (ChestMenu: polje stupca c i reda r na 8 + c * 18, 18 + r * 18), uvecan na velicinu
 * naseg slota. Broj redova (3, a 6 za dvostruku skrinju) cita se iz inventara pri
 * svakom osvjezavanju. Kao prozor peci nema WBP: stablo widgeta slaze se u C++-u.
 */
UCLASS()
class MINECRAFTCLONE_API UContainerScreenWidget : public UInventoryScreenWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

	/** Naslov prozora (Minecraftov container.chest, container.chestDouble, container.barrel) */
	virtual void SetTitle(const FText& Title) override;

	/** Broj redova koji se trenutno prikazuju (za testove) */
	int32 GetShownRows() const { return ShownRows; }

protected:
	virtual void RefreshExtraPanels() override;
	virtual UInventorySlotWidget* FindExtraSlotWidget(int32 SlotIndex) const override;

private:
	/** Slozi stablo widgeta; poziva se jednom, iz Initialize */
	void BuildLayout();

	/** Widgeti polja spremnika, redom indeksi 46..99; vidljivo ih je onoliko koliko spremnik ima polja */
	UPROPERTY()
	TArray<TObjectPtr<UInventorySlotWidget>> ContainerSlotWidgets;

	UPROPERTY()
	TObjectPtr<USizeBox> SlotArea;

	UPROPERTY()
	TObjectPtr<UTextBlock> TitleText;

	int32 ShownRows = -1;
};
