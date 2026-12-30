#include "CraftingPanel.h"
#include "InventorySlotWidget.h"
#include "ContainerMenu.h"
#include "InventoryComponent.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "MinecraftClone.h"

void UCraftingPanel::CreateSlots()
{
	if (!CraftingGrid || !OutputBox || !SlotWidgetClass)
	{
		UE_LOG(LogVoxelUI, Warning, TEXT("CraftingPanel: nedostaje BindWidget ili SlotWidgetClass"));
		return;
	}

	// Input slotovi (NxN, indeksi od CraftingInputStartIndex, kompaktno row-major)
	CraftingGrid->ClearChildren();
	InputSlotWidgets.Empty();

	const int32 InputCount = GridSize * GridSize;
	for (int32 i = 0; i < InputCount; i++)
	{
		UInventorySlotWidget* SlotWidget = CreateSlotWidget(FContainerMenu::CraftingInputStartIndex + i);
		if (SlotWidget)
		{
			UUniformGridSlot* GridSlot = CraftingGrid->AddChildToUniformGrid(SlotWidget, i / GridSize, i % GridSize);
			if (GridSlot)
			{
				GridSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
				GridSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
			}
			InputSlotWidgets.Add(SlotWidget);
		}
	}

	// Output slot
	OutputBox->ClearChildren();

	OutputSlotWidget = CreateSlotWidget(FContainerMenu::CraftingOutputIndex);
	if (OutputSlotWidget)
	{
		UHorizontalBoxSlot* BoxSlot = OutputBox->AddChildToHorizontalBox(OutputSlotWidget);
		if (BoxSlot)
		{
			BoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
			BoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		}
	}
}

void UCraftingPanel::Refresh(const FContainerMenu& Menu)
{
	for (int32 i = 0; i < InputSlotWidgets.Num(); i++)
	{
		if (InputSlotWidgets[i])
		{
			const FInventorySlot SlotData = Menu.GetSlot(FContainerMenu::CraftingInputStartIndex + i);
			InputSlotWidgets[i]->SetSlotData(SlotData.ItemType, SlotData.Quantity);
		}
	}

	if (OutputSlotWidget)
	{
		const FInventorySlot SlotData = Menu.GetSlot(FContainerMenu::CraftingOutputIndex);
		OutputSlotWidget->SetSlotData(SlotData.ItemType, SlotData.Quantity);
	}
}

UInventorySlotWidget* UCraftingPanel::FindSlotWidget(int32 SlotIndex) const
{
	if (OutputSlotWidget && OutputSlotWidget->SlotIndex == SlotIndex)
	{
		return OutputSlotWidget;
	}
	for (UInventorySlotWidget* SlotWidget : InputSlotWidgets)
	{
		if (SlotWidget && SlotWidget->SlotIndex == SlotIndex)
		{
			return SlotWidget;
		}
	}
	return nullptr;
}

UInventorySlotWidget* UCraftingPanel::CreateSlotWidget(int32 SlotIndex)
{
	UInventorySlotWidget* SlotWidget = CreateWidget<UInventorySlotWidget>(GetOwningPlayer(), SlotWidgetClass);
	if (SlotWidget)
	{
		SlotWidget->SlotIndex = SlotIndex;
		SlotWidget->OnSlotInteracted.AddDynamic(this, &UCraftingPanel::HandleSlotInteracted);
	}
	return SlotWidget;
}

void UCraftingPanel::HandleSlotInteracted(int32 SlotIndex, EInventoryClickType ClickType)
{
	OnSlotInteracted.Broadcast(SlotIndex, ClickType);
}
