#pragma once

#include "CoreMinimal.h"
#include "InventoryScreenWidget.h"
#include "StonecutterScreenWidget.generated.h"

class UCanvasPanel;
class UImage;
class UTextBlock;
class UTexture2D;

/**
 * Prozor rezaca kamena (Docs/PLAN_AllBlocks.md, dio 7c): ulaz, rezultat, mreza recepata
 * za predmet u ulazu (4 stupca, 3 reda vidljiva), klizac i igracev inventar. Raspored,
 * pogodak klika, klizac i kotacic misa su Minecraftovi (StonecutterScreen: recepti od
 * 52,14 po 16x18, klizac 12x15 na 119,15 u stazi od 54 piksela; StonecutterMenu: ulaz
 * 20,33, rezultat 143,33), uvecani na velicinu naseg slota. Kao prozor peci nema WBP.
 */
UCLASS()
class MINECRAFTCLONE_API UStonecutterScreenWidget : public UInventoryScreenWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

	/**
	 * Klik u Minecraftovim pikselima prozora (StonecutterScreen.mouseClicked): gumb recepta
	 * ga odabere i svira klik, staza klizaca pocinje vuci klizac. Vraca je li klik pogodio gumb ili stazu.
	 */
	bool ClickAt(const FVector2D& WindowPixel);

	/** Vucenje klizaca na visinu misa (mouseDragged) */
	void DragTo(const FVector2D& WindowPixel);

	/** Kotacic misa (mouseScrolled): +1 gore */
	void Scroll(float Delta);

	/** Prvi vidljivi recept (StonecutterScreen.startIndex, uvijek visekratnik od 4) */
	int32 GetStartIndex() const { return StartIndex; }

	/** Polozaj klizaca 0..1 (scrollOffs) */
	float GetScrollOffset() const { return ScrollOffs; }

	/** Broj odabira recepta koji su svirali klik (za testove) */
	int32 GetSelectSoundsPlayed() const { return SelectSoundsPlayed; }

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void RefreshExtraPanels() override;
	virtual UInventorySlotWidget* FindExtraSlotWidget(int32 SlotIndex) const override;

private:
	/** Slozi stablo widgeta; poziva se jednom, iz Initialize */
	void BuildLayout();

	/** Gumbi recepata i klizac prema stanju rezaca i polozaju misa */
	void UpdateRecipes();

	/** Polozaj misa u Minecraftovim pikselima prozora */
	FVector2D ToWindowPixel(const FVector2D& ScreenPosition) const;

	/** Ima li ulaz recepata (StonecutterScreen.displayRecipes, menu.hasInputItem) */
	bool HasRecipes() const;

	/** Broj recepata za ulaz */
	int32 GetRecipeCount() const;

	/** Redovi recepata ispod vidljiva tri (getOffscreenRows) */
	int32 GetOffscreenRows() const;

	/** Polja rezaca: ulaz i rezultat (indeksi 46 i 47) */
	UPROPERTY()
	TArray<TObjectPtr<UInventorySlotWidget>> CutterSlotWidgets;

	/** Dvanaest gumba recepata: pozadina i ikona predmeta */
	UPROPERTY()
	TArray<TObjectPtr<UImage>> ButtonImages;

	UPROPERTY()
	TArray<TObjectPtr<UImage>> RecipeIcons;

	UPROPERTY()
	TObjectPtr<UImage> ScrollerImage;

	UPROPERTY()
	TObjectPtr<UCanvasPanel> Fields;

	UPROPERTY()
	TObjectPtr<UTextBlock> TitleText;

	/** Slicice gumba (recipe, recipe_selected, recipe_highlighted) i klizaca (scroller, scroller_disabled) */
	UPROPERTY()
	TObjectPtr<UTexture2D> RecipeTexture;

	UPROPERTY()
	TObjectPtr<UTexture2D> RecipeSelectedTexture;

	UPROPERTY()
	TObjectPtr<UTexture2D> RecipeHighlightedTexture;

	UPROPERTY()
	TObjectPtr<UTexture2D> ScrollerTexture;

	UPROPERTY()
	TObjectPtr<UTexture2D> ScrollerDisabledTexture;

	float ScrollOffs = 0.f;
	int32 StartIndex = 0;
	bool bScrolling = false;
	int32 SelectSoundsPlayed = 0;
};
