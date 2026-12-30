#include "FirstPersonPlayerController.h"
#include "MinecraftCloneSettings.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "InputMappingContext.h"
#include "FirstPersonCameraManager.h"
#include "BowComponent.h"
#include "ContainerScreenWidget.h"
#include "CraftingMenu.h"
#include "FurnaceScreenWidget.h"
#include "InventoryComponent.h"
#include "InventoryScreenWidget.h"
#include "SignEditScreenWidget.h"
#include "StonecutterScreenWidget.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"
#include "VoxelWorldSubsystem.h"
#include "MinecraftClone.h"

AFirstPersonPlayerController::AFirstPersonPlayerController()
{
	// Set the player camera manager class
	PlayerCameraManagerClass = AFirstPersonCameraManager::StaticClass();
}

void AFirstPersonPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// Ekrani su u vlasnistvu kontrolera: stvaraju se jednom, skriveni, a OpenMenu/CloseMenu im pale i gase vidljivost
	if (IsLocalPlayerController())
	{
		// Ekrani s WBP-om (inventar s mrezom 2x2, radni stol 3x3) su u postavkama; ostali se slazu u C++-u
		const UMinecraftCloneSettings* Settings = GetDefault<UMinecraftCloneSettings>();
		RegisterScreen(EMenuType::Inventory, UMinecraftCloneSettings::Load(Settings->InventoryScreenClass));
		RegisterScreen(EMenuType::Crafting, UMinecraftCloneSettings::Load(Settings->CraftingTableScreenClass));
		RegisterScreen(EMenuType::Furnace, UFurnaceScreenWidget::StaticClass());
		RegisterScreen(EMenuType::Chest, UContainerScreenWidget::StaticClass());
		RegisterScreen(EMenuType::Stonecutter, UStonecutterScreenWidget::StaticClass());
	}
}

void AFirstPersonPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Predmet iz ruke i polja prozora ne smiju nestati sa svijetom
	CloseMenu();
	Super::EndPlay(EndPlayReason);
}

void AFirstPersonPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	// Only add IMCs for local player controllers
	if (IsLocalPlayerController())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
		{
			for (UInputMappingContext* CurrentContext : DefaultMappingContexts)
			{
				Subsystem->AddMappingContext(CurrentContext, 0);
			}
		}
	}
}

void AFirstPersonPlayerController::SetInventoryInputMode(bool bInventoryMode)
{
	if (!IsLocalPlayerController()) return;

	UEnhancedInputLocalPlayerSubsystem* Subsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	if (!Subsystem) return;

	if (bInventoryMode)
	{
		// Ukloni gameplay IMC-ove
		for (UInputMappingContext* IMC : DefaultMappingContexts)
		{
			Subsystem->RemoveMappingContext(IMC);
		}
		// Dodaj inventory IMC-ove
		for (UInputMappingContext* IMC : InventoryMappingContexts)
		{
			Subsystem->AddMappingContext(IMC, 0);
		}
	}
	else
	{
		// Ukloni inventory IMC-ove
		for (UInputMappingContext* IMC : InventoryMappingContexts)
		{
			Subsystem->RemoveMappingContext(IMC);
		}
		// Vrati gameplay IMC-ove
		for (UInputMappingContext* IMC : DefaultMappingContexts)
		{
			Subsystem->AddMappingContext(IMC, 0);
		}
	}
}

// ==================== Prozori ====================

void AFirstPersonPlayerController::RegisterScreen(EMenuType Type, TSubclassOf<UInventoryScreenWidget> ScreenClass)
{
	const int32 Index = (int32)Type;
	if (Screens.Num() <= Index)
	{
		Screens.SetNum(Index + 1);
	}
	UInventoryScreenWidget* Screen = ScreenClass ? CreateWidget<UInventoryScreenWidget>(this, ScreenClass) : nullptr;
	if (Screen)
	{
		Screen->AddToViewport();
		Screen->InitializeScreen();
	}
	Screens[Index] = Screen;
}

UInventoryScreenWidget* AFirstPersonPlayerController::GetScreen(EMenuType Type) const
{
	return Screens.IsValidIndex((int32)Type) ? Screens[(int32)Type].Get() : nullptr;
}

UInventoryComponent* AFirstPersonPlayerController::GetMenuInventory() const
{
	const APawn* ControlledPawn = GetPawn();
	return ControlledPawn ? ControlledPawn->FindComponentByClass<UInventoryComponent>() : nullptr;
}

void AFirstPersonPlayerController::ToggleInventory()
{
	if (IsScreenOpen())
	{
		CloseMenu();
	}
	else if (UInventoryComponent* Inventory = GetMenuInventory())
	{
		OpenMenu(MakeShared<FInventoryMenu>(*Inventory));
	}
}

void AFirstPersonPlayerController::OpenMenu(const TSharedRef<FContainerMenu>& InMenu)
{
	// Prozor uzima desnu tipku: luk se opusti bez hica
	if (UBowComponent* Bow = GetPawn() ? GetPawn()->FindComponentByClass<UBowComponent>() : nullptr)
	{
		Bow->StopUsing();
	}
	if (IsScreenOpen())
	{
		CloseMenu();
	}

	Menu = InMenu;
	if (UInventoryScreenWidget* Widget = GetScreen(Menu->GetType()))
	{
		Widget->SetMenu(Menu);
		if (!Menu->GetTitle().IsEmpty())
		{
			Widget->SetTitle(Menu->GetTitle());
		}
		Widget->RefreshAll();
		Widget->SetVisibility(ESlateVisibility::Visible);
	}

	ApplyScreenInputMode(true);
	OnInventoryToggled.Broadcast(true);
}

void AFirstPersonPlayerController::OpenTextEdit(const FIntVector& Pos, bool bFront)
{
	AVoxelWorld* World = UVoxelWorldSubsystem::GetVoxelWorld(this);
	if (!World)
	{
		return;
	}
	if (IsScreenOpen())
	{
		CloseMenu();
	}

	SignEditScreen = CreateWidget<USignEditScreenWidget>(this, USignEditScreenWidget::StaticClass());
	if (!SignEditScreen)
	{
		return;
	}
	SignEditScreen->Open(World, Pos, bFront);
	SignEditScreen->OnCloseRequested.BindUObject(this, &AFirstPersonPlayerController::CloseMenu);
	SignEditScreen->AddToViewport(10);
	SignPos = Pos;

	ApplyScreenInputMode(true);
	// Tipkovnica ide samo prozoru: slova ne smiju pomicati igraca
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(SignEditScreen->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	OnInventoryToggled.Broadcast(true);
	UE_LOG(LogMinecraftClone, Log, TEXT("Interact: znak na (%d,%d,%d), strana %s"), Pos.X, Pos.Y, Pos.Z, bFront ? TEXT("prednja") : TEXT("straznja"));
}

void AFirstPersonPlayerController::CloseMenu()
{
	if (!IsScreenOpen())
	{
		return;
	}

	// Prozor znaka sprema tekst pri svakom zatvaranju (AbstractSignEditScreen.removed -> onDone)
	if (SignEditScreen)
	{
		SignEditScreen->Commit();
		SignEditScreen->RemoveFromParent();
		SignEditScreen = nullptr;
	}

	// Predmet iz ruke natrag, pa polja koja pripadaju prozoru (mreza za izradu, ulaz rezaca) igracu
	if (const TSharedPtr<FContainerMenu> Closed = MoveTemp(Menu))
	{
		Closed->Removed();
		if (UInventoryScreenWidget* Widget = GetScreen(Closed->GetType()))
		{
			Widget->SetVisibility(ESlateVisibility::Collapsed);
			Widget->SetMenu(nullptr);
		}
	}

	ApplyScreenInputMode(false);
	OnInventoryToggled.Broadcast(false);
}

void AFirstPersonPlayerController::ApplyScreenInputMode(bool bUIMode)
{
	// Swap IMC-ova
	SetInventoryInputMode(bUIMode);

	if (bUIMode)
	{
		// Pokaži kursor i omogući UI interakciju
		SetShowMouseCursor(true);
		FInputModeGameAndUI InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetHideCursorDuringCapture(false);
		SetInputMode(InputMode);
	}
	else
	{
		// Sakrij kursor i vrati na game-only input
		SetShowMouseCursor(false);
		SetInputMode(FInputModeGameOnly());
	}
}

void AFirstPersonPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	TickOpenScreenSafety();
}

void AFirstPersonPlayerController::TickOpenScreenSafety()
{
	AVoxelWorld* World = IsScreenOpen() ? UVoxelWorldSubsystem::GetVoxelWorld(this) : nullptr;
	if (!World)
	{
		return;
	}

	// SignBlockEntity.playerIsTooFarAwayToEdit: oci dalje od bloka nego doseg interakcije (4.5) + 4
	if (SignEditScreen)
	{
		FVector EyeLocation;
		FRotator EyeRotation;
		GetPlayerViewPoint(EyeLocation, EyeRotation);
		const FVector Center = World->GridToWorld(SignPos.X, SignPos.Y, SignPos.Z);
		const FBox Cell(Center - FVector(VoxelConstants::BlockSize * 0.5f), Center + FVector(VoxelConstants::BlockSize * 0.5f));
		if (FMath::Sqrt(Cell.ComputeSquaredDistanceToPoint(EyeLocation)) >= 8.5f * VoxelConstants::BlockSize)
		{
			CloseMenu();
		}
		return;
	}

	// AbstractContainerMenu.stillValid: blok prozora unisten (i druga polovica dvostruke skrinje)
	if (!Menu->StillValid())
	{
		CloseMenu();
		return;
	}

	// Igrac predaleko od bloka (knockback, pad)
	const TArray<FIntVector>& Positions = Menu->GetBlockPositions();
	if (!Positions.IsEmpty() && GetPawn())
	{
		const FIntVector& Pos = Positions[0];
		const FVector BlockCenter = World->GridToWorld(Pos.X, Pos.Y, Pos.Z) + FVector(VoxelConstants::BlockSize * 0.5f);
		if (FVector::Dist(GetPawn()->GetActorLocation(), BlockCenter) > ScreenAutoCloseDistance)
		{
			CloseMenu();
		}
	}
}
