#include "InventoryScreenWidget.h"
#include "InventorySlotWidget.h"
#include "ContainerMenu.h"
#include "InventoryComponent.h"
#include "CraftingPanel.h"
#include "PlayerInventoryPanel.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Framework/Application/SlateApplication.h"
#include "MinecraftClone.h"

void UInventoryScreenWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Ekrani su skriveni dok ih kontroler ne otvori (OpenMenu)
	SetVisibility(ESlateVisibility::Collapsed);
}

void UInventoryScreenWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// Otpustanje se ne veze na slot (mis moze biti izvan svih slotova) - provjerava se stanje tipke
	if (Menu && Menu->IsDragging())
	{
		const FKey DragKey = Menu->IsDragRight() ? EKeys::RightMouseButton : EKeys::LeftMouseButton;
		if (!FSlateApplication::Get().GetPressedMouseButtons().Contains(DragKey))
		{
			Menu->FinishDrag();
			RefreshAll();
		}
	}

	// Cursor slot prati mis (DPI-skalirano)
	if (CursorSlot && CursorSlot->IsVisible())
	{
		APlayerController* PC = GetOwningPlayer();
		float MouseX, MouseY;
		if (PC && PC->GetMousePosition(MouseX, MouseY))
		{
			const float Scale = UWidgetLayoutLibrary::GetViewportScale(this);
			const FVector2D NewPosition(MouseX / Scale - CursorOffset.X, MouseY / Scale - CursorOffset.Y);

			if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(CursorSlot->Slot))
			{
				CanvasSlot->SetPosition(NewPosition);
			}
		}
	}
}

void UInventoryScreenWidget::InitializeScreen()
{
	if (bInitialized)
	{
		return;
	}
	bInitialized = true;

	// Dijagnostika: paneli su BindWidgetOptional pa krivo ime instance u WBP-u
	// tiho zavrsi kao nullptr - ovaj log to cini vidljivim
	UE_LOG(LogVoxelUI, Log, TEXT("InventoryScreen '%s': CraftingPanel=%s, InventoryPanel=%s"),
		*GetName(),
		CraftingPanel ? TEXT("OK") : TEXT("nema (ekran bez mreze za izradu, ili ime instance nije 'CraftingPanel')"),
		InventoryPanel ? TEXT("OK") : TEXT("NIJE PRONADEN (ime instance mora biti 'InventoryPanel')"));

	if (CraftingPanel)
	{
		CraftingPanel->CreateSlots();
		CraftingPanel->OnSlotInteracted.AddUniqueDynamic(this, &UInventoryScreenWidget::HandleSlotInteracted);
	}

	if (InventoryPanel)
	{
		InventoryPanel->CreateSlots();
		InventoryPanel->OnSlotInteracted.AddUniqueDynamic(this, &UInventoryScreenWidget::HandleSlotInteracted);
	}

	CreateCursorSlot();
	RefreshAll();
}

void UInventoryScreenWidget::SetMenu(const TSharedPtr<FContainerMenu>& InMenu)
{
	Menu = InMenu;
	LastLeftClickSlot = -1;
	LastQuickMovedType = EItemType::None;
}

void UInventoryScreenWidget::RefreshAll()
{
	if (!Menu)
	{
		return;
	}
	if (CraftingPanel)
	{
		CraftingPanel->Refresh(*Menu);
	}
	if (InventoryPanel)
	{
		InventoryPanel->Refresh(*Menu);
	}
	RefreshExtraPanels();
	UpdateCursorSlot();

	if (Menu->IsDragging())
	{
		ApplyDragPreview();
	}
}

void UInventoryScreenWidget::ApplyDragPreview()
{
	if (!Menu->IsHoldingItem())
	{
		return;
	}

	TArray<int32> Amounts;
	int32 Remaining = 0;
	Menu->ComputeDragAmounts(Amounts, Remaining);

	const TArray<int32>& DragSlots = Menu->GetDragSlots();
	const EItemType HeldType = Menu->GetHeldItem().ItemType;
	for (int32 i = 0; i < DragSlots.Num(); ++i)
	{
		if (UInventorySlotWidget* SlotWidget = FindSlotWidget(DragSlots[i]))
		{
			const FInventorySlot Target = Menu->GetSlot(DragSlots[i]);
			SlotWidget->SetSlotData(HeldType, (Target.IsEmpty() ? 0 : Target.Quantity) + Amounts[i]);
		}
	}

	if (CursorSlot)
	{
		CursorSlot->SetSlotData(HeldType, Remaining);
		CursorSlot->SetVisibility(Remaining > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
}

bool UInventoryScreenWidget::RegisterLeftClick(int32 SlotIndex)
{
	const double Now = FPlatformTime::Seconds();
	const bool bDouble = SlotIndex == LastLeftClickSlot && (Now - LastLeftClickTime) < DoubleClickSeconds;

	// Nakon dvostrukog klika niz kreće ispočetka (treći klik nije opet dvostruki)
	LastLeftClickSlot = bDouble ? -1 : SlotIndex;
	LastLeftClickTime = Now;
	return bDouble;
}

void UInventoryScreenWidget::QuickMoveAllOfType(int32 ClickedSlot)
{
	// Dio inventara: 0 = main, 1 = hotbar, 2 = crafting grid
	auto SectionOf = [](int32 Index)
	{
		if (Index >= FContainerMenu::CraftingInputStartIndex) return 2;
		return Index >= UInventoryComponent::HotbarStartIndex ? 1 : 0;
	};

	const int32 Section = SectionOf(ClickedSlot);
	for (int32 Index = 0; Index < FContainerMenu::CraftingOutputIndex; ++Index)
	{
		if (SectionOf(Index) == Section && Menu->GetSlot(Index).ItemType == LastQuickMovedType)
		{
			Menu->QuickMove(Index);
		}
	}
}

UInventorySlotWidget* UInventoryScreenWidget::FindExtraSlotWidget(int32 SlotIndex) const
{
	return nullptr;
}

UInventorySlotWidget* UInventoryScreenWidget::FindSlotWidget(int32 SlotIndex) const
{
	UInventorySlotWidget* SlotWidget = FindExtraSlotWidget(SlotIndex);
	if (SlotWidget)
	{
		return SlotWidget;
	}
	SlotWidget = CraftingPanel ? CraftingPanel->FindSlotWidget(SlotIndex) : nullptr;
	if (!SlotWidget && InventoryPanel)
	{
		SlotWidget = InventoryPanel->FindSlotWidget(SlotIndex);
	}
	return SlotWidget;
}

void UInventoryScreenWidget::HandleSlotInteracted(int32 SlotIndex, EInventoryClickType ClickType)
{
	if (!Menu)
	{
		return;
	}

	if (ClickType == EInventoryClickType::DragEnter)
	{
		if (Menu->AddDragSlot(SlotIndex))
		{
			RefreshAll();
		}
		return;
	}

	// Drugi pritisak tijekom poteza se ignorira
	if (Menu->IsDragging())
	{
		return;
	}

	const bool bLeftPress = ClickType == EInventoryClickType::Left || ClickType == EInventoryClickType::ShiftLeft;
	const bool bDoubleClick = bLeftPress && RegisterLeftClick(SlotIndex);

	// Dvostruki klik s itemom u ruci: skupi sve istog tipa (umjesto poteza)
	if (bDoubleClick && ClickType == EInventoryClickType::Left && Menu->IsHoldingItem())
	{
		Menu->CollectAll();
		RefreshAll();
		return;
	}

	// Shift+dvostruki klik: premjesti sve iteme zadnje premjestenog tipa
	if (bDoubleClick && ClickType == EInventoryClickType::ShiftLeft && LastQuickMovedType != EItemType::None)
	{
		QuickMoveAllOfType(SlotIndex);
		RefreshAll();
		return;
	}

	// Pritisak s itemom u ruci zapocinje potez (rezultat izrade izradi odmah)
	if (Menu->IsHoldingItem() && !Menu->IsCraftingResultSlot(SlotIndex)
		&& (ClickType == EInventoryClickType::Left || ClickType == EInventoryClickType::Right))
	{
		Menu->StartDrag(SlotIndex, ClickType == EInventoryClickType::Right);
		RefreshAll();
		return;
	}

	if (ClickType == EInventoryClickType::ShiftLeft)
	{
		const EItemType MovedType = Menu->GetSlot(SlotIndex).ItemType;
		if (Menu->QuickMove(SlotIndex))
		{
			LastQuickMovedType = MovedType;
		}
	}
	else
	{
		Menu->Click(SlotIndex, ClickType == EInventoryClickType::Right);
	}

	RefreshAll();
}

void UInventoryScreenWidget::UpdateCursorSlot()
{
	if (!CursorSlot || !Menu)
	{
		return;
	}

	if (Menu->IsHoldingItem())
	{
		const FInventorySlot HeldItem = Menu->GetHeldItem();
		CursorSlot->SetSlotData(HeldItem.ItemType, HeldItem.Quantity);
		CursorSlot->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		CursorSlot->SetVisibility(ESlateVisibility::Hidden);
	}
}

void UInventoryScreenWidget::CreateCursorSlot()
{
	if (!CanvasPanel || !CursorSlotWidgetClass || CursorSlot)
	{
		return;
	}

	CursorSlot = CreateWidget<UInventorySlotWidget>(GetOwningPlayer(), CursorSlotWidgetClass);
	if (CursorSlot)
	{
		CursorSlot->SlotIndex = -1;   // -1 = cursor slot
		CursorSlot->bTransparentBackground = true;   // prije AddChildToCanvas: NativeConstruct poziva SetSelected
		CursorSlot->SetSelected(false);
		CursorSlot->SetVisibility(ESlateVisibility::Hidden);

		if (UCanvasPanelSlot* CanvasSlot = CanvasPanel->AddChildToCanvas(CursorSlot))
		{
			CanvasSlot->SetSize(CursorSlotSize);
			CanvasSlot->SetPosition(FVector2D::ZeroVector);
		}
	}
}
