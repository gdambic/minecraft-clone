#include "InventoryComponent.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "BlockRegistry.h"
#include "CraftingRecipe.h"
#include "CraftingRecipeRegistry.h"
#include "ItemDrop.h"
#include "Algo/Reverse.h"
#include "Kismet/GameplayStatics.h"
#include "VoxelWorld.h"

UInventoryComponent::UInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// Inicijaliziraj 36 praznih slotova
	Slots.SetNum(TotalSlots);

	// Inicijaliziraj 10 crafting slotova (9 input za max 3x3 + 1 output)
	CraftingSlots.SetNum(TotalCraftingSlots);

	// Ulaz i rezultat rezaca kamena
	StonecutterSlots.SetNum(2);
}

void UInventoryComponent::BeginPlay()
{
	Super::BeginPlay();
}

// ==================== Slot-based API ====================

FInventorySlot* UInventoryComponent::FindSlotPtr(int32 SlotIndex)
{
	if (IsCraftingSlotIndex(SlotIndex))
	{
		return &CraftingSlots[CraftingSlotToArrayIndex(SlotIndex)];
	}
	if (SlotIndex >= 0 && SlotIndex < TotalSlots)
	{
		return &Slots[SlotIndex];
	}
	return FindContainerSlot(SlotIndex);
}

FInventorySlot* UInventoryComponent::FindContainerSlot(int32 SlotIndex) const
{
	AVoxelWorld* World = FurnaceWorld.Get();
	int32 Local = SlotIndex - ContainerSlotStartIndex;
	if (bStonecutterOpen)
	{
		return StonecutterSlots.IsValidIndex(Local) ? &StonecutterSlots[Local] : nullptr;
	}
	if (!World || Local < 0)
	{
		return nullptr;
	}
	for (const FIntVector& Pos : ContainerPositions)
	{
		FBlockEntity* Entity = World->GetBlockEntity(Pos);
		if (!Entity)
		{
			return nullptr;
		}
		if (Local < Entity->Slots.Num())
		{
			return &Entity->Slots[Local];
		}
		Local -= Entity->Slots.Num();
	}
	return nullptr;
}

int32 UInventoryComponent::GetOpenContainerSlotCount() const
{
	if (bStonecutterOpen)
	{
		return StonecutterSlots.Num();
	}
	AVoxelWorld* World = FurnaceWorld.Get();
	int32 Count = 0;
	for (const FIntVector& Pos : ContainerPositions)
	{
		const FBlockEntity* Entity = World ? World->GetBlockEntity(Pos) : nullptr;
		if (!Entity)
		{
			return 0;
		}
		Count += Entity->Slots.Num();
	}
	return Count;
}

void UInventoryComponent::OpenContainer(AVoxelWorld* World, const TArray<FIntVector>& Positions)
{
	FurnaceWorld = World;
	ContainerPositions = World ? Positions : TArray<FIntVector>();

	const FBlockEntity* Furnace = GetOpenFurnace();
	FurnaceInputShadow = Furnace && !Furnace->Slots[FFurnaceData::SlotInput].IsEmpty()
		? Furnace->Slots[FFurnaceData::SlotInput].ItemType : EItemType::None;
}

void UInventoryComponent::OpenFurnace(AVoxelWorld* World, FIntVector GridPosition)
{
	OpenContainer(World, { GridPosition });
}

void UInventoryComponent::CloseContainer()
{
	// StonecutterMenu.removed: rezultat nestaje, ulaz se vraca igracu (clearContainer), a ono sto ne stane padne kraj njega
	if (bStonecutterOpen)
	{
		bStonecutterOpen = false;
		const FInventorySlot Input = StonecutterSlots[0];
		StonecutterSlots[0].Clear();
		StonecutterSlots[1].Clear();
		SelectedStonecutterRecipe = -1;
		StonecutterInputShadow = EItemType::None;
		const int32 Leftover = Input.IsEmpty() ? 0 : AddItem(Input.ItemType, Input.Quantity);
		if (AActor* Owner = GetOwner())
		{
			for (int32 i = 0; i < Leftover; i++)
			{
				AItemDrop::SpawnItemDrop(Owner, Input.ItemType, Owner->GetActorLocation());
			}
		}
	}
	ContainerPositions.Reset();
	FurnaceWorld = nullptr;
	FurnaceInputShadow = EItemType::None;
}

FBlockEntity* UInventoryComponent::GetOpenFurnace() const
{
	AVoxelWorld* World = ContainerPositions.Num() == 1 ? FurnaceWorld.Get() : nullptr;
	return World ? World->GetFurnaceData(ContainerPositions[0]) : nullptr;
}

bool UInventoryComponent::CanPlaceInSlot(int32 SlotIndex, EItemType ItemType) const
{
	if (IsCraftingOutputSlot(SlotIndex) || (SlotIndex == FurnaceResultIndex && GetOpenFurnace()) || IsStonecutterResultSlot(SlotIndex))
	{
		return false;
	}
	if (SlotIndex == FurnaceFuelIndex && GetOpenFurnace())
	{
		// FurnaceFuelSlot.mayPlace: samo ono sto gori
		const AVoxelWorld* World = FurnaceWorld.Get();
		return World && World->GetFuelBurnTime(ItemType) > 0;
	}
	return true;
}

bool UInventoryComponent::TakeFurnaceResult()
{
	FInventorySlot* Result = FindSlotPtr(FurnaceResultIndex);
	if (!Result || Result->IsEmpty() || HeldItem.IsEmpty() || HeldItem.ItemType != Result->ItemType
		|| HeldItem.Quantity + Result->Quantity > GetMaxStackSize(HeldItem.ItemType))
	{
		return false;
	}
	HeldItem.Quantity += Result->Quantity;
	Result->Clear();
	BroadcastSlotChanged(FurnaceResultIndex);
	return true;
}

FInventorySlot UInventoryComponent::GetSlot(int32 SlotIndex) const
{
	if (SlotIndex >= ContainerSlotStartIndex)
	{
		const FInventorySlot* ContainerSlot = FindContainerSlot(SlotIndex);
		return ContainerSlot ? *ContainerSlot : FInventorySlot();
	}
	if (IsCraftingSlotIndex(SlotIndex))
	{
		return CraftingSlots[CraftingSlotToArrayIndex(SlotIndex)];
	}
	if (SlotIndex >= 0 && SlotIndex < TotalSlots)
	{
		return Slots[SlotIndex];
	}
	return FInventorySlot();
}

void UInventoryComponent::SetSlot(int32 SlotIndex, EItemType Type, int32 Quantity)
{
	if (!IsValidSlotIndex(SlotIndex))
	{
		return;
	}

	// Dohvati referencu na odgovarajući slot
	FInventorySlot* TargetSlot = FindSlotPtr(SlotIndex);

	if (Type == EItemType::None || Quantity <= 0)
	{
		TargetSlot->Clear();
	}
	else
	{
		TargetSlot->ItemType = Type;
		TargetSlot->Quantity = Quantity;
	}

	BroadcastSlotChanged(SlotIndex);
}

bool UInventoryComponent::MoveItem(int32 FromSlot, int32 ToSlot)
{
	return SwapSlots(FromSlot, ToSlot);
}

bool UInventoryComponent::SwapSlots(int32 SlotA, int32 SlotB)
{
	if (!IsValidSlotIndex(SlotA) || !IsValidSlotIndex(SlotB))
	{
		return false;
	}

	if (SlotA == SlotB)
	{
		return true; // Ništa za napraviti
	}

	// Polja spremnika imaju svoja pravila (gorivo, rezultat peci) - zamjena ih zaobilazi
	if (IsContainerSlotIndex(SlotA) || IsContainerSlotIndex(SlotB))
	{
		return false;
	}

	// Dohvati reference na odgovarajuće slotove
	FInventorySlot* SlotPtrA = nullptr;
	FInventorySlot* SlotPtrB = nullptr;

	if (IsCraftingSlotIndex(SlotA))
	{
		SlotPtrA = &CraftingSlots[CraftingSlotToArrayIndex(SlotA)];
	}
	else
	{
		SlotPtrA = &Slots[SlotA];
	}

	if (IsCraftingSlotIndex(SlotB))
	{
		SlotPtrB = &CraftingSlots[CraftingSlotToArrayIndex(SlotB)];
	}
	else
	{
		SlotPtrB = &Slots[SlotB];
	}

	// Swap
	FInventorySlot TempSlot = *SlotPtrA;
	*SlotPtrA = *SlotPtrB;
	*SlotPtrB = TempSlot;

	BroadcastSlotChanged(SlotA);
	BroadcastSlotChanged(SlotB);

	return true;
}

bool UInventoryComponent::IsValidSlotIndex(int32 SlotIndex) const
{
	// Inventory slotovi (0-35), crafting slotovi (36-45) ili polja otvorenog spremnika (46 nadalje)
	return (SlotIndex >= 0 && SlotIndex < TotalSlots) || IsCraftingSlotIndex(SlotIndex) || IsContainerSlotIndex(SlotIndex);
}

bool UInventoryComponent::IsCraftingSlotIndex(int32 SlotIndex) const
{
	return SlotIndex >= CraftingInputStartIndex && SlotIndex <= CraftingOutputIndex;
}

bool UInventoryComponent::IsCraftingInputSlot(int32 SlotIndex) const
{
	// Samo aktivni dio grida (2x2 -> 36..39, 3x3 -> 36..44)
	return SlotIndex >= CraftingInputStartIndex && SlotIndex < CraftingInputStartIndex + GetActiveCraftingInputCount();
}

bool UInventoryComponent::IsCraftingOutputSlot(int32 SlotIndex) const
{
	return SlotIndex == CraftingOutputIndex;
}

int32 UInventoryComponent::CraftingSlotToArrayIndex(int32 SlotIndex) const
{
	return SlotIndex - CraftingInputStartIndex;
}

void UInventoryComponent::UpdateCraftingOutput()
{
	FInventorySlot* OutputSlot = &CraftingSlots[CraftingSlotToArrayIndex(CraftingOutputIndex)];

	// Dohvati CraftingRecipeRegistry
	UCraftingRecipeRegistry* RecipeRegistry = UCraftingRecipeRegistry::Get(GetOwner());
	if (!RecipeRegistry)
	{
		UE_LOG(LogTemp, Warning, TEXT("UpdateCraftingOutput: No recipe registry available"));
		CurrentRecipe = nullptr;
		if (!OutputSlot->IsEmpty())
		{
			OutputSlot->Clear();
			BroadcastSlotChanged(CraftingOutputIndex);
		}
		return;
	}

	// Dohvati crafting grid kao array
	TArray<EItemType> CraftingGrid = GetCraftingGridAsArray();

	// Pronađi odgovarajući recept za aktivnu velicinu grida
	CurrentRecipe = RecipeRegistry->FindMatchingRecipe(CraftingGrid, ActiveCraftingGridSize);

	if (CurrentRecipe)
	{
		// Postavi output prema receptu
		OutputSlot->ItemType = CurrentRecipe->Result.ItemType;
		OutputSlot->Quantity = CurrentRecipe->Result.Count;
		BroadcastSlotChanged(CraftingOutputIndex);
		UE_LOG(LogTemp, Log, TEXT("UpdateCraftingOutput: Matched recipe '%s', output: %d x %d"),
			*CurrentRecipe->RecipeId, (int32)OutputSlot->ItemType, OutputSlot->Quantity);
	}
	else
	{
		// Nema matcha - isprazni output
		if (!OutputSlot->IsEmpty())
		{
			OutputSlot->Clear();
			BroadcastSlotChanged(CraftingOutputIndex);
			UE_LOG(LogTemp, Log, TEXT("UpdateCraftingOutput: No matching recipe, cleared output"));
		}
	}
}

TArray<EItemType> UInventoryComponent::GetCraftingGridAsArray() const
{
	const int32 InputCount = GetActiveCraftingInputCount();
	TArray<EItemType> Grid;
	Grid.SetNum(InputCount);

	for (int32 i = 0; i < InputCount; ++i)
	{
		Grid[i] = CraftingSlots[i].ItemType;
	}

	return Grid;
}

void UInventoryComponent::ConsumeRecipeIngredients()
{
	if (!CurrentRecipe)
	{
		return;
	}

	// CraftingMenu/ResultSlot.onTake: iz svakog zauzetog polja ode po jedan predmet,
	// i kod recepta bez oblika (svako polje je jedan sastojak)
	for (int32 i = 0; i < GetActiveCraftingInputCount(); ++i)
	{
		if (!CraftingSlots[i].IsEmpty())
		{
			CraftingSlots[i].Quantity -= 1;
			if (CraftingSlots[i].Quantity <= 0)
			{
				CraftingSlots[i].Clear();
			}
			BroadcastSlotChanged(CraftingInputStartIndex + i);
		}
	}
}

int32 UInventoryComponent::FindFirstEmptySlot() const
{
	// Prvo traži prazan slot u hotbaru (27-35) - Minecraft stil
	for (int32 i = HotbarStartIndex; i < TotalSlots; ++i)
	{
		if (Slots[i].IsEmpty())
		{
			return i;
		}
	}

	// Zatim traži u main inventory (0-26)
	for (int32 i = 0; i < HotbarStartIndex; ++i)
	{
		if (Slots[i].IsEmpty())
		{
			return i;
		}
	}

	return -1;
}

int32 UInventoryComponent::FindSlotWithItem(EItemType Type) const
{
	// Prvo traži u hotbaru (27-35)
	for (int32 i = HotbarStartIndex; i < TotalSlots; ++i)
	{
		if (Slots[i].ItemType == Type && Slots[i].Quantity > 0)
		{
			return i;
		}
	}

	// Zatim traži u main inventory (0-26)
	for (int32 i = 0; i < HotbarStartIndex; ++i)
	{
		if (Slots[i].ItemType == Type && Slots[i].Quantity > 0)
		{
			return i;
		}
	}

	return -1;
}

void UInventoryComponent::BroadcastSlotChanged(int32 SlotIndex)
{
	// Ulaz peci: kad igrac predmet uzme ili ga zamijeni drugom vrstom, taljenje
	// krece ispocetka (AbstractFurnaceBlockEntity.setItem). Promjena kolicine
	// iste vrste nista ne dira.
	if (SlotIndex == FurnaceInputIndex)
	{
		if (const FBlockEntity* Furnace = GetOpenFurnace())
		{
			const FInventorySlot& Input = Furnace->Slots[FFurnaceData::SlotInput];
			const EItemType Now = Input.IsEmpty() ? EItemType::None : Input.ItemType;
			if (Now == EItemType::None || Now != FurnaceInputShadow)
			{
				FurnaceWorld->ResetFurnaceCooking(ContainerPositions[0]);
			}
			FurnaceInputShadow = Now;
		}
	}

	if (SlotIndex == StonecutterInputIndex && bStonecutterOpen)
	{
		OnStonecutterInputChanged();
	}

	if (IsValidSlotIndex(SlotIndex))
	{
		OnSlotChanged.Broadcast(SlotIndex, GetSlot(SlotIndex));
	}
}

int32 UInventoryComponent::AddItem(EItemType Type, int32 Amount)
{
	if (Type == EItemType::None || Amount <= 0)
	{
		return 0;
	}

	int32 RemainingAmount = Amount;

	// Prvo probaj stackati na postojeće slotove s istim itemom
	// Prioritet: hotbar (27-35) pa main inventory (0-26)
	for (int32 i = HotbarStartIndex; i < TotalSlots && RemainingAmount > 0; ++i)
	{
		if (Slots[i].ItemType == Type)
		{
			Slots[i].Quantity += RemainingAmount;
			RemainingAmount = 0;
			BroadcastSlotChanged(i);
			break;
		}
	}

	// Ako nema u hotbaru, traži u main inventory
	for (int32 i = 0; i < HotbarStartIndex && RemainingAmount > 0; ++i)
	{
		if (Slots[i].ItemType == Type)
		{
			Slots[i].Quantity += RemainingAmount;
			RemainingAmount = 0;
			BroadcastSlotChanged(i);
			break;
		}
	}

	// Ako još ima ostatka, pronađi prazan slot (hotbar first)
	while (RemainingAmount > 0)
	{
		int32 EmptySlot = FindFirstEmptySlot();
		if (EmptySlot == -1)
		{
			// Nema više mjesta u inventoryu
			break;
		}

		Slots[EmptySlot].ItemType = Type;
		Slots[EmptySlot].Quantity = RemainingAmount;
		RemainingAmount = 0;
		BroadcastSlotChanged(EmptySlot);
	}

	return RemainingAmount;
}

int32 UInventoryComponent::AddItemInRange(EItemType Type, int32 Amount, int32 RangeStart, int32 RangeEndExclusive)
{
	if (Type == EItemType::None || Amount <= 0)
	{
		return 0;
	}

	// Merge u prvi slot istog tipa u rasponu (stack nije limitiran pa stane sve)
	for (int32 i = RangeStart; i < RangeEndExclusive; ++i)
	{
		if (Slots[i].ItemType == Type && Slots[i].Quantity > 0)
		{
			Slots[i].Quantity += Amount;
			BroadcastSlotChanged(i);
			return 0;
		}
	}

	// Inace prvi prazan slot u rasponu
	for (int32 i = RangeStart; i < RangeEndExclusive; ++i)
	{
		if (Slots[i].IsEmpty())
		{
			Slots[i].ItemType = Type;
			Slots[i].Quantity = Amount;
			BroadcastSlotChanged(i);
			return 0;
		}
	}

	// Nista nije stalo - nista nije ni mutirano
	return Amount;
}

void UInventoryComponent::SetActiveCraftingGridSize(int32 NewSize)
{
	NewSize = FMath::Clamp(NewSize, 2, MaxCraftingGridSize);
	if (NewSize == ActiveCraftingGridSize)
	{
		return;
	}

	// Grid je kompaktan po aktivnoj sirini pa se sadrzaj ne moze premapirati -
	// prije promjene velicine sve iteme vrati u inventar
	ReturnCraftingInputToInventory();

	ActiveCraftingGridSize = NewSize;
	UpdateCraftingOutput();

	UE_LOG(LogTemp, Log, TEXT("SetActiveCraftingGridSize: %d"), NewSize);
}

void UInventoryComponent::ReturnCraftingInputToInventory()
{
	for (int32 i = 0; i < MaxCraftingInputSize; ++i)
	{
		if (CraftingSlots[i].IsEmpty())
		{
			continue;
		}

		const int32 Leftover = AddItem(CraftingSlots[i].ItemType, CraftingSlots[i].Quantity);
		if (Leftover > 0)
		{
			// Inventar pun - dropaj ostatak pred igraca
			if (AActor* Owner = GetOwner())
			{
				AItemDrop::SpawnItemDrop(Owner, CraftingSlots[i].ItemType, Owner->GetActorLocation());
			}
		}

		CraftingSlots[i].Clear();
		BroadcastSlotChanged(CraftingInputStartIndex + i);
	}

	// Output je izveden iz inputa - ociscen input znaci prazan output
	FInventorySlot& OutputSlot = CraftingSlots[CraftingSlotToArrayIndex(CraftingOutputIndex)];
	if (!OutputSlot.IsEmpty())
	{
		OutputSlot.Clear();
		BroadcastSlotChanged(CraftingOutputIndex);
	}
	CurrentRecipe = nullptr;
}

int32 UInventoryComponent::RemoveItem(EItemType Type, int32 Amount)
{
	if (Type == EItemType::None || Amount <= 0)
	{
		return 0;
	}

	int32 TotalCount = GetItemCount(Type);
	if (TotalCount == 0)
	{
		return 0;
	}

	int32 AmountToRemove = FMath::Min(Amount, TotalCount);
	int32 RemainingToRemove = AmountToRemove;

	// Ukloni iz slotova koji sadrže ovaj item
	for (int32 i = 0; i < TotalSlots && RemainingToRemove > 0; ++i)
	{
		if (Slots[i].ItemType == Type)
		{
			int32 RemoveFromSlot = FMath::Min(RemainingToRemove, Slots[i].Quantity);
			Slots[i].Quantity -= RemoveFromSlot;
			RemainingToRemove -= RemoveFromSlot;

			if (Slots[i].Quantity <= 0)
			{
				Slots[i].Clear();
			}

			BroadcastSlotChanged(i);
		}
	}

	return AmountToRemove;
}

int32 UInventoryComponent::GetItemCount(EItemType Type) const
{
	if (Type == EItemType::None)
	{
		return 0;
	}

	int32 TotalCount = 0;
	for (const FInventorySlot& Slot : Slots)
	{
		if (Slot.ItemType == Type)
		{
			TotalCount += Slot.Quantity;
		}
	}
	return TotalCount;
}

bool UInventoryComponent::HasItem(EItemType Type, int32 Amount) const
{
	return GetItemCount(Type) >= Amount;
}

EBlockType UInventoryComponent::ItemTypeToBlockType(EItemType ItemType)
{
	// Dohvati registry - moramo koristiti GEngine jer smo u static funkciji
	UBlockRegistry* Registry = nullptr;
	if (GEngine && GEngine->GameViewport)
	{
		UWorld* World = GEngine->GameViewport->GetWorld();
		if (World)
		{
			Registry = UBlockRegistry::Get(World);
		}
	}

	if (Registry)
	{
		return Registry->GetBlockTypeForItem(ItemType);
	}

	// Fallback ako registry nije dostupan
	return EBlockType::Air;
}

EItemType UInventoryComponent::BlockTypeToItemType(EBlockType BlockType)
{
	// Dohvati registry - moramo koristiti GEngine jer smo u static funkciji
	UBlockRegistry* Registry = nullptr;
	if (GEngine && GEngine->GameViewport)
	{
		UWorld* World = GEngine->GameViewport->GetWorld();
		if (World)
		{
			Registry = UBlockRegistry::Get(World);
		}
	}

	if (Registry)
	{
		return Registry->GetItemTypeForBlock(BlockType);
	}

	// Fallback ako registry nije dostupan
	return EItemType::None;
}

bool UInventoryComponent::CanItemBePlaced(EItemType ItemType)
{
	// Dohvati registry - moramo koristiti GEngine jer smo u static funkciji
	UBlockRegistry* Registry = nullptr;
	if (GEngine && GEngine->GameViewport)
	{
		UWorld* World = GEngine->GameViewport->GetWorld();
		if (World)
		{
			Registry = UBlockRegistry::Get(World);
		}
	}

	if (Registry)
	{
		return Registry->CanItemBePlaced(ItemType);
	}

	// Fallback ako registry nije dostupan
	return false;
}

int32 UInventoryComponent::GetMaxStackSize(EItemType ItemType) const
{
	if (UBlockRegistry* Registry = UBlockRegistry::Get(GetOwner()))
	{
		return Registry->GetItemDefinitionCopy(ItemType).MaxStackSize;
	}

	// Fallback ako registry nije dostupan
	return 64;
}

FItemData UInventoryComponent::GetItemData(EItemType ItemType, UDataTable* ItemDataTable)
{
	if (!ItemDataTable)
	{
		return FItemData();
	}

	// Pretvori enum u string za Row Name
	FString RowName = UEnum::GetValueAsString(ItemType);
	// Ukloni "EItemType::" prefix ako postoji
	RowName.RemoveFromStart(TEXT("EItemType::"));

	FItemData* FoundRow = ItemDataTable->FindRow<FItemData>(FName(*RowName), TEXT("GetItemData"));
	if (FoundRow)
	{
		return *FoundRow;
	}

	return FItemData();
}

// ==================== Held Item API ====================

bool UInventoryComponent::TakeCraftingOutput()
{
	FInventorySlot* OutputSlot = &CraftingSlots[CraftingSlotToArrayIndex(CraftingOutputIndex)];

	if (OutputSlot->IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("TakeCraftingOutput FAILED: Output slot is empty"));
		return false;
	}

	if (HeldItem.IsEmpty())
	{
		// Prazna ruka - uzmi rezultat
		HeldItem = *OutputSlot;
		HeldItemSlotIndex = CraftingOutputIndex;
	}
	else
	{
		// Ruka s itemom - nadopuni samo isti tip i samo ako cijeli rezultat stane
		if (HeldItem.ItemType != OutputSlot->ItemType
			|| HeldItem.Quantity + OutputSlot->Quantity > GetMaxStackSize(HeldItem.ItemType))
		{
			return false;
		}
		HeldItem.Quantity += OutputSlot->Quantity;
	}

	OutputSlot->Clear();
	BroadcastSlotChanged(CraftingOutputIndex);

	// Potroši ingredijente prema trenutnom receptu
	ConsumeRecipeIngredients();

	// Ažuriraj output za sljedeći item
	UpdateCraftingOutput();

	UE_LOG(LogTemp, Log, TEXT("TakeCraftingOutput SUCCESS: %d u ruci"), HeldItem.Quantity);
	return true;
}

bool UInventoryComponent::PickUpItem(int32 SlotIndex)
{
	UE_LOG(LogTemp, Warning, TEXT("PickUpItem called with SlotIndex: %d"), SlotIndex);

	// Output slot: craftaj u ruku (radi i kad ruka vec drzi isti item)
	if (IsCraftingOutputSlot(SlotIndex))
	{
		return TakeCraftingOutput();
	}
	if (IsStonecutterResultSlot(SlotIndex))
	{
		return TakeStonecutterResult(/*bHalf=*/false);
	}

	// Ako već držimo item, ne možemo uzeti drugi
	if (!HeldItem.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("PickUpItem FAILED: Already holding item"));
		return false;
	}

	// Provjeri valjanost indexa
	if (!IsValidSlotIndex(SlotIndex))
	{
		UE_LOG(LogTemp, Warning, TEXT("PickUpItem FAILED: Invalid slot index %d"), SlotIndex);
		return false;
	}

	UE_LOG(LogTemp, Warning, TEXT("PickUpItem: IsCraftingSlot=%d"), IsCraftingSlotIndex(SlotIndex) ? 1 : 0);

	// Dohvati referencu na odgovarajući slot
	FInventorySlot* TargetSlot = FindSlotPtr(SlotIndex);

	// Ako je slot prazan, nema što uzeti
	if (TargetSlot->IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("PickUpItem FAILED: Slot %d is empty"), SlotIndex);
		return false;
	}

	// Uzmi item u ruku
	HeldItem = *TargetSlot;
	HeldItemSlotIndex = SlotIndex;

	// Isprazni slot
	TargetSlot->Clear();
	BroadcastSlotChanged(SlotIndex);

	// Ako je crafting input slot, ažuriraj output
	if (IsCraftingInputSlot(SlotIndex))
	{
		UpdateCraftingOutput();
	}

	UE_LOG(LogTemp, Warning, TEXT("PickUpItem SUCCESS: Picked up %d items from slot %d"), HeldItem.Quantity, SlotIndex);
	return true;
}

bool UInventoryComponent::PlaceItem(int32 SlotIndex)
{
	UE_LOG(LogTemp, Warning, TEXT("PlaceItem called with SlotIndex: %d"), SlotIndex);

	// Ako ne držimo ništa, nema što spustiti
	if (HeldItem.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("PlaceItem FAILED: Not holding any item"));
		return false;
	}

	// Provjeri valjanost indexa
	if (!IsValidSlotIndex(SlotIndex))
	{
		UE_LOG(LogTemp, Warning, TEXT("PlaceItem FAILED: Invalid slot index %d, IsCrafting=%d"), SlotIndex, IsCraftingSlotIndex(SlotIndex) ? 1 : 0);
		return false;
	}

	UE_LOG(LogTemp, Warning, TEXT("PlaceItem: Valid slot, IsCraftingSlot=%d"), IsCraftingSlotIndex(SlotIndex) ? 1 : 0);

	// Output slot ne prima iteme - klik punom rukom craftaj i nadopunjuje ruku
	if (IsCraftingOutputSlot(SlotIndex))
	{
		return TakeCraftingOutput();
	}

	// Ne dozvoli stavljanje u neaktivni crafting slot (npr. 3x3 slotovi dok je aktivan 2x2)
	if (IsCraftingSlotIndex(SlotIndex) && !IsCraftingInputSlot(SlotIndex))
	{
		UE_LOG(LogTemp, Warning, TEXT("PlaceItem FAILED: Crafting slot %d nije aktivan (grid %dx%d)"),
			SlotIndex, ActiveCraftingGridSize, ActiveCraftingGridSize);
		return false;
	}

	// Pec: iz polja rezultata se samo uzima, polje goriva prima samo gorivo
	if (SlotIndex == FurnaceResultIndex && GetOpenFurnace())
	{
		return TakeFurnaceResult();
	}
	if (IsStonecutterResultSlot(SlotIndex))
	{
		return TakeStonecutterResult(/*bHalf=*/false);
	}
	if (!CanPlaceInSlot(SlotIndex, HeldItem.ItemType))
	{
		return false;
	}

	// Dohvati referencu na odgovarajući slot
	FInventorySlot* TargetSlot = FindSlotPtr(SlotIndex);

	// Zauzeti slot ISTOG tipa: nadopuni do max stacka, ostatak ostaje u ruci
	if (!TargetSlot->IsEmpty() && TargetSlot->ItemType == HeldItem.ItemType)
	{
		const int32 Space = GetMaxStackSize(HeldItem.ItemType) - TargetSlot->Quantity;
		if (Space <= 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("PlaceItem FAILED: Slot %d is already full"), SlotIndex);
			return false;
		}

		const int32 Move = FMath::Min(Space, HeldItem.Quantity);
		TargetSlot->Quantity += Move;
		BroadcastSlotChanged(SlotIndex);

		HeldItem.Quantity -= Move;
		if (HeldItem.Quantity <= 0)
		{
			HeldItem.Clear();
			HeldItemSlotIndex = -1;
		}

		UE_LOG(LogTemp, Warning, TEXT("PlaceItem SUCCESS: Merged %d items into slot %d, %d left in hand"),
			Move, SlotIndex, HeldItem.Quantity);

		if (IsCraftingInputSlot(SlotIndex))
		{
			UpdateCraftingOutput();
		}

		return true;
	}

	// Zauzeti slot DRUGOG tipa: ne možemo spustiti (za sada - swap dolazi kasnije)
	if (!TargetSlot->IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("PlaceItem FAILED: Slot %d is not empty"), SlotIndex);
		return false;
	}

	// Spusti item u slot
	*TargetSlot = HeldItem;
	BroadcastSlotChanged(SlotIndex);

	UE_LOG(LogTemp, Warning, TEXT("PlaceItem SUCCESS: Placed item in slot %d"), SlotIndex);

	// Isprazni ruku
	HeldItem.Clear();
	HeldItemSlotIndex = -1;

	// Ako je crafting input slot, ažuriraj output
	if (IsCraftingInputSlot(SlotIndex))
	{
		UpdateCraftingOutput();
	}

	return true;
}

bool UInventoryComponent::PickUpHalf(int32 SlotIndex)
{
	// Ako već držimo item, ne možemo uzeti drugi
	if (!HeldItem.IsEmpty())
	{
		return false;
	}

	if (!IsValidSlotIndex(SlotIndex))
	{
		return false;
	}

	// Output slot drzi tocno jedan rezultat recepta - desni klik = craftaj
	// jednom, identicno punom pickupu (trosi sastojke i osvjezava output)
	if (IsCraftingOutputSlot(SlotIndex))
	{
		return PickUpItem(SlotIndex);
	}

	// Rezultat rezaca nije polje rezultata izrade: desni klik uzme polovicu, a rezanje svejedno trosi jedan predmet
	if (IsStonecutterResultSlot(SlotIndex))
	{
		return TakeStonecutterResult(/*bHalf=*/true);
	}

	FInventorySlot* TargetSlot = FindSlotPtr(SlotIndex);

	if (TargetSlot->IsEmpty())
	{
		return false;
	}

	// Uzmi vecu polovicu (ceil), ostatak ostaje u slotu
	const int32 Take = (TargetSlot->Quantity + 1) / 2;
	HeldItem.ItemType = TargetSlot->ItemType;
	HeldItem.Quantity = Take;
	HeldItemSlotIndex = SlotIndex;

	TargetSlot->Quantity -= Take;
	if (TargetSlot->Quantity <= 0)
	{
		TargetSlot->Clear();
	}
	BroadcastSlotChanged(SlotIndex);

	if (IsCraftingInputSlot(SlotIndex))
	{
		UpdateCraftingOutput();
	}

	return true;
}

bool UInventoryComponent::PlaceOne(int32 SlotIndex)
{
	// Output slot ne prima iteme - desni klik punom rukom craftaj kao i lijevi
	if (IsCraftingOutputSlot(SlotIndex))
	{
		return TakeCraftingOutput();
	}

	// Puna ruka na rezultatu rezaca: obje tipke uzimaju cijeli rezultat ako stane
	if (IsStonecutterResultSlot(SlotIndex))
	{
		return TakeStonecutterResult(/*bHalf=*/false);
	}

	return PlaceAmount(SlotIndex, 1);
}

bool UInventoryComponent::PlaceAmount(int32 SlotIndex, int32 Amount)
{
	// Ako ne držimo ništa, nema što spustiti
	if (HeldItem.IsEmpty() || Amount <= 0)
	{
		return false;
	}

	if (!IsValidSlotIndex(SlotIndex))
	{
		return false;
	}

	// Output slot ne prima iteme
	if (IsCraftingOutputSlot(SlotIndex))
	{
		return false;
	}

	// Ne dozvoli stavljanje u neaktivni crafting slot
	if (IsCraftingSlotIndex(SlotIndex) && !IsCraftingInputSlot(SlotIndex))
	{
		return false;
	}

	// Pec: polje rezultata ne prima nista, polje goriva samo gorivo
	if (!CanPlaceInSlot(SlotIndex, HeldItem.ItemType))
	{
		return false;
	}

	FInventorySlot* TargetSlot = FindSlotPtr(SlotIndex);

	if (!TargetSlot->IsEmpty() && TargetSlot->ItemType != HeldItem.ItemType)
	{
		// Drugi tip: no-op (swap ne postoji ni za lijevi klik - "swap dolazi kasnije")
		return false;
	}

	// Postuj max stack, isto kao merge u PlaceItem
	const int32 Space = GetMaxStackSize(HeldItem.ItemType) - (TargetSlot->IsEmpty() ? 0 : TargetSlot->Quantity);
	const int32 Move = FMath::Min3(Amount, HeldItem.Quantity, Space);
	if (Move <= 0)
	{
		return false;
	}

	if (TargetSlot->IsEmpty())
	{
		TargetSlot->ItemType = HeldItem.ItemType;
		TargetSlot->Quantity = 0;
	}
	TargetSlot->Quantity += Move;

	BroadcastSlotChanged(SlotIndex);

	HeldItem.Quantity -= Move;
	if (HeldItem.Quantity <= 0)
	{
		HeldItem.Clear();
		HeldItemSlotIndex = -1;
	}

	if (IsCraftingInputSlot(SlotIndex))
	{
		UpdateCraftingOutput();
	}

	return true;
}

int32 UInventoryComponent::CollectAll()
{
	if (HeldItem.IsEmpty())
	{
		return 0;
	}

	const int32 MaxStack = GetMaxStackSize(HeldItem.ItemType);

	// Redoslijed kao Minecraft izbornik: crafting grid, main, hotbar (output se preskace)
	TArray<int32> Order;
	for (int32 Index = ContainerSlotStartIndex; IsContainerSlotIndex(Index); ++Index)
	{
		// StonecutterMenu.canTakeItemForPickAll: iz rezultata rezaca se ne skuplja
		if (!IsStonecutterResultSlot(Index))
		{
			Order.Add(Index);
		}
	}
	for (int32 Index = CraftingInputStartIndex; Index < CraftingOutputIndex; ++Index)
	{
		if (IsCraftingInputSlot(Index))
		{
			Order.Add(Index);
		}
	}
	for (int32 Index = 0; Index < TotalSlots; ++Index)
	{
		Order.Add(Index);
	}

	int32 Collected = 0;
	bool bCraftingChanged = false;

	// Prolaz 0 preskace pune stackove, prolaz 1 uzima i njih
	for (int32 Pass = 0; Pass < 2 && HeldItem.Quantity < MaxStack; ++Pass)
	{
		for (const int32 Index : Order)
		{
			if (HeldItem.Quantity >= MaxStack)
			{
				break;
			}

			FInventorySlot& Source = *FindSlotPtr(Index);

			if (Source.IsEmpty() || Source.ItemType != HeldItem.ItemType
				|| (Pass == 0 && Source.Quantity >= MaxStack))
			{
				continue;
			}

			const int32 Take = FMath::Min(MaxStack - HeldItem.Quantity, Source.Quantity);
			Source.Quantity -= Take;
			if (Source.Quantity <= 0)
			{
				Source.Clear();
			}
			HeldItem.Quantity += Take;
			Collected += Take;
			BroadcastSlotChanged(Index);

			bCraftingChanged |= IsCraftingInputSlot(Index);
		}
	}

	if (bCraftingChanged)
	{
		UpdateCraftingOutput();
	}

	return Collected;
}

bool UInventoryComponent::QuickMove(int32 SlotIndex)
{
	// Quick-move radi samo praznom rukom
	if (IsHoldingItem())
	{
		return false;
	}

	if (!IsValidSlotIndex(SlotIndex))
	{
		return false;
	}

	// Output slot: craftaj koliko god sastojci i mjesto u inventaru dopustaju
	if (IsCraftingOutputSlot(SlotIndex))
	{
		FInventorySlot* OutputSlot = &CraftingSlots[CraftingSlotToArrayIndex(SlotIndex)];
		int32 CraftCount = 0;

		// Granica petlje stiti od recepta koji ne trosi sastojke
		constexpr int32 MaxCrafts = 64 * 9;
		while (!OutputSlot->IsEmpty() && CraftCount < MaxCrafts)
		{
			// AddItem je atomaran (merge uzima sve, inace prazan slot ili nista) -
			// ako nista nije stalo, ne trosi sastojke
			if (AddItem(OutputSlot->ItemType, OutputSlot->Quantity) > 0)
			{
				break;
			}

			OutputSlot->Clear();
			BroadcastSlotChanged(SlotIndex);

			ConsumeRecipeIngredients();
			UpdateCraftingOutput();
			++CraftCount;
		}

		return CraftCount > 0;
	}

	if (bStonecutterOpen && (IsContainerSlotIndex(SlotIndex) || SlotIndex < TotalSlots))
	{
		return QuickMoveStonecutter(SlotIndex);
	}

	// Polje skrinje ili bacve (ChestMenu.quickMoveStack): u igracev inventar od kraja, hotbar prvi
	if (IsContainerSlotIndex(SlotIndex) && !GetOpenFurnace())
	{
		FInventorySlot* SourceSlot = FindSlotPtr(SlotIndex);
		TArray<int32> Targets;
		for (int32 Index = TotalSlots - 1; Index >= 0; --Index)
		{
			Targets.Add(Index);
		}
		if (!SourceSlot || SourceSlot->IsEmpty() || !MoveItemStackTo(*SourceSlot, Targets))
		{
			return false;
		}
		BroadcastSlotChanged(SlotIndex);
		return true;
	}

	// Polje peci: predmet ide u inventar
	if (IsContainerSlotIndex(SlotIndex))
	{
		FInventorySlot* SourceSlot = FindSlotPtr(SlotIndex);
		if (!SourceSlot || SourceSlot->IsEmpty() || AddItem(SourceSlot->ItemType, SourceSlot->Quantity) > 0)
		{
			return false;
		}
		SourceSlot->Clear();
		BroadcastSlotChanged(SlotIndex);
		return true;
	}

	// Crafting input: vrati u inventar (hotbar-first, postojeca AddItem konvencija)
	if (IsCraftingSlotIndex(SlotIndex))
	{
		FInventorySlot* SourceSlot = &CraftingSlots[CraftingSlotToArrayIndex(SlotIndex)];
		if (SourceSlot->IsEmpty())
		{
			return false;
		}

		if (AddItem(SourceSlot->ItemType, SourceSlot->Quantity) > 0)
		{
			return false;
		}

		SourceSlot->Clear();
		BroadcastSlotChanged(SlotIndex);

		UpdateCraftingOutput();
		return true;
	}

	// Main inventory <-> hotbar
	FInventorySlot* SourceSlot = &Slots[SlotIndex];
	if (SourceSlot->IsEmpty())
	{
		return false;
	}

	// Otvorena skrinja ili bacva (ChestMenu.quickMoveStack): iz inventara u polja spremnika redom
	if (IsContainerSlotIndex(ContainerSlotStartIndex) && !GetOpenFurnace())
	{
		TArray<int32> Targets;
		for (int32 Index = ContainerSlotStartIndex; IsContainerSlotIndex(Index); ++Index)
		{
			Targets.Add(Index);
		}
		if (!MoveItemStackTo(*SourceSlot, Targets))
		{
			return false;
		}
		BroadcastSlotChanged(SlotIndex);
		return true;
	}

	// Otvorena pec (AbstractFurnaceMenu.quickMoveStack): predmet koji se moze
	// taliti ide na ulaz, inace gorivo ide u polje goriva. Ako u tom polju lezi
	// druga vrsta ili je puno, predmet ostaje gdje je.
	if (FBlockEntity* Furnace = GetOpenFurnace())
	{
		const EItemType Type = SourceSlot->ItemType;
		const AVoxelWorld* World = FurnaceWorld.Get();
		// AbstractFurnaceMenu.canSmelt: samo recepti vrste te peci (visoka pec blasting, dimilica smoking)
		const int32 TargetIndex = World->CanSmeltItem(Type, World->GetFurnaceRecipeType(ContainerPositions[0])) ? FurnaceInputIndex
			: World->GetFuelBurnTime(Type) > 0 ? FurnaceFuelIndex : INDEX_NONE;
		if (TargetIndex != INDEX_NONE)
		{
			FInventorySlot& Target = Furnace->Slots[TargetIndex - FurnaceSlotStartIndex];
			const int32 Present = Target.IsEmpty() ? 0 : Target.Quantity;
			const int32 Move = FMath::Min(GetMaxStackSize(Type) - Present, SourceSlot->Quantity);
			if ((Present > 0 && Target.ItemType != Type) || Move <= 0)
			{
				return false;
			}
			Target.ItemType = Type;
			Target.Quantity = Present + Move;
			SourceSlot->Quantity -= Move;
			if (SourceSlot->Quantity <= 0)
			{
				SourceSlot->Clear();
			}
			BroadcastSlotChanged(SlotIndex);
			BroadcastSlotChanged(TargetIndex);
			return true;
		}
	}

	const bool bFromMain = SlotIndex < HotbarStartIndex;
	const int32 RangeStart = bFromMain ? HotbarStartIndex : 0;
	const int32 RangeEnd = bFromMain ? TotalSlots : HotbarStartIndex;

	if (AddItemInRange(SourceSlot->ItemType, SourceSlot->Quantity, RangeStart, RangeEnd) > 0)
	{
		// Target raspon pun drugim tipovima - item ostaje gdje je
		return false;
	}

	SourceSlot->Clear();
	BroadcastSlotChanged(SlotIndex);
	return true;
}

bool UInventoryComponent::MoveItemStackTo(FInventorySlot& Source, const TArray<int32>& Targets)
{
	// AbstractContainerMenu.moveItemStackTo: hrpa koja se slaze prvo dopunjuje polja iste vrste,
	// pa ostatak ide cijeli u prvo prazno polje (najvise jedna hrpa)
	const int32 MaxStack = GetMaxStackSize(Source.ItemType);
	bool bMoved = false;
	if (MaxStack > 1)
	{
		for (const int32 Index : Targets)
		{
			FInventorySlot* Target = FindSlotPtr(Index);
			if (Source.IsEmpty())
			{
				break;
			}
			if (!Target || Target->IsEmpty() || Target->ItemType != Source.ItemType || Target->Quantity >= MaxStack)
			{
				continue;
			}
			const int32 Move = FMath::Min(MaxStack - Target->Quantity, Source.Quantity);
			Target->Quantity += Move;
			Source.Quantity -= Move;
			bMoved = true;
			BroadcastSlotChanged(Index);
		}
	}
	if (!Source.IsEmpty())
	{
		for (const int32 Index : Targets)
		{
			FInventorySlot* Target = FindSlotPtr(Index);
			if (Target && Target->IsEmpty() && CanPlaceInSlot(Index, Source.ItemType))
			{
				const int32 Move = FMath::Min(MaxStack, Source.Quantity);
				Target->ItemType = Source.ItemType;
				Target->Quantity = Move;
				Source.Quantity -= Move;
				bMoved = true;
				BroadcastSlotChanged(Index);
				break;
			}
		}
	}
	if (Source.Quantity <= 0)
	{
		Source.Clear();
	}
	return bMoved;
}

void UInventoryComponent::ReturnHeldItem()
{
	// Ako ne držimo ništa, nema što vratiti
	if (HeldItem.IsEmpty())
	{
		return;
	}

	// Predmet uzet iz spremnika ide u inventar, kao u Minecraftu pri zatvaranju prozora:
	// polje iz kojeg je uzet se u meduvremenu moglo napuniti
	if (HeldItemSlotIndex >= ContainerSlotStartIndex)
	{
		const int32 Leftover = AddItem(HeldItem.ItemType, HeldItem.Quantity);
		if (AActor* Owner = GetOwner())
		{
			for (int32 i = 0; i < Leftover; i++)
			{
				AItemDrop::SpawnItemDrop(Owner, HeldItem.ItemType, Owner->GetActorLocation());
			}
		}
		HeldItem.Clear();
		HeldItemSlotIndex = -1;
		return;
	}

	// Ako imamo valjan originalni slot, vrati tamo
	if (IsValidSlotIndex(HeldItemSlotIndex))
	{
		// Dohvati referencu na originalni slot
		FInventorySlot* OriginalSlot = nullptr;
		if (IsCraftingSlotIndex(HeldItemSlotIndex))
		{
			OriginalSlot = &CraftingSlots[CraftingSlotToArrayIndex(HeldItemSlotIndex)];
		}
		else
		{
			OriginalSlot = &Slots[HeldItemSlotIndex];
		}

		// Ako je originalni slot istog tipa (npr. nakon PickUpHalf), spoji natrag
		if (!OriginalSlot->IsEmpty() && OriginalSlot->ItemType == HeldItem.ItemType)
		{
			OriginalSlot->Quantity += HeldItem.Quantity;
			BroadcastSlotChanged(HeldItemSlotIndex);
		}
		// Ako je originalni slot sada zauzet drugim tipom, swap
		else if (!OriginalSlot->IsEmpty())
		{
			FInventorySlot TempSlot = *OriginalSlot;
			*OriginalSlot = HeldItem;
			BroadcastSlotChanged(HeldItemSlotIndex);

			// Pokušaj staviti swapani item negdje (samo u inventory, ne u crafting)
			int32 EmptySlot = FindFirstEmptySlot();
			if (EmptySlot != -1)
			{
				Slots[EmptySlot] = TempSlot;
				BroadcastSlotChanged(EmptySlot);
			}
			// Ako nema mjesta, item se gubi (edge case)
		}
		else
		{
			*OriginalSlot = HeldItem;
			BroadcastSlotChanged(HeldItemSlotIndex);
		}
	}
	else
	{
		// Nema originalni slot, pronađi bilo koji prazan (samo u inventory)
		int32 EmptySlot = FindFirstEmptySlot();
		if (EmptySlot != -1)
		{
			Slots[EmptySlot] = HeldItem;
			BroadcastSlotChanged(EmptySlot);
		}
		// Ako nema mjesta, item se gubi (edge case)
	}

	// Isprazni ruku
	HeldItem.Clear();
	HeldItemSlotIndex = -1;
}

// ==================== Rezac kamena ====================

void UInventoryComponent::OpenStonecutter(AVoxelWorld* World, FIntVector GridPosition)
{
	CloseContainer();
	FurnaceWorld = World;
	StonecutterPosition = GridPosition;
	bStonecutterOpen = World != nullptr;
	StonecutterSlots.Init(FInventorySlot(), 2);
	SelectedStonecutterRecipe = -1;
	StonecutterInputShadow = EItemType::None;
	LastStonecutterSoundTick = -1;
}

void UInventoryComponent::GetStonecutterRecipes(TArray<const FStonecutterRecipe*>& Out) const
{
	Out.Reset();
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	if (bStonecutterOpen && Recipes && !StonecutterSlots[0].IsEmpty())
	{
		Recipes->GetStonecutterRecipes(StonecutterSlots[0].ItemType, Out);
	}
}

bool UInventoryComponent::SelectStonecutterRecipe(int32 RecipeIndex)
{
	if (!bStonecutterOpen || RecipeIndex == SelectedStonecutterRecipe)
	{
		return false;
	}
	TArray<const FStonecutterRecipe*> Recipes;
	GetStonecutterRecipes(Recipes);
	if (Recipes.IsValidIndex(RecipeIndex))
	{
		SelectedStonecutterRecipe = RecipeIndex;
		SetupStonecutterResult();
	}
	return true;
}

void UInventoryComponent::OnStonecutterInputChanged()
{
	// Promjena kolicine iste vrste ne dira ni odabir ni rezultat
	const EItemType Now = StonecutterSlots[0].IsEmpty() ? EItemType::None : StonecutterSlots[0].ItemType;
	if (Now == StonecutterInputShadow)
	{
		return;
	}
	StonecutterInputShadow = Now;
	SelectedStonecutterRecipe = -1;
	StonecutterSlots[1].Clear();
	BroadcastSlotChanged(StonecutterResultIndex);
}

void UInventoryComponent::SetupStonecutterResult()
{
	TArray<const FStonecutterRecipe*> Recipes;
	GetStonecutterRecipes(Recipes);
	FInventorySlot& Result = StonecutterSlots[1];
	if (Recipes.IsValidIndex(SelectedStonecutterRecipe))
	{
		Result.ItemType = Recipes[SelectedStonecutterRecipe]->Result.ItemType;
		Result.Quantity = Recipes[SelectedStonecutterRecipe]->Result.Count;
	}
	else
	{
		Result.Clear();
	}
	BroadcastSlotChanged(StonecutterResultIndex);
}

bool UInventoryComponent::TakeStonecutterResult(bool bHalf)
{
	FInventorySlot& Result = StonecutterSlots[1];
	if (Result.IsEmpty())
	{
		return false;
	}

	// Slot.tryRemove: polje u koje se ne moze stavljati (allowModification false) punoj ruci daje samo cijeli rezultat
	int32 Take = Result.Quantity;
	if (HeldItem.IsEmpty())
	{
		Take = bHalf ? (Result.Quantity + 1) / 2 : Result.Quantity;
		HeldItem.ItemType = Result.ItemType;
		HeldItem.Quantity = Take;
		HeldItemSlotIndex = StonecutterResultIndex;
	}
	else
	{
		if (HeldItem.ItemType != Result.ItemType || GetMaxStackSize(HeldItem.ItemType) - HeldItem.Quantity < Result.Quantity)
		{
			return false;
		}
		HeldItem.Quantity += Take;
	}
	Result.Quantity -= Take;
	if (Result.Quantity <= 0)
	{
		Result.Clear();
	}
	BroadcastSlotChanged(StonecutterResultIndex);
	FinishStonecutterTake();
	return true;
}

void UInventoryComponent::FinishStonecutterTake()
{
	// inputSlot.remove(1); ako u ulazu jos ima predmeta, rezultat se postavi iznova (i preko ostatka u polju)
	FInventorySlot& Input = StonecutterSlots[0];
	if (!Input.IsEmpty())
	{
		Input.Quantity--;
		if (Input.Quantity <= 0)
		{
			Input.Clear();
		}
		BroadcastSlotChanged(StonecutterInputIndex);
		SetupStonecutterResult();
	}

	// Zvuk rezanja na bloku, najvise jednom po ticku
	AVoxelWorld* World = FurnaceWorld.Get();
	if (World && World->GetBlockTickCount() != LastStonecutterSoundTick)
	{
		LastStonecutterSoundTick = World->GetBlockTickCount();
		World->PlayEventSoundAt(StonecutterPosition, TEXT("ui.stonecutter.take_result"));
	}
}

bool UInventoryComponent::QuickMoveStonecutter(int32 SlotIndex)
{
	// Indeksi izbornika: 0 ulaz, 1 rezultat, 2-28 glavni inventar (nasi 0-26), 29-37 hotbar (nasi 27-35)
	const auto Range = [](int32 Start, int32 End, bool bReverse)
	{
		TArray<int32> Out;
		for (int32 Index = Start; Index < End; Index++)
		{
			Out.Add(Index);
		}
		if (bReverse)
		{
			Algo::Reverse(Out);
		}
		return Out;
	};

	// Rezultat: reze dok ima ulaza i dok rezultat stane, u inventar od kraja (hotbar prvi);
	// ostatak koji ne stane padne kraj igraca (quickMoveStack: player.drop za indeks 1)
	if (IsStonecutterResultSlot(SlotIndex))
	{
		FInventorySlot& Result = StonecutterSlots[1];
		const TArray<int32> Targets = Range(0, TotalSlots, /*bReverse=*/true);
		int32 Cuts = 0;
		while (!Result.IsEmpty() && Cuts < 64 * TotalSlots)
		{
			const EItemType Type = Result.ItemType;
			const int32 Before = Result.Quantity;
			MoveItemStackTo(Result, Targets);
			const int32 Left = Result.IsEmpty() ? 0 : Result.Quantity;
			if (Left == Before)
			{
				break;
			}
			Result.Clear();
			BroadcastSlotChanged(StonecutterResultIndex);
			FinishStonecutterTake();
			if (AActor* Owner = Left > 0 ? GetOwner() : nullptr)
			{
				for (int32 i = 0; i < Left; i++)
				{
					AItemDrop::SpawnItemDrop(Owner, Type, Owner->GetActorLocation());
				}
			}
			Cuts++;
			if (Result.ItemType != Type)
			{
				break;
			}
		}
		return Cuts > 0;
	}

	FInventorySlot* Source = FindSlotPtr(SlotIndex);
	if (!Source || Source->IsEmpty())
	{
		return false;
	}

	// Ulaz: u inventar od pocetka (glavni dio, pa hotbar). Iz inventara predmet koji rezac
	// prima ide samo u ulaz, a ostalo izmedu glavnog dijela i hotbara
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	TArray<int32> Targets;
	if (SlotIndex == StonecutterInputIndex)
	{
		Targets = Range(0, TotalSlots, false);
	}
	else if (Recipes && Recipes->IsStonecutterInput(Source->ItemType))
	{
		Targets = { StonecutterInputIndex };
	}
	else
	{
		Targets = SlotIndex < HotbarStartIndex ? Range(HotbarStartIndex, TotalSlots, false) : Range(0, HotbarStartIndex, false);
	}
	if (!MoveItemStackTo(*Source, Targets))
	{
		return false;
	}
	BroadcastSlotChanged(SlotIndex);
	return true;
}
