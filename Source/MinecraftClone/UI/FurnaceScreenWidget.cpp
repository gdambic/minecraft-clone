#include "FurnaceScreenWidget.h"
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
#include "BlockEntity.h"
#include "InventoryComponent.h"
#include "InventorySlotWidget.h"
#include "PlayerInventoryPanel.h"
#include "MinecraftClone.h"

namespace
{
	const TCHAR* GSlotWidgetClassPath = TEXT("/Game/Blueprints/UI/WBP_InventorySlot.WBP_InventorySlot_C");
	const TCHAR* GInventoryPanelClassPath = TEXT("/Game/Blueprints/UI/WBP_PlayerInventoryPanel.WBP_PlayerInventoryPanel_C");

	const TCHAR* GCraftingTableScreenClassPath = TEXT("/Game/Blueprints/UI/WBP_CraftingTable.WBP_CraftingTable_C");

	/**
	 * Mjerilo: koliko nasih jedinica zauzima jedan Minecraftov piksel prozora.
	 * WBP_InventorySlot je sirok 78 (ikona 64 + rubovi), a Minecraftov slot 18 piksela.
	 */
	constexpr float PixelScale = 78.f / 18.f;

	/** Podrucje s poljima peci u Minecraftovim pikselima prozora: od (55,16), sirine 79 i visine 55 */
	constexpr float AreaLeft = 55.f;
	constexpr float AreaTop = 16.f;
	constexpr float AreaWidth = 79.f;
	constexpr float AreaHeight = 55.f;

	/** Gornji lijevi kut okvira slota (predmet je piksel unutra): ulaz, gorivo, rezultat */
	const FVector2D GSlotPositions[FFurnaceBlockEntity::NumSlots] = {
		FVector2D(55.f, 16.f), FVector2D(55.f, 52.f), FVector2D(115.f, 34.f)
	};

	/** Plamicak 14x14 na (56,36), strelica 24x16 na (79,34) */
	const FVector2D GFlamePosition(56.f, 36.f);
	constexpr int32 FlamePixels = 14;
	const FVector2D GArrowPosition(79.f, 34.f);
	constexpr int32 ArrowPixelsWide = 24;
	constexpr int32 ArrowPixelsHigh = 16;

	FVector2D ToScreen(const FVector2D& MinecraftPixels)
	{
		return FVector2D((MinecraftPixels.X - AreaLeft) * PixelScale, (MinecraftPixels.Y - AreaTop) * PixelScale);
	}

	UTexture2D* LoadFurnaceTexture(const TCHAR* Name)
	{
		const FString Path = FString::Printf(TEXT("/Game/UI/Furnace/%s.%s"), Name, Name);
		UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *Path);
		if (!Texture)
		{
			UE_LOG(LogVoxelUI, Error, TEXT("FurnaceScreen: nema teksture %s - pokreni Tools > MinecraftClone > Import Furnace"), *Path);
		}
		return Texture;
	}
}

bool UFurnaceScreenWidget::Initialize()
{
	const bool bFirstTime = Super::Initialize();
	if (bFirstTime && WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}
	return bFirstTime;
}

void UFurnaceScreenWidget::SetTitle(const FText& Title)
{
	if (TitleText)
	{
		TitleText->SetText(Title);
	}
}

void UFurnaceScreenWidget::BuildLayout()
{
	UClass* SlotClass = LoadClass<UInventorySlotWidget>(nullptr, GSlotWidgetClassPath);
	UClass* PanelClass = LoadClass<UPlayerInventoryPanel>(nullptr, GInventoryPanelClassPath);
	if (!SlotClass || !PanelClass)
	{
		UE_LOG(LogVoxelUI, Error, TEXT("FurnaceScreen: nema %s ili %s"), GSlotWidgetClassPath, GInventoryPanelClassPath);
		return;
	}
	// Slot koji prati mis je isti kao na ekranu radnog stola (postavke su u njegovom WBP-u)
	CursorSlotWidgetClass = SlotClass;
	if (UClass* TableClass = LoadClass<UInventoryScreenWidget>(nullptr, GCraftingTableScreenClassPath))
	{
		const UInventoryScreenWidget* Table = GetDefault<UInventoryScreenWidget>(TableClass);
		CursorSlotSize = Table->CursorSlotSize;
		CursorOffset = Table->CursorOffset;
		if (Table->CursorSlotWidgetClass)
		{
			CursorSlotWidgetClass = Table->CursorSlotWidgetClass;
		}
	}

	// Korijen preko cijelog ekrana; po njemu se krece i slot koji prati mis
	CanvasPanel = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CanvasPanel"));
	WidgetTree->RootWidget = CanvasPanel;

	// Tamna ploca na sredini ekrana, ista kao na ekranu radnog stola
	// (WBP_CraftingTable): naslov, polja peci, razmak, igracev inventar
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

	TitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TitleText"));
	TitleText->SetText(FText::FromString(TEXT("Furnace")));
	Column->AddChildToVerticalBox(TitleText);

	USizeBox* Area = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("FurnaceArea"));
	Area->SetWidthOverride(AreaWidth * PixelScale);
	Area->SetHeightOverride(AreaHeight * PixelScale);
	if (UVerticalBoxSlot* AreaSlot = Column->AddChildToVerticalBox(Area))
	{
		AreaSlot->SetHorizontalAlignment(HAlign_Center);
	}

	UCanvasPanel* Fields = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("FurnaceFields"));
	Area->SetContent(Fields);

	const auto AddImage = [this, Fields](const TCHAR* Name, UTexture2D* Texture, const FVector2D& Position, const FVector2D& PixelSize)
	{
		UImage* Image = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), Name);
		if (Texture)
		{
			Image->SetBrushFromTexture(Texture);
		}
		else
		{
			Image->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (UCanvasPanelSlot* ImageSlot = Fields->AddChildToCanvas(Image))
		{
			ImageSlot->SetPosition(ToScreen(Position));
			ImageSlot->SetSize(PixelSize * PixelScale);
		}
		return Image;
	};

	// Prazni obrisi plamicka i strelice, pa preko njih dio koji se puni
	FlameTexture = LoadFurnaceTexture(TEXT("T_FurnaceFlame"));
	ArrowTexture = LoadFurnaceTexture(TEXT("T_FurnaceArrow"));
	AddImage(TEXT("FlameEmpty"), LoadFurnaceTexture(TEXT("T_FurnaceFlameEmpty")), GFlamePosition, FVector2D(FlamePixels, FlamePixels));
	AddImage(TEXT("ArrowEmpty"), LoadFurnaceTexture(TEXT("T_FurnaceArrowEmpty")), GArrowPosition, FVector2D(ArrowPixelsWide, ArrowPixelsHigh));
	FlameImage = AddImage(TEXT("Flame"), FlameTexture, GFlamePosition, FVector2D(FlamePixels, FlamePixels));
	ArrowImage = AddImage(TEXT("Arrow"), ArrowTexture, GArrowPosition, FVector2D(ArrowPixelsWide, ArrowPixelsHigh));
	FlameImage->SetVisibility(ESlateVisibility::Collapsed);
	ArrowImage->SetVisibility(ESlateVisibility::Collapsed);

	static const TCHAR* SlotNames[FFurnaceBlockEntity::NumSlots] = { TEXT("InputSlot"), TEXT("FuelSlot"), TEXT("ResultSlot") };
	for (int32 Index = 0; Index < FFurnaceBlockEntity::NumSlots; Index++)
	{
		UInventorySlotWidget* SlotWidget = WidgetTree->ConstructWidget<UInventorySlotWidget>(SlotClass, SlotNames[Index]);
		SlotWidget->SlotIndex = UInventoryComponent::FurnaceSlotStartIndex + Index;
		SlotWidget->OnSlotInteracted.AddDynamic(this, &UFurnaceScreenWidget::HandleSlotInteracted);
		if (UCanvasPanelSlot* CanvasSlot = Fields->AddChildToCanvas(SlotWidget))
		{
			// Slot zadrzava velicinu iz svog WBP-a, kao u mrezama ostalih ekrana
			CanvasSlot->SetPosition(ToScreen(GSlotPositions[Index]));
			CanvasSlot->SetAutoSize(true);
		}
		FurnaceSlotWidgets.Add(SlotWidget);
	}

	USpacer* Gap = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass(), TEXT("Gap"));
	Gap->SetSize(FVector2D(1.f, 20.f));
	Column->AddChildToVerticalBox(Gap);

	InventoryPanel = WidgetTree->ConstructWidget<UPlayerInventoryPanel>(PanelClass, TEXT("InventoryPanel"));
	Column->AddChildToVerticalBox(InventoryPanel);
}

void UFurnaceScreenWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// Pec radi i dok igrac nista ne klika: polja i napredak se osvjezavaju svaki frame
	if (IsVisible())
	{
		RefreshExtraPanels();
	}
}

void UFurnaceScreenWidget::RefreshExtraPanels()
{
	if (!InventoryComp)
	{
		return;
	}
	for (UInventorySlotWidget* SlotWidget : FurnaceSlotWidgets)
	{
		if (SlotWidget)
		{
			const FInventorySlot SlotData = InventoryComp->GetSlot(SlotWidget->SlotIndex);
			if (SlotWidget->GetCurrentItemType() != SlotData.ItemType || SlotWidget->GetCurrentQuantity() != SlotData.Quantity)
			{
				SlotWidget->SetSlotData(SlotData.ItemType, SlotData.Quantity);
			}
		}
	}
	UpdateProgress();
}

UInventorySlotWidget* UFurnaceScreenWidget::FindExtraSlotWidget(int32 SlotIndex) const
{
	const int32 Index = SlotIndex - UInventoryComponent::FurnaceSlotStartIndex;
	return FurnaceSlotWidgets.IsValidIndex(Index) ? FurnaceSlotWidgets[Index] : nullptr;
}

void UFurnaceScreenWidget::UpdateProgress()
{
	const FFurnaceBlockEntity* Furnace = InventoryComp ? InventoryComp->GetOpenFurnace() : nullptr;

	// AbstractFurnaceScreen.renderBg: plamicak je visok ceil(udio * 13) + 1 piksela
	// i crta se odozdo; strelica je siroka ceil(udio * 24) piksela, slijeva
	const int32 FlameNow = Furnace && Furnace->IsLit() ? FMath::CeilToInt(Furnace->GetLitProgress() * 13.f) + 1 : 0;
	const int32 ArrowNow = Furnace ? FMath::CeilToInt(Furnace->GetBurnProgress() * ArrowPixelsWide) : 0;

	if (FlameImage && FlameTexture && FlameNow != ShownFlamePixels)
	{
		ShownFlamePixels = FlameNow;
		FlameImage->SetVisibility(FlameNow > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (FlameNow > 0)
		{
			const float Hidden = (float)(FlamePixels - FlameNow);
			FSlateBrush Brush = FlameImage->GetBrush();
			Brush.SetUVRegion(FBox2f(FVector2f(0.f, Hidden / FlamePixels), FVector2f(1.f, 1.f)));
			FlameImage->SetBrush(Brush);
			if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(FlameImage->Slot))
			{
				CanvasSlot->SetPosition(ToScreen(GFlamePosition + FVector2D(0.f, Hidden)));
				CanvasSlot->SetSize(FVector2D(FlamePixels, FlameNow) * PixelScale);
			}
		}
	}

	if (ArrowImage && ArrowTexture && ArrowNow != ShownArrowPixels)
	{
		ShownArrowPixels = ArrowNow;
		ArrowImage->SetVisibility(ArrowNow > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (ArrowNow > 0)
		{
			FSlateBrush Brush = ArrowImage->GetBrush();
			Brush.SetUVRegion(FBox2f(FVector2f(0.f, 0.f), FVector2f((float)ArrowNow / ArrowPixelsWide, 1.f)));
			ArrowImage->SetBrush(Brush);
			if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(ArrowImage->Slot))
			{
				CanvasSlot->SetSize(FVector2D(ArrowNow, ArrowPixelsHigh) * PixelScale);
			}
		}
	}
}
