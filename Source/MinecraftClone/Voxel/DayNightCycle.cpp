#include "DayNightCycle.h"
#include "Engine/DirectionalLight.h"
#include "Components/LightComponent.h"
#include "Math/UnrealMathUtility.h"
#include "EngineUtils.h"
#include "VoxelWorld.h"

namespace
{
	// timeline/day.json, minecraft:gameplay/sky_light_level: puno svjetlo od 133 do 11867, pad do 13670,
	// noc do 22330, porast do 133 sljedeceg dana
	constexpr int64 DayTicks = 24000;
	constexpr int64 DayStart = 133;
	constexpr int64 DuskStart = 11867;
	constexpr int64 NightStart = 13670;
	constexpr int64 DawnStart = 22330;
}

ADayNightCycle::ADayNightCycle()
{
	PrimaryActorTick.bCanEverTick = true;

	SunLight = nullptr;
	MoonLight = nullptr;

	// Default intenziteti
	SunIntensity = 5.0f;
	MoonIntensity = 0.3f;
	MoonColor = FLinearColor(0.7f, 0.8f, 1.0f);  // Blijedo plava
}

void ADayNightCycle::BeginPlay()
{
	Super::BeginPlay();

	TActorIterator<AVoxelWorld> It(GetWorld());
	VoxelWorld = It ? *It : nullptr;

	// Postavi početne vrijednosti
	UpdateSunRotation();
	UpdateMoonRotation();
	UpdateLightIntensities();
}

void ADayNightCycle::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UpdateSunRotation();
	UpdateMoonRotation();
	UpdateLightIntensities();
}

void ADayNightCycle::UpdateSunRotation()
{
	if (!SunLight)
	{
		return;
	}

	float SunPitch = 0.0f;
	EDayPhase Phase = GetCurrentPhase();
	float Progress = GetPhaseProgress();

	switch (Phase)
	{
	case EDayPhase::Dawn:
		// Sunce izlazi: 0° (horizont) → -50° (visoko na nebu)
		SunPitch = FMath::Lerp(0.0f, -50.0f, Progress);
		break;

	case EDayPhase::Day:
		// Sunce prelazi nebo: -50° → -50° (luk preko neba, koristimo sin za prirodniji pokret)
		// Na sredini dana (Progress=0.5) sunce je najviše (-70°), na rubovima -50°
		SunPitch = -50.0f - 20.0f * FMath::Sin(Progress * UE_PI);
		break;

	case EDayPhase::Dusk:
		// Sunce zalazi: -50° → 0° (horizont)
		SunPitch = FMath::Lerp(-50.0f, 0.0f, Progress);
		break;

	case EDayPhase::Night:
		// Sunce ispod horizonta: 0° → 30° → 0° (luk ispod)
		SunPitch = 30.0f * FMath::Sin(Progress * UE_PI);
		break;
	}

	// Primijeni rotaciju (Pitch rotira oko Y osi)
	FRotator NewRotation = SunLight->GetActorRotation();
	NewRotation.Pitch = SunPitch;
	SunLight->SetActorRotation(NewRotation);
}

void ADayNightCycle::UpdateMoonRotation()
{
	if (!MoonLight)
	{
		return;
	}

	float MoonPitch = 0.0f;
	EDayPhase Phase = GetCurrentPhase();
	float Progress = GetPhaseProgress();

	// Mjesec ide suprotno od sunca
	switch (Phase)
	{
	case EDayPhase::Dawn:
		// Mjesec zalazi: -50° → 0° (horizont)
		MoonPitch = FMath::Lerp(-50.0f, 0.0f, Progress);
		break;

	case EDayPhase::Day:
		// Mjesec ispod horizonta
		MoonPitch = 30.0f * FMath::Sin(Progress * UE_PI);
		break;

	case EDayPhase::Dusk:
		// Mjesec izlazi: 0° (horizont) → -50° (visoko)
		MoonPitch = FMath::Lerp(0.0f, -50.0f, Progress);
		break;

	case EDayPhase::Night:
		// Mjesec na nebu: luk preko neba
		MoonPitch = -50.0f - 20.0f * FMath::Sin(Progress * UE_PI);
		break;
	}

	FRotator NewRotation = MoonLight->GetActorRotation();
	NewRotation.Pitch = MoonPitch;
	MoonLight->SetActorRotation(NewRotation);
}

void ADayNightCycle::UpdateLightIntensities()
{
	EDayPhase Phase = GetCurrentPhase();
	float Progress = GetPhaseProgress();

	float SunFactor = 0.0f;
	float MoonFactor = 0.0f;

	switch (Phase)
	{
	case EDayPhase::Dawn:
		// Sunce: 0% → 100%, Mjesec: 100% → 0%
		SunFactor = Progress;
		MoonFactor = 1.0f - Progress;
		break;

	case EDayPhase::Day:
		// Sunce: 100%, Mjesec: 0%
		SunFactor = 1.0f;
		MoonFactor = 0.0f;
		break;

	case EDayPhase::Dusk:
		// Sunce: 100% → 0%, Mjesec: 0% → 100%
		SunFactor = 1.0f - Progress;
		MoonFactor = Progress;
		break;

	case EDayPhase::Night:
		// Sunce: 0%, Mjesec: 100%
		SunFactor = 0.0f;
		MoonFactor = 1.0f;
		break;
	}

	// Oba lighta mogu biti aktivna - UE5 podržava ako je Atmosphere Sun Light Index različit
	// Sunce: Index 0 (default), Mjesec: Index 1 (postaviti u editoru)
	if (SunLight)
	{
		SunLight->GetLightComponent()->SetIntensity(SunIntensity * SunFactor);
	}

	if (MoonLight)
	{
		MoonLight->GetLightComponent()->SetIntensity(MoonIntensity * MoonFactor);
		MoonLight->GetLightComponent()->SetLightColor(MoonColor);
	}
}

int64 ADayNightCycle::GetTimeOfDay() const
{
	if (!VoxelWorld.IsValid())
	{
		return 0;
	}
	return ((VoxelWorld->DayTime % DayTicks) + DayTicks) % DayTicks;
}

EDayPhase ADayNightCycle::GetCurrentPhase() const
{
	const int64 Time = GetTimeOfDay();
	if (Time >= DawnStart || Time < DayStart)
	{
		return EDayPhase::Dawn;
	}
	if (Time < DuskStart)
	{
		return EDayPhase::Day;
	}
	if (Time < NightStart)
	{
		return EDayPhase::Dusk;
	}
	return EDayPhase::Night;
}

float ADayNightCycle::GetPhaseProgress() const
{
	// Vraća napredak unutar trenutne faze (0.0 - 1.0)
	const int64 Time = GetTimeOfDay();
	switch (GetCurrentPhase())
	{
	case EDayPhase::Dawn:
		return (float)(((Time - DawnStart) % DayTicks + DayTicks) % DayTicks) / (float)(DayStart + DayTicks - DawnStart);

	case EDayPhase::Day:
		return (float)(Time - DayStart) / (float)(DuskStart - DayStart);

	case EDayPhase::Dusk:
		return (float)(Time - DuskStart) / (float)(NightStart - DuskStart);

	case EDayPhase::Night:
		return (float)(Time - NightStart) / (float)(DawnStart - NightStart);

	default:
		return 0.0f;
	}
}
