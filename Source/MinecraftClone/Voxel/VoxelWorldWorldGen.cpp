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
#include "MinecraftClone.h"

using namespace VoxelGrid;

/**
 * voxel.worldtest - provjeri korak 10 ([WORLD] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelWorldTestCmd(
	TEXT("voxel.worldtest"),
	TEXT("Provjeri korak 10: pijesak i pjescenjak pustinje i obale, strop nad spiljom, dno obale, diskovi pod vodom, biljke, geode."),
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
		UE_LOG(LogVoxelGen, Warning, TEXT("[WORLD] test: nema registryja"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelGen, Log, TEXT("[WORLD] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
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
			// Bez biljaka u oba niza: disk na rubu kopna mijenja podlogu, pa i biljku na njoj
			const TArray<FDiskFeature>& Disks = Params.Underground->Disks;
			FChunkGenParams NoPlants = Params;
			NoPlants.Vegetation = nullptr;
			FChunkGenParams NoDisks = NoPlants;
			TSharedPtr<FUndergroundGenData, ESPMode::ThreadSafe> Data = MakeShared<FUndergroundGenData, ESPMode::ThreadSafe>(*Params.Underground);
			Data->Disks.Reset();
			NoDisks.Underground = Data;
			TArray<TArray<EBlockType>> Plain;
			TArray<TArray<EBlockType>> WithDisks;
			Plain.SetNum(Coords.Num());
			WithDisks.SetNum(Coords.Num());
			ParallelFor(Coords.Num(), [&](int32 Index)
				{
					TArray<uint8> Unused;
					Plain[Index] = FChunkGenerator::GenerateChunkData(NoDisks, Coords[Index], Unused);
					WithDisks[Index] = FChunkGenerator::GenerateChunkData(NoPlants, Coords[Index], Unused);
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
							const EBlockType After = WithDisks[Index][Cell];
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
		UE_LOG(LogVoxelGen, Log, TEXT("[WORLD] %s oko (%d,%d): %dx%d chunkova za %.0f ms, stupaca na kopnu %d, pod plitkim morem %d, pod dubokim %d"),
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

	RunVegetationChecks(Check);
	RunGeodeChecks(Check);

	UE_LOG(LogVoxelGen, Log, TEXT("[WORLD] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.f;
}

void AVoxelWorld::RunVegetationChecks(TFunctionRef<void(bool, const FString&)> Check)
{
	// --- Dio 10c: biljke na povrsini (FVegetationGenerator, Vegetation.json) ---
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FChunkGenParams& Params = CachedGenParams;
	if (!Params.Vegetation || Params.Vegetation->Features.IsEmpty())
	{
		Check(false, TEXT("biljke: Vegetation.json nije ucitan"));
		return;
	}
	const FVegetationGenData& Vegetation = *Params.Vegetation;

	// Vrste koje znacajke postavljaju
	TSet<EBlockType> PlantTypes;
	for (const FVegetationFeature& Feature : Vegetation.Features)
	{
		for (const TArray<FVegetationBlock>* List : { &Feature.Blocks, &Feature.LowBlocks, &Feature.HighBlocks })
		{
			for (const FVegetationBlock& Block : *List)
			{
				PlantTypes.Add(Block.Type);
			}
		}
	}

	// BIOME_INFO_NOISE (Minecraftov SimplexNoise): vrijednosti u -1..1 i udio ispod praga -0.8 na kutovima chunkova
	{
		int32 Below = 0;
		int32 Samples = 0;
		double Min = 1.0;
		double Max = -1.0;
		for (int32 CY = -256; CY < 256; CY++)
		{
			for (int32 CX = -256; CX < 256; CX++)
			{
				const double Value = Vegetation.CountNoise.Sample(CX * ChunkSize / 200.0, CY * ChunkSize / 200.0);
				Min = FMath::Min(Min, Value);
				Max = FMath::Max(Max, Value);
				Below += Value < -0.8 ? 1 : 0;
				Samples++;
			}
		}
		Check(Min >= -1.0 && Max <= 1.0 && Min < -0.8 && Max > 0.8, FString::Printf(
			TEXT("BIOME_INFO_NOISE na %d kutova chunkova: %.3f..%.3f, ispod -0.8 %.1f %%"),
			Samples, Min, Max, 100.0 * Below / Samples));
	}

	struct FPlantArea
	{
		const TCHAR* Label;
		const TCHAR* Biome;
		TArray<TArray<EBlockType>> Required;   // iz svake skupine mora postojati barem jedna vrsta
	};
	const FPlantArea Areas[] = {
		{ TEXT("ravnica"), TEXT("Plains"), { { EBlockType::ShortGrass }, { EBlockType::TallGrass }, { EBlockType::Bush },
			{ EBlockType::Dandelion, EBlockType::Poppy, EBlockType::AzureBluet, EBlockType::OxeyeDaisy, EBlockType::Cornflower,
				EBlockType::OrangeTulip, EBlockType::RedTulip, EBlockType::PinkTulip, EBlockType::WhiteTulip } } },
		{ TEXT("pustinja"), TEXT("Desert"), { { EBlockType::DeadBush }, { EBlockType::ShortDryGrass, EBlockType::TallDryGrass } } },
		{ TEXT("obala"), TEXT("Beach"), {} },
	};
	constexpr int32 Radius = 3;
	for (const FPlantArea& Area : Areas)
	{
		int32 Biome = INDEX_NONE;
		for (int32 Index = 0; Index < Registry->GetBiomeCount(); Index++)
		{
			Biome = Registry->GetBiome(Index).Name == FName(Area.Biome) ? Index : Biome;
		}
		FIntPoint Column;
		if (Biome == INDEX_NONE || !FindNearestBiomeColumn(Biome, Column))
		{
			Check(false, FString::Printf(TEXT("biljke, %s: nema stupca bioma"), Area.Label));
			continue;
		}
		FIntPoint Center = GridToChunk(FIntVector(Column.X, Column.Y, 0));

		// Ravnica i pustinja: najblizi chunk kojem je sredina svih 5x5 chunkova oko njega u biomu,
		// da podrucje bude unutrasnjost bioma, a ne rub (obala je uzak pojas, za nju vrijedi najblizi stupac)
		if (Area.Required.Num() > 0)
		{
			const auto IsInterior = [&Params, Biome](const FIntPoint& Chunk)
			{
				for (int32 DY = -2; DY <= 2; DY++)
				{
					for (int32 DX = -2; DX <= 2; DX++)
					{
						const FIntVector Middle = ChunkOrigin(Chunk + FIntPoint(DX, DY)) + FIntVector(ChunkSize / 2, ChunkSize / 2, 0);
						if (FChunkGenerator::GetBiomeIndex(Params, Middle.X, Middle.Y) != Biome)
						{
							return false;
						}
					}
				}
				return true;
			};
			bool bFound = false;
			for (int32 Ring = 0; Ring <= 96 && !bFound; Ring++)
			{
				for (int32 DY = -Ring; DY <= Ring && !bFound; DY++)
				{
					for (int32 DX = -Ring; DX <= Ring && !bFound; DX++)
					{
						if (FMath::Max(FMath::Abs(DX), FMath::Abs(DY)) == Ring && IsInterior(Center + FIntPoint(DX, DY)))
						{
							Center += FIntPoint(DX, DY);
							bFound = true;
						}
					}
				}
			}
			if (!bFound)
			{
				Check(false, FString::Printf(TEXT("biljke, %s: nema 5x5 chunkova bioma unutar 96 chunkova"), Area.Label));
				continue;
			}
			Column = FIntPoint(ChunkOrigin(Center).X, ChunkOrigin(Center).Y);
		}
		TArray<FIntPoint> Coords;
		for (int32 DY = -Radius; DY <= Radius; DY++)
		{
			for (int32 DX = -Radius; DX <= Radius; DX++)
			{
				Coords.Add(Center + FIntPoint(DX, DY));
			}
		}

		// Isto podrucje s biljkama i bez njih: biljke se dodaju samo u zrak, a stablo smije zauzeti mjesto biljke
		FChunkGenParams NoPlants = Params;
		NoPlants.Vegetation = nullptr;
		TArray<TArray<EBlockType>> PlantBlocks;
		TArray<TArray<uint16>> States;
		TArray<TArray<EBlockType>> Bare;
		PlantBlocks.SetNum(Coords.Num());
		States.SetNum(Coords.Num());
		Bare.SetNum(Coords.Num());
		double PlantMs = 0.0;
		double BareMs = 0.0;
		for (int32 Pass = 0; Pass < 2; Pass++)
		{
			const double Start = FPlatformTime::Seconds();
			ParallelFor(Coords.Num(), [&](int32 Index)
				{
					TArray<uint8> Unused;
					if (Pass == 0)
					{
						PlantBlocks[Index] = FChunkGenerator::GenerateChunkData(Params, Coords[Index], Unused, &States[Index]);
					}
					else
					{
						Bare[Index] = FChunkGenerator::GenerateChunkData(NoPlants, Coords[Index], Unused);
					}
				});
			(Pass == 0 ? PlantMs : BareMs) = (FPlatformTime::Seconds() - Start) * 1000.0;
		}

		TMap<EBlockType, int32> Counts;
		int32 BadGround = 0;
		int32 InSea = 0;
		int32 BrokenDouble = 0;
		int32 NotAddedToAir = 0;
		int32 OtherChanges = 0;
		FString FirstBad;
		for (int32 Index = 0; Index < Coords.Num(); Index++)
		{
			const TArray<EBlockType>& Chunk = PlantBlocks[Index];
			const FIntVector Origin = ChunkOrigin(Coords[Index]);
			const auto StateAt = [&States, Index](int32 Cell) { return States[Index].Num() == BlocksPerChunk ? States[Index][Cell] : (uint16)0; };
			for (int32 LocalY = 0; LocalY < ChunkSize; LocalY++)
			{
				for (int32 LocalX = 0; LocalX < ChunkSize; LocalX++)
				{
					for (int32 Z = WorldMinZ + 1; Z < WorldMaxZ; Z++)
					{
						const int32 Cell = LocalIndex(FIntVector(LocalX, LocalY, Z));
						const EBlockType Type = Chunk[Cell];
						const EBlockType Before = Bare[Index][Cell];
						if (Type == Before)
						{
							continue;
						}
						if (!PlantTypes.Contains(Type))
						{
							// Bez biljaka ovdje je bilo nesto drugo: dopusteno samo kad je stablo dobilo celiju koju
							// je bez biljaka izgubilo (redoslijed biljaka i stabala), inace je razlika greska
							OtherChanges++;
							continue;
						}
						NotAddedToAir += Before == EBlockType::Air ? 0 : 1;
						Counts.FindOrAdd(Type)++;

						const int32 X = Origin.X + LocalX;
						const int32 Y = Origin.Y + LocalY;
						InSea += FChunkGenerator::IsSeaWater(Params, X, Y, Z) ? 1 : 0;
						const EBlockType Below = Chunk[LocalIndex(FIntVector(LocalX, LocalY, Z - 1))];
						const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
						const uint16* UpperState = Vegetation.UpperStates.Find(Type);
						if (UpperState && StateAt(Cell) == *UpperState)
						{
							BrokenDouble += Below == Type && StateAt(LocalIndex(FIntVector(LocalX, LocalY, Z - 1))) != *UpperState ? 0 : 1;
							continue;
						}
						if (UpperState)
						{
							const int32 Above = LocalIndex(FIntVector(LocalX, LocalY, Z + 1));
							BrokenDouble += Chunk[Above] == Type && StateAt(Above) == *UpperState ? 0 : 1;
						}
						bool bGroundOk = true;
						if (Def && UBlockRegistry::IsPlantOnGround(Def->Behavior))
						{
							bGroundOk = Registry->PlantMayPlaceOn(*Def, Below);
						}
						else if (Type == EBlockType::Pumpkin)
						{
							bGroundOk = Below == EBlockType::Grass;
						}
						if (!bGroundOk && BadGround++ == 0)
						{
							FirstBad = FString::Printf(TEXT(" (prva %s na %s u (%d,%d,%d))"),
								*StaticEnum<EBlockType>()->GetNameStringByValue((int64)Type),
								*StaticEnum<EBlockType>()->GetNameStringByValue((int64)Below), X, Y, Z);
						}
					}
				}
			}
		}

		FString Summary;
		int32 Total = 0;
		Counts.KeySort([](EBlockType A, EBlockType B) { return (uint16)A < (uint16)B; });
		for (const TPair<EBlockType, int32>& Pair : Counts)
		{
			Summary += FString::Printf(TEXT(" %s %.2f"), *StaticEnum<EBlockType>()->GetNameStringByValue((int64)Pair.Key),
				(float)Pair.Value / Coords.Num());
			Total += Pair.Value;
		}
		UE_LOG(LogVoxelGen, Log, TEXT("[WORLD] biljke, %s oko (%d,%d): %d celija biljaka u %d chunkova, po chunku:%s; generacija %.0f ms (bez biljaka %.0f ms)"),
			Area.Label, Column.X, Column.Y, Total, Coords.Num(), Summary.IsEmpty() ? TEXT(" nista") : *Summary, PlantMs, BareMs);
		Check(BadGround == 0 && InSea == 0 && BrokenDouble == 0 && NotAddedToAir == 0 && OtherChanges == 0, FString::Printf(
			TEXT("biljke, %s: na krivom tlu %d%s, u moru %d, nepotpunih dvostrukih %d, nije u zraku %d, druga razlika %d"),
			Area.Label, BadGround, *FirstBad, InSea, BrokenDouble, NotAddedToAir, OtherChanges));

		bool bRequired = true;
		for (const TArray<EBlockType>& Group : Area.Required)
		{
			bool bAny = false;
			for (EBlockType Type : Group)
			{
				bAny |= Counts.FindRef(Type) > 0;
			}
			bRequired &= bAny;
		}
		Check(bRequired, FString::Printf(TEXT("biljke, %s: svaka ocekivana skupina biljaka postoji (%d skupina)"), Area.Label, Area.Required.Num()));
	}
}

void AVoxelWorld::RunGeodeChecks(TFunctionRef<void(bool, const FString&)> Check)
{
	// --- Dio 10d: ametistne geode (FUndergroundGenerator::PlaceGeode, "geodes" u Underground.json) ---
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FChunkGenParams& Params = CachedGenParams;
	if (!Params.Underground || Params.Underground->Geodes.IsEmpty())
	{
		Check(false, TEXT("geode: Underground.json nema \"geodes\""));
		return;
	}
	const FGeodeFeature& Geode = Params.Underground->Geodes[0];
	static const FIntVector Directions[6] = { FIntVector(0, 0, -1), FIntVector(0, 0, 1), FIntVector(0, -1, 0),
		FIntVector(0, 1, 0), FIntVector(-1, 0, 0), FIntVector(1, 0, 0) };

	// Podaci: glatki bazalt je kocka s receptom i tablicom plijena, pupoljci imaju stanje za svaki smjer
	const FBlockDefinition* Basalt = Registry->GetBlockDefinition(EBlockType::SmoothBasalt);
	bool bFacings = Geode.PlacementStates.Num() == Geode.InnerPlacements.Num() * 6;
	for (int32 Index = 0; bFacings && Index < Geode.PlacementStates.Num(); Index++)
	{
		const FBlockDefinition* Bud = Registry->GetBlockDefinition(Geode.InnerPlacements[Index / 6]);
		bFacings = Bud && Bud->GetFacing(Geode.PlacementStates[Index]) == Directions[Index % 6];
	}
	Check(Basalt && Registry->GetLootTable(EBlockType::SmoothBasalt) && Geode.Outer == EBlockType::SmoothBasalt
		&& Geode.AlternateInner == EBlockType::BuddingAmethyst && bFacings, FString::Printf(
		TEXT("geode: glatki bazalt (%s, plijen %s), slojevi %d/%d/%d/%d, %d pupoljaka sa stanjem za 6 smjerova %s"),
		Basalt ? TEXT("ima ga") : TEXT("NEMA"), Registry->GetLootTable(EBlockType::SmoothBasalt) ? TEXT("da") : TEXT("ne"),
		(int32)Geode.Filling, (int32)Geode.Inner, (int32)Geode.Middle, (int32)Geode.Outer, Geode.InnerPlacements.Num(),
		bFacings ? TEXT("da") : TEXT("NE")));

	// Ishodista na 64x64 chunka: rijetkost 1/24, visina Z -121..-33; odbacene (vise od jedne tocke u zraku) se broje
	TArray<FGeodePlacement> All;
	for (int32 CY = -32; CY < 32; CY++)
	{
		for (int32 CX = -32; CX < 32; CX++)
		{
			FUndergroundGenerator::GetGeodePlacements(Params, FIntPoint(CX, CY), All);
		}
	}
	int32 Accepted = 0;
	int32 MinZ = MAX_int32;
	int32 MaxZ = MIN_int32;
	TArray<FGeodePlacement> Kept;
	TArray<EBlockType> Scratch;
	Scratch.SetNumZeroed(BlocksPerChunk);
	for (const FGeodePlacement& Placement : All)
	{
		MinZ = FMath::Min(MinZ, Placement.Origin.Z);
		MaxZ = FMath::Max(MaxZ, Placement.Origin.Z);
		if (FUndergroundGenerator::PlaceGeode(Params, Geode, Placement.Origin, Placement.Seed,
			GridToChunk(Placement.Origin), Scratch, nullptr))
		{
			Accepted++;
			Kept.Add(Placement);
		}
	}
	const float PerChunk = (float)All.Num() / (64 * 64);
	Check(PerChunk > 0.8f / Geode.OneInChunks && PerChunk < 1.2f / Geode.OneInChunks && MinZ >= Geode.MinZ && MaxZ <= Geode.MaxZ
		&& Accepted > 0, FString::Printf(TEXT("geode na 64x64 chunka: %d ishodista (1 na %.1f chunka, ocekivano %d), Z %d..%d, postavljeno %d (%.0f %%)"),
		All.Num(), PerChunk > 0.f ? 1.f / PerChunk : 0.f, Geode.OneInChunks, MinZ, MaxZ, Accepted, 100.f * Accepted / FMath::Max(All.Num(), 1)));

	// Tri geode najblize spawnu: 3x3 chunka oko ishodista s geodama i bez njih
	Kept.Sort([](const FGeodePlacement& A, const FGeodePlacement& B)
	{
		return FMath::Square(A.Origin.X) + FMath::Square(A.Origin.Y) < FMath::Square(B.Origin.X) + FMath::Square(B.Origin.Y);
	});
	FChunkGenParams NoGeodes = Params;
	TSharedPtr<FUndergroundGenData, ESPMode::ThreadSafe> Data = MakeShared<FUndergroundGenData, ESPMode::ThreadSafe>(*Params.Underground);
	Data->Geodes.Reset();
	NoGeodes.Underground = Data;
	for (int32 Pick = 0; Pick < FMath::Min(3, Kept.Num()); Pick++)
	{
		const FGeodePlacement& Target = Kept[Pick];
		const FIntPoint Center = GridToChunk(Target.Origin);
		TArray<FIntPoint> Coords;
		for (int32 DY = -1; DY <= 1; DY++)
		{
			for (int32 DX = -1; DX <= 1; DX++)
			{
				Coords.Add(Center + FIntPoint(DX, DY));
			}
		}
		TArray<TArray<EBlockType>> With;
		TArray<TArray<uint16>> States;
		TArray<TArray<EBlockType>> Without;
		With.SetNum(Coords.Num());
		States.SetNum(Coords.Num());
		Without.SetNum(Coords.Num());
		double WithMs = 0.0;
		double WithoutMs = 0.0;
		for (int32 Pass = 0; Pass < 2; Pass++)
		{
			const double Start = FPlatformTime::Seconds();
			ParallelFor(Coords.Num(), [&](int32 Index)
				{
					TArray<uint8> Unused;
					if (Pass == 0)
					{
						With[Index] = FChunkGenerator::GenerateChunkData(Params, Coords[Index], Unused, &States[Index]);
					}
					else
					{
						Without[Index] = FChunkGenerator::GenerateChunkData(NoGeodes, Coords[Index], Unused);
					}
				});
			(Pass == 0 ? WithMs : WithoutMs) = (FPlatformTime::Seconds() - Start) * 1000.0;
		}

		// Sve geode koje dosezu ovo podrucje (izvori 5x5 chunkova) i svi njihovi pupoljci
		TArray<FGeodePlacement> Near;
		for (int32 DY = -2; DY <= 2; DY++)
		{
			for (int32 DX = -2; DX <= 2; DX++)
			{
				FUndergroundGenerator::GetGeodePlacements(Params, Center + FIntPoint(DX, DY), Near);
			}
		}
		TSet<FIntVector> Buds;
		for (const FGeodePlacement& Placement : Near)
		{
			TArray<FIntVector> Own;
			FUndergroundGenerator::PlaceGeode(Params, Geode, Placement.Origin, Placement.Seed, GridToChunk(Placement.Origin), Scratch,
				nullptr, &Own);
			Buds.Append(Own);
		}

		TMap<EBlockType, int32> Counts;
		int32 OutsideBox = 0;
		int32 BudsFound = 0;
		int32 BudWrong = 0;
		int32 BudMissing = 0;
		for (int32 Index = 0; Index < Coords.Num(); Index++)
		{
			const FIntVector Origin = ChunkOrigin(Coords[Index]);
			const auto At = [&](const FIntVector& Pos) -> EBlockType
			{
				const FIntPoint Chunk = GridToChunk(Pos);
				const int32 Other = Coords.IndexOfByKey(Chunk);
				return Other == INDEX_NONE || !IsValidZ(Pos.Z) ? EBlockType::Air : With[Other][LocalIndex(GridToLocal(Pos))];
			};
			for (int32 LocalY = 0; LocalY < ChunkSize; LocalY++)
			{
				for (int32 LocalX = 0; LocalX < ChunkSize; LocalX++)
				{
					for (int32 Z = WorldMinZ; Z <= WorldMaxZ; Z++)
					{
						const int32 Cell = LocalIndex(FIntVector(LocalX, LocalY, Z));
						const FIntVector Pos(Origin.X + LocalX, Origin.Y + LocalY, Z);
						const EBlockType Type = With[Index][Cell];
						const bool bBud = Buds.Contains(Pos);
						if (bBud)
						{
							// Pupoljak gleda od pupajuceg ametista iza sebe
							const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
							const uint16 State = States[Index].Num() == BlocksPerChunk ? States[Index][Cell] : 0;
							const bool bKind = Geode.InnerPlacements.Contains(Type) && Def;
							BudsFound += bKind ? 1 : 0;
							BudMissing += bKind ? 0 : 1;
							BudWrong += bKind && At(Pos - Def->GetFacing(State)) != EBlockType::BuddingAmethyst ? 1 : 0;
						}
						else if (Geode.InnerPlacements.Contains(Type))
						{
							BudWrong++;
						}
						if (Type == Without[Index][Cell])
						{
							continue;
						}
						Counts.FindOrAdd(Type)++;
						bool bInside = false;
						for (const FGeodePlacement& Placement : Near)
						{
							const FIntVector L = Pos - Placement.Origin;
							bInside |= FMath::Min3(L.X, L.Y, L.Z) >= Geode.MinGenOffset && FMath::Max3(L.X, L.Y, L.Z) <= Geode.MaxGenOffset;
						}
						OutsideBox += bInside ? 0 : 1;
					}
				}
			}
		}
		const auto Count = [&Counts](EBlockType Type) { return Counts.FindRef(Type); };
		Check(OutsideBox == 0 && BudMissing == 0 && BudWrong == 0 && BudsFound > 0 && Count(EBlockType::SmoothBasalt) > 0
			&& Count(EBlockType::Calcite) > 0 && Count(EBlockType::AmethystBlock) > 0 && Count(EBlockType::BuddingAmethyst) > 0,
			FString::Printf(TEXT("geoda %d u (%d,%d,%d), %d geoda u 5x5 izvora: glatki bazalt %d, kalcit %d, ametist %d, pupajuci %d (%.1f %% unutarnjeg), "
				"zrak %d, pupoljaka %d (krivih %d, nedostaje %d), promjena izvan kocke geode %d; 3x3 chunka %.0f ms (bez geoda %.0f ms)"),
				Pick + 1, Target.Origin.X, Target.Origin.Y, Target.Origin.Z, Near.Num(), Count(EBlockType::SmoothBasalt),
				Count(EBlockType::Calcite), Count(EBlockType::AmethystBlock), Count(EBlockType::BuddingAmethyst),
				100.f * Count(EBlockType::BuddingAmethyst) / FMath::Max(Count(EBlockType::AmethystBlock) + Count(EBlockType::BuddingAmethyst), 1),
				Count(EBlockType::Air), BudsFound, BudWrong, BudMissing, OutsideBox, WithMs, WithoutMs));
	}
}
