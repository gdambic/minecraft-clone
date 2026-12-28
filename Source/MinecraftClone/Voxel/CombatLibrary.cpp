#include "CombatLibrary.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MinecraftClone.h"
#include "VoxelConstants.h"

bool UCombatLibrary::ApplyKnockback(ACharacter* Victim, FVector HorizontalDir,
	float StrengthBlocksPerTick, float KnockbackResistance)
{
	if (!Victim)
	{
		return false;
	}

	// Vanilla: jacina *= (1 - knockback_resistance); 1.0 znaci potpuni imunitet
	StrengthBlocksPerTick *= 1.0f - FMath::Clamp(KnockbackResistance, 0.0f, 1.0f);
	if (StrengthBlocksPerTick <= 0.0f)
	{
		return false;
	}

	// Smjer je strogo horizontalan - inace razlika u visini kapsula pojede dio jacine
	HorizontalDir.Z = 0.0f;
	if (!HorizontalDir.Normalize())
	{
		return false;
	}

	UCharacterMovementComponent* Move = Victim->GetCharacterMovement();
	if (!Move)
	{
		return false;
	}

	const FVector OldVelocity = Move->Velocity;
	const float StrengthUU = StrengthBlocksPerTick * BlocksPerTickToUU;

	// XY: pola postojece brzine + knockback (zato udarac u moba koji bjezi prema
	// tebi ne "zbroji" njegov zalet, nego ga prepolovi kao u vanilli)
	FVector NewVelocity = OldVelocity * 0.5f + HorizontalDir * StrengthUU;

	if (Move->IsMovingOnGround())
	{
		NewVelocity.Z = FMath::Min(MaxVerticalKnockback * BlocksPerTickToUU,
			OldVelocity.Z * 0.5f + StrengthUU);
	}
	else
	{
		// Zrtva koja je vec u zraku ne dobiva dodatni hop
		NewVelocity.Z = OldVelocity.Z;
	}

	// LaunchCharacter prebacuje u MOVE_Falling, pa brzinu ne pojede trenje tla
	Victim->LaunchCharacter(NewVelocity, true, true);

	UE_LOG(LogMinecraftClone, Log,
		TEXT("[KB] %s jacina=%.2f b/t smjer=%s brzina %s -> %s"),
		*Victim->GetName(), StrengthBlocksPerTick, *HorizontalDir.ToCompactString(),
		*OldVelocity.ToCompactString(), *NewVelocity.ToCompactString());

	return true;
}

FVector UCombatLibrary::HorizontalDirection(const AActor* From, const AActor* To)
{
	if (!From || !To)
	{
		return FVector::ZeroVector;
	}

	FVector Dir = To->GetActorLocation() - From->GetActorLocation();
	Dir.Z = 0.0f;
	return Dir.GetSafeNormal();
}

float UCombatLibrary::AirDragForDelta(float DeltaTime)
{
	return FMath::Pow(AirDragPerTick, DeltaTime / VoxelConstants::TickSeconds);
}
