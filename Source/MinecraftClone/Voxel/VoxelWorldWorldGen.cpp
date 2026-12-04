// Korak 10 plana svih blokova (Docs/PLAN_AllBlocks.md, odjeljak 5f): blokovi u svijetu.
// Ovdje je voxel.worldtest; pravila povrsine su u FChunkGenerator.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "Async/ParallelFor.h"
#include "BlockRegistry.h"
#include "ChunkGenerator.h"
#include "UndergroundGenerator.h"
#include "EngineUtils.h"
#include "TimerManager.h"

using namespace VoxelGrid;

/**
 * voxel.worldtest - provjeri korak 10 ([WORLD] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelWorldTestCmd(
	TEXT("voxel.worldtest"),
	TEXT("Provjeri korak 10: pijesak i pjescenjak pustinje i obale, strop nad spiljom, dno obale, diskovi pod vodom."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunWorldGenTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunWorldGenTest()
{
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Registry)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WORLD] test: nema registryja"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogTemp, Log, TEXT("[WORLD] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const auto FindBiome = [Registry](const TCHAR* Name)
	{
		for (int32 Index = 0; Index < Registry->GetBiomeCount(); Index++)
		{
			if (Registry->GetBiome(Index).Name == FName(Name))
			{
				return Index;
			}
		}
		return (int32)INDEX_NONE;
	};

	const FChunkGenParams& Params = CachedGenParams;
	const int32 Desert = FindBiome(TEXT("Desert"));
	Check(Desert != INDEX_NONE && Params.CoastBiome != INDEX_NONE && Registry->GetBiome(Params.CoastBiome).Name == TEXT("Beach"),
		FString::Printf(TEXT("biomi: pustinja %d, obala %d (placement coast)"), Desert, Params.CoastBiome));

	// --- Dio 10a: povrsina pustinje i obale ---

	// Raspodjela debljine pjescenjka pustinje na sirokom uzorku: nas noise nije Minecraftov
	// NormalNoise, pa se pojacanje ugada da percentili 1 i 99 pokriju raspon 0..30
	if (Desert != INDEX_NONE)
	{
		const FBiomeGenData& DesertData = Params.BiomeGenData[Desert];
		TArray<int32> Samples;
		for (int32 Y = -1024; Y < 1024; Y += 8)
		{
			for (int32 X = -1024; X < 1024; X += 8)
			{
				Samples.Add(FChunkGenerator::GetDeepLayers(Params, DesertData, X, Y));
			}
		}
		Samples.Sort();
		const auto Percentile = [&Samples](float P) { return Samples[FMath::Clamp((int32)(P * Samples.Num()), 0, Samples.Num() - 1)]; };
		Check(Percentile(0.01f) <= DesertData.DeepDepthRange / 10 && Percentile(0.99f) >= DesertData.DeepDepthRange * 9 / 10,
			FString::Printf(TEXT("pjescenjak pustinje na 2048x2048: p1 %d p10 %d p50 %d p90 %d p99 %d (raspon 0..%d, pojacanje noisea %.2f)"),
				Percentile(0.01f), Percentile(0.1f), Percentile(0.5f), Percentile(0.9f), Percentile(0.99f),
				DesertData.DeepDepthRange, Params.SurfaceSecondaryGain));
	}

	struct FArea
	{
		const TCHAR* Label;
		int32 Biome;
		int32 ExpectedRange;   // -1 = podrucje samo za diskove (bez provjere slojeva pijeska)
	};
	// Ocean: najblizi stupac oceana je uz obalu, gdje je dno plitko i zemljano - jedino tu diskovi imaju metu
	const FArea Areas[] = { { TEXT("pustinja"), Desert, 30 }, { TEXT("obala"), Params.CoastBiome, 6 },
		{ TEXT("plitki ocean"), Params.OceanBiome, -1 } };
	constexpr int32 Radius = 3;   // 7x7 chunkova oko najblizeg stupca bioma
	TMap<FString, int32> TotalDisks;
	TMap<FString, int32> TotalDiskCells;
	for (const FArea& Area : Areas)
	{
		FIntPoint Column;
		if (Area.Biome < 0 || !FindNearestBiomeColumn(Area.Biome, Column))
		{
			Check(false, FString::Printf(TEXT("%s: nema stupca bioma unutar +-1024"), Area.Label));
			continue;
		}
		const FIntPoint Center = GridToChunk(FIntVector(Column.X, Column.Y, 0));

		TArray<FIntPoint> Coords;
		for (int32 DY = -Radius; DY <= Radius; DY++)
		{
			for (int32 DX = -Radius; DX <= Radius; DX++)
			{
				Coords.Add(Center + FIntPoint(DX, DY));
			}
		}
		TArray<TArray<EBlockType>> ChunkBlocks;
		TArray<TArray<uint8>> Biomes;
		ChunkBlocks.SetNum(Coords.Num());
		Biomes.SetNum(Coords.Num());
		const double Start = FPlatformTime::Seconds();
		ParallelFor(Coords.Num(), [&](int32 Index)
			{
				ChunkBlocks[Index] = FChunkGenerator::GenerateChunkData(Params, Coords[Index], Biomes[Index]);
			});
		const double GenMs = (FPlatformTime::Seconds() - Start) * 1000.0;

		// --- Dio 10b: diskovi na dnu pod vodom. Isto podrucje bez diskova: svaka razlika mora biti
		// u krugu diska cije ishodiste je voda iznad dna, a svaka celija mete u krugu mora se promijeniti ---
		if (Params.Underground && !Params.Underground->Disks.IsEmpty())
		{
			const TArray<FDiskFeature>& Disks = Params.Underground->Disks;
			FChunkGenParams NoDisks = Params;
			TSharedPtr<FUndergroundGenData, ESPMode::ThreadSafe> Data = MakeShared<FUndergroundGenData, ESPMode::ThreadSafe>(*Params.Underground);
			Data->Disks.Reset();
			NoDisks.Underground = Data;
			TArray<TArray<EBlockType>> Plain;
			Plain.SetNum(Coords.Num());
			ParallelFor(Coords.Num(), [&](int32 Index)
				{
					TArray<uint8> Unused;
					Plain[Index] = FChunkGenerator::GenerateChunkData(NoDisks, Coords[Index], Unused);
				});

			TArray<int32> PerDisk;
			PerDisk.SetNumZeroed(Disks.Num());
			TArray<int32> CellsPerDisk;
			CellsPerDisk.SetNumZeroed(Disks.Num());
			int32 Outside = 0;
			int32 Missed = 0;
			int32 OriginNotWater = 0;
			int32 InnerChunks = 0;
			for (int32 Index = 0; Index < Coords.Num(); Index++)
			{
				const FIntPoint Coord = Coords[Index];
				const bool bInner = FMath::Abs(Coord.X - Center.X) < Radius && FMath::Abs(Coord.Y - Center.Y) < Radius;
				TArray<FDiskPlacement> Placements;
				for (int32 DY = -1; DY <= 1; DY++)
				{
					for (int32 DX = -1; DX <= 1; DX++)
					{
						TArray<FDiskPlacement> Own;
						FUndergroundGenerator::GetDiskPlacements(Params, Coord + FIntPoint(DX, DY), Own);
						if (DX == 0 && DY == 0 && bInner)
						{
							InnerChunks++;
							for (const FDiskPlacement& Placement : Own)
							{
								PerDisk[Placement.Feature]++;
								const FIntVector& O = Placement.Origin;
								OriginNotWater += FChunkGenerator::IsSeaWater(Params, O.X, O.Y, O.Z)
									&& FChunkGenerator::GetGroundHeight(Params, O.X, O.Y) == O.Z - 1 ? 0 : 1;
							}
						}
						Placements.Append(Own);
					}
				}

				const FIntVector Origin = ChunkOrigin(Coord);
				for (int32 LocalY = 0; LocalY < ChunkSize; LocalY++)
				{
					for (int32 LocalX = 0; LocalX < ChunkSize; LocalX++)
					{
						const FIntVector Cell2D(Origin.X + LocalX, Origin.Y + LocalY, 0);
						for (int32 Z = WorldMinZ + 1; Z <= WorldMaxZ; Z++)
						{
							const int32 Cell = LocalIndex(FIntVector(LocalX, LocalY, Z));
							const EBlockType Before = Plain[Index][Cell];
							const EBlockType After = ChunkBlocks[Index][Cell];
							int32 Covering = INDEX_NONE;   // prvi disk ciji krug sadrzi celiju i kojem je stari blok meta
							bool bCoversResult = false;
							for (const FDiskPlacement& Placement : Placements)
							{
								const FDiskFeature& Disk = Disks[Placement.Feature];
								const int32 DX = Cell2D.X - Placement.Origin.X;
								const int32 DY = Cell2D.Y - Placement.Origin.Y;
								if (DX * DX + DY * DY > Placement.Radius * Placement.Radius
									|| Z > Placement.Origin.Z + Disk.HalfHeight || Z <= Placement.Origin.Z - Disk.HalfHeight - 1)
								{
									continue;
								}
								if (Covering == INDEX_NONE && Disk.Targets.Contains(Before))
								{
									Covering = Placement.Feature;
								}
								bCoversResult |= After == Disk.Block || After == Disk.BelowAirBlock;
							}
							if (Before != After)
							{
								Outside += Covering == INDEX_NONE || !bCoversResult ? 1 : 0;
								if (Covering != INDEX_NONE && bInner)
								{
									CellsPerDisk[Covering]++;
								}
							}
							else
							{
								Missed += Covering != INDEX_NONE ? 1 : 0;
							}
						}
					}
				}
			}

			FString Counts;
			for (int32 DiskIndex = 0; DiskIndex < Disks.Num(); DiskIndex++)
			{
				Counts += FString::Printf(TEXT(" %s %d (%.2f po chunku, %d celija)"), *Disks[DiskIndex].Name, PerDisk[DiskIndex],
					(float)PerDisk[DiskIndex] / FMath::Max(InnerChunks, 1), CellsPerDisk[DiskIndex]);
			}
			Check(OriginNotWater == 0 && Outside == 0 && Missed == 0, FString::Printf(
				TEXT("%s diskovi u %d unutarnjih chunkova:%s; ishodiste nije voda nad dnom %d, promjena izvan diska %d, propustena meta %d"),
				Area.Label, InnerChunks, *Counts, OriginNotWater, Outside, Missed));
			for (int32 DiskIndex = 0; DiskIndex < Disks.Num(); DiskIndex++)
			{
				TotalDisks.FindOrAdd(Disks[DiskIndex].Name) += PerDisk[DiskIndex];
				TotalDiskCells.FindOrAdd(Disks[DiskIndex].Name) += CellsPerDisk[DiskIndex];
			}
		}

		if (Area.ExpectedRange < 0)
		{
			continue;
		}

		int32 LandColumns = 0;
		int32 CheckedColumns = 0;
		int32 WrongLayers = 0;
		FString FirstWrong;
		int32 DeepSum = 0;
		int32 DeepMin = MAX_int32;
		int32 DeepMax = 0;
		int32 CeilingCells = 0;
		int32 HangingSand = 0;
		int32 Logs = 0;
		int32 ShallowColumns = 0;
		int32 ShallowWrong = 0;
		int32 DeepColumns = 0;
		int32 DeepWrong = 0;
		for (int32 Index = 0; Index < Coords.Num(); Index++)
		{
			const TArray<EBlockType>& Chunk = ChunkBlocks[Index];
			const FIntVector Origin = ChunkOrigin(Coords[Index]);
			for (int32 LocalY = 0; LocalY < ChunkSize; LocalY++)
			{
				for (int32 LocalX = 0; LocalX < ChunkSize; LocalX++)
				{
					const auto At = [&Chunk, LocalX, LocalY](int32 Z) { return Chunk[LocalIndex(FIntVector(LocalX, LocalY, Z))]; };

					// Nijedan pijesak nad zrakom, u cijelom podrucju
					for (int32 Z = WorldMinZ + 1; Z <= WorldMaxZ; Z++)
					{
						HangingSand += At(Z) == EBlockType::Sand && At(Z - 1) == EBlockType::Air ? 1 : 0;
					}
					if (Biomes[Index][ColumnIndex(LocalX, LocalY)] != Area.Biome)
					{
						continue;
					}

					const int32 X = Origin.X + LocalX;
					const int32 Y = Origin.Y + LocalY;
					const int32 Height = FChunkGenerator::GetTerrainHeight(Params, X, Y);
					const FBiomeGenData Surface = FChunkGenerator::GetColumnSurface(Params, Area.Biome, Height);
					const int32 DeepLayers = FChunkGenerator::GetDeepLayers(Params, Surface, X, Y);
					for (int32 Z = Height + 1; Z <= WorldMaxZ; Z++)
					{
						Logs += At(Z) == EBlockType::OakLog || At(Z) == EBlockType::BirchLog ? 1 : 0;
					}
					if (Height < Params.SeaLevel)
					{
						// Dno: plitko pijesak (Minecraftova grana water -6), duboko sljunak
						const bool bShallow = Params.SeaLevel - Height <= Params.ShallowWaterDepth;
						const EBlockType Expected = bShallow ? EBlockType::Sand : EBlockType::Gravel;
						if (At(Height) != EBlockType::Air)
						{
							(bShallow ? ShallowColumns : DeepColumns)++;
							(bShallow ? ShallowWrong : DeepWrong) += At(Height) != Expected && At(Height) != EBlockType::Sandstone ? 1 : 0;
						}
						if (!bShallow)
						{
							continue;
						}
					}
					else
					{
						LandColumns++;
					}

					DeepSum += DeepLayers;
					DeepMin = FMath::Min(DeepMin, DeepLayers);
					DeepMax = FMath::Max(DeepMax, DeepLayers);

					// Strop nad spiljom: pjescenjak u povrsinskom sloju sa zrakom ispod
					const int32 SurfaceBottom = Height - Surface.SubsurfaceDepth;
					bool bCarved = false;
					for (int32 Z = Height; Z > SurfaceBottom - DeepLayers - 1 && Z > WorldMinZ; Z--)
					{
						bCarved |= At(Z) == EBlockType::Air;
						CeilingCells += Z > SurfaceBottom && At(Z) == EBlockType::Sandstone && At(Z - 1) == EBlockType::Air ? 1 : 0;
					}
					if (bCarved)
					{
						continue;   // spilja u stupcu - slojeve provjerava samo neizdubljen stupac
					}

					// Neizdubljen stupac: SubsurfaceDepth pijeska, DeepLayers pjescenjka, pa ni jedno ni drugo
					CheckedColumns++;
					bool bOk = true;
					for (int32 Z = Height; Z >= SurfaceBottom - DeepLayers - 2 && Z > WorldMinZ; Z--)
					{
						const EBlockType Expected = Z > SurfaceBottom ? EBlockType::Sand
							: Z > SurfaceBottom - DeepLayers ? EBlockType::Sandstone : EBlockType::Air;
						bOk &= Expected == EBlockType::Air ? At(Z) != EBlockType::Sand && At(Z) != EBlockType::Sandstone
							: At(Z) == Expected;
					}
					if (!bOk && WrongLayers++ == 0)
					{
						FirstWrong = FString::Printf(TEXT(" (prvi (%d,%d) vrh Z=%d, pjescenjak %d)"), X, Y, Height, DeepLayers);
					}
				}
			}
		}

		const int32 Columns = FMath::Max(LandColumns + ShallowColumns, 1);
		UE_LOG(LogTemp, Log, TEXT("[WORLD] %s oko (%d,%d): %dx%d chunkova za %.0f ms, stupaca na kopnu %d, pod plitkim morem %d, pod dubokim %d"),
			Area.Label, Column.X, Column.Y, Radius * 2 + 1, Radius * 2 + 1, GenMs, LandColumns, ShallowColumns, DeepColumns);
		Check(CheckedColumns > 0 && WrongLayers == 0, FString::Printf(
			TEXT("%s slojevi: %d neizdubljenih stupaca, pijesak %d sloja pa pjescenjak prosjek %.1f (%d..%d, ocekivano 0..%d); krivih %d%s"),
			Area.Label, CheckedColumns, Params.BiomeGenData[Area.Biome].SubsurfaceDepth, (float)DeepSum / Columns,
			DeepMin == MAX_int32 ? 0 : DeepMin, DeepMax, Area.ExpectedRange, WrongLayers, *FirstWrong));
		Check(DeepMax <= Area.ExpectedRange && DeepMax >= Area.ExpectedRange / 2, FString::Printf(
			TEXT("%s: najdeblji pjescenjak %d unutar 0..%d i barem pola raspona"), Area.Label, DeepMax, Area.ExpectedRange));
		Check(HangingSand == 0, FString::Printf(TEXT("%s: pijesak nad zrakom %d, pjescenjak kao strop nad spiljom %d"),
			Area.Label, HangingSand, CeilingCells));
		Check(Logs == 0, FString::Printf(TEXT("%s: debala na stupcima bioma %d (biom nema stabala)"), Area.Label, Logs));
		Check(ShallowWrong == 0 && DeepWrong == 0, FString::Printf(
			TEXT("%s dno: plitko pijesak (%d stupaca, krivih %d), duboko sljunak (%d stupaca, krivih %d)"),
			Area.Label, ShallowColumns, ShallowWrong, DeepColumns, DeepWrong));
	}

	if (Params.Underground)
	{
		FString Totals;
		bool bAll = !Params.Underground->Disks.IsEmpty();
		for (const FDiskFeature& Disk : Params.Underground->Disks)
		{
			const int32 Count = TotalDisks.FindRef(Disk.Name);
			const int32 Cells = TotalDiskCells.FindRef(Disk.Name);
			bAll &= Count > 0 && Cells > 0;
			Totals += FString::Printf(TEXT(" %s %d (%d celija)"), *Disk.Name, Count, Cells);
		}
		Check(bAll, FString::Printf(TEXT("diskovi: svaka vrsta postavljena i nesto zamijenila:%s"), *Totals));
	}

	UE_LOG(LogTemp, Log, TEXT("[WORLD] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.f;
}
