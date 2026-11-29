#include "VoxelCharacterMovement.h"
#include "GameFramework/Character.h"

namespace
{
	// Vanilla po ticku (20/s): vodoravna brzina x0.91 (LivingEntity.travelInAir),
	// okomita x0.6 (Player.travel u letu). Kao potencija s 20*dt brzina prati
	// istu krivulju neovisno o broju frameova.
	constexpr float TicksPerSecond = 20.0f;
	constexpr float HorizontalDragPerTick = 0.91f;
	constexpr float VerticalDragPerTick = 0.6f;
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
			if (bFlyDown)
			{
				Velocity.Z = FMath::Max(Velocity.Z, 0.f);
			}
		}
		ClimbWantedVelocity = Velocity;
		return;
	}
	if (MovementMode != MOVE_Flying || !bCreativeFlying || HasAnimRootMotion() || CurrentRootMotion.HasOverrideVelocity())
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

	const float Ticks = DeltaTime * TicksPerSecond;
	const float HorizontalKeep = FMath::Pow(HorizontalDragPerTick, Ticks);
	const float VerticalKeep = FMath::Pow(VerticalDragPerTick, Ticks);

	Velocity.X = TargetXY.X + (Velocity.X - TargetXY.X) * HorizontalKeep;
	Velocity.Y = TargetXY.Y + (Velocity.Y - TargetXY.Y) * HorizontalKeep;
	Velocity.Z = TargetZ + (Velocity.Z - TargetZ) * VerticalKeep;

	bFlyMovingDown = Velocity.Z < -1.f;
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
