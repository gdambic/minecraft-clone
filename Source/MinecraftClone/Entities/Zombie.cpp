#include "Zombie.h"
#include "HeadLookComponent.h"
#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BrainComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MinecraftClone.h"
#include "VoxelConstants.h"
#include "GameClockSubsystem.h"

namespace
{
	// Sve iz Minecraft 1.21.11 jara (Docs/PLAN_Zombie.md)

	// LivingEntity.updateWalkAnimation: cilj = min(pomak u blokovima * 4, 1),
	// WalkAnimationState.update: speed += (cilj - speed) * 0.4, position += speed
	constexpr float WalkTargetScale = 4.0f;
	constexpr float WalkSpeedLerp = 0.4f;

	// HumanoidModel.setupAnim: cos(walkPos * 0.6662)
	constexpr float WalkFrequency = 0.6662f;

	// LivingEntity.hurtDuration = 10 tickova crvenog tinta
	constexpr float HurtTintSeconds = 10 * VoxelConstants::TickSeconds;

	// SwingAnimation default: WHACK, 6 tickova
	constexpr float AttackSeconds = 6 * VoxelConstants::TickSeconds;

	// LivingEntity.tickDeath: entitet nestaje na deathTime = 20
	constexpr float DeathSeconds = 20 * VoxelConstants::TickSeconds;

	// Hitbox 0.6 x 1.95 bloka
	constexpr float CapsuleRadius = 30.0f;
	constexpr float CapsuleHalfHeight = 97.5f;

	// Sredina glave (glava je 24..32 px iznad tla, 1 px = 6.25 UU) iznad sredine kapsule
	constexpr float HeadCenterAboveCapsuleCenter = 28 * 6.25f - CapsuleHalfHeight;

	const FName TargetActorKeyName(TEXT("TargetActor"));
	const FName HurtAmountParam(TEXT("HurtAmount"));
}

AZombie::AZombie()
{
	EntityTypeId = TEXT("zombie");

	// Set Minecraft zombie default values
	MaxHealth = 20.0f;
	CurrentHealth = 20.0f;
	AttackDamage = 3.0f;
	AttackRange = 150.0f;        // 1.5 blocks
	AttackCooldown = 2.0f;       // 2 seconds between attacks
	DetectionRange = 3500.0f;    // 35 blocks
	LoseTargetRange = 4000.0f;   // 40 blocks
	WalkSpeed = 230.0f;          // Minecraft zombie speed
	WanderRadius = 500.0f;       // 5 blocks

	GetCapsuleComponent()->InitCapsuleSize(CapsuleRadius, CapsuleHalfHeight);
	GetCapsuleComponent()->SetCanEverAffectNavigation(false);
	GetCapsuleComponent()->bDynamicObstacle = false;

	// Skeletal mesh is set in Blueprint (BP_Zombie)
	// GetMesh() returns the inherited USkeletalMeshComponent from ACharacter
	if (GetMesh())
	{
		// SK_Zombie ima ishodiste na tlu i gleda prema +Y (kao mannequin)
		GetMesh()->SetRelativeLocationAndRotation(
			FVector(0.0f, 0.0f, -CapsuleHalfHeight), FRotator(0.0f, -90.0f, 0.0f));
		GetMesh()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		GetMesh()->SetCanEverAffectNavigation(false);
	}

	HeadLook = CreateDefaultSubobject<UHeadLookComponent>(TEXT("HeadLook"));
	HeadLook->HeadHeightOffset = HeadCenterAboveCapsuleCenter;
	// Kost glave je vec na vratu, kao pivot u Minecraftu
	HeadLook->HeadPivotOffset = FVector::ZeroVector;
}

void AZombie::BeginPlay()
{
	Super::BeginPlay();

	// Apply walk speed
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->MaxWalkSpeed = WalkSpeed;
	}

	LastTickLocation = GetActorLocation();

	if (GetMesh())
	{
		BodyMaterial = GetMesh()->CreateDynamicMaterialInstance(0);
	}

	// Minecraft hod se racuna po ticku (20 Hz); frame izmedu tickova
	// interpoliraju GetWalkAmount/GetWalkCycleTime kao Minecraftov renderer
	if (UGameClockSubsystem* Clock = UGameClockSubsystem::Get(this))
	{
		Clock->Register(EGameTickPhase::Entities, this, [this]() { StepWalkAnimation(); });
	}
}

void AZombie::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UGameClockSubsystem* Clock = UGameClockSubsystem::Get(this))
	{
		Clock->Unregister(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AZombie::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const float Now = GetWorld()->GetTimeSeconds();

	if (!bDead)
	{
		AActor* Target = FindTarget();
		bAggressive = Target != nullptr;
		HeadLook->SetForcedTarget(Target);
	}

	if (bIsAttacking && Now >= AttackEndTime)
	{
		OnAttackAnimationEnd();
	}

	// Minecraft: crveno dok traje ozljeda i cijelo vrijeme umiranja
	SetHurtTint((bDead || Now < HurtTintEndTime) ? 1.0f : 0.0f);
}

void AZombie::StepWalkAnimation()
{
	const FVector Location = GetActorLocation();
	const float MovedBlocks = FVector::Dist2D(Location, LastTickLocation) / VoxelConstants::BlockSize;
	LastTickLocation = Location;

	const float Target = FMath::Min(MovedBlocks * WalkTargetScale, 1.0f);
	WalkSpeedOld = WalkSpeed01;
	WalkSpeed01 += (Target - WalkSpeed01) * WalkSpeedLerp;
	WalkPos += WalkSpeed01;
}

float AZombie::GetPartialTick() const
{
	const UGameClockSubsystem* Clock = UGameClockSubsystem::Get(this);
	return Clock ? Clock->GetPartialTick() : 0.f;
}

float AZombie::GetWalkAmount() const
{
	// WalkAnimationState.speed(partialTick)
	const float Partial = GetPartialTick();
	return FMath::Lerp(WalkSpeedOld, WalkSpeed01, Partial);
}

float AZombie::GetWalkCycleTime() const
{
	// WalkAnimationState.position(partialTick) = position - speed * (1 - partialTick)
	const float Partial = GetPartialTick();
	const float Pos = WalkPos - WalkSpeed01 * (1.0f - Partial);
	const float Cycles = Pos * WalkFrequency / (2.0f * PI);
	return (Cycles - FMath::FloorToFloat(Cycles)) * WalkLoopSeconds;
}

AActor* AZombie::FindTarget() const
{
	const AAIController* AI = Cast<AAIController>(GetController());
	const UBlackboardComponent* Blackboard = AI ? AI->GetBlackboardComponent() : nullptr;
	return Blackboard ? Cast<AActor>(Blackboard->GetValueAsObject(TargetActorKeyName)) : nullptr;
}

void AZombie::SetHurtTint(float Amount)
{
	if (BodyMaterial && Amount != CurrentHurtTint)
	{
		BodyMaterial->SetScalarParameterValue(HurtAmountParam, Amount);
	}
	CurrentHurtTint = Amount;
}

void AZombie::PerformAttack()
{
	// Call base to update LastAttackTime
	Super::PerformAttack();

	// Trigger attack animation
	bIsAttacking = true;
	AttackEndTime = GetWorld()->GetTimeSeconds() + AttackSeconds;

	// Minecraft zamah krece i zavrsava bez pretapanja
	UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (Anim && AttackAnimation)
	{
		Anim->PlaySlotAnimationAsDynamicMontage(AttackAnimation, UpperBodySlot, 0.0f, 0.0f);
	}

	// Display HIT message on screen
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(
			-1,                    // Key (-1 = don't overwrite)
			1.0f,                  // Duration
			FColor::Red,           // Color
			TEXT("HIT!")           // Message
		);
	}

	// Udarac jos ne skida zdravlje igracu (Docs/BACKLOG.md): bit ce Player->Hurt(FDamageSource::MobAttack(this), AttackDamage)
}

void AZombie::OnAttackAnimationEnd()
{
	bIsAttacking = false;
}

bool AZombie::Hurt(const FDamageSource& Source, float Amount)
{
	const bool bCouldBeHurt = CanBeHurt();
	const bool bKilled = Super::Hurt(Source, Amount);
	if (bCouldBeHurt)
	{
		HurtTintEndTime = GetWorld()->GetTimeSeconds() + HurtTintSeconds;
	}
	return bKilled;
}

void AZombie::OnDeath()
{
	if (bDead)
	{
		return;
	}
	bDead = true;
	bAggressive = false;
	bIsAttacking = false;
	HeadLook->SetForcedTarget(nullptr);
	HeadLook->SetSuppressed(true);

	// Bez AI-a do kraja: mrtvi zombi samo pada i lezi. Knockback koji jos
	// traje zavrsava sam (EndKnockback bez kontrolera ne radi nista).
	if (AController* OldController = GetController())
	{
		if (const AAIController* AI = Cast<AAIController>(OldController))
		{
			if (UBrainComponent* Brain = AI->GetBrainComponent())
			{
				Brain->StopLogic(TEXT("Death"));
			}
		}
		OldController->UnPossess();
		OldController->Destroy();
	}

	// Igrac prolazi kroz lesinu i ne pogada je trace-om
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);

	UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (Anim && DeathAnimation)
	{
		if (UAnimMontage* Montage = Anim->PlaySlotAnimationAsDynamicMontage(
			DeathAnimation, FullBodySlot, 0.0f, 0.0f))
		{
			// Lezi na zadnjem frameu dok ga SetLifeSpan ne ukloni
			Montage->bEnableAutoBlendOut = false;
		}
	}

	UE_LOG(LogMinecraftClone, Log, TEXT("[ZOMBIE] %s umire, nestaje za %.2f s"), *GetName(), DeathSeconds);
	SetLifeSpan(DeathSeconds);
}
