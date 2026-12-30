#include "InventorySlotWidget.h"
#include "ItemRenderCache.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "BlockRegistry.h"
#include "Engine/Texture2D.h"
#include "Styling/SlateColor.h"
#include "MinecraftClone.h"

void UInventorySlotWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Bind na button ako postoji
	if (ClickButton)
	{
		ClickButton->OnClicked.AddDynamic(this, &UInventorySlotWidget::OnClickButtonClicked);
	}

	// Postavi početno stanje - prazan, neselektiran slot
	SetSelected(false);
	ClearSlotVisual();
}

FReply UInventorySlotWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// Shift mijenja znacenje samo za lijevi klik; shift+desni = obicni desni
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		const EInventoryClickType ClickType = InMouseEvent.IsShiftDown()
			? EInventoryClickType::ShiftLeft
			: EInventoryClickType::Left;
		OnSlotInteracted.Broadcast(SlotIndex, ClickType);
		return FReply::Handled();
	}

	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		OnSlotInteracted.Broadcast(SlotIndex, EInventoryClickType::Right);
		return FReply::Handled();
	}

	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

FReply UInventorySlotWidget::NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void UInventorySlotWidget::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);

	// Ekran ignorira ako drag-split nije u tijeku
	OnSlotInteracted.Broadcast(SlotIndex, EInventoryClickType::DragEnter);
}

void UInventorySlotWidget::OnClickButtonClicked()
{
	OnSlotInteracted.Broadcast(SlotIndex, EInventoryClickType::Left);
}

void UInventorySlotWidget::SetSelected(bool bSelected)
{
	bIsSelected = bSelected;

	if (SlotBorder)
	{
		if (bTransparentBackground)
		{
			SlotBorder->SetBrushColor(FLinearColor::Transparent);
		}
		else
		{
			SlotBorder->SetBrushColor(bSelected ? SelectedBorderColor : DefaultBorderColor);
		}
	}
}

void UInventorySlotWidget::SetSlotData(EItemType ItemType, int32 Quantity)
{
	// Spremi trenutno stanje
	CurrentItemType = ItemType;
	CurrentQuantity = Quantity;
	bIsEmpty = (ItemType == EItemType::None || Quantity <= 0);

	if (bIsEmpty)
	{
		ClearSlotVisual();
	}
	else
	{
		// Dohvati podatke o itemu (naziv za tooltip)
		const FItemDefinition* Data = GetItemData(ItemType);

		UpdateIconVisual(ItemType);
		UpdateQuantityVisual(Quantity);
		UpdateTooltip(Data ? *Data : FItemDefinition());
	}
}

UTexture2D* UInventorySlotWidget::GetItemIcon(EItemType ItemType) const
{
	UItemRenderCache* RenderCache = UItemRenderCache::Get(this);
	return RenderCache ? RenderCache->GetItemIconTexture(ItemType) : nullptr;
}

const FItemDefinition* UInventorySlotWidget::GetItemData(EItemType ItemType) const
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Registry)
	{
		UE_LOG(LogVoxelUI, Warning, TEXT("UInventorySlotWidget::GetItemData - BlockRegistry not available!"));
		return nullptr;
	}

	return Registry->GetItemDefinition(ItemType);
}

void UInventorySlotWidget::UpdateIconVisual(EItemType ItemType)
{
	if (!ItemIcon)
	{
		return;
	}

	ItemIcon->SetVisibility(ESlateVisibility::Visible);

	// Generirani izometrijski sprite bloka (Items.json "display" -> T_Item_<Block>)
	UTexture2D* IconTexture = GetItemIcon(ItemType);
	if (IconTexture)
	{
		ItemIcon->SetBrushTintColor(FSlateColor(FLinearColor::White));
		ItemIcon->SetBrushFromTexture(IconTexture, false);
	}
	else
	{
		// Item bez block prikaza (alat, hrana, sadnica...) - placeholder (transparentno)
		ItemIcon->SetBrushTintColor(FSlateColor(FLinearColor::Transparent));
	}
}

void UInventorySlotWidget::UpdateQuantityVisual(int32 Quantity)
{
	if (!QuantityText)
	{
		return;
	}

	// Prikaži količinu samo ako je > 1 (Minecraft stil)
	if (Quantity > 1)
	{
		QuantityText->SetVisibility(ESlateVisibility::Visible);
		QuantityText->SetText(FText::AsNumber(Quantity));
	}
	else
	{
		QuantityText->SetVisibility(ESlateVisibility::Hidden);
	}
}

void UInventorySlotWidget::UpdateTooltip(const FItemDefinition& Data)
{
	// Postavi tooltip na DisplayName itema
	SetToolTipText(Data.DisplayName);
}

void UInventorySlotWidget::ClearSlotVisual()
{
	// Sakrij ikonu
	if (ItemIcon)
	{
		ItemIcon->SetVisibility(ESlateVisibility::Hidden);
	}

	// Sakrij količinu
	if (QuantityText)
	{
		QuantityText->SetVisibility(ESlateVisibility::Hidden);
	}

	// Isprazni tooltip
	SetToolTipText(FText::GetEmpty());
}
