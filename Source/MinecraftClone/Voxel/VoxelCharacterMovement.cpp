#include "VoxelCharacterMovement.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "VoxelConstants.h"

namespace
{
	// Vanilla po ticku (20/s): vodoravna brzina x0.91 (LivingEntity.travelInAir),
	// okomita x0.6 (Player.travel u letu). Kao potencija s 20*dt brzina prati
	// istu krivulju neovisno o broju frameova.
	constexpr float HorizontalDragPerTick = 0.91f;
	constexpr float VerticalDragPerTick = 0.6f;

	// LivingEntity.travel: gravitacija 0.08 i otpor 0.98 po ticku; zadano trenje bloka 0.6
	constexpr double Gravity = 0.08;
	constexpr double VerticalDrag = 0.98;
	constexpr float DefaultFriction = 0.6f;

	// WebBlock.entityInside -> Entity.makeStuckInBlock: pomak se mnozi s (0.25, 0.05, 0.25), a brzina se ponisti
	constexpr float WebHorizontal = 0.25f;
	constexpr float WebVertical = 0.05f;
	// U zraku lik ubrzava s flyingSpeed 0.02 umjesto brzine hoda 0.1 (igrac; sprint mijenja oboje jednako)
	constexpr float AirAccelerationRatio = 0.2f;
	// Pad u paucini: brzina iz mirovanja (0 - 0.08) * 0.98 puta 0.05 = 0.00392 bloka/tick = 7.84 UU/s
	constexpr float WebFallSpeed = (float)(Gravity * VerticalDrag) * WebVertical * VoxelConstants::TicksPerSecond * VoxelConstants::BlockSize;
}

float UVoxelCharacterMovement::SlimeStepFactor()
{
	// Stojeci lik: brzina b se odbije u +b, pa gravitacija daje (b - 0.08) * 0.98 = -b -> b = 0.08 * 0.98 / 1.98
	const double StandingVY = Gravity * VerticalDrag / (1.0 + VerticalDrag);
	return (float)(0.4 + StandingVY * 0.2);
}

float UVoxelCharacterMovement::MinecraftGroundSpeedRatio(float Friction, bool bSlimeStep, float* OutRetention)
{
	// Obican blok: K = 0.546, A = 1: pomak po ticku tezi A / (1 - K); to je brzina hoda u igri
	const float DefaultRetention = DefaultFriction * HorizontalDragPerTick;
	const float Retention = Friction * HorizontalDragPerTick * (bSlimeStep ? SlimeStepFactor() : 1.f);
	const float Acceleration = 0.216f / (Friction * Friction * Friction);
	if (OutRetention)
	{
		*OutRetention = Retention;
	}
	return Acceleration * (1.f - DefaultRetention) / (1.f - Retention);
}

float UVoxelCharacterMovement::MinecraftSlimeBounceHeight(float FallBlocks)
{
	// Pad od mirovanja: svaki tick pomak za v, pa v = (v - 0.08) * 0.98; sudar u ticku u kojem pomak dosegne pod
	double V = 0.0;
	double Fallen = 0.0;
	for (int32 Tick = 0; Tick < 100000; Tick++)
	{
		V = (V - Gravity) * VerticalDrag;
		if (Fallen - V >= FallBlocks)
		{
			break;
		}
		Fallen -= V;
	}
	// bounceUp: brzina se obrne, pa u istom ticku gravitacija i otpor
	double Up = -V;
	double Rise = 0.0;
	for (int32 Tick = 0; Tick < 100000; Tick++)
	{
		Up = (Up - Gravity) * VerticalDrag;
		if (Up <= 0.0)
		{
			break;
		}
		Rise += Up;
	}
	return (float)Rise;
}

AVoxelWorld* UVoxelCharacterMovement::FindVoxelWorld() const
{
	if (!VoxelWorld.IsValid())
	{
		for (TActorIterator<AVoxelWorld> It(GetWorld()); It; ++It)
		{
			VoxelWorld = *It;
			break;
		}
	}
	return VoxelWorld.Get();
}

const FBlockDefinition* UVoxelCharacterMovement::GetBlockUnder(const FHitResult& FloorHit) const
{
	AVoxelWorld* World = FindVoxelWorld();
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!World || !Registry || !FloorHit.bBlockingHit || !UpdatedComponent)
	{
		return nullptr;
	}
	// Tocka pogotka moze lezati na rubu dviju celija: pomak od 1 UU prema sredini lika i ispod povrsine
	FVector Point = FloorHit.ImpactPoint;
	const FVector ToCenter = FVector(UpdatedComponent->GetComponentLocation() - Point).GetSafeNormal2D();
	Point += ToCenter + FVector(0.f, 0.f, -1.f);
	const EBlockType Type = World->GetBlockTypeAt(World->WorldToGridPublic(Point));
	return Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
}

FVector UVoxelCharacterMovement::GetMoveInput() const
{
	const float MaxAccel = FMath::Max(GetMaxAcceleration(), KINDA_SMALL_NUMBER);
	FVector Input = FVector(Acceleration.X, Acceleration.Y, 0.f) / MaxAccel;
	if (Input.IsNearlyZero() && bHasRequestedVelocity)
	{
		Input = FVector(RequestedVelocity.X, RequestedVelocity.Y, 0.f) / FMath::Max(GetMaxSpeed(), KINDA_SMALL_NUMBER);
	}
	return Input.GetClampedToMaxSize(1.f);
}

bool UVoxelCharacterMovement::IsInCobweb() const
{
	AVoxelWorld* World = FindVoxelWorld();
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!World || !Registry || !UpdatedComponent)
	{
		return false;
	}
	// Entity.checkInsideBlocks: kutija lika smanjena za 1e-5 bloka
	const FBox Box = UpdatedComponent->Bounds.GetBox().ExpandBy(-0.001);
	const FIntVector Min = World->WorldToGridPublic(Box.Min);
	const FIntVector Max = World->WorldToGridPublic(Box.Max);
	for (int32 X = Min.X; X <= Max.X; X++)
	{
		for (int32 Y = Min.Y; Y <= Max.Y; Y++)
		{
			for (int32 Z = Min.Z; Z <= Max.Z; Z++)
			{
				const EBlockType Type = World->GetBlockTypeAt(FIntVector(X, Y, Z));
				const FBlockDefinition* Def = Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
				if (Def && Def->Behavior == EBlockBehavior::Cobweb)
				{
					return true;
				}
			}
		}
	}
	return false;
}

void UVoxelCharacterMovement::SetCreativeFlyInput(bool bUp, bool bDown, bool bSprint)
{
	bFlyUp = bUp;
	bFlyDown = bDown;
	bFlySprint = bSprint;
}

void UVoxelCharacterMovement::CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration)
{
	if (MovementMode == MOVE_Flying && bClimbing && !bCreativeFlying && !HasAnimRootMotion())
	{
		// Vodoravno kao hod, svaka os ogranicena na +-0.15 bloka/tick (Mth.clamp po x i z)
		const float MaxAccel = FMath::Max(GetMaxAcceleration(), KINDA_SMALL_NUMBER);
		const FVector Input = (FVector(Acceleration.X, Acceleration.Y, 0.f) / MaxAccel).GetClampedToMaxSize(1.f);
		Velocity.X = FMath::Clamp(Input.X * MaxWalkSpeed, -ClimbMaxSpeed, ClimbMaxSpeed);
		Velocity.Y = FMath::Clamp(Input.Y * MaxWalkSpeed, -ClimbMaxSpeed, ClimbMaxSpeed);
		// Guranje u zid ili skok: dizanje; inace gravitacija do -0.15 bloka/tick; Shift drzi na mjestu
		if (bFlyUp || bHorizontalCollision)
		{
			Velocity.Z = ClimbUpSpeed;
		}
		else
		{
			Velocity.Z = FMath::Max(Velocity.Z + GetGravityZ() * DeltaTime, -ClimbMaxSpeed);
			// isSuppressingSlidingDownLadder ne vrijedi u skeli: uz Shift se kroz nju spusta
			if (bFlyDown && !bClimbingScaffolding)
			{
				Velocity.Z = FMath::Max(Velocity.Z, 0.f);
			}
		}
		ClimbWantedVelocity = Velocity;
		return;
	}
	const bool bRootMotion = HasAnimRootMotion() || CurrentRootMotion.HasOverrideVelocity();
	if ((MovementMode == MOVE_Walking || MovementMode == MOVE_Falling) && !bRootMotion)
	{
		const bool bGround = MovementMode == MOVE_Walking;
		const FBlockDefinition* Under = bGround ? GetBlockUnder(CurrentFloor.HitResult) : nullptr;
		const float BlockFriction = Under ? Under->Friction : DefaultFriction;
		// SlimeBlock.stepOn ne vrijedi uz Shift (isSteppingCarefully)
		const bool bSlimeStep = Under && Under->Behavior == EBlockBehavior::Slime && !bFlyDown;
		if (IsInCobweb())
		{
			// Brzina se svaki tick ponisti: pomak je ubrzanje jednog ticka (na tlu A, u zraku flyingSpeed) puta 0.25
			const float Accel = bGround ? 0.216f / (BlockFriction * BlockFriction * BlockFriction) : AirAccelerationRatio;
			const FVector Target = GetMoveInput() * GetMaxSpeed() * Accel * (1.f - DefaultFriction * HorizontalDragPerTick) * WebHorizontal;
			Velocity.X = Target.X;
			Velocity.Y = Target.Y;
			return;
		}
		if (bGround && (bSlimeStep || !FMath::IsNearlyEqual(BlockFriction, DefaultFriction)))
		{
			// LivingEntity.travel po ticku: pomak = v + A, nova brzina = pomak * K -> pomak tezi A / (1 - K)
			float Retention = 0.f;
			const float Ratio = MinecraftGroundSpeedRatio(BlockFriction, bSlimeStep, &Retention);
			const FVector Target = GetMoveInput() * GetMaxSpeed() * Ratio;
			const float Keep = FMath::Pow(Retention, DeltaTime * VoxelConstants::TicksPerSecond);
			Velocity.X = Target.X + (Velocity.X - Target.X) * Keep;
			Velocity.Y = Target.Y + (Velocity.Y - Target.Y) * Keep;
			return;
		}
	}
	if (MovementMode != MOVE_Flying || !bCreativeFlying || bRootMotion)
	{
		Super::CalcVelocity(DeltaTime, Friction, bFluid, BrakingDeceleration);
		return;
	}

	// Acceleration je input skaliran na MaxAcceleration; vodoravni dio je WASD
	const float MaxAccel = FMath::Max(GetMaxAcceleration(), KINDA_SMALL_NUMBER);
	const FVector Input = (FVector(Acceleration.X, Acceleration.Y, 0.f) / MaxAccel).GetClampedToMaxSize(1.f);
	const float Speed = CreativeFlySpeed * (bFlySprint ? CreativeFlySprintMultiplier : 1.f);
	const FVector TargetXY = Input * Speed;

	// Skok i Shift zajedno se ponistavaju (LocalPlayer.aiStep)
	const float VerticalInput = (bFlyUp ? 1.f : 0.f) - (bFlyDown ? 1.f : 0.f);
	const float TargetZ = VerticalInput * CreativeFlyVerticalSpeed;

	const float Ticks = DeltaTime * VoxelConstants::TicksPerSecond;
	const float HorizontalKeep = FMath::Pow(HorizontalDragPerTick, Ticks);
	const float VerticalKeep = FMath::Pow(VerticalDragPerTick, Ticks);

	Velocity.X = TargetXY.X + (Velocity.X - TargetXY.X) * HorizontalKeep;
	Velocity.Y = TargetXY.Y + (Velocity.Y - TargetXY.Y) * HorizontalKeep;
	Velocity.Z = TargetZ + (Velocity.Z - TargetZ) * VerticalKeep;
	if (IsInCobweb())
	{
		// Brzina se svaki tick ponisti, pa je pomak samo ubrzanje jednog ticka: vodoravno 0.05 * 0.98 (stalna brzina
		// leta je to / 0.09), okomito 0.15 (stalna 0.375), puta pomak u paucini
		Velocity.X = TargetXY.X * (1.f - HorizontalDragPerTick) * WebHorizontal;
		Velocity.Y = TargetXY.Y * (1.f - HorizontalDragPerTick) * WebHorizontal;
		Velocity.Z = TargetZ * (1.f - VerticalDragPerTick) * WebVertical;
	}

	bFlyMovingDown = Velocity.Z < -1.f;
}

float UVoxelCharacterMovement::GetScaffoldingFloor(const FVector& CapsuleLocation, float MinZ) const
{
	const ACharacter* Character = CharacterOwner;
	if (!bStandsOnScaffolding || !FindVoxelWorld() || !Character || bCreativeFlying)
	{
		return -MAX_flt;
	}
	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const FVector Feet = CapsuleLocation - FVector(0.f, 0.f, Capsule->GetScaledCapsuleHalfHeight());
	// Entity.isDescending igraca je Shift (isShiftKeyDown)
	return VoxelWorld->FindScaffoldingFloorZ(Feet, Capsule->GetScaledCapsuleRadius(), bFlyDown, MinZ);
}

void UVoxelCharacterMovement::FindFloor(const FVector& CapsuleLocation, FFindFloorResult& OutFloorResult, bool bCanUseCachedLocation,
	const FHitResult* DownwardSweepResult) const
{
	Super::FindFloor(CapsuleLocation, OutFloorResult, bCanUseCachedLocation, DownwardSweepResult);
	if (!UpdatedComponent || !CharacterOwner)
	{
		return;
	}
	const float HalfHeight = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float FeetZ = (float)CapsuleLocation.Z - HalfHeight;
	// Isti doseg kao Super: MAX_FLOOR_DIST i korak niz stepenicu (MAX_STEP_SIDE_Z je 0.08 u CharacterMovementComponent.cpp)
	const float Reach = FMath::Max(MAX_FLOOR_DIST + 0.08f, MaxStepHeight + MAX_FLOOR_DIST);
	const float Floor = GetScaffoldingFloor(CapsuleLocation, FeetZ - Reach);
	if (Floor <= -MAX_flt * 0.5f)
	{
		return;
	}
	const float Distance = FeetZ - Floor;
	if (OutFloorResult.bBlockingHit && OutFloorResult.FloorDist <= Distance)
	{
		return;
	}
	FHitResult Hit(1.f);
	Hit.bBlockingHit = true;
	Hit.Time = 0.f;
	Hit.Normal = FVector::UpVector;
	Hit.ImpactNormal = FVector::UpVector;
	Hit.Location = FVector(CapsuleLocation.X, CapsuleLocation.Y, Floor + HalfHeight);
	Hit.ImpactPoint = FVector(CapsuleLocation.X, CapsuleLocation.Y, Floor);
	Hit.TraceStart = CapsuleLocation;
	Hit.TraceEnd = CapsuleLocation - FVector(0.f, 0.f, Reach);
	OutFloorResult.SetFromSweep(Hit, Distance, true);
}

void UVoxelCharacterMovement::PhysFalling(float DeltaTime, int32 Iterations)
{
	const FVector Before = UpdatedComponent->GetComponentLocation();
	Super::PhysFalling(DeltaTime, Iterations);
	if (MovementMode != MOVE_Falling || !CharacterOwner)
	{
		return;
	}
	// Pod skele u dosegu ovog pomaka: stopala su prije bila iznad njega, a sada su ispod
	const FVector After = UpdatedComponent->GetComponentLocation();
	const float HalfHeight = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (After.Z >= Before.Z)
	{
		return;
	}
	const float Floor = GetScaffoldingFloor(FVector(After.X, After.Y, Before.Z), (float)After.Z - HalfHeight);
	if (Floor <= -MAX_flt * 0.5f)
	{
		return;
	}
	UpdatedComponent->SetWorldLocation(FVector(After.X, After.Y, Floor + HalfHeight + MIN_FLOOR_DIST), false, nullptr, ETeleportType::TeleportPhysics);
	Velocity.Z = 0.f;
	SetMovementMode(MOVE_Walking);
}

void UVoxelCharacterMovement::PhysFlying(float DeltaTime, int32 Iterations)
{
	bFlyMovingDown = false;
	const FVector Before = UpdatedComponent->GetComponentLocation();
	Super::PhysFlying(DeltaTime, Iterations);
	// Super nakon pomaka postavi Velocity na stvarni pomak; trazenu je zapamtio CalcVelocity
	const FVector WantedVelocity = ClimbWantedVelocity;

	if (bClimbing && !bCreativeFlying)
	{
		// Entity.move: horizontalCollision kad pomak po x ili z nije jednak trazenom
		const FVector Moved = UpdatedComponent->GetComponentLocation() - Before;
		const auto Blocked = [DeltaTime](double Want, double Done)
		{
			return FMath::Abs(Want * DeltaTime) > 0.01 && FMath::Abs(Done) < FMath::Abs(Want * DeltaTime) - 0.01;
		};
		bHorizontalCollision = Blocked(WantedVelocity.X, Moved.X) || Blocked(WantedVelocity.Y, Moved.Y);

		// Spustanje na pod zavrsi penjanje
		if (WantedVelocity.Z < 0.f && MovementMode == MOVE_Flying)
		{
			FFindFloorResult Floor;
			FindFloor(UpdatedComponent->GetComponentLocation(), Floor, false);
			if (Floor.IsWalkableFloor() && Floor.FloorDist <= MAX_FLOOR_DIST)
			{
				bClimbing = false;
				SetMovementMode(MOVE_Walking);
			}
		}
		return;
	}

	// PhysFlying ne trazi tlo. Vanilla gasi let kad je lik onGround, a to
	// postane samo pomakom prema dolje koji udari u pod - let tik iznad tla
	// ili udarac glavom u strop ne prekida let.
	if (!bCreativeFlying || !bFlyMovingDown || MovementMode != MOVE_Flying)
	{
		return;
	}

	FFindFloorResult Floor;
	FindFloor(UpdatedComponent->GetComponentLocation(), Floor, false);
	if (Floor.IsWalkableFloor() && Floor.FloorDist <= MAX_FLOOR_DIST)
	{
		SetMovementMode(MOVE_Walking);
	}
}

void UVoxelCharacterMovement::ProcessLanded(const FHitResult& Hit, float RemainingTime, int32 Iterations)
{
	const FVector Impact = Velocity;
	const FBlockDefinition* Under = GetBlockUnder(Hit);
	Super::ProcessLanded(Hit, RemainingTime, Iterations);

	// SlimeBlock.updateEntityMovementAfterFallOn: bez Shifta (isSuppressingBounce) okomita brzina se obrne. Igra nema
	// Minecraftov otpor zraka, pa lik dobije brzinu koja ga digne na visinu koju bi Minecraft dao za isti pad.
	if (!Under || Under->Behavior != EBlockBehavior::Slime || bFlyDown || Impact.Z >= 0.f || !CharacterOwner)
	{
		return;
	}
	const float GravityAbs = FMath::Abs(GetGravityZ());
	const float FallBlocks = (float)(Impact.Z * Impact.Z) / (2.f * GravityAbs) / VoxelConstants::BlockSize;
	const float Rise = MinecraftSlimeBounceHeight(FallBlocks);
	if (Rise <= 0.f)
	{
		return;
	}
	CharacterOwner->LaunchCharacter(FVector(Impact.X, Impact.Y, FMath::Sqrt(2.f * GravityAbs * Rise * VoxelConstants::BlockSize)), true, true);
}

FVector UVoxelCharacterMovement::NewFallVelocity(const FVector& InitialVelocity, const FVector& InGravity, float DeltaTime) const
{
	if (!IsInCobweb())
	{
		WebLastVelocityZ = 0.f;
		return Super::NewFallVelocity(InitialVelocity, InGravity, DeltaTime);
	}
	// Entity.move: pomak x0.05, pa brzina 0; sljedeci tick je brzina samo gravitacija jednog ticka. Nova veca uzlazna
	// brzina (skok) vrijedi jednom, x0.05.
	FVector Result = InitialVelocity;
	Result.Z = InitialVelocity.Z > 0.f && InitialVelocity.Z > WebLastVelocityZ + 1.f ? InitialVelocity.Z * WebVertical : -WebFallSpeed;
	WebLastVelocityZ = Result.Z;
	return Result;
}
