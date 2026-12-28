// voxel.macetest: Mace ([MACE] u logu, Docs/PLAN_Mace.md). Headless run nema inputa, pa test sam pritisce i pusta tipku:
//   1) kratka vrtnja (0.15 s) pa bacanje prema stvorenju (pogodak u letu), cekanje povratka
//   2) bacanje pa ponovni pritisak nakon 0.1 s (Dropping), drzanje 1 s, pustanje
// Prolaz: oba povratka u Idle, udaljenost nikad preko MaxLaunchLength, >= 1 pogodak. Korak testa ide svaki frame iz
// UMaceComponent::TickComponent, prije simulacije kugle. Headless run se 24 s nakon komande sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "CreatureBase.h"
#include "EngineUtils.h"
#include "EnemyBase.h"
#include "FirstPersonCharacter.h"
#include "MaceComponent.h"
#include "MinecraftClone.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"

class FMaceTest : public FVoxelTest
{
public:
	FMaceTest() : FVoxelTest(TEXT("[MACE]"), LogMinecraftClone) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;

private:
	/** Meta 5 blokova ispred igraca i pocetak skripte */
	void Begin();

	/** Jedan frame skripte (prije simulacije kugle u istom frameu) */
	void Step(float DeltaTime);

	// Terraria vrijednosti iz tModLoader ExampleAdvancedFlailProjectile (vanilla AI_015_Flails): 1 tile = 16 px = 1 blok
	// = 100 UU, tick = 1/60 s
	static constexpr float PxToUU = VoxelConstants::BlockSize / VoxelConstants::PixelsPerBlock;
	static constexpr float TerrariaTickSeconds = 1.0f / 60.0f;
	static constexpr float LaunchRange = 14.0f * PxToUU * 15;   // LaunchSpeed 14 px/tick * LaunchTimeLimit 15
	static constexpr float MaxLaunchLength = 800.0f * PxToUU;
	static constexpr float MaxDroppedRange = LaunchRange + 160.0f * PxToUU;

	static const TCHAR* StateName(EMaceState State);

	TWeakObjectPtr<UMaceComponent> Mace;
	float Time = 0.0f;
	int32 StepIndex = 0;
	float MaxDist = 0.0f;
	int64 LoggedTick = -1;
};

static TVoxelTestCommand<FMaceTest> GMaceTestCommand(
	TEXT("voxel.macetest"),
	TEXT("Simuliraj Mace: vrtnja, bacanje prema stvorenju, drop. [MACE] linije u logu."),
	0.0f);

const TCHAR* FMaceTest::StateName(EMaceState State)
{
	switch (State)
	{
	case EMaceState::Idle:             return TEXT("Idle");
	case EMaceState::Spinning:         return TEXT("Spinning");
	case EMaceState::LaunchingForward: return TEXT("LaunchingForward");
	case EMaceState::Retracting:       return TEXT("Retracting");
	case EMaceState::ForcedRetracting: return TEXT("ForcedRetracting");
	case EMaceState::Ricochet:         return TEXT("Ricochet");
	case EMaceState::Dropping:         return TEXT("Dropping");
	default:                           return TEXT("?");
	}
}

float FMaceTest::Run(const TArray<FString>& Args)
{
	// Svijet i mobovi trebaju par sekundi za generaciju i spawn
	Schedule(6.0f, [this]() { Begin(); });
	return 6.0f + 18.0f;
}

void FMaceTest::Begin()
{
	UMaceComponent* M = Player.IsValid() ? Player->FindComponentByClass<UMaceComponent>() : nullptr;
	if (!M)
	{
		Warn(TEXT("test: igrac nema MaceComponent"));
		return;
	}
	Mace = M;

	AFirstPersonCharacter* Owner = M->OwnerCharacter;
	AVoxelWorld* World = M->VoxelWorld;
	if (!Owner || !World)
	{
		Warn(TEXT("test: nema igraca ili svijeta"));
		return;
	}

	// Stvorenje najblize igracu stavi 5 blokova ispred njega, na tlo. Prednost ima neprijatelj: on prilazi
	// igracu i ulazi u vrtnju, sto daje pogodak; pasivno stvorenje samo kad neprijatelja nema.
	ACreatureBase* Target = nullptr;
	bool bTargetIsEnemy = false;
	float BestDistSq = TNumericLimits<float>::Max();
	for (TActorIterator<ACreatureBase> It(M->GetWorld()); It; ++It)
	{
		const bool bEnemy = It->IsA<AEnemyBase>();
		const float DistSq = FVector::DistSquared(It->GetActorLocation(), Owner->GetActorLocation());
		if ((bEnemy && !bTargetIsEnemy) || (bEnemy == bTargetIsEnemy && DistSq < BestDistSq))
		{
			BestDistSq = DistSq;
			Target = *It;
			bTargetIsEnemy = bEnemy;
		}
	}

	FVector Forward = Owner->GetControlRotation().Vector();
	Forward.Z = 0.0f;
	Forward = Forward.GetSafeNormal(KINDA_SMALL_NUMBER, FVector::ForwardVector);

	if (Target)
	{
		const FVector Spot = Owner->GetActorLocation() + Forward * 500.0f;
		const FVector Rel = (Spot - World->GetActorLocation()) / VoxelConstants::BlockSize;
		FIntVector Grid(FMath::RoundToInt(Rel.X), FMath::RoundToInt(Rel.Y), FMath::RoundToInt(Rel.Z) + 6);
		for (int32 Down = 0; Down < 20 && World->GetBlockTypeAt(Grid - FIntVector(0, 0, 1)) == EBlockType::Air; ++Down)
		{
			--Grid.Z;
		}
		const float HalfHeight = Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const FVector Ground = World->GridToWorld(Grid.X, Grid.Y, Grid.Z)
			- FVector(0.0f, 0.0f, VoxelConstants::BlockSize * 0.5f);
		Target->SetActorLocation(Ground + FVector(0.0f, 0.0f, HalfHeight + 2.0f), false, nullptr,
			ETeleportType::TeleportPhysics);

		// Pogled na metu (headless kamera prati control rotation)
		if (AController* Controller = Owner->GetController())
		{
			const FVector Eye = Owner->GetFirstPersonCameraComponent()->GetComponentLocation();
			Controller->SetControlRotation((Target->GetActorLocation() - Eye).Rotation());
		}
		Log(FString::Printf(TEXT("test: meta %s na %s, igrac na %s"),
			*Target->GetName(), *Target->GetActorLocation().ToCompactString(),
			*Owner->GetActorLocation().ToCompactString()));
	}
	else
	{
		Warn(TEXT("test: u svijetu nema stvorenja, pogodak se ne mjeri"));
	}

	Log(FString::Printf(TEXT("test: domet leta %.0f UU (ocekivano), najvise %.0f UU, drop do %.0f UU"),
		LaunchRange, MaxLaunchLength, MaxDroppedRange));

	M->SelfTestTick = [Self = SharedThis(this)](float DeltaTime) { Self->Step(DeltaTime); };
	M->bSelfTest = true;
	Time = 0.0f;
	StepIndex = 0;
	MaxDist = 0.0f;
	M->SelfTestHits = 0;
	M->LastUseTick = -1000;
	M->KilledTick = -1000;
	M->Kill();
}

void FMaceTest::Step(float DeltaTime)
{
	UMaceComponent* M = Mace.Get();
	const float Dist = FVector::Dist(M->BallPos, M->GetMountedCenter());
	if (M->State != EMaceState::Idle && M->State != EMaceState::Spinning)
	{
		MaxDist = FMath::Max(MaxDist, Dist);
	}

	// Visina kugle nad tlom dok lezi (Dropping)
	if (M->State == EMaceState::Dropping && M->TickCount % 15 == 0 && M->TickCount != LoggedTick)
	{
		LoggedTick = M->TickCount;
		UE_LOG(LogMinecraftClone, Log, TEXT("[MACE] t=%.3f lezi: pozicija=%s brzina=%s"),
			M->TickCount * TerrariaTickSeconds, *M->BallPos.ToCompactString(), *M->Velocity.ToCompactString());
	}

	switch (StepIndex)
	{
	case 0:   // pritisak: vrtnja
		if (Time >= 0.5f)
		{
			M->PressAttack();
			++StepIndex;
		}
		break;
	case 1:   // pusti prije prve stete vrtnje (12 tickova): bacanje u metu
		if (Time >= 0.65f)
		{
			M->ReleaseAttack();
			++StepIndex;
		}
		break;
	case 2:   // cekaj povratak
		if (M->State == EMaceState::Idle && Time > 0.75f)
		{
			UE_LOG(LogMinecraftClone, Log, TEXT("[MACE] test 1: vracena nakon %.2f s leta, najveca udaljenost %.0f UU"),
				Time - 0.65f, MaxDist);
			Time = 9.5f;
			++StepIndex;
		}
		else if (Time > 8.0f && Time < 9.0f)
		{
			UE_LOG(LogMinecraftClone, Warning, TEXT("[MACE] test 1: kugla se nije vratila (stanje %s)"), StateName(M->State));
			StepIndex = 100;
		}
		break;
	case 3:   // novi pritisak 0.5 s nakon povratka (2 ticka nakon nestanka kugla se ne moze baciti)
		if (Time >= 10.0f)
		{
			M->PressAttack();
			++StepIndex;
		}
		break;
	case 4:   // kratka vrtnja pa bacanje
		if (Time >= 10.3f)
		{
			M->ReleaseAttack();
			++StepIndex;
		}
		break;
	case 5:   // ponovni pritisak tijekom leta: Dropping
		if (Time >= 10.4f)
		{
			M->PressAttack();
			++StepIndex;
		}
		break;
	case 6:   // drzi 1 s pa pusti
		if (Time >= 11.4f)
		{
			M->ReleaseAttack();
			++StepIndex;
		}
		break;
	case 7:
		if (M->State == EMaceState::Idle)
		{
			const bool bOk = MaxDist <= MaxLaunchLength && M->SelfTestHits > 0;
			UE_LOG(LogMinecraftClone, Log,
				TEXT("[MACE] test GOTOVO: oba povratka OK, najveca udaljenost %.0f UU, pogodaka %d -> %s"),
				MaxDist, M->SelfTestHits, bOk ? TEXT("OK") : TEXT("FAIL"));
			StepIndex = 100;
		}
		else if (Time > 16.0f)
		{
			UE_LOG(LogMinecraftClone, Warning, TEXT("[MACE] test 2: kugla se nije vratila (stanje %s)"), StateName(M->State));
			StepIndex = 100;
		}
		break;
	default:
		M->bSelfTest = false;
		break;
	}
	Time += DeltaTime;
}

#endif
