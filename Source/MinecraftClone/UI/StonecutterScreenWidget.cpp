#include "StonecutterScreenWidget.h"
#include "MinecraftCloneSettings.h"
#include "ItemRenderCache.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Kismet/GameplayStatics.h"
#include "BlockRegistry.h"
#include "CraftingRecipe.h"
#include "StonecutterMenu.h"
#include "InventorySlotWidget.h"
#include "PlayerInventoryPanel.h"
#include "MinecraftClone.h"

namespace
{
	/** Koliko nasih jedinica zauzima jedan Minecraftov piksel prozora (kao u prozoru peci) */
	constexpr float CutterPixelScale = 78.f / 18.f;

	/** Podrucje rezaca u Minecraftovim pikselima prozora: od okvira ulaza (19,14) do desnog ruba okvira rezultata */
	constexpr float CutterAreaLeft = 19.f;
	constexpr float CutterAreaTop = 14.f;
	constexpr float CutterAreaWidth = 141.f;
	constexpr float CutterAreaHeight = 58.f;

	/** Gornji lijevi kut okvira slota (predmet je piksel unutra): ulaz 20,33 i rezultat 143,33 */
	const FVector2D GCutterSlotPositions[2] = { FVector2D(19.f, 32.f), FVector2D(142.f, 32.f) };

	/** StonecutterScreen: recepti od 52,14 u 4 stupca i 3 reda po 16x18; klizac 12x15 na 119, staza 54 */
	constexpr int32 RecipesX = 52;
	constexpr int32 RecipesY = 14;
	constexpr int32 RecipeColumns = 4;
	constexpr int32 RecipeRows = 3;
	constexpr int32 RecipeWidth = 16;
	constexpr int32 RecipeHeight = 18;
	constexpr int32 ScrollerX = 119;
	constexpr int32 ScrollerY = 15;
	constexpr int32 ScrollerWidth = 12;
	constexpr int32 ScrollerHeight = 15;
	constexpr int32 ScrollerFullHeight = 54;

	FVector2D CutterToScreen(const FVector2D& MinecraftPixels)
	{
		return FVector2D((MinecraftPixels.X - CutterAreaLeft) * CutterPixelScale, (MinecraftPixels.Y - CutterAreaTop) * CutterPixelScale);
	}

	UTexture2D* LoadStonecutterTexture(const TCHAR* Name)
	{
		const FString Path = FString::Printf(TEXT("/Game/UI/Stonecutter/%s.%s"), Name, Name);
		UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *Path);
		if (!Texture)
		{
			UE_LOG(LogVoxelUI, Error, TEXT("StonecutterScreen: nema teksture %s - pokreni Tools > MinecraftClone > Import Furnace"), *Path);
		}
		return Texture;
	}
}

bool UStonecutterScreenWidget::Initialize()
{
	const bool bFirstTime = Super::Initialize();
	if (bFirstTime && WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}
	return bFirstTime;
}

void UStonecutterScreenWidget::BuildLayout()
{
	const UMinecraftCloneSettings* Settings = GetDefault<UMinecraftCloneSettings>();
	UClass* SlotClass = UMinecraftCloneSettings::Load(Settings->InventorySlotWidgetClass);
	UClass* PanelClass = UMinecraftCloneSettings::Load(Settings->PlayerInventoryPanelClass);
	if (!SlotClass || !PanelClass)
	{
		UE_LOG(LogVoxelUI, Error, TEXT("StonecutterScreen: nema %s ili %s"), *Settings->InventorySlotWidgetClass.ToString(), *Settings->PlayerInventoryPanelClass.ToString());
		return;
	}
	// Slot koji prati mis je isti kao na ekranu radnog stola (postavke su u njegovom WBP-u)
	CursorSlotWidgetClass = SlotClass;
	if (UClass* TableClass = UMinecraftCloneSettings::Load(Settings->CraftingTableScreenClass))
	{
		const UInventoryScreenWidget* Table = GetDefault<UInventoryScreenWidget>(TableClass);
		CursorSlotSize = Table->CursorSlotSize;
		CursorOffset = Table->CursorOffset;
		if (Table->CursorSlotWidgetClass)
		{
			CursorSlotWidgetClass = Table->CursorSlotWidgetClass;
		}
	}

	CanvasPanel = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CanvasPanel"));
	WidgetTree->RootWidget = CanvasPanel;

	// Tamna ploca na sredini ekrana, kao prozor peci: naslov, rezac, razmak, igracev inventar
	UBorder* Frame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Background"));
	Frame->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.7f));
	Frame->SetPadding(FMargin(40.f));
	if (UCanvasPanelSlot* FrameSlot = CanvasPanel->AddChildToCanvas(Frame))
	{
		FrameSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		FrameSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		FrameSlot->SetPosition(FVector2D::ZeroVector);
		FrameSlot->SetAutoSize(true);
	}

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MainContainer"));
	Frame->SetContent(Column);

	// container.stonecutter (en_us)
	TitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TitleText"));
	TitleText->SetText(FText::FromString(TEXT("Stonecutter")));
	Column->AddChildToVerticalBox(TitleText);

	USizeBox* Area = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("StonecutterArea"));
	Area->SetWidthOverride(CutterAreaWidth * CutterPixelScale);
	Area->SetHeightOverride(CutterAreaHeight * CutterPixelScale);
	if (UVerticalBoxSlot* AreaSlot = Column->AddChildToVerticalBox(Area))
	{
		AreaSlot->SetHorizontalAlignment(HAlign_Center);
	}

	Fields = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("StonecutterFields"));
	Area->SetContent(Fields);

	RecipeTexture = LoadStonecutterTexture(TEXT("T_StonecutterRecipe"));
	RecipeSelectedTexture = LoadStonecutterTexture(TEXT("T_StonecutterRecipeSelected"));
	RecipeHighlightedTexture = LoadStonecutterTexture(TEXT("T_StonecutterRecipeHighlighted"));
	ScrollerTexture = LoadStonecutterTexture(TEXT("T_StonecutterScroller"));
	ScrollerDisabledTexture = LoadStonecutterTexture(TEXT("T_StonecutterScrollerDisabled"));

	const auto AddImage = [this](const FString& Name, const FVector2D& Position, const FVector2D& PixelSize)
	{
		UImage* Image = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), *Name);
		Image->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* ImageSlot = Fields->AddChildToCanvas(Image))
		{
			ImageSlot->SetPosition(CutterToScreen(Position));
			ImageSlot->SetSize(PixelSize * CutterPixelScale);
		}
		return Image;
	};

	// renderButtons: gumb na (x, y - 1) velicine 16x18, gdje je y = 14 + red * 18 + 2; predmet na (x, y)
	for (int32 Index = 0; Index < RecipeColumns * RecipeRows; Index++)
	{
		const float X = RecipesX + (Index % RecipeColumns) * RecipeWidth;
		const float Y = RecipesY + (Index / RecipeColumns) * RecipeHeight + 2;
		ButtonImages.Add(AddImage(FString::Printf(TEXT("RecipeButton%d"), Index), FVector2D(X, Y - 1.f), FVector2D(RecipeWidth, RecipeHeight)));
		RecipeIcons.Add(AddImage(FString::Printf(TEXT("RecipeIcon%d"), Index), FVector2D(X, Y), FVector2D(16.f, 16.f)));
	}
	ScrollerImage = AddImage(TEXT("Scroller"), FVector2D(ScrollerX, ScrollerY), FVector2D(ScrollerWidth, ScrollerHeight));

	static const TCHAR* SlotNames[2] = { TEXT("InputSlot"), TEXT("ResultSlot") };
	for (int32 Index = 0; Index < 2; Index++)
	{
		UInventorySlotWidget* SlotWidget = WidgetTree->ConstructWidget<UInventorySlotWidget>(SlotClass, SlotNames[Index]);
		SlotWidget->SlotIndex = FStonecutterMenu::StonecutterInputIndex + Index;
		SlotWidget->OnSlotInteracted.AddDynamic(this, &UStonecutterScreenWidget::HandleSlotInteracted);
		if (UCanvasPanelSlot* CanvasSlot = Fields->AddChildToCanvas(SlotWidget))
		{
			CanvasSlot->SetPosition(CutterToScreen(GCutterSlotPositions[Index]));
			CanvasSlot->SetAutoSize(true);
		}
		CutterSlotWidgets.Add(SlotWidget);
	}

	USpacer* Gap = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass(), TEXT("Gap"));
	Gap->SetSize(FVector2D(1.f, 20.f));
	Column->AddChildToVerticalBox(Gap);

	InventoryPanel = WidgetTree->ConstructWidget<UPlayerInventoryPanel>(PanelClass, TEXT("InventoryPanel"));
	Column->AddChildToVerticalBox(InventoryPanel);
}

bool UStonecutterScreenWidget::HasRecipes() const
{
	return GetRecipeCount() > 0;
}

int32 UStonecutterScreenWidget::GetRecipeCount() const
{
	TArray<const FStonecutterRecipe*> Recipes;
	if (const FStonecutterMenu* Cutter = CastMenu<FStonecutterMenu>(Menu.Get()))
	{
		Cutter->GetRecipes(Recipes);
	}
	return Recipes.Num();
}

int32 UStonecutterScreenWidget::GetOffscreenRows() const
{
	return (GetRecipeCount() + RecipeColumns - 1) / RecipeColumns - RecipeRows;
}

FVector2D UStonecutterScreenWidget::ToWindowPixel(const FVector2D& ScreenPosition) const
{
	if (!Fields)
	{
		return FVector2D(-1.f, -1.f);
	}
	const FVector2D Local = Fields->GetCachedGeometry().AbsoluteToLocal(ScreenPosition);
	return Local / CutterPixelScale + FVector2D(CutterAreaLeft, CutterAreaTop);
}

bool UStonecutterScreenWidget::ClickAt(const FVector2D& WindowPixel)
{
	bScrolling = false;
	FStonecutterMenu* Cutter = CastMenu<FStonecutterMenu>(Menu.Get());
	if (!Cutter || !HasRecipes())
	{
		return false;
	}

	// Gumb recepta: pogodak se racuna od y = 14 + red * 18 (bez pomaka od 2 piksela iz crtanja)
	const int32 Count = GetRecipeCount();
	for (int32 Index = StartIndex; Index < StartIndex + RecipeColumns * RecipeRows && Index < Count; Index++)
	{
		const int32 Visible = Index - StartIndex;
		const double DX = WindowPixel.X - (RecipesX + (Visible % RecipeColumns) * RecipeWidth);
		const double DY = WindowPixel.Y - (RecipesY + (Visible / RecipeColumns) * RecipeHeight);
		if (DX >= 0. && DY >= 0. && DX < RecipeWidth && DY < RecipeHeight)
		{
			if (Cutter->ClickMenuButton(Index))
			{
				// SimpleSoundInstance.forUI: bez polozaja u svijetu
				SelectSoundsPlayed++;
				float Volume = 1.f;
				float Pitch = 1.f;
				UBlockRegistry* Registry = UBlockRegistry::Get(this);
				if (USoundBase* Sound = Registry ? Registry->GetEventSound(TEXT("ui.stonecutter.select_recipe"), Volume, Pitch) : nullptr)
				{
					UGameplayStatics::PlaySound2D(this, Sound, Volume, Pitch);
				}
				RefreshAll();
			}
			return true;
		}
	}

	// Staza klizaca: x od 119 sirine 12, y od 9 visine 54
	if (WindowPixel.X >= ScrollerX && WindowPixel.X < ScrollerX + ScrollerWidth
		&& WindowPixel.Y >= 9. && WindowPixel.Y < 9. + ScrollerFullHeight)
	{
		bScrolling = true;
		return true;
	}
	return false;
}

void UStonecutterScreenWidget::DragTo(const FVector2D& WindowPixel)
{
	if (!bScrolling || GetRecipeCount() <= RecipeColumns * RecipeRows)
	{
		return;
	}
	const float Top = RecipesY;
	const float Bottom = Top + ScrollerFullHeight;
	ScrollOffs = FMath::Clamp(((float)WindowPixel.Y - Top - 7.5f) / ((Bottom - Top) - 15.f), 0.f, 1.f);
	StartIndex = (int32)((double)(ScrollOffs * GetOffscreenRows()) + 0.5) * RecipeColumns;
}

void UStonecutterScreenWidget::Scroll(float Delta)
{
	if (!HasRecipes() || GetRecipeCount() <= RecipeColumns * RecipeRows)
	{
		return;
	}
	const int32 Offscreen = GetOffscreenRows();
	ScrollOffs = FMath::Clamp(ScrollOffs - Delta / Offscreen, 0.f, 1.f);
	StartIndex = (int32)((double)(ScrollOffs * Offscreen) + 0.5) * RecipeColumns;
}

FReply UStonecutterScreenWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && ClickAt(ToWindowPixel(InMouseEvent.GetScreenSpacePosition())))
	{
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

FReply UStonecutterScreenWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	bScrolling = false;
	return Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);
}

FReply UStonecutterScreenWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bScrolling)
	{
		DragTo(ToWindowPixel(InMouseEvent.GetScreenSpacePosition()));
		return FReply::Handled();
	}
	return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
}

FReply UStonecutterScreenWidget::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Scroll(InMouseEvent.GetWheelDelta());
	return FReply::Handled();
}

void UStonecutterScreenWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (IsVisible())
	{
		UpdateRecipes();
	}
}

void UStonecutterScreenWidget::RefreshExtraPanels()
{
	if (!Menu)
	{
		return;
	}
	for (UInventorySlotWidget* SlotWidget : CutterSlotWidgets)
	{
		if (SlotWidget)
		{
			const FInventorySlot SlotData = Menu->GetSlot(SlotWidget->SlotIndex);
			if (SlotWidget->GetCurrentItemType() != SlotData.ItemType || SlotWidget->GetCurrentQuantity() != SlotData.Quantity)
			{
				SlotWidget->SetSlotData(SlotData.ItemType, SlotData.Quantity);
			}
		}
	}
	UpdateRecipes();
}

UInventorySlotWidget* UStonecutterScreenWidget::FindExtraSlotWidget(int32 SlotIndex) const
{
	const int32 Index = SlotIndex - FStonecutterMenu::StonecutterInputIndex;
	return CutterSlotWidgets.IsValidIndex(Index) ? CutterSlotWidgets[Index] : nullptr;
}

void UStonecutterScreenWidget::UpdateRecipes()
{
	TArray<const FStonecutterRecipe*> Recipes;
	if (const FStonecutterMenu* Cutter = CastMenu<FStonecutterMenu>(Menu.Get()))
	{
		Cutter->GetRecipes(Recipes);
	}

	// containerChanged: bez recepata se klizac vraca na vrh
	if (Recipes.Num() == 0)
	{
		ScrollOffs = 0.f;
		StartIndex = 0;
	}

	const bool bHasMouse = FSlateApplication::IsInitialized();
	const FVector2D Mouse = bHasMouse ? ToWindowPixel(FSlateApplication::Get().GetCursorPos()) : FVector2D(-1.f, -1.f);
	const FStonecutterMenu* Cutter = CastMenu<FStonecutterMenu>(Menu.Get());
	const int32 Selected = Cutter ? Cutter->GetSelectedRecipe() : -1;
	UItemRenderCache* RenderCache = UItemRenderCache::Get(this);

	for (int32 Visible = 0; Visible < ButtonImages.Num(); Visible++)
	{
		UImage* Button = ButtonImages[Visible];
		UImage* Icon = RecipeIcons[Visible];
		const int32 Index = StartIndex + Visible;
		if (!Button || !Icon)
		{
			continue;
		}
		if (!Recipes.IsValidIndex(Index))
		{
			Button->SetVisibility(ESlateVisibility::Collapsed);
			Icon->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}

		// Odabrani recept, pa onaj pod misem (od y = 14 + red * 18 + 2), pa obican
		const float X = RecipesX + (Visible % RecipeColumns) * RecipeWidth;
		const float Y = RecipesY + (Visible / RecipeColumns) * RecipeHeight + 2;
		const bool bHover = Mouse.X >= X && Mouse.Y >= Y && Mouse.X < X + RecipeWidth && Mouse.Y < Y + RecipeHeight;
		UTexture2D* Texture = Index == Selected ? RecipeSelectedTexture : bHover ? RecipeHighlightedTexture : RecipeTexture;
		if (Texture && Button->GetBrush().GetResourceObject() != Texture)
		{
			Button->SetBrushFromTexture(Texture);
		}
		Button->SetVisibility(ESlateVisibility::HitTestInvisible);

		UTexture2D* IconTexture = RenderCache ? RenderCache->GetItemIconTexture(Recipes[Index]->Result.ItemType) : nullptr;
		if (IconTexture && Icon->GetBrush().GetResourceObject() != IconTexture)
		{
			Icon->SetBrushFromTexture(IconTexture);
		}
		Icon->SetVisibility(IconTexture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (ScrollerImage)
	{
		const bool bActive = Recipes.Num() > RecipeColumns * RecipeRows;
		UTexture2D* Texture = bActive ? ScrollerTexture : ScrollerDisabledTexture;
		if (Texture && ScrollerImage->GetBrush().GetResourceObject() != Texture)
		{
			ScrollerImage->SetBrushFromTexture(Texture);
		}
		ScrollerImage->SetVisibility(Texture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(ScrollerImage->Slot))
		{
			CanvasSlot->SetPosition(CutterToScreen(FVector2D(ScrollerX, ScrollerY + (int32)(41.f * ScrollOffs))));
		}
	}
}
