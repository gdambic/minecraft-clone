#include "Sheep.h"
#include "HeadLookComponent.h"
#include "LootTable.h"

ASheep::ASheep()
{
	EntityTypeId = TEXT("sheep");

	// Minecraft-accurate values
	MaxHealth = 8.0f;         // 4 hearts
	WalkSpeed = 140.0f;       // Slower than most mobs
	WanderRadius = 500.0f;

	// Flee behavior
	FleeDistance = 800.0f;          // 8 blocks
	ThreatDetectionRange = 300.0f;  // 3 blocks

	HeadLook = CreateDefaultSubobject<UHeadLookComponent>(TEXT("HeadLook"));
}

void ASheep::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// A fleeing sheep has no time for curiosity
	HeadLook->SetSuppressed(GetCurrentThreat() != nullptr);
}

void ASheep::FillLootContext(FLootContext& Context) const
{
	Context.SheepColor = TEXT("white");
	Context.bSheared = false;
}
