#include "BowComponent.h"
#include "ArrowProjectile.h"
#include "BlockRegistry.h"
#include "FirstPersonArmComponent.h"
#include "FirstPersonCharacter.h"
#include "InventoryComponent.h"
#include "MinecraftClone.h"
#include "VoxelWorld.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "VoxelConstants.h"
#include "GameClockSubsystem.h"

UBowComponent::UBowComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	Random.Initialize(FMath::Rand());
}

void UBowComponent::SetVoxelWorld(AVoxelWorld* InVoxelWorld)
{
	VoxelWorld = InVoxelWorld;
}

bool UBowComponent::IsBow(const UObject* WorldContext, EItemType Item)
{
	const UBlockRegistry* Registry = Item != EItemType::None ? UBlockRegistry::Get(WorldContext) : nullptr;
	const FItemDefinition* Def = Registry ? Registry->GetItemDefinition(Item) : nullptr;
	return Def && Def->BowPower > 0.f;
}

float UBowComponent::GetPowerForTime(int32 Ticks)
{
	float Power = (float)Ticks / 20.f;
	Power = (Power * Power + Power * 2.f) / 3.f;
	return FMath::Min(Power, 1.f);
}

AFirstPersonCharacter* UBowComponent::GetCharacter() const
{
	return Cast<AFirstPersonCharacter>(GetOwner());
}

int32 UBowComponent::FindArrowSlot() const
{
	const AFirstPersonCharacter* Character = GetCharacter();
	const UInventoryComponent* Inventory = Character ? Character->GetInventoryComponent() : nullptr;
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Inventory || !Registry)
	{
		return INDEX_NONE;
	}
	// Player.getProjectile: Inventory od polja 0, a Minecraftova polja 0-8 su traka predmeta (kod nas 27-35), pa inventar
	TArray<int32> Order;
	for (int32 i = 0; i < UInventoryComponent::HotbarSize; i++)
	{
		Order.Add(UInventoryComponent::HotbarStartIndex + i);
	}
	for (int32 i = 0; i < UInventoryComponent::HotbarStartIndex; i++)
	{
		Order.Add(i);
	}
	for (const int32 Index : Order)
	{
		const FInventorySlot Slot = Inventory->GetSlot(Index);
		const FItemDefinition* Def = Slot.IsEmpty() ? nullptr : Registry->GetItemDefinition(Slot.ItemType);
		if (Def && Def->ArrowDamage > 0.f)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

bool UBowComponent::StartUsing(EItemType Bow)
{
	// BowItem.use: bez strijele luk se ne napinje (InteractionResult.FAIL)
	if (!IsBow(this, Bow) || FindArrowSlot() == INDEX_NONE)
	{
		return false;
	}
	bUsing = true;
	UsedItem = Bow;
	UseTicks = 0;
	UpdateHandPose();
	return true;
}

void UBowComponent::StopUsing()
{
	bUsing = false;
	UsedItem = EItemType::None;
	UseTicks = 0;
	UpdateHandPose();
}

void UBowComponent::BeginPlay()
{
	Super::BeginPlay();
	if (UGameClockSubsystem* Clock = UGameClockSubsystem::Get(this))
	{
		Clock->Register(EGameTickPhase::Entities, this, [this]() { StepUseTick(); });
	}
}

void UBowComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UGameClockSubsystem* Clock = UGameClockSubsystem::Get(this))
	{
		Clock->Unregister(this);
	}
	Super::EndPlay(EndPlayReason);
}

void UBowComponent::TickBow(EItemType HeldItem)
{
	if (!bUsing)
	{
		return;
	}
	// LivingEntity.updatingUsingItem: drugi predmet u ruci prekida koristenje bez hica
	if (HeldItem != UsedItem)
	{
		StopUsing();
		return;
	}
	UpdateHandPose();
}

void UBowComponent::StepUseTick()
{
	if (bUsing && ++UseTicks >= MaxUseTicks)
	{
		// Isteklo trajanje koristenja (completeUsingItem): luk ne puca
		StopUsing();
	}
}

void UBowComponent::UpdateHandPose()
{
	AFirstPersonCharacter* Character = GetCharacter();
	UFirstPersonArmComponent* Arm = Character ? Character->FindComponentByClass<UFirstPersonArmComponent>() : nullptr;
	if (!Arm)
	{
		return;
	}
	if (!bUsing)
	{
		Arm->SetUsePose(-1, 0.f);
		return;
	}
	// items/bow.json: range_dispatch po use_duration * 0.05 (sekunde napinjanja), pragovi 0.65 i 0.9
	const float Seconds = UseTicks * VoxelConstants::TickSeconds;
	const int32 Pose = Seconds >= 0.9f ? 2 : Seconds >= 0.65f ? 1 : 0;
	const UGameClockSubsystem* Clock = UGameClockSubsystem::Get(this);
	Arm->SetUsePose(Pose, UseTicks + (Clock ? Clock->GetPartialTick() : 0.f));
}

float UBowComponent::GetFieldOfViewModifier() const
{
	if (!bUsing)
	{
		return 1.f;
	}
	float F = (float)UseTicks / 20.f;
	F = F > 1.f ? 1.f : F * F;
	return 1.f - F * 0.15f;
}

AArrowProjectile* UBowComponent::ReleaseUsing()
{
	if (!bUsing)
	{
		return nullptr;
	}
	const EItemType Bow = UsedItem;
	const int32 Ticks = UseTicks;
	StopUsing();

	AFirstPersonCharacter* Character = GetCharacter();
	AVoxelWorld* World = VoxelWorld.Get();
	UInventoryComponent* Inventory = Character ? Character->GetInventoryComponent() : nullptr;
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FItemDefinition* BowDef = Registry ? Registry->GetItemDefinition(Bow) : nullptr;
	UCameraComponent* Camera = Character ? Character->GetFirstPersonCameraComponent() : nullptr;
	if (!World || !Inventory || !BowDef || !Camera)
	{
		return nullptr;
	}

	// BowItem.releaseUsing: jacina iz tickova napinjanja; ispod 0.1 nista se ne dogodi
	const float Power = GetPowerForTime(Ticks);
	if (Power < MinPower)
	{
		return nullptr;
	}
	const int32 ArrowSlot = FindArrowSlot();
	if (ArrowSlot == INDEX_NONE)
	{
		return nullptr;
	}
	const FInventorySlot Slot = Inventory->GetSlot(ArrowSlot);
	const EItemType ArrowItem = Slot.ItemType;

	// AbstractArrow(owner): tocka je visina ociju umanjena za 0.1; Projectile.shootFromRotation u smjeru pogleda,
	// brzina jacina * snaga luka (Minecraft 3), rasipanje 1.0, pa brzina strijelca (okomita samo kad nije na tlu)
	const double Block = VoxelConstants::BlockSize;
	const FVector Position = (Camera->GetComponentLocation() - World->GetActorLocation()) / Block - FVector(0.0, 0.0, 0.1);
	FVector Direction = Character->GetControlRotation().Vector();
	if (bInaccuracy)
	{
		// Projectile.getMovementToShoot: normalize + triangle(0, 0.0172275 * rasipanje) po osi
		const double Spread = 0.0172275 * 1.0;
		auto Triangle = [&]() { return Spread * (Random.GetFraction() - Random.GetFraction()); };
		Direction = Direction.GetSafeNormal() + FVector(Triangle(), Triangle(), Triangle());
	}
	FVector Velocity = Direction * (double)(Power * BowDef->BowPower);
	if (const UCharacterMovementComponent* Move = Character->GetCharacterMovement())
	{
		const FVector Own = Move->Velocity / Block / 20.0;
		Velocity += FVector(Own.X, Own.Y, Move->IsMovingOnGround() ? 0.0 : Own.Z);
	}
	const bool bCrit = Power == 1.f;
	AArrowProjectile* Arrow = AArrowProjectile::Launch(World, Character, ArrowItem, Position, Velocity, bCrit);

	// ProjectileWeaponItem.useAmmo: jedna strijela iz hrpe
	Inventory->SetSlot(ArrowSlot, Slot.Quantity > 1 ? ArrowItem : EItemType::None, Slot.Quantity - 1);

	// Zvuk hica: 1 / (slucajno * 0.4 + 1.2) + jacina * 0.5
	World->PlayEventSoundAtLocation(Character->GetActorLocation(), TEXT("entity.arrow.shoot"), 1.f,
		1.f / (Random.GetFraction() * 0.4f + 1.2f) + Power * 0.5f);

	LastShotPower = Power;
	LastShotVelocity = Velocity;
	UE_LOG(LogMinecraftClone, Log, TEXT("[BOW] hitac: %s, tickova %d, jacina %.3f, brzina %.3f bloka/tick%s"),
		*StaticEnum<EItemType>()->GetNameStringByValue((int64)Bow), Ticks, Power, Velocity.Size(), bCrit ? TEXT(", kriticna") : TEXT(""));
	return Arrow;
}
