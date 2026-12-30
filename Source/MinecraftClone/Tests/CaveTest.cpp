// voxel.cavetest: spilje ([CAVE] u logu, Docs/PLAN_Underground.md) - generira 9x9 chunkova oko igraca i mjeri udio
// supljina po dubini, otvore na povrsini, dodire mora i spilja (mora biti 0), stabla nad rupom (0), slojeve kamena,
// broj blokova svakog tipa te slaganje upita za tocku s generacijom chunka. Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"
#include "VoxelChunkMap.h"

#if !UE_BUILD_SHIPPING

#include "Async/ParallelFor.h"
#include "ChunkGenerator.h"
#include "FirstPersonCharacter.h"
#include "MinecraftClone.h"
#include "VoxelWorld.h"
#include <atomic>

using namespace VoxelGrid;

class FCaveTest : public FVoxelTest
{
public:
	FCaveTest() : FVoxelTest(TEXT("[CAVE]"), LogVoxelGen) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FCaveTest> GCaveTestCommand(
	TEXT("voxel.cavetest"),
	TEXT("Provjeri spilje: udio supljina po dubini, otvori, dodir s morem, stabla nad rupom."));

float FCaveTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	const AFirstPersonCharacter* P = Player.Get();
	const FIntPoint CenterChunk = P ? GridToChunk(World->WorldToGrid(P->GetActorLocation())) : World->SpawnCenterChunk;
	const FChunkGenParams& Params = World->ChunkMap->GetGenParams();

	constexpr int32 Radius = 4;
	constexpr int32 Side = 2 * Radius + 1;
	const FIntPoint MinChunk = CenterChunk - FIntPoint(Radius, Radius);
	const FIntVector RegionOrigin = ChunkOrigin(MinChunk);
	constexpr int32 RegionColumns = Side * ChunkSize;

	UE_LOG(LogVoxelGen, Log, TEXT("[CAVE] test: %dx%d chunkova oko chunka (%d,%d), seed %d"),
		Side, Side, CenterChunk.X, CenterChunk.Y, World->WorldSeed);

	// --- Trajanje generacije: sredisnjih 3x3 chunka jedan po jedan, s podzemljem i bez ---
	FChunkGenParams NoCaves = Params;
	NoCaves.Caves.Reset();
	NoCaves.Underground.Reset();
	double WithMs = 0.0;
	double WithMaxMs = 0.0;
	double WithoutMs = 0.0;
	for (int32 DY = -1; DY <= 1; DY++)
	{
		for (int32 DX = -1; DX <= 1; DX++)
		{
			TArray<uint8> Biomes;
			const double T0 = FPlatformTime::Seconds();
			FChunkGenerator::GenerateChunkData(Params, CenterChunk + FIntPoint(DX, DY), Biomes);
			const double T1 = FPlatformTime::Seconds();
			FChunkGenerator::GenerateChunkData(NoCaves, CenterChunk + FIntPoint(DX, DY), Biomes);
			const double T2 = FPlatformTime::Seconds();
			WithMs += (T1 - T0) * 1000.0;
			WithMaxMs = FMath::Max(WithMaxMs, (T1 - T0) * 1000.0);
			WithoutMs += (T2 - T1) * 1000.0;
		}
	}
	UE_LOG(LogVoxelGen, Log, TEXT("[CAVE] generacija chunka: %.2f ms s podzemljem (najsporiji %.2f), %.2f ms bez"),
		WithMs / 9.0, WithMaxMs, WithoutMs / 9.0);

	// --- Podaci cijelog podrucja (cista generacija, bez igracevih izmjena) ---
	TArray<TArray<EBlockType>> Region;
	Region.SetNum(Side * Side);
	ParallelFor(Region.Num(), [&](int32 Index)
	{
		TArray<uint8> Biomes;
		Region[Index] = FChunkGenerator::GenerateChunkData(Params, MinChunk + FIntPoint(Index % Side, Index / Side), Biomes);
	});
	TArray<int32> Heights;
	Heights.SetNumUninitialized(RegionColumns * RegionColumns);
	ParallelFor(RegionColumns, [&](int32 RY)
	{
		for (int32 RX = 0; RX < RegionColumns; RX++)
		{
			Heights[RY * RegionColumns + RX] = FChunkGenerator::GetTerrainHeight(Params, RegionOrigin.X + RX, RegionOrigin.Y + RY);
		}
	});

	// RX, RY = stupac unutar podrucja (0..RegionColumns-1)
	const auto BlockAt = [&](int32 RX, int32 RY, int32 Z)
	{
		return Region[(RY >> ChunkSizeLog2) * Side + (RX >> ChunkSizeLog2)]
			[LocalIndex(FIntVector(RX & ChunkSizeMask, RY & ChunkSizeMask, Z))];
	};
	const auto InRegion = [&](int32 RX, int32 RY)
	{
		return RX >= 0 && RX < RegionColumns && RY >= 0 && RY < RegionColumns;
	};

	// --- Supljine po pojasevima visine, otvori, dodir s morem, stabla nad rupom ---
	constexpr int32 BandSize = 32;
	constexpr int32 NumBands = WorldHeight / BandSize;
	int64 BandCells[NumBands] = {};
	int64 BandCarved[NumBands] = {};
	int32 Openings = 0;
	int32 LandColumns = 0;
	int32 SeaContacts = 0;
	int32 FloatingLogs = 0;
	static const FIntPoint Sides[4] = { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) };

	for (int32 RY = 0; RY < RegionColumns; RY++)
	{
		for (int32 RX = 0; RX < RegionColumns; RX++)
		{
			const int32 Height = FMath::Min(Heights[RY * RegionColumns + RX], WorldMaxZ);
			for (int32 Z = WorldMinZ; Z <= Height; Z++)
			{
				const int32 Band = (Z - WorldMinZ) / BandSize;
				BandCells[Band]++;
				BandCarved[Band] += BlockAt(RX, RY, Z) == EBlockType::Air ? 1 : 0;
			}
			if (Height >= World->SeaLevel)
			{
				LandColumns++;
				Openings += BlockAt(RX, RY, Height) == EBlockType::Air ? 1 : 0;
			}

			// More (prazne celije iznad povrsine do SeaLevel) ne smije dodirivati izdubljenu celiju
			for (int32 Z = Height + 1; Z <= World->SeaLevel; Z++)
			{
				if (Z - 1 == Height && BlockAt(RX, RY, Height) == EBlockType::Air)
				{
					SeaContacts++;
				}
				for (const FIntPoint& D : Sides)
				{
					if (InRegion(RX + D.X, RY + D.Y) && Z <= Heights[(RY + D.Y) * RegionColumns + RX + D.X]
						&& BlockAt(RX + D.X, RY + D.Y, Z) == EBlockType::Air)
					{
						SeaContacts++;
					}
				}
			}

			// Deblo ciji je donji blok zrak = stablo posadeno nad ulazom
			for (int32 Z = Height + 1; Z <= FMath::Min(Height + 2, WorldMaxZ); Z++)
			{
				const EBlockType Type = BlockAt(RX, RY, Z);
				if ((Type == EBlockType::OakLog || Type == EBlockType::BirchLog) && BlockAt(RX, RY, Z - 1) == EBlockType::Air)
				{
					FloatingLogs++;
				}
			}
		}
	}

	// --- Slojevi kamena i nakupine: broj blokova svakog tipa i pravila slojeva ---
	TArray<int64> TypeCounts;
	TypeCounts.SetNumZeroed(VoxelGrid::MaxBlockTypes);
	int32 BedrockFloorErrors = 0;
	int32 DeepLayerErrors = 0;
	const FStoneLayers StoneLayers = Params.Underground ? Params.Underground->Layers : FStoneLayers();
	for (int32 RY = 0; RY < RegionColumns; RY++)
	{
		for (int32 RX = 0; RX < RegionColumns; RX++)
		{
			const int32 Height = FMath::Min(Heights[RY * RegionColumns + RX], WorldMaxZ);
			for (int32 Z = WorldMinZ; Z <= Height; Z++)
			{
				const EBlockType Type = BlockAt(RX, RY, Z);
				TypeCounts[(uint16)Type]++;
				if (StoneLayers.DeepBlock != EBlockType::Air && Z <= StoneLayers.DeepFullAtAndBelow && Type == StoneLayers.DeepReplaces)
				{
					DeepLayerErrors++;
				}
			}
			if (StoneLayers.BedrockBlock != EBlockType::Air && BlockAt(RX, RY, WorldMinZ) != StoneLayers.BedrockBlock)
			{
				BedrockFloorErrors++;
			}
		}
	}
	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	for (int32 Type = 1; Type < VoxelGrid::MaxBlockTypes; Type++)
	{
		if (TypeCounts[Type] > 0)
		{
			UE_LOG(LogVoxelGen, Log, TEXT("[CAVE] blok %-22s %9lld ukupno, %8.1f po chunku"),
				*BlockEnum->GetNameStringByValue(Type), TypeCounts[Type], (double)TypeCounts[Type] / (Side * Side));
		}
	}
	if (Params.Underground)
	{
		UE_LOG(LogVoxelGen, Log, TEXT("[CAVE] slojevi: najdonji sloj koji nije %s: %d stupaca (ocekivano 0); %s na ili ispod Z %d: %d (ocekivano 0)"),
			*BlockEnum->GetNameStringByValue((int64)StoneLayers.BedrockBlock), BedrockFloorErrors,
			*BlockEnum->GetNameStringByValue((int64)StoneLayers.DeepReplaces), StoneLayers.DeepFullAtAndBelow, DeepLayerErrors);
	}

	int64 TotalCells = 0;
	int64 TotalCarved = 0;
	for (int32 Band = NumBands - 1; Band >= 0; Band--)
	{
		TotalCells += BandCells[Band];
		TotalCarved += BandCarved[Band];
		if (BandCells[Band] > 0)
		{
			UE_LOG(LogVoxelGen, Log, TEXT("[CAVE] Z %4d..%4d: supljine %5.2f %% (%lld od %lld celija terena)"),
				WorldMinZ + Band * BandSize, WorldMinZ + (Band + 1) * BandSize - 1,
				100.0 * BandCarved[Band] / BandCells[Band], BandCarved[Band], BandCells[Band]);
		}
	}
	UE_LOG(LogVoxelGen, Log, TEXT("[CAVE] ukupno supljina %.2f %%; otvori na povrsini: %d od %d stupaca kopna (%.2f %%)"),
		TotalCells > 0 ? 100.0 * TotalCarved / TotalCells : 0.0, Openings, LandColumns,
		LandColumns > 0 ? 100.0 * Openings / LandColumns : 0.0);

	// --- Upit za jednu tocku mora dati isto sto i generacija chunka (sredisnji chunk) ---
	const int32 CenterBase = Radius * ChunkSize;
	std::atomic<int32> PointMismatches{ 0 };
	std::atomic<int32> GroundMismatches{ 0 };
	std::atomic<int32> PointsChecked{ 0 };
	ParallelFor(ColumnsPerChunk, [&](int32 Column)
	{
		const int32 RX = CenterBase + (Column & ChunkSizeMask);
		const int32 RY = CenterBase + (Column >> ChunkSizeLog2);
		const int32 X = RegionOrigin.X + RX;
		const int32 Y = RegionOrigin.Y + RY;
		const int32 Height = FMath::Min(Heights[RY * RegionColumns + RX], WorldMaxZ);
		int32 Ground = Height;
		bool bGroundFound = false;
		for (int32 Z = Height; Z >= WorldMinZ; Z--)
		{
			const bool bAir = BlockAt(RX, RY, Z) == EBlockType::Air;
			if (FChunkGenerator::IsCaveCell(Params, X, Y, Z) != bAir)
			{
				PointMismatches++;
			}
			if (!bGroundFound && !bAir)
			{
				Ground = Z;
				bGroundFound = true;
			}
			PointsChecked++;
		}
		if (FChunkGenerator::GetGroundHeight(Params, X, Y) != Ground)
		{
			GroundMismatches++;
		}
	});
	UE_LOG(LogVoxelGen, Log, TEXT("[CAVE] tocka = chunk: %d celija provjereno, %d razlika; visina tla: %d razlika od %d stupaca"),
		PointsChecked.load(), PointMismatches.load(), GroundMismatches.load(), ColumnsPerChunk);

	const bool bCavesOn = Params.Caves && Params.Caves->Config.bEnabled;
	const bool bOk = SeaContacts == 0 && FloatingLogs == 0 && PointMismatches == 0 && GroundMismatches == 0
		&& BedrockFloorErrors == 0 && DeepLayerErrors == 0 && (!bCavesOn || TotalCarved > 0);
	UE_LOG(LogVoxelGen, Log, TEXT("[CAVE] test GOTOVO: dodir mora i spilje %d (ocekivano 0), stabla nad rupom %d (ocekivano 0), supljih celija %lld -> %s"),
		SeaContacts, FloatingLogs, TotalCarved, bOk ? TEXT("OK") : TEXT("FAIL"));

	return 0.f;
}

#endif
