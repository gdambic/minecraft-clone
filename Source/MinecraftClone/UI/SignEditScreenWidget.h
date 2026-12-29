#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SignEditState.h"
#include "SignEditScreenWidget.generated.h"

class AVoxelWorld;
class UTexture2D;

/**
 * Prozor za upis teksta na znak (Minecraftov SignEditScreen i HangingSignEditScreen; Docs/PLAN_AllBlocks.md,
 * dio 4f2). Bez WBP-a: sve crta NativePaint u Minecraftovim GUI pikselima (auto GUI scale: najvece
 * mjerilo uz koje zaslon ima barem 320 x 240 piksela). Raspored je iz bytecodea: naslov na y 40,
 * znak oko y 90 (viseci 125), gumb Done 200 x 20 na (sredina - 100, visina / 4 + 144).
 * Tipke idu u FSignEditState; Esc i Done spremaju tekst kao Minecraftov onDone.
 */
UCLASS()
class MINECRAFTCLONE_API USignEditScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Pripremi prozor za stranu znaka na Pos */
	void Open(AVoxelWorld* InWorld, const FIntVector& InPos, bool bInFront);

	/** Spremi tekst u znak (AbstractSignEditScreen.onDone) */
	void Commit();

	/** Zove se kad prozor treba zatvoriti (Done, Esc, znak nestao) */
	DECLARE_DELEGATE(FOnCloseRequested);
	FOnCloseRequested OnCloseRequested;

	const FSignEditState& GetEditState() const { return State; }

protected:
	virtual bool Initialize() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyChar(const FGeometry& InGeometry, const FCharacterEvent& InCharEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	/** Window.calculateScale za auto: najvece mjerilo uz barem 320 x 240 GUI piksela */
	static int32 ComputeGuiScale(const FVector2D& PixelSize);

	/** Pravokutnik gumba Done u GUI pikselima */
	FBox2D GetDoneButtonRect(const FVector2D& GuiSize) const;

	TWeakObjectPtr<AVoxelWorld> World;
	FIntVector Pos = FIntVector::ZeroValue;
	bool bFront = true;
	bool bCommitted = false;

	FSignEditState State;

	/** Minecraftov tick ekrana (faza klijenta sata igre): kursor trepce svakih 6 tickova */
	int32 Frame = 0;

	/** Mis iznad gumba (button_highlighted) */
	bool bDoneHovered = false;

	// Crtanje: naslov, boja teksta, slika znaka
	FString Title;
	FColor TextColor = FColor::Black;
	int32 LineHeight = 10;
	float TextScale = 1.f;
	float SignY = 90.f;
	bool bHanging = false;
	bool bStanding = false;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> FontAtlas;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> SignTexture;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> ButtonTexture;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> ButtonHighlightedTexture;
};
