#include "BlockInteractionComponent.h"
#include "VoxelWorldSubsystem.h"
#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "BlockBehavior.h"
#include "ItemBehavior.h"
#include "ItemComponents.h"
#include "FirstPersonCharacter.h"
#include "FirstPersonPlayerController.h"
#include "FirstPersonArmComponent.h"
#include "BlockOutlineComponent.h"
#include "BlockMiningComponent.h"
#include "BowComponent.h"
#include "InventoryComponent.h"
#include "CreatureBase.h"
#include "MobBase.h"
#include "CombatLibrary.h"
#include "MinecraftClone.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

const FIntVector UBlockInteractionComponent::OutlineHiddenPos(MIN_int32, MIN_int32, MIN_int32);

UBlockInteractionComponent::UBlockInteractionComponent()
{
	// Tick zove lik (TickInteraction), da redoslijed s kretanjem i kopanjem ostane isti
	PrimaryComponentTick.bCanEverTick = false;
}

void UBlockInteractionComponent::BeginPlay()
{
	Super::BeginPlay();
	VoxelWorld = UVoxelWorldSubsystem::GetVoxelWorld(this);
	Registry = UBlockRegistry::Get(this);
}

AFirstPersonCharacter* UBlockInteractionComponent::GetCharacter() const
{
	return Cast<AFirstPersonCharacter>(GetOwner());
}

void UBlockInteractionComponent::TickInteraction(float DeltaTime)
{
	Pick();

	// Kopanje: komponenta zna cilj (Pick) i drzi li se tipka (StartAttack/StopAttack); promjena predmeta u ruci
	// resetira progres
	AFirstPersonCharacter* Character = GetCharacter();
	UBlockMiningComponent* Mining = Character ? Character->GetMiningComponent() : nullptr;
	if (Mining && Mining->TickMining(DeltaTime, Character->GetSelectedItemType()))
	{
		// Blok je nestao pod obrubom - ugasi ga do sljedeceg Picka
		HideOutline();
	}
}

void UBlockInteractionComponent::Pick()
{
	AFirstPersonCharacter* Character = GetCharacter();
	const UCameraComponent* Camera = Character ? Character->GetFirstPersonCameraComponent() : nullptr;
	if (!Camera)
	{
		return;
	}

	const FVector Start = Camera->GetComponentLocation();
	const FVector End = Start + Camera->GetForwardVector() * BlockInteractionRange;
	FHitResult Hit;
	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(Character);
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, QueryParams);

	HitResult.bHit = false;
	HitResult.Normal = bHit ? FVector(Hit.ImpactNormal) : FVector::ZeroVector;
	if (bHit)
	{
		HitResult.Location = Hit.ImpactPoint;
		// Svijet su ISM instance: pogodak se prevede u polozaj i vrstu bloka
		FIntVector Pos;
		EBlockType Type;
		if (VoxelWorld && VoxelWorld->ResolveHitToGrid(Hit, Pos, Type))
		{
			HitResult.bHit = true;
			HitResult.Pos = Pos;
			HitResult.Type = Type;
		}
	}

	UBlockMiningComponent* Mining = Character->GetMiningComponent();
	if (HitResult.bHit)
	{
		ShowOutline(HitResult.Pos, HitResult.Type);
		if (Mining)
		{
			Mining->SetTarget(HitResult.Pos);
		}
	}
	else
	{
		HideOutline();
		if (Mining)
		{
			Mining->ClearTarget();
		}
	}
}

void UBlockInteractionComponent::ShowOutline(const FIntVector& Pos, EBlockType Type)
{
	AFirstPersonCharacter* Character = GetCharacter();
	UBlockOutlineComponent* Outline = Character ? Character->GetBlockOutlineComponent() : nullptr;
	if (!Outline || !VoxelWorld || Pos == OutlinePos)
	{
		return;
	}

	OutlinePos = Pos;
	Outline->SetOutlineBox(VoxelWorld->GetBlockOutlineBox(Type, VoxelWorld->GetBlockStateAt(Pos)));
	// Obris cvijeta prati nasumicni pomak modela (getShape s getOffset), obris trave ne
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	Outline->SetWorldLocation(VoxelWorld->GridToWorld(Pos.X, Pos.Y, Pos.Z)
		+ (Def && Def->bShapeOffset ? VoxelWorld->GetBlockOffset(*Def, Pos) : FVector::ZeroVector));
	Outline->SetVisibility(true);
}

void UBlockInteractionComponent::HideOutline()
{
	AFirstPersonCharacter* Character = GetCharacter();
	UBlockOutlineComponent* Outline = Character ? Character->GetBlockOutlineComponent() : nullptr;
	if (!Outline || OutlinePos == OutlineHiddenPos)
	{
		return;
	}

	OutlinePos = OutlineHiddenPos;
	Outline->SetVisibility(false);
}

void UBlockInteractionComponent::StartAttack()
{
	AFirstPersonCharacter* Character = GetCharacter();
	if (!Character)
	{
		return;
	}

	// Predmet koji napada sam (buzdovan, Terraria noMelee) preuzima lijevu tipku: ne kopa i ne udara melee
	const EItemType Held = Character->GetSelectedItemType();
	const FItemDefinition* HeldDef = Registry && Held != EItemType::None ? Registry->GetItemDefinition(Held) : nullptr;
	if (HeldDef && HeldDef->GetBehavior().StartAttack(*Character))
	{
		AttackingItem = Held;
		return;
	}

	// Zamah ruke na svaki pritisak
	if (UFirstPersonArmComponent* Arm = Character->GetFirstPersonArmComponent())
	{
		float Damage = 0.f;
		float Cooldown = 0.f;
		GetEquippedAttack(Damage, Cooldown);
		Arm->PlaySwingAnimation(Cooldown * 0.6f);
	}

	// Stvorenje u dosegu ima prednost pred blokom
	if (MeleeTrace() != nullptr)
	{
		PerformMeleeAttack();
		return;
	}

	if (UBlockMiningComponent* Mining = Character->GetMiningComponent())
	{
		Mining->StartMining();
	}
}

void UBlockInteractionComponent::StopAttack()
{
	AFirstPersonCharacter* Character = GetCharacter();
	if (!Character)
	{
		return;
	}

	// Napad predmeta zavrsava predmet koji ga je poceo, i kad je u ruci vec drugi
	const FItemDefinition* AttackingDef = Registry && AttackingItem != EItemType::None ? Registry->GetItemDefinition(AttackingItem) : nullptr;
	if (AttackingDef)
	{
		AttackingDef->GetBehavior().StopAttack(*Character);
	}
	AttackingItem = EItemType::None;

	// Pustena tipka resetira progres i brise pukotinu
	if (UBlockMiningComponent* Mining = Character->GetMiningComponent())
	{
		Mining->StopMining();
	}
}

void UBlockInteractionComponent::StartUseItem()
{
	AFirstPersonCharacter* Character = GetCharacter();
	UInventoryComponent* Inventory = Character ? Character->GetInventoryComponent() : nullptr;
	if (!VoxelWorld || !Inventory)
	{
		return;
	}
	// Minecraft.startUseItem: najprije klik na blok pod nisanom (useItemOn), pa Item.use u zrak (luk)
	if (HitResult.bHit && UseItemOnBlock())
	{
		return;
	}
	FInventorySlot Held = Inventory->GetSlot(Character->GetSelectedSlotIndex());
	const FItemDefinition* HeldDef = Registry && !Held.IsEmpty() ? Registry->GetItemDefinition(Held.ItemType) : nullptr;
	if (HeldDef)
	{
		HeldDef->GetBehavior().Use(*Character, Held);
	}
}

void UBlockInteractionComponent::ReleaseUsingItem()
{
	AFirstPersonCharacter* Character = GetCharacter();
	UBowComponent* Bow = Character ? Character->GetBowComponent() : nullptr;
	if (Bow && Bow->IsUsing())
	{
		Bow->ReleaseUsing();
	}
}

bool UBlockInteractionComponent::UseItemOnBlock()
{
	// Blok pod nisanom (useItemOn, pa useWithoutItem): prozor bloka (radni stol, pec, skrinja, rezac kamena), znak,
	// polica, gramofon, posuda, kompostiste, tegla, bundeva, zvono, poluga, gumb, vrata. Igrac koji drzi Shift i
	// predmet preskace blok (isSecondaryUseActive)
	AFirstPersonCharacter* Character = GetCharacter();
	UInventoryComponent* Inventory = Character->GetInventoryComponent();
	const UCameraComponent* Camera = Character->GetFirstPersonCameraComponent();
	const FVector LookDirection = Camera ? Camera->GetForwardVector() : Character->GetActorForwardVector();
	const FVector ClickLocation = (HitResult.Location - VoxelWorld->GetActorLocation()) / AVoxelWorld::BlockSize;
	const bool bSecondaryUse = Character->IsSecondaryUseActive();
	const int32 HeldIndex = Character->GetSelectedSlotIndex();
	FInventorySlot Held = Inventory->GetSlot(HeldIndex);
	const auto StoreHeld = [Inventory, HeldIndex](const FInventorySlot& Slot)
	{
		const FInventorySlot Old = Inventory->GetSlot(HeldIndex);
		if (Old.ItemType != Slot.ItemType || Old.Quantity != Slot.Quantity)
		{
			Inventory->SetSlot(HeldIndex, Slot.ItemType, Slot.Quantity);
		}
	};
	if (!(bSecondaryUse && !Held.IsEmpty()))
	{
		FBlockUseContext BlockContext;
		BlockContext.LookDirection = LookDirection;
		BlockContext.HitLocation = ClickLocation;
		BlockContext.HitNormal = HitResult.Normal;
		BlockContext.Player = Character;
		BlockContext.MenuOpener = Cast<AFirstPersonPlayerController>(Character->GetController());
		const bool bUsed = VoxelWorld->UseBlock(HitResult.Pos, Held, BlockContext);
		StoreHeld(Held);
		if (bUsed)
		{
			return true;
		}
	}

	// Item.useOn: ponasanje predmeta u ruci (sjekira, lopata, kostano brasno, sace, jaje, postavljanje bloka)
	const FItemDefinition* ItemDef = Registry && !Held.IsEmpty() ? Registry->GetItemDefinition(Held.ItemType) : nullptr;
	if (!ItemDef)
	{
		return false;
	}
	FItemUseOnContext Context;
	Context.ClickedPos = HitResult.Pos;
	Context.ClickedFace = HitResult.GetFace();
	Context.ClickLocation = ClickLocation;
	Context.LookDirection = LookDirection;
	Context.bSecondaryUse = bSecondaryUse;
	Context.Player = Character;
	const EItemType UsedItem = Held.ItemType;
	// Kliknuta trava se zamijeni (BlockPlaceContext), pa predmet zavrsi na njenom mjestu
	const FIntVector PlacedPos = VoxelWorld->GetPlacePosition(Context.ClickedPos, Context.ClickedFace, UsedItem);
	const EBlockUseResult Result = ItemDef->GetBehavior().UseOn(*VoxelWorld, Context, Held);
	if (Result == EBlockUseResult::Pass)
	{
		return false;
	}
	StoreHeld(Held);
	// SignItem.updateCustomBlockEntityTag: postavljen znak odmah otvara upis prednje strane
	if (Result == EBlockUseResult::Success && Registry->CanItemBePlaced(UsedItem) && VoxelWorld->GetSignData(PlacedPos))
	{
		if (AFirstPersonPlayerController* PC = Cast<AFirstPersonPlayerController>(Character->GetController()))
		{
			PC->OpenTextEdit(PlacedPos, true);
		}
	}
	return true;
}

// === UDARAC ===

ACreatureBase* UBlockInteractionComponent::MeleeTrace() const
{
	AFirstPersonCharacter* Character = GetCharacter();
	const UCameraComponent* Camera = Character ? Character->GetFirstPersonCameraComponent() : nullptr;
	if (!Camera)
	{
		return nullptr;
	}

	const FVector Start = Camera->GetComponentLocation();
	const FVector End = Start + Camera->GetForwardVector() * MeleeRange;
	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(Character);

	// Stvorenja su na kanalu Pawn
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Pawn, Params))
	{
		return Cast<ACreatureBase>(Hit.GetActor());
	}
	return nullptr;
}

void UBlockInteractionComponent::GetEquippedAttack(float& OutDamage, float& OutCooldown) const
{
	const AFirstPersonCharacter* Character = GetCharacter();
	const EItemType Held = Character ? Character->GetSelectedItemType() : EItemType::None;
	const FItemDefinition* Def = Registry && Held != EItemType::None ? Registry->GetItemDefinition(Held) : nullptr;
	OutDamage = Def ? Def->GetAttackDamage() : (float)ItemAttributes::PlayerBaseAttackDamage;
	const float AttackSpeed = Def ? Def->GetAttackSpeed() : (float)ItemAttributes::PlayerBaseAttackSpeed;
	OutCooldown = AttackSpeed > 0.f ? 1.f / AttackSpeed : 0.25f;
}

float UBlockInteractionComponent::CalculateDamageMultiplier(float CooldownProgress)
{
	// 0 % napunjenosti: 0.2, 50 %: 0.4, 100 %: 1.0
	const float ClampedProgress = FMath::Clamp(CooldownProgress, 0.0f, 1.0f);
	return 0.2f + FMath::Square(ClampedProgress) * 0.8f;
}

void UBlockInteractionComponent::PerformMeleeAttack()
{
	AFirstPersonCharacter* Character = GetCharacter();
	if (!Character)
	{
		return;
	}
	const float CurrentTime = GetWorld()->GetTimeSeconds();

	float Damage = 0.f;
	float Cooldown = 0.f;
	GetEquippedAttack(Damage, Cooldown);

	// Udarac prije isteka punjenja ne radi nista
	const float TimeSinceAttack = CurrentTime - LastAttackTime;
	if (TimeSinceAttack < Cooldown)
	{
		return;
	}

	// I promasaj i pogodak resetiraju punjenje
	ACreatureBase* Target = MeleeTrace();
	LastAttackTime = CurrentTime;
	if (!Target)
	{
		return;
	}

	// Vanilla: pogodak unutar prozora nepovredivosti (0.5 s) ne radi nista - ni stetu ni knockback
	if (!Target->CanBeHurt())
	{
		return;
	}

	const float CooldownProgress = FMath::Clamp(TimeSinceAttack / Cooldown, 0.0f, 1.0f);
	const float DamageMultiplier = CalculateDamageMultiplier(CooldownProgress);
	const float FinalDamage = Damage * DamageMultiplier;
	const bool bKilled = Target->Hurt(FDamageSource::PlayerAttack(Character), FinalDamage);

	if (UFirstPersonArmComponent* Arm = Character->GetFirstPersonArmComponent())
	{
		Arm->PlayHitSound();
	}

	// Knockback: osnovnih 0.4 bloka/tick + 0.5 za sprint-hit (vanilla zahtijeva
	// napunjen cooldown >= 84.8%); oruzje ga ne mijenja.
	const bool bSprintHit = Character->IsSprinting()
		&& CooldownProgress >= UCombatLibrary::SprintAttackChargeThreshold;

	float KnockbackStrength = UCombatLibrary::BaseKnockbackStrength;
	if (bSprintHit)
	{
		KnockbackStrength += UCombatLibrary::SprintKnockbackBonus;
	}

	// Smjer je yaw pogleda (vanilla sprint-knockback smjer), a ne razlika
	// pozicija - inace odbacivanje skrene kad je mob postrance u kapsuli
	FVector KnockbackDir = Character->GetControlRotation().Vector();
	KnockbackDir.Z = 0.0f;
	if (!KnockbackDir.Normalize())
	{
		KnockbackDir = UCombatLibrary::HorizontalDirection(Character, Target);
	}

	if (!bKilled)
	{
		Target->ReceiveKnockback(KnockbackDir, KnockbackStrength);
	}

	// Vanilla: sprint-hit napadacu pojede zalet i prekine sprint
	if (bSprintHit)
	{
		if (UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement())
		{
			MoveComp->Velocity.X *= UCombatLibrary::SprintAttackSelfSlowdown;
			MoveComp->Velocity.Y *= UCombatLibrary::SprintAttackSelfSlowdown;
		}
		Character->StopSprint();
	}

	// Pasivna stvorenja bjeze
	if (AMobBase* Mob = Cast<AMobBase>(Target))
	{
		Mob->OnDamageTaken(Character);
	}

	UE_LOG(LogMinecraftClone, Log,
		TEXT("Melee hit %s for %.1f damage (item: %s, multiplier: %.2f, knockback: %.2f b/t%s)"),
		*Target->GetName(),
		FinalDamage,
		*StaticEnum<EItemType>()->GetNameStringByValue((int64)Character->GetSelectedItemType()),
		DamageMultiplier,
		KnockbackStrength,
		bSprintHit ? TEXT(", sprint") : TEXT(""));
}
