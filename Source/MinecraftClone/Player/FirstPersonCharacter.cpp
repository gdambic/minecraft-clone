#include "FirstPersonCharacter.h"
#include "VoxelWorldSubsystem.h"
#include "BlockLightReceiverComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "InputActionValue.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MinecraftClone.h"
#include "BlockOutlineComponent.h"
#include "BlockMiningComponent.h"
#include "BlockInteractionComponent.h"
#include "BlockRegistry.h"
#include "InventoryComponent.h"
#include "FirstPersonPlayerController.h"
#include "InputCoreTypes.h"
#include "FirstPersonArmComponent.h"
#include "ItemDrop.h"
#include "MaceComponent.h"
#include "BowComponent.h"
#include "VoxelCharacterMovement.h"
#include "WorldTravelSubsystem.h"

AFirstPersonCharacter::AFirstPersonCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UVoxelCharacterMovement>(ACharacter::CharacterMovementComponentName))
{
	// Enable Tick
	PrimaryActorTick.bCanEverTick = true;

	SelectedItemIndex = 0;

	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(34.0f, 96.0f);

	// Create the Camera Component attached directly to capsule
	FirstPersonCameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCameraComponent->SetupAttachment(GetCapsuleComponent());
	FirstPersonCameraComponent->SetRelativeLocation(FVector(0.0f, 0.0f, 64.0f)); // Eye height
	FirstPersonCameraComponent->bUsePawnControlRotation = true;

	// Don't show the mesh (no visible body)
	GetMesh()->SetOwnerNoSee(true);
	GetMesh()->SetVisibility(false);

	// Configure character movement
	if (UVoxelCharacterMovement* VoxelMove = Cast<UVoxelCharacterMovement>(GetCharacterMovement()))
	{
		// Pod skele (ScaffoldingBlock.getCollisionShape), penjanje i kocenje u vodi vrijede za igraca
		VoxelMove->SetIsPlayer(true);
	}
	GetCharacterMovement()->BrakingDecelerationFalling = 1500.0f;
	GetCharacterMovement()->AirControl = 0.5f;
	// Minecraftov atribut step_height igraca je 0.6 bloka: na plocu i stepenicu se
	// zakorakne bez skoka, na punu kocku ne
	GetCharacterMovement()->MaxStepHeight = 60.0f;
	// Plivanje (Docs/PLAN_Water.md, faza 4): Minecraft tone ~1.6 bloka/s. Uz
	// kocenje vode 4.46 /s (AVoxelWaterVolume) tonjenje je g*(1-Buoyancy)/4.46,
	// pa 160 UU/s pri g=980 daje Buoyancy 0.27. Vodoravno ~2 bloka/s.
	GetCharacterMovement()->Buoyancy = 0.27f;
	GetCharacterMovement()->MaxSwimSpeed = 200.0f;
	// Izlaz na obalu: na povrsini je sredina na razini vode, a stopala ~1 blok
	// ispod nje. Kad lik izade iz vode s razmakom i W prema zidu,
	// UCharacterMovementComponent::CheckWaterJump ga odbaci s OutofWaterZ.
	// Default trazi pogled gore >11.25° (Minecraft ne trazi) i 420 UU/s (vrh
	// 90 UU, premalo za obalu Z=0); 520 UU/s digne stopala ~30 UU iznad bloka.
	GetCharacterMovement()->JumpOutOfWaterPitch = -90.0f;
	GetCharacterMovement()->OutofWaterZ = 520.0f;

	// Create inventory component
	InventoryComponent = CreateDefaultSubobject<UInventoryComponent>(TEXT("InventoryComponent"));

	// Create first person arm component
	FirstPersonArmComponent = CreateDefaultSubobject<UFirstPersonArmComponent>(TEXT("FirstPersonArmComponent"));

	// Meshevi ruke kao native komponente (prezive PIE izmjene svojstava);
	// mesh assete, materijale i transformacije postavlja FirstPersonArmComponent
	ArmMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FPArmMesh"));
	ArmMeshComponent->SetupAttachment(FirstPersonCameraComponent);

	HeldItemMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FPHeldItemMesh"));
	HeldItemMeshComponent->SetupAttachment(ArmMeshComponent);

	HeldSpriteMeshComponent = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("FPHeldSpriteMesh"));
	HeldSpriteMeshComponent->SetupAttachment(ArmMeshComponent);

	// Obrub stoji na bloku u svijetu, pa mu transform ne smije nasljedivati
	// igracev - attachment je tu samo zbog zivotnog ciklusa komponente.
	BlockOutlineComponent = CreateDefaultSubobject<UBlockOutlineComponent>(TEXT("BlockOutline"));
	BlockOutlineComponent->SetupAttachment(GetCapsuleComponent());
	BlockOutlineComponent->SetUsingAbsoluteLocation(true);
	BlockOutlineComponent->SetUsingAbsoluteRotation(true);
	BlockOutlineComponent->SetUsingAbsoluteScale(true);

	MiningComponent = CreateDefaultSubobject<UBlockMiningComponent>(TEXT("BlockMining"));

	InteractionComponent = CreateDefaultSubobject<UBlockInteractionComponent>(TEXT("BlockInteraction"));

	MaceComponent = CreateDefaultSubobject<UMaceComponent>(TEXT("Mace"));

	BowComponent = CreateDefaultSubobject<UBowComponent>(TEXT("Bow"));

	// Svjetlo baklje na ruci, predmetu u ruci i buzdovanu: svjetlina celije u kojoj su igracu oci
	CreateDefaultSubobject<UBlockLightReceiverComponent>(TEXT("BlockLightReceiver"));
}

bool AFirstPersonCharacter::Hurt(const FDamageSource& Source, float Amount)
{
	if (Health <= 0.0f || GetWorld()->GetTimeSeconds() - LastHurtTime < HurtImmunityTime)
	{
		return false;
	}
	LastHurtTime = GetWorld()->GetTimeSeconds();
	Health = FMath::Max(Health - Amount, 0.0f);
	UE_LOG(LogMinecraftClone, Log, TEXT("igrac: steta %.1f (vrsta %d), zdravlje %.1f od %.1f"), Amount, (int32)Source.Type, Health, MaxHealth);
	return false;
}

void AFirstPersonCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	// Set up action bindings
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		// Jumping
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &AFirstPersonCharacter::DoJumpStart);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &AFirstPersonCharacter::DoJumpEnd);

		// Moving
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AFirstPersonCharacter::MoveInput);

		// Looking/Aiming
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &AFirstPersonCharacter::LookInput);
		EnhancedInputComponent->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &AFirstPersonCharacter::LookInput);

		// Attack/Destroy
		EnhancedInputComponent->BindAction(AttackAction, ETriggerEvent::Started, this, &AFirstPersonCharacter::StartAttack);
		EnhancedInputComponent->BindAction(AttackAction, ETriggerEvent::Completed, this, &AFirstPersonCharacter::StopAttack);

		// Interact/Place Block
		EnhancedInputComponent->BindAction(InteractAction, ETriggerEvent::Started, this, &AFirstPersonCharacter::OnInteractPressed);
		EnhancedInputComponent->BindAction(InteractAction, ETriggerEvent::Completed, this, &AFirstPersonCharacter::OnInteractReleased);

		// Scroll Inventory
		if (ScrollAction)
		{
			EnhancedInputComponent->BindAction(ScrollAction, ETriggerEvent::Triggered, this, &AFirstPersonCharacter::ScrollInventory);
		}

		// Toggle Inventory (E tipka)
		if (ToggleInventoryAction)
		{
			EnhancedInputComponent->BindAction(ToggleInventoryAction, ETriggerEvent::Started, this, &AFirstPersonCharacter::ToggleInventory);
		}

		// Sprint (uvjet za sprint-hit knockback); Ctrl kao u Minecraftu
		if (SprintAction)
		{
			EnhancedInputComponent->BindAction(SprintAction, ETriggerEvent::Started, this, &AFirstPersonCharacter::StartSprint);
			EnhancedInputComponent->BindAction(SprintAction, ETriggerEvent::Completed, this, &AFirstPersonCharacter::StopSprint);
		}
		else
		{
			// Bez IA_Sprint asseta: Ctrl se vezuje legacy putem, pa sprint radi
			// odmah. Kad asset postoji i postavi se u BP, ova grana se ne izvodi.
			PlayerInputComponent->BindKey(EKeys::LeftControl, IE_Pressed, this, &AFirstPersonCharacter::StartSprint);
			PlayerInputComponent->BindKey(EKeys::LeftControl, IE_Released, this, &AFirstPersonCharacter::StopSprint);
		}

		// Shift: u letu spustanje (kasnije sneak na tlu); nema IA asseta
		PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Pressed, this, &AFirstPersonCharacter::StartDescend);
		PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Released, this, &AFirstPersonCharacter::StopDescend);
	}
	else
	{
		UE_LOG(LogMinecraftClone, Error, TEXT("'%s' Failed to find an Enhanced Input Component!"), *GetNameSafe(this));
	}
}

void AFirstPersonCharacter::MoveInput(const FInputActionValue& Value)
{
	FVector2D MovementVector = Value.Get<FVector2D>();
	DoMove(MovementVector.X, MovementVector.Y);
}

void AFirstPersonCharacter::LookInput(const FInputActionValue& Value)
{
	FVector2D LookAxisVector = Value.Get<FVector2D>();
	DoAim(LookAxisVector.X, LookAxisVector.Y);
}

void AFirstPersonCharacter::DoAim(float Yaw, float Pitch)
{
	if (GetController())
	{
		AddControllerYawInput(Yaw);
		AddControllerPitchInput(Pitch);
	}
}

void AFirstPersonCharacter::DoMove(float Right, float Forward)
{
	if (GetController())
	{
		// LocalPlayer.modifyInput: dok se luk napinje, unos kretanja je petina (UseEffects luka, speedMultiplier 0.2)
		const float UseMultiplier = BowComponent ? BowComponent->GetMoveInputMultiplier() : 1.f;
		AddMovementInput(GetActorRightVector(), Right * UseMultiplier);
		AddMovementInput(GetActorForwardVector(), Forward * UseMultiplier);
	}
}

UVoxelCharacterMovement* AFirstPersonCharacter::GetVoxelMovement() const
{
	return Cast<UVoxelCharacterMovement>(GetCharacterMovement());
}

void AFirstPersonCharacter::StartSprint()
{
	// UseEffects luka: canSprint = false dok se napinje
	UVoxelCharacterMovement* Move = GetVoxelMovement();
	if (Move && !(BowComponent && BowComponent->IsUsing()))
	{
		Move->SetSprinting(true);
	}
}

void AFirstPersonCharacter::StopSprint()
{
	if (UVoxelCharacterMovement* Move = GetVoxelMovement())
	{
		Move->SetSprinting(false);
	}
}

bool AFirstPersonCharacter::IsSprinting() const
{
	const UVoxelCharacterMovement* Move = GetVoxelMovement();
	return Move && Move->IsSprinting();
}

bool AFirstPersonCharacter::IsSecondaryUseActive() const
{
	const UVoxelCharacterMovement* Move = GetVoxelMovement();
	return Move && Move->IsDescendHeld();
}

void AFirstPersonCharacter::DoJumpStart()
{
	UVoxelCharacterMovement* Move = GetVoxelMovement();
	if (!Move)
	{
		return;
	}
	Move->SetJumpInput(true);

	// Vanilla: prvi pritisak pokrene prozor od 7 tickova, drugi unutar njega
	// prebaci let. U vodi se pritisci ne broje (plivanje gore).
	const bool bCanToggle = Move->CanToggleCreativeFlying();
	const double Now = GetWorld()->GetTimeSeconds();
	if (bCanToggle && LastJumpPressTime >= 0.0 && Now - LastJumpPressTime <= FlyToggleWindow)
	{
		LastJumpPressTime = -1.0;
		Move->SetCreativeFlying(!Move->IsCreativeFlying());
		return;
	}
	LastJumpPressTime = bCanToggle ? Now : -1.0;
	Jump();
}

void AFirstPersonCharacter::DoJumpEnd()
{
	if (UVoxelCharacterMovement* Move = GetVoxelMovement())
	{
		Move->SetJumpInput(false);
	}
	StopJumping();
}

void AFirstPersonCharacter::StartDescend()
{
	if (UVoxelCharacterMovement* Move = GetVoxelMovement())
	{
		Move->SetDescendInput(true);
	}
}

void AFirstPersonCharacter::StopDescend()
{
	if (UVoxelCharacterMovement* Move = GetVoxelMovement())
	{
		Move->SetDescendInput(false);
	}
}

void AFirstPersonCharacter::SimulateInput(ESimulatedInput Input, bool bPressed)
{
	switch (Input)
	{
	case ESimulatedInput::Jump:
		bPressed ? DoJumpStart() : DoJumpEnd();
		break;
	case ESimulatedInput::Descend:
		bPressed ? StartDescend() : StopDescend();
		break;
	case ESimulatedInput::Sprint:
		bPressed ? StartSprint() : StopSprint();
		break;
	case ESimulatedInput::Use:
		bPressed ? OnInteractPressed() : OnInteractReleased();
		break;
	case ESimulatedInput::MoveForward:
		TestMoveInput = bPressed ? FVector2D(0.f, 1.f) : FVector2D::ZeroVector;
		break;
	}
}

bool AFirstPersonCharacter::IsCreativeFlying() const
{
	const UVoxelCharacterMovement* Move = GetVoxelMovement();
	return Move && Move->IsCreativeFlying();
}

void AFirstPersonCharacter::SetCreativeFlying(bool bFly)
{
	if (UVoxelCharacterMovement* Move = GetVoxelMovement())
	{
		Move->SetCreativeFlying(bFly);
	}
}

void AFirstPersonCharacter::UpdateFlyFieldOfView(float DeltaTime)
{
	if (!FirstPersonCameraComponent || BaseFieldOfView <= 0.0f)
	{
		return;
	}
	// AbstractClientPlayer.getFieldOfViewModifier: x1.1 u letu; GameRenderer
	// mu se primice za pola razlike po ticku
	// Luk koji se napinje suzava vidno polje (isti getFieldOfViewModifier)
	const float Target = (IsCreativeFlying() ? 1.1f : 1.0f) * (BowComponent ? BowComponent->GetFieldOfViewModifier() : 1.f);
	FieldOfViewModifier = Target + (FieldOfViewModifier - Target) * FMath::Pow(0.5f, DeltaTime * 20.0f);
	FirstPersonCameraComponent->SetFieldOfView(BaseFieldOfView * FieldOfViewModifier);
}

void AFirstPersonCharacter::BeginPlay()
{
	AVoxelWorld* VoxelWorld = UVoxelWorldSubsystem::GetVoxelWorld(this);
	Registry = UBlockRegistry::Get(this);
	if (!VoxelWorld)
	{
		UE_LOG(LogMinecraftClone, Warning, TEXT("FirstPersonCharacter: VoxelWorld not found in scene!"));
	}
	if (MiningComponent)
	{
		MiningComponent->SetVoxelWorld(VoxelWorld);
	}
	if (MaceComponent)
	{
		MaceComponent->SetVoxelWorld(VoxelWorld);
	}
	if (BowComponent)
	{
		BowComponent->SetVoxelWorld(VoxelWorld);
	}

	// Prati promjene sadržaja slotova - ruka se mora osvježiti i kad se
	// odabrani slot isprazni/napuni bez promjene indeksa
	if (InventoryComponent)
	{
		InventoryComponent->OnSlotChanged.AddDynamic(this, &AFirstPersonCharacter::OnInventorySlotChanged);
	}

	// Igrac stigao iz drugog svijeta: inventar je onaj s kojim je otisao (Docs/PLAN_Stargate.md)
	TArray<FInventorySlot> CarriedSlots;
	int32 CarriedSelectedIndex = 0;
	UWorldTravelSubsystem* Travel = UWorldTravelSubsystem::Get(this);
	if (InventoryComponent && Travel && Travel->TakeCarriedInventory(CarriedSlots, CarriedSelectedIndex))
	{
		for (int32 Index = 0; Index < CarriedSlots.Num(); Index++)
		{
			InventoryComponent->SetSlot(Index, CarriedSlots[Index].ItemType, CarriedSlots[Index].Quantity);
		}
		SelectedItemIndex = CarriedSelectedIndex;
	}
	// Početni inventory - stavi iteme u hotbar (slotovi 27-35)
	else if (InventoryComponent)
	{
		// Slot 27 = hotbar pozicija 0 (Dirt)
		InventoryComponent->SetSlot(UInventoryComponent::HotbarStartIndex + 0, EItemType::Dirt, 10);
		// Slot 28 = hotbar pozicija 1 (Stone)
		InventoryComponent->SetSlot(UInventoryComponent::HotbarStartIndex + 1, EItemType::Stone, 10);
		// Slot 29 = hotbar pozicija 2 (OakLog)
		InventoryComponent->SetSlot(UInventoryComponent::HotbarStartIndex + 2, EItemType::OakLog, 10);
		// Slot 31 = hotbar pozicija 4 (DiamondSword) - za testiranje
		InventoryComponent->SetSlot(UInventoryComponent::HotbarStartIndex + 4, EItemType::DiamondSword, 1);
		// Slot 32 = hotbar pozicija 5 (Mace) - za testiranje
		InventoryComponent->SetSlot(UInventoryComponent::HotbarStartIndex + 5, EItemType::Mace, 1);
		// Stargateum za prsten vrata (Docs/PLAN_Stargate.md): 64 komada u prvom slobodnom polju hotbara
		for (int32 Slot = UInventoryComponent::HotbarStartIndex; Slot < UInventoryComponent::HotbarStartIndex + UInventoryComponent::HotbarSize; Slot++)
		{
			if (InventoryComponent->GetSlot(Slot).ItemType == EItemType::None)
			{
				InventoryComponent->SetSlot(Slot, EItemType::Stargateum, 64);
				break;
			}
		}
	}

	// WoodenSword se ne dobiva u startnom inventoryju nego kao drop u svijetu.
	// Odgodeno timerom: teren se generira u VoxelWorld::BeginPlay koji moze
	// doci NAKON characterovog BeginPlay - trace u ovom trenutku nema sto pogoditi.
	FTimerHandle SwordDropTimer;
	GetWorldTimerManager().SetTimer(SwordDropTimer, this,
		&AFirstPersonCharacter::SpawnStartingItemDrops, 0.2f, false);

	// Initialize first person arm with current held item
	if (FirstPersonArmComponent && InventoryComponent)
	{
		EItemType InitialItem = GetSelectedItemType();
		FirstPersonArmComponent->SetHeldItem(InitialItem);
	}

	if (FirstPersonCameraComponent)
	{
		BaseFieldOfView = FirstPersonCameraComponent->FieldOfView;
	}

	Super::BeginPlay();
}

void AFirstPersonCharacter::SpawnStartingItemDrops()
{
	// 2 bloka desno od igraca - 1 blok (100 UU) bi bio unutar auto-pickup
	// radiusa (150 UU) pa bi se mac pokupio odmah pri spawnu. Drop sam
	// padne na tlo vlastitom gravitacijom.
	const FVector SpawnLocation = GetActorLocation() + GetActorRightVector() * 200.0f;

	UE_LOG(LogVoxelPlayer, Log, TEXT("SpawnStartingSwordDrop: igrac na %s, drop na %s"),
		*GetActorLocation().ToCompactString(), *SpawnLocation.ToCompactString());

	AItemDrop::SpawnItemDrop(this, EItemType::WoodenSword, SpawnLocation);
	AItemDrop::SpawnItemDrop(this, EItemType::WoodenAxe, GetActorLocation() + GetActorRightVector() * 300.0f);
	AItemDrop::SpawnItemDrop(this, EItemType::WoodenPickaxe, GetActorLocation() + GetActorRightVector() * 400.0f);
}

void AFirstPersonCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// Blok pod nisanom, obris i kopanje
	if (InteractionComponent)
	{
		InteractionComponent->TickInteraction(DeltaTime);
	}

	UpdateFlyFieldOfView(DeltaTime);
	if (!TestMoveInput.IsZero())
	{
		DoMove(TestMoveInput.X, TestMoveInput.Y);
	}

	// U vodi skok ne radi (CanJump trazi tlo), pa drzanje skoka pliva prema gore
	const UVoxelCharacterMovement* Move = GetVoxelMovement();
	if (Move && Move->IsJumpHeld() && Move->IsSwimming())
	{
		AddMovementInput(FVector::UpVector, 1.f);
	}

	if (MaceComponent)
	{
		MaceComponent->TickMace(DeltaTime, GetSelectedItemType());
	}

	if (BowComponent)
	{
		BowComponent->TickBow(GetSelectedItemType());
		// Sprint koji je trajao prije napinjanja prestaje (LocalPlayer.aiStep: canSprint je false)
		if (BowComponent->IsUsing() && IsSprinting())
		{
			StopSprint();
		}
	}
}

void AFirstPersonCharacter::OnInteractPressed()
{
	if (InteractionComponent)
	{
		InteractionComponent->StartUseItem();
	}
}

void AFirstPersonCharacter::OnInteractReleased()
{
	if (InteractionComponent)
	{
		InteractionComponent->ReleaseUsingItem();
	}
}

void AFirstPersonCharacter::StartAttack()
{
	if (InteractionComponent)
	{
		InteractionComponent->StartAttack();
	}
}

void AFirstPersonCharacter::StopAttack()
{
	if (InteractionComponent)
	{
		InteractionComponent->StopAttack();
	}
}

void AFirstPersonCharacter::ScrollInventory(const FInputActionValue& Value)
{
	if (!InventoryComponent) return;

	float ScrollValue = Value.Get<float>();
	int32 OldIndex = SelectedItemIndex;

	if (ScrollValue > 0)
	{
		// Scroll gore = prema početku hotbara
		SelectedItemIndex--;
		if (SelectedItemIndex < 0)
		{
			SelectedItemIndex = UInventoryComponent::HotbarSize - 1; // Wrap na kraj (8)
		}
	}
	else if (ScrollValue < 0)
	{
		// Scroll dolje = prema kraju hotbara
		SelectedItemIndex++;
		if (SelectedItemIndex >= UInventoryComponent::HotbarSize)
		{
			SelectedItemIndex = 0; // Wrap na početak
		}
	}

	// Broadcast delegate ako se index promijenio
	if (OldIndex != SelectedItemIndex)
	{
		EItemType NewItemType = GetSelectedItemType();
		OnSelectedItemChanged.Broadcast(SelectedItemIndex, NewItemType);

		// Update first person arm held item display
		if (FirstPersonArmComponent)
		{
			FirstPersonArmComponent->SetHeldItem(NewItemType);
		}
	}
}

void AFirstPersonCharacter::OnInventorySlotChanged(int32 SlotIndex, FInventorySlot NewSlot)
{
	if (FirstPersonArmComponent &&
		SlotIndex == GetSelectedSlotIndex())
	{
		FirstPersonArmComponent->SetHeldItem(NewSlot.ItemType);
	}
}

EItemType AFirstPersonCharacter::GetSelectedItemType() const
{
	if (!InventoryComponent) return EItemType::None;

	return InventoryComponent->GetSlot(GetSelectedSlotIndex()).ItemType;
}

EBlockType AFirstPersonCharacter::GetSelectedBlockType() const
{
	EItemType SelectedItem = GetSelectedItemType();
	if (SelectedItem == EItemType::None) return EBlockType::Air;

	return Registry ? Registry->GetBlockTypeForItem(SelectedItem) : EBlockType::Air;
}

void AFirstPersonCharacter::ToggleInventory()
{
	if (AFirstPersonPlayerController* PC = Cast<AFirstPersonPlayerController>(GetController()))
	{
		PC->ToggleInventory();
	}
}
