#include "HotbarWidget.h"
#include "InventorySlotWidget.h"
#include "FirstPersonCharacter.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "EngineUtils.h"
#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "Engine/DataTable.h"
#include "MinecraftClone.h"

void UHotbarWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Ime itema je skriveno dok se odabrani item ne promijeni
	ItemNameTimeLeft = 0.0f;
	ApplyItemNameOpacity();

	// Natpis gramofona: isti font i sidro kao ime predmeta, u istom canvasu
	UCanvasPanel* Canvas = SelectedItemName ? Cast<UCanvasPanel>(SelectedItemName->GetParent()) : nullptr;
	if (Canvas && !OverlayMessage)
	{
		OverlayMessage = NewObject<UTextBlock>(this, TEXT("OverlayMessage"));
		OverlayMessage->SetFont(SelectedItemName->GetFont());
		OverlayMessage->SetJustification(ETextJustify::Center);
		OverlayMessage->SetShadowOffset(SelectedItemName->GetShadowOffset());
		OverlayMessage->SetShadowColorAndOpacity(SelectedItemName->GetShadowColorAndOpacity());
		OverlayMessage->SetVisibility(ESlateVisibility::Hidden);
		if (UCanvasPanelSlot* OverlaySlot = Canvas->AddChildToCanvas(OverlayMessage))
		{
			if (const UCanvasPanelSlot* NameSlot = Cast<UCanvasPanelSlot>(SelectedItemName->Slot))
			{
				OverlaySlot->SetLayout(NameSlot->GetLayout());
				OverlaySlot->SetAutoSize(NameSlot->GetAutoSize());
				OverlaySlot->SetZOrder(NameSlot->GetZOrder());
			}
		}
	}

	// Automatski pronađi player charactera ako nije postavljen
	if (!PlayerCharacter)
	{
		APlayerController* PC = GetOwningPlayer();
		if (PC)
		{
			PlayerCharacter = Cast<AFirstPersonCharacter>(PC->GetPawn());
		}
	}

	// Bind na delegate ako imamo player charactera
	// (unbind prvo: SetPlayerCharacter je mogao vec bindati prije AddToViewport)
	if (PlayerCharacter)
	{
		if (UInventoryComponent* InvComp = PlayerCharacter->GetInventoryComponent())
		{
			InvComp->OnSlotChanged.RemoveDynamic(this, &UHotbarWidget::OnSlotChangedHandler);
			InvComp->OnSlotChanged.AddDynamic(this, &UHotbarWidget::OnSlotChangedHandler);
		}
		PlayerCharacter->OnSelectedItemChanged.RemoveDynamic(this, &UHotbarWidget::OnSelectedItemChangedHandler);
		PlayerCharacter->OnSelectedItemChanged.AddDynamic(this, &UHotbarWidget::OnSelectedItemChangedHandler);
	}
}

void UHotbarWidget::NativeDestruct()
{
	// Unbind delegate
	if (PlayerCharacter)
	{
		if (UInventoryComponent* InvComp = PlayerCharacter->GetInventoryComponent())
		{
			InvComp->OnSlotChanged.RemoveDynamic(this, &UHotbarWidget::OnSlotChangedHandler);
		}
		PlayerCharacter->OnSelectedItemChanged.RemoveDynamic(this, &UHotbarWidget::OnSelectedItemChangedHandler);
	}

	Super::NativeDestruct();
}

void UHotbarWidget::CreateHotbarSlots()
{
	if (!SlotContainer)
	{
		UE_LOG(LogVoxelUI, Warning, TEXT("UHotbarWidget::CreateHotbarSlots - SlotContainer is not bound!"));
		return;
	}

	if (!InventorySlotWidgetClass)
	{
		UE_LOG(LogVoxelUI, Warning, TEXT("UHotbarWidget::CreateHotbarSlots - InventorySlotWidgetClass is not set!"));
		return;
	}

	// Očisti postojeće slotove
	SlotContainer->ClearChildren();
	SlotWidgets.Empty();

	// Kreiraj 9 slotova
	for (int32 i = 0; i < HotbarSlotCount; i++)
	{
		UInventorySlotWidget* SlotWidget = CreateWidget<UInventorySlotWidget>(GetOwningPlayer(), InventorySlotWidgetClass);
		if (SlotWidget)
		{
			// Dodaj u kontejner
			UHorizontalBoxSlot* BoxSlot = SlotContainer->AddChildToHorizontalBox(SlotWidget);
			if (BoxSlot)
			{
				BoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
				BoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
			}

			// Dodaj u array
			SlotWidgets.Add(SlotWidget);
		}
	}

	// Bind delegate ako još nije (može se desiti da NativeConstruct nije našao playera)
	if (PlayerCharacter)
	{
		if (UInventoryComponent* InvComp = PlayerCharacter->GetInventoryComponent())
		{
			// Unbind prvo da ne bude duplikata
			InvComp->OnSlotChanged.RemoveDynamic(this, &UHotbarWidget::OnSlotChangedHandler);
			InvComp->OnSlotChanged.AddDynamic(this, &UHotbarWidget::OnSlotChangedHandler);
		}
		PlayerCharacter->OnSelectedItemChanged.RemoveDynamic(this, &UHotbarWidget::OnSelectedItemChangedHandler);
		PlayerCharacter->OnSelectedItemChanged.AddDynamic(this, &UHotbarWidget::OnSelectedItemChangedHandler);
	}

	// Automatski osvježi sve slotove nakon kreiranja
	RefreshAllSlots();
}

void UHotbarWidget::HandleSlotChanged(int32 SlotIndex, FInventorySlot NewSlot)
{
	// Provjeri je li slot u hotbar rasponu (27-35)
	if (SlotIndex < HotbarStartIndex || SlotIndex > HotbarStartIndex + HotbarSlotCount - 1)
	{
		return;
	}

	// Konvertiraj u hotbar index
	int32 HotbarIndex = InventoryToHotbarIndex(SlotIndex);

	// Ažuriraj widget
	if (IsValidHotbarIndex(HotbarIndex))
	{
		UInventorySlotWidget* SlotWidget = SlotWidgets[HotbarIndex];
		if (SlotWidget)
		{
			SlotWidget->SetSlotData(NewSlot.ItemType, NewSlot.Quantity);
		}
	}

	// Promjena sadrzaja odabranog slota (pickup u prazan slot, lom alata) pali ime kao u Minecraftu
	if (HotbarIndex == CurrentSelectedIndex)
	{
		UpdateItemNameHighlight(true);
	}
}

void UHotbarWidget::SelectedItemChanged(int32 NewIndex, EItemType NewItemType)
{
	// Provjeri je li stari index validan i deselektiraj
	if (IsValidHotbarIndex(CurrentSelectedIndex))
	{
		if (UInventorySlotWidget* OldSlot = SlotWidgets[CurrentSelectedIndex])
		{
			OldSlot->SetSelected(false);
		}
	}

	// Provjeri je li novi index validan i selektiraj
	if (IsValidHotbarIndex(NewIndex))
	{
		if (UInventorySlotWidget* NewSlot = SlotWidgets[NewIndex])
		{
			NewSlot->SetSelected(true);
		}
	}

	// Ažuriraj trenutni index
	CurrentSelectedIndex = NewIndex;

	UpdateItemNameHighlight(true);
}

void UHotbarWidget::RefreshAllSlots()
{
	// Pokušaj pronaći player charactera ako nije postavljen
	if (!PlayerCharacter)
	{
		APlayerController* PC = GetOwningPlayer();
		if (PC)
		{
			PlayerCharacter = Cast<AFirstPersonCharacter>(PC->GetPawn());

			// Ako smo sada pronašli playera, bindaj delegate
			if (PlayerCharacter)
			{
				if (UInventoryComponent* InvComp = PlayerCharacter->GetInventoryComponent())
				{
					InvComp->OnSlotChanged.RemoveDynamic(this, &UHotbarWidget::OnSlotChangedHandler);
					InvComp->OnSlotChanged.AddDynamic(this, &UHotbarWidget::OnSlotChangedHandler);
				}
				PlayerCharacter->OnSelectedItemChanged.RemoveDynamic(this, &UHotbarWidget::OnSelectedItemChangedHandler);
				PlayerCharacter->OnSelectedItemChanged.AddDynamic(this, &UHotbarWidget::OnSelectedItemChangedHandler);
			}
		}
	}

	UInventoryComponent* InvComp = GetInventoryComponent();
	if (!InvComp)
	{
		return;
	}

	// Dohvati selected index od playera
	int32 SelectedIndex = 0;
	if (PlayerCharacter)
	{
		SelectedIndex = PlayerCharacter->SelectedItemIndex;
	}

	// Iteriraj kroz sve hotbar slotove
	for (int32 i = 0; i < HotbarSlotCount; i++)
	{
		if (!IsValidHotbarIndex(i))
		{
			continue;
		}

		// Dohvati slot iz inventara (offset +27 za hotbar)
		int32 InventorySlotIndex = HotbarStartIndex + i;
		FInventorySlot SlotData = InvComp->GetSlot(InventorySlotIndex);

		// Ažuriraj widget
		UInventorySlotWidget* SlotWidget = SlotWidgets[i];
		if (SlotWidget)
		{
			SlotWidget->SetSlotData(SlotData.ItemType, SlotData.Quantity);

			// Postavi selekciju
			bool bIsSelected = (i == SelectedIndex);
			SlotWidget->SetSelected(bIsSelected);
		}
	}

	// Ažuriraj trenutni selektirani index
	CurrentSelectedIndex = SelectedIndex;

	// Samo zapamti item u ruci - ulazak u svijet ne pokazuje ime
	UpdateItemNameHighlight(false);
}

void UHotbarWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (ItemNameTimeLeft > 0.0f)
	{
		ItemNameTimeLeft = FMath::Max(0.0f, ItemNameTimeLeft - InDeltaTime);
		ApplyItemNameOpacity();
	}
	UpdateOverlayMessage();
}

void UHotbarWidget::UpdateOverlayMessage()
{
	if (!OverlayMessage)
	{
		return;
	}
	if (!OverlayWorld.IsValid() && GetWorld())
	{
		for (TActorIterator<AVoxelWorld> It(GetWorld()); It; ++It)
		{
			OverlayWorld = *It;
			break;
		}
	}
	FString Text;
	float TicksLeft = 0.f;
	if (!OverlayWorld.IsValid() || !OverlayWorld->GetNowPlayingOverlay(Text, TicksLeft) || (int32)(TicksLeft * 255.f / 20.f) <= 0)
	{
		OverlayMessage->SetVisibility(ESlateVisibility::Hidden);
		return;
	}
	// Gui.renderOverlayMessage: alfa (int)(t * 255 / 20) do 255; boja Mth.hsvToArgb(t / 50, 0.7, 0.6) u prikaznom prostoru
	const float Opacity = FMath::Min((int32)(TicksLeft * 255.f / 20.f), 255) / 255.f;
	const FLinearColor Hsv(FMath::Fmod(TicksLeft / 50.f, 1.f) * 360.f, 0.7f, 0.6f);
	FLinearColor Color(FColor(Hsv.HSVToLinearRGB().ToFColor(false)));
	Color.A = Opacity;
	OverlayMessage->SetText(FText::FromString(Text));
	OverlayMessage->SetColorAndOpacity(FSlateColor(Color));
	// Jedan redak iznad imena predmeta
	if (UCanvasPanelSlot* OverlaySlot = Cast<UCanvasPanelSlot>(OverlayMessage->Slot))
	{
		if (const UCanvasPanelSlot* NameSlot = SelectedItemName ? Cast<UCanvasPanelSlot>(SelectedItemName->Slot) : nullptr)
		{
			const float LineHeight = SelectedItemName->GetDesiredSize().Y > 0.f ? SelectedItemName->GetDesiredSize().Y : (float)SelectedItemName->GetFont().Size;
			OverlaySlot->SetPosition(NameSlot->GetPosition() - FVector2D(0., LineHeight));
		}
	}
	OverlayMessage->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UHotbarWidget::UpdateItemNameHighlight(bool bAllowShow)
{
	UInventoryComponent* InvComp = GetInventoryComponent();
	const EItemType CurrentItem = InvComp
		? InvComp->GetSlot(HotbarStartIndex + CurrentSelectedIndex).ItemType
		: EItemType::None;

	if (CurrentItem == EItemType::None)
	{
		// Prazan slot: ime odmah nestaje
		ItemNameTimeLeft = 0.0f;
	}
	else if (CurrentItem != LastHighlightedItem && bAllowShow)
	{
		// Drugi item: upisi ime i pokreni timer (isti item, npr. promjena kolicine, ne resetira)
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FItemDefinition* Def = Registry ? Registry->GetItemDefinition(CurrentItem) : nullptr;
		const FText Name = Def ? Def->DisplayName : FText::GetEmpty();

		if (SelectedItemName)
		{
			SelectedItemName->SetText(Name);
		}
		ItemNameTimeLeft = ItemNameDisplayTime;
		UE_LOG(LogVoxelUI, Log, TEXT("[ITEMNAME] prikaz \"%s\" na %.2f s"), *Name.ToString(), ItemNameDisplayTime);
	}

	LastHighlightedItem = CurrentItem;
	ApplyItemNameOpacity();
}

void UHotbarWidget::ApplyItemNameOpacity()
{
	if (!SelectedItemName)
	{
		return;
	}

	if (ItemNameTimeLeft <= 0.0f)
	{
		SelectedItemName->SetVisibility(ESlateVisibility::Hidden);
		return;
	}

	// Puna alfa do zadnjih ItemNameFadeTime sekundi, zatim linearno do nule
	const float Alpha = ItemNameFadeTime > 0.0f
		? FMath::Clamp(ItemNameTimeLeft / ItemNameFadeTime, 0.0f, 1.0f)
		: 1.0f;
	SelectedItemName->SetRenderOpacity(Alpha);
	SelectedItemName->SetVisibility(ESlateVisibility::HitTestInvisible);
}

UInventorySlotWidget* UHotbarWidget::GetSlotWidget(int32 Index) const
{
	if (IsValidHotbarIndex(Index))
	{
		return SlotWidgets[Index];
	}
	return nullptr;
}

void UHotbarWidget::SetPlayerCharacter(AFirstPersonCharacter* Character)
{
	// Unbind od starog charactera
	if (PlayerCharacter)
	{
		if (UInventoryComponent* OldInvComp = PlayerCharacter->GetInventoryComponent())
		{
			OldInvComp->OnSlotChanged.RemoveDynamic(this, &UHotbarWidget::OnSlotChangedHandler);
		}
		PlayerCharacter->OnSelectedItemChanged.RemoveDynamic(this, &UHotbarWidget::OnSelectedItemChangedHandler);
	}

	PlayerCharacter = Character;

	// Bind na novog charactera
	if (PlayerCharacter)
	{
		if (UInventoryComponent* NewInvComp = PlayerCharacter->GetInventoryComponent())
		{
			NewInvComp->OnSlotChanged.AddDynamic(this, &UHotbarWidget::OnSlotChangedHandler);
		}
		PlayerCharacter->OnSelectedItemChanged.AddDynamic(this, &UHotbarWidget::OnSelectedItemChangedHandler);
	}
}

UInventoryComponent* UHotbarWidget::GetInventoryComponent() const
{
	if (PlayerCharacter)
	{
		return PlayerCharacter->GetInventoryComponent();
	}
	return nullptr;
}

bool UHotbarWidget::IsValidHotbarIndex(int32 Index) const
{
	return Index >= 0 && Index < SlotWidgets.Num();
}

int32 UHotbarWidget::InventoryToHotbarIndex(int32 InventorySlotIndex) const
{
	return InventorySlotIndex - HotbarStartIndex;
}

void UHotbarWidget::OnSlotChangedHandler(int32 SlotIndex, FInventorySlot NewSlot)
{
	HandleSlotChanged(SlotIndex, NewSlot);
}

void UHotbarWidget::OnSelectedItemChangedHandler(int32 NewIndex, EItemType NewItemType)
{
	SelectedItemChanged(NewIndex, NewItemType);
}
