#pragma once

#include "CoreMinimal.h"
#include "MobBase.h"
#include "Pig.generated.h"

class UHeadLookComponent;

/**
 * Pig - passive mob that wanders, flees when attacked, and drops porkchops on death
 * (Minecraftova tablica entities/pig: 1-3 sirove svinjetine).
 */
UCLASS()
class MINECRAFTCLONE_API APig : public AMobBase
{
	GENERATED_BODY()

public:
	APig();

	virtual void Tick(float DeltaTime) override;

	// ==================== Components ====================

	/** Glances at the player; the AnimBP reads its HeadLook* outputs */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pig|HeadLook")
	UHeadLookComponent* HeadLook;

	virtual FString GetLootTableId() const override { return TEXT("entities/pig"); }
};
