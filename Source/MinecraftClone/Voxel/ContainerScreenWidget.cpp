#include "ContainerScreenWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "InventoryComponent.h"
#include "InventorySlotWidget.h"
#include "PlayerInventoryPanel.h"
#include "MinecraftClone.h"

namespace
{
	const TCHAR* GContainerSlotClassPath = TEXT("/Game/Blueprints/UI/WBP_InventorySlot.WBP_InventorySlot_C");
	const TCHAR* GContainerPanelClassPath = TEXT("/Game/Blueprints/UI/WBP_PlayerInventoryPanel.WBP_PlayerInventoryPanel_C");
	const TCHAR* GContainerTableClassPath = TEXT("/Game/Blueprints/UI/WBP_CraftingTable.WBP_CraftingTable_C");

	/** Koliko nasih jedinica zauzima jedan Minecraftov piksel prozora (kao u prozoru peci) */
	constexpr float ContainerPixelScale = 78.f / 18.f;

	/** Minecraftov slot je 18 piksela; red ima devet polja */
	constexpr float ContainerSlotPixels = 18.f;
	constexpr int32 ContainerColumns = 9;
}

bool UContainerScreenWidget::Initialize()
{
	const bool bFirstTime = Super::Initialize();
	if (bFirstTime && WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}
	return bFirstTime;
}

void UContainerScreenWidget::BuildLayout()
{
	UClass* SlotClass = LoadClass<UInventorySlotWidget>(nullptr, GContainerSlotClassPath);
	UClass* PanelClass = LoadClass<UPlayerInventoryPanel>(nullptr, GContainerPanelClassPath);
	if (!SlotClass || !PanelClass)
	{
		UE_LOG(LogVoxelUI, Error, TEXT("ContainerScreen: nema %s ili %s"), GContainerSlotClassPath, GContainerPanelClassPath);
		return;
	}
	// Slot koji prati mis je isti kao na ekranu radnog stola (postavke su u njegovom WBP-u)
	CursorSlotWidgetClass = SlotClass;
	if (UClass* TableClass = LoadClass<UInventoryScreenWidget>(nullptr, GContainerTableClassPath))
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

	// Tamna ploca na sredini ekrana, kao prozor peci: naslov, polja spremnika, razmak, igracev inventar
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
	Column->AddChildToVerticalBox(TitleText);

	SlotArea = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ContainerArea"));
	SlotArea->SetWidthOverride(ContainerColumns * ContainerSlotPixels * ContainerPixelScale);
	SlotArea->SetHeightOverride(3 * ContainerSlotPixels * ContainerPixelScale);
	if (UVerticalBoxSlot* AreaSlot = Column->AddChildToVerticalBox(SlotArea))
	{
		AreaSlot->SetHorizontalAlignment(HAlign_Center);
	}

	UCanvasPanel* Fields = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("ContainerFields"));
	SlotArea->SetContent(Fields);

	for (int32 Index = 0; Index < UInventoryComponent::MaxContainerSlots; Index++)
	{
		UInventorySlotWidget* SlotWidget = WidgetTree->ConstructWidget<UInventorySlotWidget>(SlotClass,
			*FString::Printf(TEXT("ContainerSlot%d"), Index));
		SlotWidget->SlotIndex = UInventoryComponent::ContainerSlotStartIndex + Index;
		SlotWidget->OnSlotInteracted.AddDynamic(this, &UContainerScreenWidget::HandleSlotInteracted);
		if (UCanvasPanelSlot* CanvasSlot = Fields->AddChildToCanvas(SlotWidget))
		{
			CanvasSlot->SetPosition(FVector2D((float)(Index % ContainerColumns), (float)(Index / ContainerColumns)) * ContainerSlotPixels * ContainerPixelScale);
			CanvasSlot->SetAutoSize(true);
		}
		ContainerSlotWidgets.Add(SlotWidget);
	}

	USpacer* Gap = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass(), TEXT("Gap"));
	Gap->SetSize(FVector2D(1.f, 20.f));
	Column->AddChildToVerticalBox(Gap);

	InventoryPanel = WidgetTree->ConstructWidget<UPlayerInventoryPanel>(PanelClass, TEXT("InventoryPanel"));
	Column->AddChildToVerticalBox(InventoryPanel);
}

void UContainerScreenWidget::SetTitle(const FText& Title)
{
	if (TitleText)
	{
		TitleText->SetText(Title);
	}
}

void UContainerScreenWidget::RefreshExtraPanels()
{
	if (!InventoryComp)
	{
		return;
	}
	const int32 Count = InventoryComp->GetOpenContainerSlotCount();
	const int32 Rows = FMath::DivideAndRoundUp(Count, ContainerColumns);
	if (Rows != ShownRows && SlotArea)
	{
		ShownRows = Rows;
		SlotArea->SetHeightOverride(FMath::Max(Rows, 1) * ContainerSlotPixels * ContainerPixelScale);
	}
	for (int32 Index = 0; Index < ContainerSlotWidgets.Num(); Index++)
	{
		UInventorySlotWidget* SlotWidget = ContainerSlotWidgets[Index];
		if (!SlotWidget)
		{
			continue;
		}
		if (Index >= Count)
		{
			SlotWidget->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}
		SlotWidget->SetVisibility(ESlateVisibility::Visible);
		const FInventorySlot SlotData = InventoryComp->GetSlot(SlotWidget->SlotIndex);
		if (SlotWidget->GetCurrentItemType() != SlotData.ItemType || SlotWidget->GetCurrentQuantity() != SlotData.Quantity)
		{
			SlotWidget->SetSlotData(SlotData.ItemType, SlotData.Quantity);
		}
	}
}

UInventorySlotWidget* UContainerScreenWidget::FindExtraSlotWidget(int32 SlotIndex) const
{
	const int32 Index = SlotIndex - UInventoryComponent::ContainerSlotStartIndex;
	return ContainerSlotWidgets.IsValidIndex(Index) ? ContainerSlotWidgets[Index] : nullptr;
}
