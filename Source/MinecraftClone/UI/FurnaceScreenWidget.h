#pragma once

#include "CoreMinimal.h"
#include "InventoryScreenWidget.h"
#include "FurnaceScreenWidget.generated.h"

class UImage;
class UTextBlock;
class UTexture2D;

/**
 * Prozor peci (Docs/PLAN_Furnace.md): tri polja peci (ulaz, gorivo, rezultat),
 * plamicak koji pokazuje preostalo gorivo, strelica napretka taljenja i igracev
 * inventar. Raspored polja je Minecraftov (AbstractFurnaceMenu: ulaz 56,17,
 * gorivo 56,53, rezultat 116,35; AbstractFurnaceScreen: plamicak 56,36,
 * strelica 79,34), uvecan na velicinu naseg slota.
 *
 * Za razliku od ostalih ekrana ovaj nema WBP: cijelo stablo widgeta slaze se u
 * C++-u (BuildLayout), a slotovi i donji dio s inventarom su postojeci
 * WBP_InventorySlot i WBP_PlayerInventoryPanel.
 */
UCLASS()
class MINECRAFTCLONE_API UFurnaceScreenWidget : public UInventoryScreenWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

	/** Naslov prozora: ime bloka (Furnace, Blast Furnace, Smoker) */
	virtual void SetTitle(const FText& Title) override;

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void RefreshExtraPanels() override;
	virtual UInventorySlotWidget* FindExtraSlotWidget(int32 SlotIndex) const override;

private:
	/** Slozi stablo widgeta; poziva se jednom, iz Initialize */
	void BuildLayout();

	/** Plamicak i strelica prema stanju otvorene peci */
	void UpdateProgress();

	/** Widgeti polja peci, redom ulaz, gorivo, rezultat (indeksi 46-48) */
	UPROPERTY()
	TArray<TObjectPtr<UInventorySlotWidget>> FurnaceSlotWidgets;

	UPROPERTY()
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY()
	TObjectPtr<UImage> FlameImage;

	UPROPERTY()
	TObjectPtr<UImage> ArrowImage;

	UPROPERTY()
	TObjectPtr<UTexture2D> FlameTexture;

	UPROPERTY()
	TObjectPtr<UTexture2D> ArrowTexture;

	/** Zadnje nacrtane vrijednosti u Minecraftovim pikselima (-1 = jos nista) */
	int32 ShownFlamePixels = -1;
	int32 ShownArrowPixels = -1;
};
