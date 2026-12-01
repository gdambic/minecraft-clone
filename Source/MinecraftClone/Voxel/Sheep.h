#pragma once

#include "CoreMinimal.h"
#include "MobBase.h"
#include "Sheep.generated.h"

class UHeadLookComponent;

/**
 * Sheep - passive mob that wanders, flees when attacked, and drops wool on death
 * (Minecraftova tablica entities/sheep: 1-2 sirove ovcetine i vuna svoje boje dok nije ostrizena).
 */
UCLASS()
class MINECRAFTCLONE_API ASheep : public AMobBase
{
	GENERATED_BODY()

public:
	ASheep();

	virtual void Tick(float DeltaTime) override;

	// ==================== Components ====================

	/** Glances at the player; the AnimBP reads its HeadLook* outputs */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sheep|HeadLook")
	UHeadLookComponent* HeadLook;

	virtual FString GetLootTableId() const override { return TEXT("entities/sheep"); }

protected:
	/** Ovce u igri su bijele i ne mogu se ostrici */
	virtual void FillLootContext(FLootContext& Context) const override;
};
