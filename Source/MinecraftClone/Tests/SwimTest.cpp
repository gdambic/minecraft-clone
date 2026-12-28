// voxel.swimtest: plivanje ([WATER] swim u logu) - igrac lebdi nad najblizim dubokim morem dok se chunkovi ne ucitaju,
// padne u vodu, tone, pa drzi skok (plivanje gore) i pusti ga; Dirt drop pada u more i izroni. Headless run se nakon
// testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "FirstPersonCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"
#include "VoxelWorld.h"

class FSwimTest : public FVoxelTest
{
public:
	FSwimTest() : FVoxelTest(TEXT("[WATER]"), LogVoxelWorld) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FSwimTest> GSwimTestCommand(
	TEXT("voxel.swimtest"),
	TEXT("Izmjeri plivanje: pad u najblize duboko more, tonjenje, plivanje gore."));

float FSwimTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	AFirstPersonCharacter* Character = Player.Get();
	UCharacterMovementComponent* Move = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Move)
	{
		Warn(TEXT("swim: nema igraca"));
		return 0.f;
	}

	// Najblize more dublje od 8 blokova (dovoljno za tonjenje bez dna)
	const FIntVector PlayerGrid = World->WorldToGrid(Character->GetActorLocation());
	constexpr int32 MinDepth = 8;
	FIntPoint Target;
	if (!World->FindNearestSeaColumn(FIntPoint(PlayerGrid.X, PlayerGrid.Y), MinDepth, Target))
	{
		Warn(FString::Printf(TEXT("swim: nema mora dubljeg od %d blokova u krugu 512"), MinDepth));
		return 0.f;
	}

	// Lebdi 3 bloka iznad povrsine dok streaming ne ucita dno (Flying ne pada)
	const float SurfaceZ = World->GetWaterSurfaceZ();
	Character->SetActorLocation(World->GridToWorld(Target.X, Target.Y, World->SeaLevel + 3), false, nullptr, ETeleportType::TeleportPhysics);
	Move->Velocity = FVector::ZeroVector;
	Move->SetMovementMode(MOVE_Flying);
	Log(FString::Printf(TEXT("swim: stupac (%d,%d), dno Z=%d, povrsina Z=%.1f, gravitacija %.0f, MaxSwimSpeed %.0f, Buoyancy %.2f"),
		Target.X, Target.Y, World->GetTerrainHeightAt(Target.X, Target.Y), SurfaceZ, Move->GetGravityZ(), Move->MaxSwimSpeed, Move->Buoyancy));

	// Plutanje dropa (faza 5): Dirt 3 bloka dalje (izvan pickup zone) pada u
	// more odmah; drop sam ispise "[WATER] drop ... izronio", ovdje samo visina
	const FVector DropStart = World->GridToWorld(Target.X + 3, Target.Y, World->SeaLevel + 3);
	float DropSurfaceZ = 0.f;
	const bool bDropOverSea = World->GetSeaSurfaceAt(DropStart, DropSurfaceZ);
	TWeakObjectPtr<AItemDrop> WeakDrop = AItemDrop::SpawnItemDrop(World, EItemType::Dirt, DropStart);
	Log(FString::Printf(TEXT("drop test: Dirt na %s, more ispod: %s"),
		*DropStart.ToCompactString(), bDropOverSea ? TEXT("da") : TEXT("NE")));

	// Faze: 0..4 s lebdi, 4 s pusti (pada u vodu i tone), 10 s drzi skok do
	// povrsine i jos ~4 s na njoj, 18 s pusti
	constexpr float ReleaseAt = 4.f;
	constexpr float SwimUpAt = 10.f;
	constexpr float SwimUpEnd = 18.f;
	constexpr float EndAt = 21.f;
	constexpr float SampleEvery = 0.1f;

	Schedule(ReleaseAt, [this]()
	{
		if (AFirstPersonCharacter* P = Player.Get())
		{
			P->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		}
	});
	Schedule(SwimUpAt, [this]()
	{
		if (AFirstPersonCharacter* P = Player.Get())
		{
			P->SimulateInput(ESimulatedInput::Jump, true);
		}
	});
	Schedule(SwimUpEnd, [this]()
	{
		if (AFirstPersonCharacter* P = Player.Get())
		{
			P->SimulateInput(ESimulatedInput::Jump, false);
		}
	});
	for (float T = 0.f; T < ReleaseAt; T += SampleEvery)
	{
		Schedule(T + 0.01f, [this, WeakDrop, T, SurfaceZ]()
		{
			if (const AItemDrop* D = WeakDrop.Get())
			{
				Log(FString::Printf(TEXT("drop t=%4.2f sredina-povrsina=%7.1f"), T, D->GetActorLocation().Z - SurfaceZ));
			}
		});
	}
	for (float T = ReleaseAt; T <= EndAt + KINDA_SMALL_NUMBER; T += SampleEvery)
	{
		Schedule(T + 0.01f, [this, T, SurfaceZ, SwimUpAt, SwimUpEnd]()
		{
			AFirstPersonCharacter* P = Player.Get();
			if (!P)
			{
				return;
			}
			const UCharacterMovementComponent* M = P->GetCharacterMovement();
			const TCHAR* Phase = T < SwimUpAt ? TEXT("tone") : (T < SwimUpEnd ? TEXT("skok") : TEXT("pusten"));
			Log(FString::Printf(TEXT("swim t=%5.2f %-6s mod=%-9s sredina-povrsina=%7.1f vZ=%7.1f vXY=%5.1f"),
				T - ReleaseAt, Phase, *StaticEnum<EMovementMode>()->GetNameStringByValue(M->MovementMode).RightChop(5),
				P->GetActorLocation().Z - SurfaceZ, M->Velocity.Z, M->Velocity.Size2D()));
		});
	}
	return EndAt;
}

#endif
