#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DayNightCycle.generated.h"

class ADirectionalLight;
class AVoxelWorld;

UENUM(BlueprintType)
enum class EDayPhase : uint8
{
	Dawn,   // Jutro
	Day,    // Dan
	Dusk,   // Sumrak
	Night   // Noć
};

/**
 * Sunce i mjesec po dobu dana svijeta (AVoxelWorld::DayTime, Minecraftovih 24000 tickova po danu).
 * Granice faza su iz Minecraftovog timeline/day.json (sky_light_level): dan 133-11867, sumrak do 13670,
 * noc do 22330, zora do 133 sljedeceg dana. voxel.time zato mijenja i nebo.
 */
UCLASS()
class MINECRAFTCLONE_API ADayNightCycle : public AActor
{
	GENERATED_BODY()

public:
	ADayNightCycle();

	virtual void Tick(float DeltaTime) override;

	// === REFERENCE ===

	/** Directional light koji predstavlja sunce */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DayNight|References")
	ADirectionalLight* SunLight;

	/** Directional light koji predstavlja mjesec */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DayNight|References")
	ADirectionalLight* MoonLight;

	// === SVJETLO ===

	/** Maksimalni intenzitet sunca (lux) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DayNight|Light", meta = (ClampMin = "0.0"))
	float SunIntensity;

	/** Maksimalni intenzitet mjeseca (lux) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DayNight|Light", meta = (ClampMin = "0.0"))
	float MoonIntensity;

	/** Boja mjesečeve svjetlosti */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DayNight|Light")
	FLinearColor MoonColor;

	// === HELPER FUNKCIJE ===

	/** Vraća trenutnu fazu dana */
	UFUNCTION(BlueprintPure, Category = "DayNight")
	EDayPhase GetCurrentPhase() const;

	/** Vraća napredak unutar trenutne faze (0.0 - 1.0) */
	UFUNCTION(BlueprintPure, Category = "DayNight")
	float GetPhaseProgress() const;

protected:
	virtual void BeginPlay() override;

private:
	void UpdateSunRotation();
	void UpdateMoonRotation();
	void UpdateLightIntensities();

	/** Doba dana u danu (0-23999) iz svijeta; 0 dok svijet ne postoji */
	int64 GetTimeOfDay() const;

	/** Svijet iz kojeg se cita DayTime (prvi AVoxelWorld u razini) */
	TWeakObjectPtr<AVoxelWorld> VoxelWorld;
};
