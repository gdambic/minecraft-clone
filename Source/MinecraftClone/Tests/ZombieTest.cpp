// voxel.zombietest: Minecraft zombi ([ZOMBIE] u logu, Docs/PLAN_Zombie.md). Headless run nema inputa ni renderiranja.
// Test uzme zombija iz svijeta, natjera mesh da racuna kosti i bez renderiranja, 14 s prati kako lovi igraca (hod,
// agresivne ruke, napad, glava), pa ga ozlijedi i ubije. Ocekivano: ruka ~120 dok ima metu, noga se njise do walk*80,
// tint=1 nakon pogotka, root ide do 90 i zombi nestaje 1 s nakon smrti. Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "Animation/AnimInstance.h"
#include "Animation/AnimSequenceBase.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "MinecraftClone.h"
#include "NavigationSystem.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"
#include "Zombie.h"

class FZombieTest : public FVoxelTest
{
public:
	FZombieTest() : FVoxelTest(TEXT("[ZOMBIE]"), LogMinecraftClone) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;

private:
	static constexpr float TestStart = 3.0f;
	static constexpr float ChaseSeconds = 14.0f;
	static constexpr float SampleStep = 0.25f;

	/** Pocetak testa: zombi iz svijeta, asseti i navigacija, pa lov, ozljeda i smrt */
	void Begin();

	/** Jedna [ZOMBIE] linija sa stanjem i kutovima kostiju svakih Step sekundi dok ne istekne Remaining */
	void SampleLoop(const TCHAR* Label, float Remaining, float Step);

	/** Jedna [ZOMBIE] linija sa stanjem i kutovima kostiju */
	void LogState(const TCHAR* Label) const;

	TWeakObjectPtr<AZombie> Zombie;
};

static TVoxelTestCommand<FZombieTest> GZombieTestCommand(
	TEXT("voxel.zombietest"),
	TEXT("Prati zombija koji lovi igraca, pa ga ozlijedi i ubije; [ZOMBIE] linije u logu"),
	1.0f);

float FZombieTest::Run(const TArray<FString>& Args)
{
	Schedule(TestStart, [this]() { Begin(); });
	return TestStart + ChaseSeconds + 2.0f + 1.5f;
}

void FZombieTest::LogState(const TCHAR* Label) const
{
	const AZombie* Z = Zombie.Get();
	const USkeletalMeshComponent* BodyMesh = Z->GetMesh();
	// Kut kosti od rest poze (rest rotacije su jedinicne, build_zombie_blender.py)
	auto BoneAngle = [BodyMesh](const TCHAR* Bone) -> float
	{
		if (!BodyMesh || BodyMesh->GetBoneIndex(Bone) == INDEX_NONE)
		{
			return -1.0f;
		}
		return FMath::RadiansToDegrees(BodyMesh->GetBoneQuaternion(Bone, EBoneSpaces::ComponentSpace).GetAngle());
	};

	const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(Z, 0);
	const float DistanceBlocks = PlayerPawn ? FVector::Dist2D(Z->GetActorLocation(), PlayerPawn->GetActorLocation()) / VoxelConstants::BlockSize : -1.0f;

	UE_LOG(LogMinecraftClone, Log,
		TEXT("[ZOMBIE] %s %s: dist=%.1f v=%.0f walk=%.2f cikl=%.3f aggr=%d napad=%d tint=%.0f | noga=%.1f ruka=%.1f trup=%.1f glava=%.1f root=%.1f"),
		Label, *Z->GetName(), DistanceBlocks, Z->GetVelocity().Size2D(), Z->GetWalkAmount(), Z->GetWalkCycleTime(),
		Z->bAggressive ? 1 : 0, Z->bIsAttacking ? 1 : 0, Z->CurrentHurtTint,
		BoneAngle(TEXT("right_leg")), BoneAngle(TEXT("right_arm")), BoneAngle(TEXT("body")),
		BoneAngle(TEXT("head")), BoneAngle(TEXT("root")));
}

void FZombieTest::SampleLoop(const TCHAR* Label, float Remaining, float Step)
{
	if (!Zombie.IsValid())
	{
		return;
	}
	LogState(Label);
	if (Remaining <= Step)
	{
		return;
	}
	Schedule(Step, [this, Label, Remaining, Step]()
	{
		SampleLoop(Label, Remaining - Step, Step);
	});
}

void FZombieTest::Begin()
{
	UWorld* World = VoxelWorld->GetWorld();
	TActorIterator<AZombie> It(World);
	if (!It)
	{
		Warn(TEXT("test: u svijetu nema zombija"));
		return;
	}
	Zombie = *It;
	USkeletalMeshComponent* Mesh = Zombie->GetMesh();

	// Bez renderiranja ACharacter mesh ne osvjezava kosti
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	const UAnimInstance* Anim = Mesh->GetAnimInstance();
	UE_LOG(LogMinecraftClone, Log, TEXT("[ZOMBIE] test: %s mesh=%s anim=%s attack=%s death=%s materijal=%s"),
		*Zombie->GetName(),
		Mesh->GetSkeletalMeshAsset() ? *Mesh->GetSkeletalMeshAsset()->GetName() : TEXT("None"),
		Anim ? *Anim->GetClass()->GetName() : TEXT("None"),
		Zombie->AttackAnimation ? *Zombie->AttackAnimation->GetName() : TEXT("None"),
		Zombie->DeathAnimation ? *Zombie->DeathAnimation->GetName() : TEXT("None"),
		Mesh->GetMaterial(0) ? *Mesh->GetMaterial(0)->GetName() : TEXT("None"));

	// Navigacija na startu: gdje su zombi i igrac, kako se zombi krece i jesu li na navmeshu
	const ACharacter* PlayerCharacter = UGameplayStatics::GetPlayerCharacter(World, 0);
	const UCharacterMovementComponent* Move = Zombie->GetCharacterMovement();
	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	auto OnNavMesh = [NavSys](const AActor* Actor) -> FString
	{
		FNavLocation NavLoc;
		if (!Actor || !NavSys)
		{
			return TEXT("nema");
		}
		return NavSys->ProjectPointToNavigation(Actor->GetActorLocation(), NavLoc)
			? FString::Printf(TEXT("DA (Z=%.0f)"), NavLoc.Location.Z) : TEXT("NE");
	};
	UE_LOG(LogMinecraftClone, Log, TEXT("[ZOMBIE] test: nav zombi=%s igrac=%s kretanje=%s na tlu=%s walk=%.0f | zombi na navmeshu %s, igrac na navmeshu %s"),
		*Zombie->GetActorLocation().ToString(),
		PlayerCharacter ? *PlayerCharacter->GetActorLocation().ToString() : TEXT("None"),
		Move ? *UEnum::GetValueAsString(Move->MovementMode.GetValue()) : TEXT("None"),
		Move && Move->IsMovingOnGround() ? TEXT("DA") : TEXT("NE"),
		Move ? Move->MaxWalkSpeed : 0.0f,
		*OnNavMesh(Zombie.Get()), *OnNavMesh(PlayerCharacter));

	SampleLoop(TEXT("lov"), ChaseSeconds, SampleStep);

	Schedule(ChaseSeconds + 0.5f, [this]()
	{
		if (!Zombie.IsValid())
		{
			return;
		}
		Zombie->Hurt(FDamageSource::Generic(), 2.0f);
		SampleLoop(TEXT("ozljeda"), 1.0f, SampleStep);
	});

	Schedule(ChaseSeconds + 2.0f, [this]()
	{
		if (!Zombie.IsValid())
		{
			return;
		}
		Zombie->Hurt(FDamageSource::Generic(), 1000.0f);
		SampleLoop(TEXT("smrt"), 1.2f, 0.1f);

		Schedule(1.5f, [this]()
		{
			UE_LOG(LogMinecraftClone, Log, TEXT("[ZOMBIE] test GOTOVO: zombi nakon 1.5 s %s"),
				Zombie.IsValid() ? TEXT("JOS POSTOJI -> FAIL") : TEXT("uklonjen -> OK"));
		});
	});
}

#endif
