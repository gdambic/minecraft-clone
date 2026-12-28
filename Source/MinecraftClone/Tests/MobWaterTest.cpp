// voxel.mobwatertest: mobovi ne ulaze u more ([WATER] mob u logu) - igrac stane na najblizu obalu s plitkim morem,
// kraj njega se stvori 6 ovaca na kopnu (bjeze od igraca prema moru) i jedna u moru (mora izaci). Headless run se
// nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "Components/CapsuleComponent.h"
#include "FirstPersonCharacter.h"
#include "MinecraftClone.h"
#include "MobBase.h"
#include "VoxelWorld.h"

class FMobWaterTest : public FVoxelTest
{
public:
	FMobWaterTest() : FVoxelTest(TEXT("[WATER]"), LogVoxelWorld) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;

private:
	TArray<TWeakObjectPtr<AMobBase>> LandMobs;
	TWeakObjectPtr<AMobBase> SeaMob;
	int32 MaxLandInSea = 0;
	float SeaMobExitTime = -1.f;
};

static TVoxelTestCommand<FMobWaterTest> GMobWaterTestCommand(
	TEXT("voxel.mobwatertest"),
	TEXT("Provjeri da mobovi ne ulaze u more i da mob iz mora izade."));

float FMobWaterTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	AFirstPersonCharacter* Character = Player.Get();
	TSubclassOf<AMobBase> MobClass = World->MobSpawns.Num() > 0 ? World->MobSpawns[0].MobClass : nullptr;
	if (!Character || !MobClass)
	{
		Warn(TEXT("mob test: nema igraca ili klase moba"));
		return 0.f;
	}

	// Najbliza obala: kopno visine 0..1 kojem je 2 stupca dalje plitko more (dno -1..-3)
	const int32 SeaLevel = World->SeaLevel;
	const FIntVector PlayerGrid = World->WorldToGrid(Character->GetActorLocation());
	const FIntPoint Dirs[] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
	FIntPoint Shore;
	FIntPoint SeaDir;
	int64 BestDistSq = TNumericLimits<int64>::Max();
	for (int32 DY = -256; DY <= 256; DY += 2)
	{
		for (int32 DX = -256; DX <= 256; DX += 2)
		{
			const int64 DistSq = (int64)DX * DX + (int64)DY * DY;
			const int32 X = PlayerGrid.X + DX;
			const int32 Y = PlayerGrid.Y + DY;
			const int32 H = DistSq < BestDistSq ? World->GetTerrainHeightAt(X, Y) : -1000;
			if (H < SeaLevel || H > SeaLevel + 1)
			{
				continue;
			}
			for (const FIntPoint& D : Dirs)
			{
				const int32 SeaH = World->GetTerrainHeightAt(X + 2 * D.X, Y + 2 * D.Y);
				// Iza obale mora biti kopno da igrac ima gdje stati
				if (SeaH <= SeaLevel - 1 && SeaH >= SeaLevel - 3 && World->IsLandColumn(X - 4 * D.X, Y - 4 * D.Y))
				{
					BestDistSq = DistSq;
					Shore = FIntPoint(X, Y);
					SeaDir = D;
					break;
				}
			}
		}
	}
	if (BestDistSq == TNumericLimits<int64>::Max())
	{
		Warn(TEXT("mob test: nema obale s plitkim morem u krugu 256"));
		return 0.f;
	}

	// Igrac 4 bloka u kopno: ovce od njega bjeze prema moru
	const FIntPoint PlayerCol = Shore - SeaDir * 4;
	Character->SetActorLocation(World->GridToWorld(PlayerCol.X, PlayerCol.Y, World->GetGroundHeightAt(PlayerCol.X, PlayerCol.Y) + 2),
		false, nullptr, ETeleportType::TeleportPhysics);
	const FIntPoint SeaCol = Shore + SeaDir * 2;
	Log(FString::Printf(TEXT("mob test: obala (%d,%d), more prema (%d,%d), igrac (%d,%d), ovca u moru (%d,%d) dno Z=%d"),
		Shore.X, Shore.Y, SeaDir.X, SeaDir.Y, PlayerCol.X, PlayerCol.Y, SeaCol.X, SeaCol.Y, World->GetTerrainHeightAt(SeaCol.X, SeaCol.Y)));

	constexpr float SpawnAt = 6.f;    // navmesh oko nove pozicije igraca
	constexpr float TestTime = 60.f;

	Schedule(SpawnAt, [this, World, MobClass, Shore, SeaDir, SeaCol]()
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		// Kopno izmedu igraca i obale, uz rub mora
		const FIntPoint Side(SeaDir.Y, SeaDir.X);
		for (int32 I = 0; I < 6; I++)
		{
			const FIntPoint Col = Shore - SeaDir * (I % 2) + Side * (I / 2 - 1) * 2;
			if (!World->IsLandColumn(Col.X, Col.Y))
			{
				continue;
			}
			const FVector Pos = World->GridToWorld(Col.X, Col.Y, World->GetGroundHeightAt(Col.X, Col.Y) + 1) + FVector(0.f, 0.f, 50.f);
			LandMobs.Add(World->GetWorld()->SpawnActor<AMobBase>(MobClass, Pos, FRotator::ZeroRotator, Params));
		}
		const FVector SeaPos = World->GridToWorld(SeaCol.X, SeaCol.Y, World->GetTerrainHeightAt(SeaCol.X, SeaCol.Y) + 1) + FVector(0.f, 0.f, 50.f);
		SeaMob = World->GetWorld()->SpawnActor<AMobBase>(MobClass, SeaPos, FRotator::ZeroRotator, Params);
		Log(FString::Printf(TEXT("mob test: %d ovaca na kopnu, ovca u moru: %s"),
			LandMobs.Num(), SeaMob.IsValid() ? TEXT("da") : TEXT("NE")));
	});

	for (float T = 1.f; T <= TestTime; T += 1.f)
	{
		Schedule(SpawnAt + T, [this, World, T, TestTime]()
		{
			int32 InSea = 0;
			for (const TWeakObjectPtr<AMobBase>& Mob : LandMobs)
			{
				float SurfaceZ = 0.f;
				if (Mob.IsValid() && World->GetSeaSurfaceAt(Mob->GetActorLocation(), SurfaceZ))
				{
					// U vodi = stopala ispod plohe; sredina malo preko ruba obale sa
					// stopalima na kopnu nije more
					const float FeetZ = Mob->GetActorLocation().Z - Mob->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
					const bool bInWater = FeetZ < SurfaceZ;
					InSea += bInWater ? 1 : 0;
					const FVector L = Mob->GetActorLocation();
					Warn(FString::Printf(TEXT("mob t=%.0f %s nad stupcem mora (%.0f,%.0f), stopala %.1f od plohe -> %s"),
						T, *Mob->GetName(), L.X, L.Y, FeetZ - SurfaceZ, bInWater ? TEXT("U VODI") : TEXT("na rubu kopna")));
				}
			}
			MaxLandInSea = FMath::Max(MaxLandInSea, InSea);

			float SurfaceZ = 0.f;
			if (SeaMobExitTime < 0.f && SeaMob.IsValid()
				&& !World->GetSeaSurfaceAt(SeaMob->GetActorLocation(), SurfaceZ))
			{
				SeaMobExitTime = T;
				Log(FString::Printf(TEXT("mob t=%.0f ovca iz mora izasla na kopno"), T));
			}

			if (T >= TestTime)
			{
				Log(FString::Printf(TEXT("mob test GOTOVO: kopnenih ovaca nad morem najvise %d (mora 0), ovca iz mora %s -> %s"),
					MaxLandInSea,
					SeaMobExitTime >= 0.f ? *FString::Printf(TEXT("izasla nakon %.0f s"), SeaMobExitTime) : TEXT("NIJE izasla"),
					MaxLandInSea == 0 && SeaMobExitTime >= 0.f ? TEXT("OK") : TEXT("FAIL")));
			}
		});
	}
	return SpawnAt + TestTime;
}

#endif
