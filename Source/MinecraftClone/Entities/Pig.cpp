#include "Pig.h"
#include "HeadLookComponent.h"

APig::APig()
{
	EntityTypeId = TEXT("pig");

	// Minecraft-accurate values
	MaxHealth = 10.0f;        // 5 hearts
	WalkSpeed = 150.0f;       // Slightly faster than sheep
	WanderRadius = 500.0f;

	// Flee behavior
	FleeDistance = 800.0f;          // 8 blocks
	ThreatDetectionRange = 300.0f;  // 3 blocks

	HeadLook = CreateDefaultSubobject<UHeadLookComponent>(TEXT("HeadLook"));
}

void APig::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// A fleeing pig has no time for curiosity
	HeadLook->SetSuppressed(GetCurrentThreat() != nullptr);
}
