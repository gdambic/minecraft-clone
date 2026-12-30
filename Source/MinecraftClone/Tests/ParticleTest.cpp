// voxel.particletest: plamen i dim baklje ([PARTICLE] u logu, Docs/PLAN_Torches.md) - mjesto nastanka, trajanje, gibanje
// (dim staje pod stropom), ucestalost i vizuali. Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "Components/InstancedStaticMeshComponent.h"
#include "FirstPersonCharacter.h"
#include "Materials/MaterialInterface.h"
#include "MinecraftClone.h"
#include "VoxelWorld.h"
#include "BlockParticleComponent.h"

using namespace VoxelGrid;

class FParticleTest : public FVoxelTest
{
public:
	FParticleTest() : FVoxelTest(TEXT("[PARTICLE]"), LogVoxelWorld) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FParticleTest> GParticleTestCommand(
	TEXT("voxel.particletest"),
	TEXT("Provjeri plamen i dim baklje: mjesto nastanka, trajanje, gibanje i ucestalost."));

float FParticleTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	const APawn* Character = Player.Get();
	if (!Character)
	{
		Warn(TEXT("test: nema igraca"));
		return 0.f;
	}

	UBlockParticleComponent* Particles = World->Particles;

	// Poligon visoko nad igracem: kamen, na njemu stojeca baklja, na njegovom boku zidna, nad stojecom strop
	const FIntVector PlayerGrid = World->WorldToGrid(Character->GetActorLocation());
	const FIntVector Stone(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 12));
	const FIntVector Standing = Stone + FIntVector(0, 0, 1);
	const FIntVector Hanging = Stone + FIntVector(1, 0, 0);
	const FIntVector Ceiling = Standing + FIntVector(0, 0, 3);
	World->PlaceBlockAt(Stone, EBlockType::Stone);
	World->PlaceBlockAt(Ceiling, EBlockType::Stone);
	const bool bPlaced = World->PlaceItemAt(Standing, EItemType::Torch, FIntVector(0, 0, 1), FVector(0.f, 0.f, -1.f))
		&& World->PlaceItemAt(Hanging, EItemType::Torch, FIntVector(1, 0, 0), FVector(-1.f, 0.f, 0.f));
	Check(bPlaced && World->GetBlockTypeAt(Standing) == EBlockType::Torch && World->GetBlockTypeAt(Hanging) == EBlockType::WallTorch,
		TEXT("poligon: stojeca i zidna baklja postavljene"));

	World->Particles->EnsureComponents();
	Particles->GetParticles(0).Reset();
	Particles->GetParticles(1).Reset();

	// 1. Mjesto nastanka: stojeca 0.2 bloka iznad sredista celije; zidna jos 0.22 gore i 0.27 prema zidu.
	// Plamen se od tog mjesta pomakne najvise 0.05 po osi, dim nimalo.
	const FVector ExpectedStanding(Standing.X, Standing.Y, Standing.Z + 0.2);
	const FVector ExpectedHanging(Hanging.X - 0.27, Hanging.Y, Hanging.Z + 0.42);
	double WorstFlame = 0.0;
	double WorstSmoke = 0.0;
	for (int32 Round = 0; Round < 200; Round++)
	{
		for (const TPair<FIntVector, FVector>& Case : { TPair<FIntVector, FVector>(Standing, ExpectedStanding), TPair<FIntVector, FVector>(Hanging, ExpectedHanging) })
		{
			Particles->GetParticles(0).Reset();
			Particles->GetParticles(1).Reset();
			World->AnimateBlock(Case.Key);
			if (Particles->GetParticles(0).Num() == 1 && Particles->GetParticles(1).Num() == 1)
			{
				WorstFlame = FMath::Max(WorstFlame, (Particles->GetParticles(0)[0].Position - Case.Value).GetAbsMax());
				WorstSmoke = FMath::Max(WorstSmoke, (Particles->GetParticles(1)[0].Position - Case.Value).GetAbsMax());
			}
			else
			{
				WorstFlame = WorstSmoke = 1.0;
			}
		}
	}
	Check(WorstFlame <= 0.05001 && WorstSmoke < 1e-6 && !World->AnimateBlock(Stone),
		FString::Printf(TEXT("mjesto nastanka: plamen najvise %.3f bloka od ocekivanog (do 0.05), dim %.3f (0); kamen ne ispusta cestice"),
			WorstFlame, WorstSmoke));

	// 2. Trajanje i gibanje: 400 parova cestica stojece baklje, simulacija dok sve ne nestanu
	Particles->GetParticles(0).Reset();
	Particles->GetParticles(1).Reset();
	for (int32 Round = 0; Round < 400; Round++)
	{
		World->AnimateBlock(Standing);
	}
	int32 MinFlameLife = MAX_int32, MaxFlameLife = 0, MinSmokeLife = MAX_int32, MaxSmokeLife = 0;
	for (const FBlockParticle& Particle : Particles->GetParticles(0))
	{
		MinFlameLife = FMath::Min(MinFlameLife, Particle.Lifetime);
		MaxFlameLife = FMath::Max(MaxFlameLife, Particle.Lifetime);
	}
	for (const FBlockParticle& Particle : Particles->GetParticles(1))
	{
		MinSmokeLife = FMath::Min(MinSmokeLife, Particle.Lifetime);
		MaxSmokeLife = FMath::Max(MaxSmokeLife, Particle.Lifetime);
	}
	double FlameDrift = 0.0;
	double SmokeTop = -1e9;
	int32 Ticks = 0;
	while (Particles->GetParticles(0).Num() + Particles->GetParticles(1).Num() > 0 && Ticks < 200)
	{
		World->StepBlockParticles();
		Ticks++;
		for (const FBlockParticle& Particle : Particles->GetParticles(0))
		{
			FlameDrift = FMath::Max(FlameDrift, (Particle.Position - ExpectedStanding).Size());
		}
		for (const FBlockParticle& Particle : Particles->GetParticles(1))
		{
			SmokeTop = FMath::Max(SmokeTop, Particle.Position.Z);
		}
	}
	// Plamen 8 / (0.2..1) + 4 = 12..44 ticka, dim 8 / (0.2..1) = 8..40. Dim se dize, ali ne kroz strop
	// (donja ploha stropa je pola bloka ispod njegovog sredista).
	Check(MinFlameLife >= 12 && MaxFlameLife <= 44 && MinSmokeLife >= 8 && MaxSmokeLife <= 40 && Ticks <= 46,
		FString::Printf(TEXT("trajanje: plamen %d..%d tickova (12..44), dim %d..%d (8..40), sve nestalo nakon %d tickova"),
			MinFlameLife, MaxFlameLife, MinSmokeLife, MaxSmokeLife, Ticks));
	Check(FlameDrift < 0.2 && SmokeTop > ExpectedStanding.Z + 0.5 && SmokeTop <= Ceiling.Z - 0.5,
		FString::Printf(TEXT("gibanje: plamen se udalji najvise %.3f bloka (ispod 0.2), dim se digne do %.2f (iznad %.2f, ne iznad stropa %.2f)"),
			FlameDrift, SmokeTop, ExpectedStanding.Z + 0.5, Ceiling.Z - 0.5));

	// 3. Ucestalost: baklja u celiji oko koje se uzorkuje dolazi na red 667 * (1/16^3 + 1/32^3) = 0.183 puta po ticku
	Particles->GetParticles(0).Reset();
	Particles->GetParticles(1).Reset();
	World->DestroyBlockAt(Hanging, /*bDropItems=*/false);
	constexpr int32 SampleTicks = 2000;
	int32 Animated = 0;
	for (int32 Tick = 0; Tick < SampleTicks; Tick++)
	{
		Animated += World->AnimateTickAround(Standing);
		Particles->GetParticles(0).Reset();
		Particles->GetParticles(1).Reset();
	}
	const double PerTick = (double)Animated / SampleTicks;
	Check(PerTick > 0.14 && PerTick < 0.23,
		FString::Printf(TEXT("ucestalost: %.3f puta po ticku kroz %d tickova (ocekivano 0.183)"), PerTick, SampleTicks));

	// 4. Vizuali: broj instanci prati broj cestica
	World->AnimateBlock(Standing);
	World->Particles->UpdateVisuals(0.5f);
	const int32 FlameInstances = Particles->GetInstances(0) ? Particles->GetInstances(0)->GetInstanceCount() : -1;
	const int32 SmokeInstances = Particles->GetInstances(1) ? Particles->GetInstances(1)->GetInstanceCount() : -1;
	Particles->GetParticles(0).Reset();
	Particles->GetParticles(1).Reset();
	World->Particles->UpdateVisuals(0.f);
	const int32 InstancesAfter = (Particles->GetInstances(0) ? Particles->GetInstances(0)->GetInstanceCount() : -1)
		+ (Particles->GetInstances(1) ? Particles->GetInstances(1)->GetInstanceCount() : -1);
	Check(FlameInstances == 1 && SmokeInstances == 1 && InstancesAfter == 0
		&& Particles->GetInstances(0)->GetMaterial(0) && Particles->GetInstances(0)->GetMaterial(0)->GetName() == TEXT("MI_ParticleFlame")
		&& Particles->GetInstances(1)->GetMaterial(0) && Particles->GetInstances(1)->GetMaterial(0)->GetName() == TEXT("MI_ParticleSmoke"),
		FString::Printf(TEXT("vizuali: instanci plamena %d (1), dima %d (1), nakon brisanja %d (0), materijali %s i %s"),
			FlameInstances, SmokeInstances, InstancesAfter,
			Particles->GetInstances(0) && Particles->GetInstances(0)->GetMaterial(0) ? *Particles->GetInstances(0)->GetMaterial(0)->GetName() : TEXT("NEMA"),
			Particles->GetInstances(1) && Particles->GetInstances(1)->GetMaterial(0) ? *Particles->GetInstances(1)->GetMaterial(0)->GetName() : TEXT("NEMA")));

	// Poligon se uklanja da ne ostane u svijetu
	World->DestroyBlockAt(Standing, /*bDropItems=*/false);
	World->DestroyBlockAt(Stone, /*bDropItems=*/false);
	World->DestroyBlockAt(Ceiling, /*bDropItems=*/false);

	Finish();
	return 1.0f;
}

#endif
