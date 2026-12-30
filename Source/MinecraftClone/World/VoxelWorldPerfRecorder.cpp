// Snimka performansi igre (Docs/PLAN_PerfRecorder.md): uzorak po frameu iz AVoxelWorld::Tick.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "ChunkGenerator.h"
#include "VoxelChunkMap.h"
#include "VoxelChunkRenderer.h"
#include "VoxelWaterComponent.h"
#include "VoxelWorldSubsystem.h"
#include "BlockMiningComponent.h"
#include "CreatureBase.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "ProfilingDebugging/MiscTrace.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

/** voxel.perf.save - zapisi snimku sada (igra se nastavlja snimati) */
static FAutoConsoleCommandWithWorld GVoxelPerfSaveCmd(
	TEXT("voxel.perf.save"),
	TEXT("Zapisi dosadasnju snimku performansi u Saved/PerfSessions (snimanje se nastavlja)."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			AVoxelWorld* VoxelWorld = UVoxelWorldSubsystem::GetVoxelWorld(World);
			if (VoxelWorld && VoxelWorld->PerfRecorder.IsRecording())
			{
				VoxelWorld->PerfRecorder.AddEvent(TEXT("spremanje"), TEXT("voxel.perf.save"));
				VoxelWorld->PerfRecorder.Save();
			}
		}));

void AVoxelWorld::RecordPerfFrame(float DeltaSeconds)
{
	if (!PerfRecorder.IsRecording())
	{
		return;
	}
	FPerfFrameSample& Perf = PerfRecorder.Current();

	// Igrac: polozaj u blokovima, smjer pogleda, brzina i stanje kretanja
	if (const APlayerController* Controller = UGameplayStatics::GetPlayerController(GetWorld(), 0))
	{
		const FRotator View = Controller->GetControlRotation();
		Perf.Yaw = (float)FRotator::NormalizeAxis(View.Yaw);
		Perf.Pitch = (float)FRotator::NormalizeAxis(View.Pitch);
	}
	if (const ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0)))
	{
		const FVector Location = Player->GetActorLocation() / BlockSize;
		Perf.Position = FVector3f((float)Location.X, (float)Location.Y, (float)Location.Z);
		Perf.Speed = (float)Player->GetVelocity().Size();
		const UCharacterMovementComponent* Movement = Player->GetCharacterMovement();
		const AFirstPersonCharacter* FirstPerson = Cast<AFirstPersonCharacter>(Player);
		const UBlockMiningComponent* Mining = FirstPerson ? FirstPerson->GetMiningComponent() : nullptr;
		Perf.Flags = (FirstPerson && FirstPerson->IsCreativeFlying() ? (uint8)EPerfFlag::Flying : 0)
			| (Movement && Movement->IsFalling() ? (uint8)EPerfFlag::Falling : 0)
			| (Water->IsPlayerSwimming() ? (uint8)EPerfFlag::Swimming : 0)
			| (Water->IsCameraUnderwater() ? (uint8)EPerfFlag::CameraUnderwater : 0)
			| (Mining && Mining->IsMining() ? (uint8)EPerfFlag::Mining : 0);
	}

	// Chunkovi: ucitani, u generaciji, s podacima koji cekaju vizuale
	for (const TPair<FIntPoint, TUniquePtr<FVoxelChunk>>& Pair : *ChunkMap)
	{
		const FVoxelChunk& Chunk = *Pair.Value;
		Perf.ChunksLoaded++;
		Perf.ChunksGenerating += Chunk.State == EChunkState::Generating ? 1 : 0;
		Perf.ChunksAwaitingVisuals += Chunk.State == EChunkState::DataReady && !Renderer->HasVisuals(Chunk.Coord) ? 1 : 0;
	}

	// Jednom u sekundi: instance svih chunkova, stvorenja i dropovi
	PerfSlowSampleTimer += DeltaSeconds;
	if (PerfSlowSampleTimer >= 1.f)
	{
		PerfSlowSampleTimer = 0.f;
		Perf.Instances = 0;
		for (const TPair<FIntPoint, TUniquePtr<FVoxelChunk>>& Pair : *ChunkMap)
		{
			Perf.Instances += Renderer->CountInstances(Pair.Key, true, true);
		}
		Perf.Creatures = 0;
		for (TActorIterator<ACreatureBase> It(GetWorld()); It; ++It)
		{
			Perf.Creatures++;
		}
		Perf.Drops = 0;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			Perf.Drops++;
		}
	}

	PerfRecorder.Commit(DeltaSeconds);
}

/** voxel.perfprobe X Y Z yaw pitch radijus_podzemlja [smirivanje_s] [mjerenje_s] */
static FAutoConsoleCommandWithWorldAndArgs GVoxelPerfProbeCmd(
	TEXT("voxel.perfprobe"),
	TEXT("Igrac lebdi na (X Y Z) s pogledom (yaw pitch) uz zadani radijus vizuala podzemlja; izmjeri performanse i ugasi igru."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() < 6)
			{
				UE_LOG(LogVoxelWorld, Warning, TEXT("[PERFPROBE] ocekujem X Y Z yaw pitch radijus [smirivanje] [mjerenje]"));
				return;
			}
			if (AVoxelWorld* VoxelWorld = UVoxelWorldSubsystem::GetVoxelWorld(World))
			{
				VoxelWorld->RunPerfProbe(FIntVector(FCString::Atoi(*Args[0]), FCString::Atoi(*Args[1]), FCString::Atoi(*Args[2])),
					FCString::Atof(*Args[3]), FCString::Atof(*Args[4]), FCString::Atoi(*Args[5]),
					Args.Num() > 6 ? FCString::Atof(*Args[6]) : 20.f, Args.Num() > 7 ? FCString::Atof(*Args[7]) : 10.f);
			}
		}));

void AVoxelWorld::RunPerfProbe(const FIntVector& Target, float Yaw, float Pitch, int32 DeepRadius, float SettleSeconds, float MeasureSeconds)
{
	UndergroundVisualRadius = DeepRadius;
	UE_LOG(LogVoxelWorld, Log, TEXT("[PERFPROBE] radijus podzemlja %d, cilj (%d,%d,%d) yaw %.0f pitch %.0f"),
		DeepRadius, Target.X, Target.Y, Target.Z, Yaw, Pitch);

	// Prvo pricekati da se svijet oko spawna slozi, pa tek onda teleport (svjezi chunkovi grade se s novim radijusom)
	FTimerHandle MoveHandle;
	GetWorldTimerManager().SetTimer(MoveHandle, FTimerDelegate::CreateWeakLambda(this, [this, Target, Yaw, Pitch, SettleSeconds, MeasureSeconds]()
		{
			// Najbliza celija zraka (spilja ili iznad terena) s dvije slobodne celije, da igrac lebdi, a ne stoji u kamenu
			const FChunkGenParams& Params = ChunkMap->GetGenParams();
			const auto IsOpen = [&Params](const FIntVector& P)
			{
				return P.Z > FChunkGenerator::GetTerrainHeight(Params, P.X, P.Y) || FChunkGenerator::IsCaveCell(Params, P.X, P.Y, P.Z);
			};
			FIntVector Spot = Target;
			bool bFound = false;
			for (int32 Radius = 0; Radius <= 12 && !bFound; Radius++)
			{
				for (int32 DZ = -Radius; DZ <= Radius && !bFound; DZ++)
				{
					for (int32 DY = -Radius; DY <= Radius && !bFound; DY++)
					{
						for (int32 DX = -Radius; DX <= Radius && !bFound; DX++)
						{
							const FIntVector P = Target + FIntVector(DX, DY, DZ);
							if (FMath::Max3(FMath::Abs(DX), FMath::Abs(DY), FMath::Abs(DZ)) == Radius
								&& IsOpen(P) && IsOpen(P + FIntVector(0, 0, 1)) && IsOpen(P + FIntVector(0, 0, 2)))
							{
								Spot = P;
								bFound = true;
							}
						}
					}
				}
			}
			AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
			APlayerController* Controller = UGameplayStatics::GetPlayerController(GetWorld(), 0);
			if (!Player || !Controller)
			{
				return;
			}
			Player->SetCreativeFlying(true);
			Player->SetActorLocation(GridToWorld(Spot.X, Spot.Y, Spot.Z) + FVector(50.f, 50.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
			Controller->SetControlRotation(FRotator(Pitch, Yaw, 0.f));
			UE_LOG(LogVoxelWorld, Log, TEXT("[PERFPROBE] igrac na (%d,%d,%d)%s"), Spot.X, Spot.Y, Spot.Z, bFound ? TEXT("") : TEXT(" (zrak nije nadjen)"));

			const float MeasureStart = PerfRecorder.Now() + SettleSeconds;

			// Trace regija oko mjerenja (Unreal Insights, -trace=...): izvoz statistike samo za nju
			FTimerHandle RegionHandle;
			GetWorldTimerManager().SetTimer(RegionHandle, FTimerDelegate::CreateWeakLambda(this, []()
				{
					TRACE_BEGIN_REGION(TEXT("PerfProbe"));
				}), SettleSeconds, false);

			FTimerHandle MeasureHandle;
			GetWorldTimerManager().SetTimer(MeasureHandle, FTimerDelegate::CreateWeakLambda(this, [this, MeasureStart, Spot]()
				{
					const TArray<FPerfFrameSample>& Frames = PerfRecorder.GetFrames();
					int32 Count = 0;
					double Delta = 0.0, Game = 0.0, Render = 0.0, Gpu = 0.0, Draw = 0.0, World = 0.0;
					int32 Instances = 0;
					int32 DeepBuilt = 0;
					for (const FPerfFrameSample& F : Frames)
					{
						if (F.Time < MeasureStart)
						{
							continue;
						}
						Count++;
						Delta += F.DeltaMs;
						Game += F.GameMs;
						Render += F.RenderMs;
						Gpu += F.GpuMs;
						Draw += F.DrawCalls;
						World += F.WorldTickMs;
						Instances = F.Instances;
						DeepBuilt += F.DeepSectionsBuilt;
					}
					const double N = FMath::Max(Count, 1);
					UE_LOG(LogVoxelWorld, Log, TEXT("[PERFPROBE] rezultat radijus %d na (%d,%d,%d): %d frameova, %.1f FPS, frame %.2f ms, game %.2f, render %.2f, gpu %.2f, svijet %.2f ms, draw %.0f, instanci %d, odsjecaka izgradeno %d"),
						UndergroundVisualRadius, Spot.X, Spot.Y, Spot.Z, Count, 1000.0 / (Delta / N), Delta / N, Game / N, Render / N, Gpu / N,
						World / N, Draw / N, Instances, DeepBuilt);
					TRACE_END_REGION(TEXT("PerfProbe"));
					FPlatformMisc::RequestExit(false);
				}), SettleSeconds + MeasureSeconds, false);
		}), 4.f, false);
}
