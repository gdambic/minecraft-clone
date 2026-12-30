#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InventorySlotWidget.h"   // EInventoryClickType
#include "InventoryScreenWidget.generated.h"

class UCanvasPanel;
class UCraftingPanel;
class UPlayerInventoryPanel;
class UInventorySlotWidget;
class FContainerMenu;

/**
 * Bazna klasa svih inventory UI ekrana (Minecraftov AbstractContainerScreen). Ekran se u WBP-u SASTAVLJA od
 * ponovno iskoristivih panela (UCraftingPanel, UPlayerInventoryPanel...), a ova klasa daje zajednicko:
 * cursor slot koji prati mis, prijevod klikova u radnje menua i osvjezavanje svih panela. Polja i pravila
 * klika su u menuu otvorenog prozora (FContainerMenu); ekran ga samo prikazuje.
 *
 * Ekrani: WBP_FullInventory (CraftingPanel GridSize=2 + InventoryPanel),
 * WBP_CraftingTable (CraftingPanel GridSize=3 + InventoryPanel). Buduci
 * ekrani (furnace, chest) dodaju svoje panele; paneli koji ne postoje u
 * WBP-u se preskacu (BindWidgetOptional).
 *
 * BindWidget elementi:
 * - CanvasPanel (UCanvasPanel, obavezan) - korijen za cursor slot
 * - CraftingPanel (UCraftingPanel, opcionalan)
 * - InventoryPanel (UPlayerInventoryPanel, opcionalan)
 */
UCLASS()
class MINECRAFTCLONE_API UInventoryScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCanvasPanel> CanvasPanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCraftingPanel> CraftingPanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPlayerInventoryPanel> InventoryPanel;

	/** Klasa widgeta za cursor slot (WBP_InventorySlot) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Screen|Config")
	TSubclassOf<UInventorySlotWidget> CursorSlotWidgetClass;

	/** Veličina cursor slota */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Screen|Config")
	FVector2D CursorSlotSize = FVector2D(64.0f, 64.0f);

	/** Offset za centriranje cursor slota na miš */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Screen|Config")
	FVector2D CursorOffset = FVector2D(32.0f, 32.0f);

	/** Kreira slotove u svim panelima + cursor slot. Idempotentno. */
	UFUNCTION(BlueprintCallable, Category = "Screen")
	void InitializeScreen();

	/** Osvjezi sve panele i cursor slot iz menua */
	UFUNCTION(BlueprintCallable, Category = "Screen")
	void RefreshAll();

	/** Naslov prozora (ime bloka); ekran s WBP-om ima svoj */
	virtual void SetTitle(const FText& Title) {}

	/** Menu koji ekran prikazuje (nullptr dok je ekran zatvoren) */
	void SetMenu(const TSharedPtr<FContainerMenu>& InMenu);
	FContainerMenu* GetMenu() const { return Menu.Get(); }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** Klik slota u radnju menua (klik, povlacenje, dvoklik, Shift+klik), pa refresh - zajednicko svim ekranima */
	UFUNCTION()
	void HandleSlotInteracted(int32 SlotIndex, EInventoryClickType ClickType);

	/** Ažurira prikaz cursor slota (vidljivost + sadrzaj held itema) */
	void UpdateCursorSlot();

	/** Ekran s vlastitim poljima (pec) ovdje osvjezava njihov prikaz; poziva ga RefreshAll */
	virtual void RefreshExtraPanels() {}

	/** Ekran s vlastitim poljima (pec) ovdje vraca widget polja s danim indexom */
	virtual UInventorySlotWidget* FindExtraSlotWidget(int32 SlotIndex) const;

	/** Menu otvorenog prozora */
	TSharedPtr<FContainerMenu> Menu;

	UPROPERTY()
	TObjectPtr<UInventorySlotWidget> CursorSlot;

private:
	bool bInitialized = false;

	void CreateCursorSlot();

	/** Prikaz rasporeda povlacenja u slotovima i cursor slotu dok tipka jos nije otpustena */
	void ApplyDragPreview();

	UInventorySlotWidget* FindSlotWidget(int32 SlotIndex) const;

	// ==================== Dvostruki klik (Minecraft prag 250 ms, mjeri se ovdje) ====================

	/** Najveci razmak dva lijeva klika na isti slot koji se broji kao dvostruki klik */
	static constexpr double DoubleClickSeconds = 0.25;

	double LastLeftClickTime = 0.0;
	int32 LastLeftClickSlot = -1;

	/** Tip itema zadnjeg shift+klika - shift+dvostruki klik premjesta sve takve */
	EItemType LastQuickMovedType = EItemType::None;

	/** Lijevi pritisak: je li ovo drugi klik dvostrukog klika (i zapamti ovaj) */
	bool RegisterLeftClick(int32 SlotIndex);

	/** Shift+dvostruki klik (AbstractContainerScreen.mouseReleased): quick-move svaki slot s LastQuickMovedType u istom dijelu */
	void QuickMoveAllOfType(int32 ClickedSlot);
};
