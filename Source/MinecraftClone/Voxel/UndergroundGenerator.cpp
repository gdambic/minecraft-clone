#include "UndergroundGenerator.h"
#include "ChunkGenerator.h"
#include "VoxelChunk.h"
#include "Math/RandomStream.h"

namespace
{
	/** Saltovi neovisnih potrosaca slucajnosti (stabla imaju svoj u ChunkGenerator.cpp). */
	constexpr uint32 OreStreamSalt = 0x0BE5EED5;
	constexpr uint32 DiskStreamSalt = 0x0D15C5ED;
	constexpr uint32 BedrockSalt = 0xBED20C00;
	constexpr uint32 DeepslateSalt = 0xDEE95A7E;

	/**
	 * Slucajan broj [0,1) vezan uz celiju - zamjena za Minecraftov positional
	 * random. Ne ovisi o redoslijedu obrade, pa chunk i njegov susjed za istu
	 * celiju dobiju isti broj.
	 */
	FORCEINLINE float CellRandom(uint32 Seed, int32 X, int32 Y, int32 Z)
	{
		uint32 Hash = HashCombine(HashCombine(HashCombine(Seed, GetTypeHash(X)), GetTypeHash(Y)), GetTypeHash(Z));
		Hash ^= Hash >> 16;
		Hash *= 0x85EBCA6Bu;
		Hash ^= Hash >> 13;
		Hash *= 0xC2B2AE35u;
		Hash ^= Hash >> 16;
		return (Hash >> 8) * (1.f / 16777216.f);
	}

	int32 SampleHeight(const FOreFeature& Feature, FRandomStream& Random)
	{
		if (Feature.MinZ >= Feature.MaxZ)
		{
			return Feature.MinZ;
		}
		if (Feature.HeightType == EOreHeightType::Uniform)
		{
			return Random.RandRange(Feature.MinZ, Feature.MaxZ);
		}
		// TrapezoidHeight.sample s platoom 0: zbroj dva ravnomjerna broja
		const int32 Range = Feature.MaxZ - Feature.MinZ;
		const int32 Half = Range / 2;
		const int32 Rest = Range - Half;
		return Feature.MinZ + Random.RandRange(0, Rest) + Random.RandRange(0, Half);
	}
}

void FUndergroundGenerator::ApplyLayers(const FChunkGenParams& Params, const FIntPoint& Coord, TArray<EBlockType>& Blocks)
{
	using namespace VoxelGrid;

	if (!Params.Underground)
	{
		return;
	}
	const FStoneLayers& Layers = Params.Underground->Layers;
	const FIntVector Origin = ChunkOrigin(Coord);
	const uint32 BedrockSeed = HashCombine(GetTypeHash(Params.WorldSeed), BedrockSalt);
	const uint32 DeepSeed = HashCombine(GetTypeHash(Params.WorldSeed), DeepslateSalt);

	const bool bDeep = Layers.DeepBlock != EBlockType::Air && Layers.DeepNoneAtAndAbove > Layers.DeepFullAtAndBelow;
	const int32 DeepTop = FMath::Min(Layers.DeepNoneAtAndAbove - 1, WorldMaxZ);
	const bool bBedrock = Layers.BedrockBlock != EBlockType::Air && Layers.BedrockLayers > 0;
	const int32 BedrockTop = FMath::Min(WorldMinZ + Layers.BedrockLayers - 1, WorldMaxZ);

	for (int32 LocalY = 0; LocalY < ChunkSize; LocalY++)
	{
		for (int32 LocalX = 0; LocalX < ChunkSize; LocalX++)
		{
			const int32 X = Origin.X + LocalX;
			const int32 Y = Origin.Y + LocalY;

			if (bDeep)
			{
				for (int32 Z = WorldMinZ; Z <= DeepTop; Z++)
				{
					EBlockType& Cell = Blocks[LocalIndex(FIntVector(LocalX, LocalY, Z))];
					if (Cell != Layers.DeepReplaces)
					{
						continue;
					}
					// vertical_gradient: sigurno do DeepFullAtAndBelow, iznad toga vjerojatnost pada linearno do 0
					const float Chance = Z <= Layers.DeepFullAtAndBelow ? 1.f
						: (float)(Layers.DeepNoneAtAndAbove - Z) / (Layers.DeepNoneAtAndAbove - Layers.DeepFullAtAndBelow);
					if (Chance >= 1.f || CellRandom(DeepSeed, X, Y, Z) < Chance)
					{
						Cell = Layers.DeepBlock;
					}
				}
			}

			if (bBedrock)
			{
				for (int32 Z = WorldMinZ; Z <= BedrockTop; Z++)
				{
					EBlockType& Cell = Blocks[LocalIndex(FIntVector(LocalX, LocalY, Z))];
					if (Cell == EBlockType::Air)
					{
						continue;
					}
					const float Chance = 1.f - (float)(Z - WorldMinZ) / Layers.BedrockLayers;
					if (Z == WorldMinZ || CellRandom(BedrockSeed, X, Y, Z) < Chance)
					{
						Cell = Layers.BedrockBlock;
					}
				}
			}
		}
	}
}

void FUndergroundGenerator::ApplyFeatures(const FChunkGenParams& Params, const FIntPoint& Coord, TArray<EBlockType>& Blocks,
	int32 MaxHeight)
{
	using namespace VoxelGrid;

	if (!Params.Underground)
	{
		return;
	}

	// Redoslijed: nakupina po nakupina (kao u JSON-u), unutar nje izvorni
	// chunkovi fiksnim redom (Y pa X). Isti redoslijed vrijedi u svakom chunku
	// koji racuna iste nakupine, pa se preklapanja rjesavaju jednako.
	const TArray<FOreFeature>& Features = Params.Underground->Features;
	for (int32 FeatureIndex = 0; FeatureIndex < Features.Num(); FeatureIndex++)
	{
		const FOreFeature& Feature = Features[FeatureIndex];
		if (Feature.Targets.IsEmpty() || Feature.Size <= 0)
		{
			continue;
		}

		for (int32 DY = -1; DY <= 1; DY++)
		{
			for (int32 DX = -1; DX <= 1; DX++)
			{
				const FIntPoint Source = Coord + FIntPoint(DX, DY);
				const FIntVector SourceOrigin = ChunkOrigin(Source);
				const uint32 FeatureSeed = HashCombine((uint32)ChunkSeed(Params.WorldSeed, Source, OreStreamSalt),
					GetTypeHash(FeatureIndex));

				FRandomStream CountStream((int32)FeatureSeed);
				if (Feature.OneInChunks > 1 && CountStream.RandRange(0, Feature.OneInChunks - 1) != 0)
				{
					continue;
				}
				const int32 Attempts = CountStream.RandRange(Feature.AttemptsMin, FMath::Max(Feature.AttemptsMin, Feature.AttemptsMax));

				for (int32 Attempt = 0; Attempt < Attempts; Attempt++)
				{
					// Svaki pokusaj ima vlastiti stream: odbaceni pokusaj ne pomice niz sljedecem
					FRandomStream Random((int32)HashCombine(FeatureSeed, GetTypeHash(Attempt + 1)));
					FIntVector Origin;
					Origin.X = SourceOrigin.X + Random.RandRange(0, ChunkSize - 1);
					Origin.Y = SourceOrigin.Y + Random.RandRange(0, ChunkSize - 1);
					Origin.Z = SampleHeight(Feature, Random);

					if (!Feature.Biomes.IsEmpty()
						&& !Feature.Biomes.Contains(FChunkGenerator::GetBiomeIndex(Params, Origin.X, Origin.Y)))
					{
						continue;
					}
					PlaceBlob(Params, Feature, FeatureSeed, Origin, Random, Coord, Blocks, MaxHeight);
				}
			}
		}
	}
}

void FUndergroundGenerator::GetDiskPlacements(const FChunkGenParams& Params, const FIntPoint& Source, TArray<FDiskPlacement>& Out)
{
	using namespace VoxelGrid;

	if (!Params.Underground)
	{
		return;
	}
	const FIntVector SourceOrigin = ChunkOrigin(Source);
	const TArray<FDiskFeature>& Disks = Params.Underground->Disks;
	for (int32 DiskIndex = 0; DiskIndex < Disks.Num(); DiskIndex++)
	{
		const FDiskFeature& Disk = Disks[DiskIndex];
		const uint32 DiskSeed = HashCombine((uint32)ChunkSeed(Params.WorldSeed, Source, DiskStreamSalt), GetTypeHash(DiskIndex));
		for (int32 Attempt = 0; Attempt < Disk.Attempts; Attempt++)
		{
			// Svaki pokusaj ima vlastiti stream: odbaceni pokusaj ne pomice niz sljedecem
			FRandomStream Random((int32)HashCombine(DiskSeed, GetTypeHash(Attempt + 1)));
			const int32 X = SourceOrigin.X + Random.RandRange(0, ChunkSize - 1);
			const int32 Y = SourceOrigin.Y + Random.RandRange(0, ChunkSize - 1);
			const int32 Radius = Random.RandRange(Disk.RadiusMin, FMath::Max(Disk.RadiusMin, Disk.RadiusMax));

			// heightmap OCEAN_FLOOR_WG: celija iznad najviseg cvrstog bloka; filtar: u njoj je voda.
			// Biomski filtar propusta sve, jer je svaki disk u svakom nasem biomu. Stupac s povrsinom
			// na razini mora ili iznad nema vode (jeftina provjera prije trazenja dna kroz spilje).
			if (FChunkGenerator::GetTerrainHeight(Params, X, Y) >= Params.SeaLevel)
			{
				continue;
			}
			const int32 Z = FChunkGenerator::GetGroundHeight(Params, X, Y) + 1;
			if (!FChunkGenerator::IsSeaWater(Params, X, Y, Z))
			{
				continue;
			}
			FDiskPlacement& Placement = Out.AddDefaulted_GetRef();
			Placement.Feature = DiskIndex;
			Placement.Origin = FIntVector(X, Y, Z);
			Placement.Radius = Radius;
		}
	}
}

void FUndergroundGenerator::ApplyDisks(const FChunkGenParams& Params, const FIntPoint& Coord, TArray<EBlockType>& Blocks)
{
	using namespace VoxelGrid;

	if (!Params.Underground || Params.Underground->Disks.IsEmpty())
	{
		return;
	}

	// Izvori fiksnim redom (Y pa X): isti redoslijed u svakom chunku koji racuna iste diskove
	TArray<FDiskPlacement> Placements;
	for (int32 DY = -1; DY <= 1; DY++)
	{
		for (int32 DX = -1; DX <= 1; DX++)
		{
			GetDiskPlacements(Params, Coord + FIntPoint(DX, DY), Placements);
		}
	}

	const FIntVector ChunkMin = ChunkOrigin(Coord);
	for (const FDiskPlacement& Placement : Placements)
	{
		// DiskFeature.place: stupci u krugu polumjera, svaki od Origin.Z + HalfHeight do iznad
		// Origin.Z - HalfHeight - 1; celija koja odgovara metu postaje blok diska
		const FDiskFeature& Disk = Params.Underground->Disks[Placement.Feature];
		const int32 Top = Placement.Origin.Z + Disk.HalfHeight;
		const int32 Bottom = Placement.Origin.Z - Disk.HalfHeight - 1;
		const int32 Radius = Placement.Radius;
		for (int32 DY = -Radius; DY <= Radius; DY++)
		{
			for (int32 DX = -Radius; DX <= Radius; DX++)
			{
				const int32 LocalX = Placement.Origin.X + DX - ChunkMin.X;
				const int32 LocalY = Placement.Origin.Y + DY - ChunkMin.Y;
				if (DX * DX + DY * DY > Radius * Radius || LocalX < 0 || LocalX >= ChunkSize || LocalY < 0 || LocalY >= ChunkSize)
				{
					continue;
				}
				for (int32 Z = FMath::Min(Top, WorldMaxZ); Z > Bottom && Z > WorldMinZ; Z--)
				{
					EBlockType& Cell = Blocks[LocalIndex(FIntVector(LocalX, LocalY, Z))];
					if (!Disk.Targets.Contains(Cell))
					{
						continue;
					}
					const bool bAirBelow = Blocks[LocalIndex(FIntVector(LocalX, LocalY, Z - 1))] == EBlockType::Air;
					Cell = bAirBelow && Disk.BelowAirBlock != EBlockType::Air ? Disk.BelowAirBlock : Disk.Block;
				}
			}
		}
	}
}

void FUndergroundGenerator::PlaceBlob(const FChunkGenParams& Params, const FOreFeature& Feature, uint32 FeatureSeed,
	const FIntVector& Origin, FRandomStream& Random, const FIntPoint& Coord, TArray<EBlockType>& Blocks, int32 MaxHeight)
{
	using namespace VoxelGrid;

	// OreFeature.place: nakupina je niz kugli duz duzine izmedu dvije tocke.
	// Minecraftove osi (x, y gore, z) ovdje su (X, Z gore, Y).
	const int32 Size = Feature.Size;
	const float Angle = Random.FRand() * UE_PI;
	const float HalfLength = Size / 8.f;
	const int32 Pad = FMath::CeilToInt((Size / 16.f * 2.f + 1.f) / 2.f);
	const double StartX = Origin.X + FMath::Sin(Angle) * HalfLength;
	const double EndX = Origin.X - FMath::Sin(Angle) * HalfLength;
	const double StartY = Origin.Y + FMath::Cos(Angle) * HalfLength;
	const double EndY = Origin.Y - FMath::Cos(Angle) * HalfLength;
	const double StartZ = Origin.Z + Random.RandRange(0, 2) - 2;
	const double EndZ = Origin.Z + Random.RandRange(0, 2) - 2;

	const int32 Reach = FMath::CeilToInt(HalfLength) + Pad;
	const int32 BoxMinX = Origin.X - Reach;
	const int32 BoxMinY = Origin.Y - Reach;
	const int32 BoxMinZ = Origin.Z - 2 - Pad;
	const int32 BoxSpanXY = 2 * Reach;
	const int32 BoxSpanZ = 2 * (2 + Pad);

	// Samo dio koji pada u ovaj chunk i u teren
	const FIntVector ChunkMin = ChunkOrigin(Coord);
	const int32 ClipMinX = ChunkMin.X;
	const int32 ClipMaxX = ChunkMin.X + ChunkSize - 1;
	const int32 ClipMinY = ChunkMin.Y;
	const int32 ClipMaxY = ChunkMin.Y + ChunkSize - 1;
	const int32 ClipMinZ = WorldMinZ;
	const int32 ClipMaxZ = FMath::Min(MaxHeight, WorldMaxZ);
	if (BoxMinX > ClipMaxX || BoxMinX + BoxSpanXY < ClipMinX || BoxMinY > ClipMaxY || BoxMinY + BoxSpanXY < ClipMinY
		|| BoxMinZ > ClipMaxZ || BoxMinZ + BoxSpanZ < ClipMinZ)
	{
		return;
	}

	// OreFeature.doPlace: kugle (x, y, z, polumjer)
	struct FSphere
	{
		double X, Y, Z, Radius;
	};
	TArray<FSphere, TInlineAllocator<64>> Spheres;
	Spheres.SetNumUninitialized(Size);
	for (int32 Index = 0; Index < Size; Index++)
	{
		const float Alpha = (float)Index / Size;
		const double Thickness = Random.FRand() * Size / 16.0;
		FSphere& Sphere = Spheres[Index];
		Sphere.X = FMath::Lerp(StartX, EndX, (double)Alpha);
		Sphere.Y = FMath::Lerp(StartY, EndY, (double)Alpha);
		Sphere.Z = FMath::Lerp(StartZ, EndZ, (double)Alpha);
		Sphere.Radius = ((FMath::Sin(UE_PI * Alpha) + 1.f) * Thickness + 1.0) / 2.0;
	}

	// Kugla koja je cijela unutar druge se izbacuje
	for (int32 A = 0; A < Size - 1; A++)
	{
		if (Spheres[A].Radius <= 0.0)
		{
			continue;
		}
		for (int32 B = A + 1; B < Size; B++)
		{
			if (Spheres[B].Radius <= 0.0)
			{
				continue;
			}
			const double DX = Spheres[A].X - Spheres[B].X;
			const double DY = Spheres[A].Y - Spheres[B].Y;
			const double DZ = Spheres[A].Z - Spheres[B].Z;
			const double DRadius = Spheres[A].Radius - Spheres[B].Radius;
			if (DRadius * DRadius > DX * DX + DY * DY + DZ * DZ)
			{
				if (DRadius > 0.0)
				{
					Spheres[B].Radius = -1.0;
				}
				else
				{
					Spheres[A].Radius = -1.0;
				}
			}
		}
	}

	// Zrak za pravilo "odbaci ako dodiruje zrak": prazna celija koja nije more.
	// Unutar chunka cita podatke, preko ruba pita formulu (ista pravila).
	const auto IsAir = [&](int32 X, int32 Y, int32 Z)
	{
		if (!IsValidZ(Z))
		{
			return false;
		}
		if (X >= ClipMinX && X <= ClipMaxX && Y >= ClipMinY && Y <= ClipMaxY)
		{
			return Blocks[LocalIndex(FIntVector(X - ChunkMin.X, Y - ChunkMin.Y, Z))] == EBlockType::Air
				&& !(Z <= Params.SeaLevel && FChunkGenerator::IsSeaWater(Params, X, Y, Z));
		}
		if (Z > FChunkGenerator::GetTerrainHeight(Params, X, Y))
		{
			return Z > Params.SeaLevel;
		}
		return FChunkGenerator::IsCaveCell(Params, X, Y, Z);
	};

	for (const FSphere& Sphere : Spheres)
	{
		const double Radius = Sphere.Radius;
		if (Radius < 0.0)
		{
			continue;
		}
		const int32 MinX = FMath::Max(FMath::FloorToInt32(Sphere.X - Radius), BoxMinX);
		const int32 MinY = FMath::Max(FMath::FloorToInt32(Sphere.Y - Radius), BoxMinY);
		const int32 MinZ = FMath::Max(FMath::FloorToInt32(Sphere.Z - Radius), BoxMinZ);
		const int32 MaxX = FMath::Max(FMath::FloorToInt32(Sphere.X + Radius), MinX);
		const int32 MaxY = FMath::Max(FMath::FloorToInt32(Sphere.Y + Radius), MinY);
		const int32 MaxZ = FMath::Max(FMath::FloorToInt32(Sphere.Z + Radius), MinZ);

		for (int32 X = FMath::Max(MinX, ClipMinX); X <= FMath::Min(MaxX, ClipMaxX); X++)
		{
			const double NX = (X + 0.5 - Sphere.X) / Radius;
			if (NX * NX >= 1.0)
			{
				continue;
			}
			for (int32 Z = FMath::Max(MinZ, ClipMinZ); Z <= FMath::Min(MaxZ, ClipMaxZ); Z++)
			{
				const double NZ = (Z + 0.5 - Sphere.Z) / Radius;
				if (NX * NX + NZ * NZ >= 1.0)
				{
					continue;
				}
				for (int32 Y = FMath::Max(MinY, ClipMinY); Y <= FMath::Min(MaxY, ClipMaxY); Y++)
				{
					const double NY = (Y + 0.5 - Sphere.Y) / Radius;
					if (NX * NX + NZ * NZ + NY * NY >= 1.0)
					{
						continue;
					}

					EBlockType& Cell = Blocks[LocalIndex(FIntVector(X - ChunkMin.X, Y - ChunkMin.Y, Z))];
					for (const FOreTarget& Target : Feature.Targets)
					{
						if (!Target.Replace.Contains(Cell))
						{
							continue;
						}
						// OreFeature.canPlaceOre + shouldSkipAirCheck
						const float Discard = Feature.DiscardOnAirExposure;
						const bool bSkipAirCheck = Discard <= 0.f
							|| (Discard < 1.f && CellRandom(FeatureSeed, X, Y, Z) >= Discard);
						if (bSkipAirCheck || !(IsAir(X + 1, Y, Z) || IsAir(X - 1, Y, Z) || IsAir(X, Y + 1, Z)
							|| IsAir(X, Y - 1, Z) || IsAir(X, Y, Z + 1) || IsAir(X, Y, Z - 1)))
						{
							Cell = Target.Block;
						}
						break;
					}
				}
			}
		}
	}
}

namespace
{
	/** Salt streama geoda; svaka geoda dodaje svoj redni broj */
	constexpr uint32 GeodeStreamSalt = 0x6E0DE5A1;

	/** Direction.values(): DOWN, UP, NORTH, SOUTH, WEST, EAST u nasim osima (Minecraftov z je nas Y) */
	const FIntVector GeodeDirections[6] = { FIntVector(0, 0, -1), FIntVector(0, 0, 1), FIntVector(0, -1, 0),
		FIntVector(0, 1, 0), FIntVector(-1, 0, 0), FIntVector(1, 0, 0) };

	/** Vrsta celije geode u lokalnoj resetci */
	enum class EGeodeCell : uint8
	{
		None,          // izvan ljuske: ostaje sto je bilo
		Crack,         // pukotina: zrak
		Filling,
		Inner,
		AlternateInner,
		Middle,
		Outer,
	};

	/** Slucajni broj 0..1 vezan uz celiju i geodu - isti u svakom chunku, neovisno o redoslijedu obilaska */
	float CellRandom(uint32 Seed, const FIntVector& Pos, uint32 Salt)
	{
		const uint32 Hash = HashCombine(HashCombine(HashCombine(HashCombine(Seed, GetTypeHash(Pos.X)), GetTypeHash(Pos.Y)),
			GetTypeHash(Pos.Z)), Salt);
		return (float)(FRandomStream((int32)Hash).GetUnsignedInt() & 0xFFFFFF) / (float)0x1000000;
	}

	/** Je li celija zrak ili voda u generiranom svijetu bez geoda: iznad terena (more) ili izdubljena spiljom */
	bool IsOpenCell(const FChunkGenParams& Params, const FIntVector& Pos)
	{
		return Pos.Z > FChunkGenerator::GetTerrainHeight(Params, Pos.X, Pos.Y) || FChunkGenerator::IsCaveCell(Params, Pos.X, Pos.Y, Pos.Z);
	}
}

void FUndergroundGenerator::ApplyGeodes(const FChunkGenParams& Params, const FIntPoint& Coord, TArray<EBlockType>& Blocks,
	TArray<uint16>* OutStates)
{
	using namespace VoxelGrid;

	if (!Params.Underground || Params.Underground->Geodes.IsEmpty())
	{
		return;
	}
	// Izvori fiksnim redom (Y pa X): geoda seze najvise MaxGenOffset (16) od ishodista, pa 3x3 chunka
	TArray<FGeodePlacement> Placements;
	for (int32 SourceDY = -1; SourceDY <= 1; SourceDY++)
	{
		for (int32 SourceDX = -1; SourceDX <= 1; SourceDX++)
		{
			GetGeodePlacements(Params, Coord + FIntPoint(SourceDX, SourceDY), Placements);
		}
	}
	const FIntVector ChunkMin = ChunkOrigin(Coord);
	for (const FGeodePlacement& Placement : Placements)
	{
		const FGeodeFeature& Geode = Params.Underground->Geodes[Placement.Feature];
		const FIntVector& Origin = Placement.Origin;
		if (Origin.X + Geode.MaxGenOffset >= ChunkMin.X && Origin.X + Geode.MinGenOffset < ChunkMin.X + ChunkSize
			&& Origin.Y + Geode.MaxGenOffset >= ChunkMin.Y && Origin.Y + Geode.MinGenOffset < ChunkMin.Y + ChunkSize)
		{
			PlaceGeode(Params, Geode, Origin, Placement.Seed, Coord, Blocks, OutStates);
		}
	}
}

void FUndergroundGenerator::GetGeodePlacements(const FChunkGenParams& Params, const FIntPoint& Source, TArray<FGeodePlacement>& Out)
{
	using namespace VoxelGrid;

	if (!Params.Underground)
	{
		return;
	}
	const FIntVector SourceMin = ChunkOrigin(Source);
	for (int32 GeodeIndex = 0; GeodeIndex < Params.Underground->Geodes.Num(); GeodeIndex++)
	{
		const FGeodeFeature& Geode = Params.Underground->Geodes[GeodeIndex];
		FRandomStream Stream(ChunkSeed(Params.WorldSeed, Source, GeodeStreamSalt + GeodeIndex));

		// RarityFilter, InSquarePlacement, HeightRangePlacement (uniform)
		if (Stream.FRand() >= 1.f / FMath::Max(Geode.OneInChunks, 1))
		{
			continue;
		}
		FGeodePlacement& Placement = Out.AddDefaulted_GetRef();
		Placement.Feature = GeodeIndex;
		Placement.Origin = FIntVector(SourceMin.X + Stream.RandRange(0, ChunkSize - 1), SourceMin.Y + Stream.RandRange(0, ChunkSize - 1),
			Stream.RandRange(Geode.MinZ, Geode.MaxZ));
		Placement.Seed = Stream.GetUnsignedInt();
	}
}

bool FUndergroundGenerator::PlaceGeode(const FChunkGenParams& Params, const FGeodeFeature& Geode, const FIntVector& Origin,
	uint32 Seed, const FIntPoint& Coord, TArray<EBlockType>& Blocks, TArray<uint16>* OutStates, TArray<FIntVector>* OutBuds)
{
	using namespace VoxelGrid;

	// GeodeFeature.place. Minecraftove osi (x, y gore, z) su ovdje (X, Z gore, Y).
	FRandomStream Random((int32)Seed);
	const int32 Points = Random.RandRange(Geode.DistributionPointsMin, Geode.DistributionPointsMax);
	const double WallRatio = (double)Points / FMath::Max(Geode.OuterWallDistanceMax, 1);
	const double FillingThreshold = 1.0 / FMath::Sqrt(Geode.FillingLayer);
	const double InnerThreshold = 1.0 / FMath::Sqrt(Geode.InnerLayer + WallRatio);
	const double MiddleThreshold = 1.0 / FMath::Sqrt(Geode.MiddleLayer + WallRatio);
	const double OuterThreshold = 1.0 / FMath::Sqrt(Geode.OuterLayer + WallRatio);
	const double CrackThreshold = 1.0 / FMath::Sqrt(Geode.CrackBaseSize + Random.FRand() / 2.0 + (Points > 3 ? WallRatio : 0.0));
	const bool bCrack = Random.FRand() < Geode.CrackChance;

	// Tocke oblika: pomak OuterWallDistance po svakoj osi od ishodista; vise od praga tocaka u zraku
	// ili u nedopustenom bloku odbacuje geodu (zrak i more daje svijet bez geoda, Bedrock je dublje od tocaka)
	TArray<TPair<FIntVector, int32>, TInlineAllocator<4>> Distribution;
	int32 Invalid = 0;
	for (int32 Point = 0; Point < Points; Point++)
	{
		const int32 OffsetX = Random.RandRange(Geode.OuterWallDistanceMin, Geode.OuterWallDistanceMax);
		const int32 OffsetUp = Random.RandRange(Geode.OuterWallDistanceMin, Geode.OuterWallDistanceMax);
		const int32 OffsetY = Random.RandRange(Geode.OuterWallDistanceMin, Geode.OuterWallDistanceMax);
		const FIntVector Pos = Origin + FIntVector(OffsetX, OffsetY, OffsetUp);
		if (IsOpenCell(Params, Pos) && ++Invalid > Geode.InvalidBlocksThreshold)
		{
			return false;
		}
		Distribution.Add({ Pos, Random.RandRange(Geode.PointOffsetMin, Geode.PointOffsetMax) });
	}

	// Pukotina: tri tocke na jednoj od cetiri strane, na visinama 7, 5 i 1 iznad ishodista
	TArray<FIntVector, TInlineAllocator<3>> CrackPoints;
	if (bCrack)
	{
		const int32 Side = Random.RandRange(0, 3);
		const int32 Size = Points * 2 + 1;
		const int32 DX = Side == 0 || Side == 2 ? Size : 0;
		const int32 DY = Side == 1 || Side == 2 ? Size : 0;
		for (int32 Up : { 7, 5, 1 })
		{
			CrackPoints.Add(Origin + FIntVector(DX, DY, Up));
		}
	}

	// Lokalna resetka kocke MinGenOffset..MaxGenOffset; obilazak kao BlockPos.betweenClosed (x, pa gore, pa z)
	const int32 Span = Geode.MaxGenOffset - Geode.MinGenOffset + 1;
	const auto GridIndex = [Span, &Geode, &Origin](const FIntVector& Pos)
	{
		const FIntVector L = Pos - Origin - FIntVector(Geode.MinGenOffset);
		return (L.Y * Span + L.Z) * Span + L.X;
	};
	const auto InBox = [&Geode, &Origin](const FIntVector& Pos)
	{
		const FIntVector L = Pos - Origin;
		return L.X >= Geode.MinGenOffset && L.X <= Geode.MaxGenOffset && L.Y >= Geode.MinGenOffset && L.Y <= Geode.MaxGenOffset
			&& L.Z >= Geode.MinGenOffset && L.Z <= Geode.MaxGenOffset;
	};
	TArray<EGeodeCell> Cells;
	Cells.SetNumZeroed(Span * Span * Span);
	TArray<FIntVector> Potential;
	const auto DistSqr = [](const FIntVector& D) { return (double)D.X * D.X + (double)D.Y * D.Y + (double)D.Z * D.Z; };
	const int32 McYOffset = 63 - Params.SeaLevel;
	for (int32 LY = Geode.MinGenOffset; LY <= Geode.MaxGenOffset; LY++)
	{
		for (int32 LZ = Geode.MinGenOffset; LZ <= Geode.MaxGenOffset; LZ++)
		{
			for (int32 LX = Geode.MinGenOffset; LX <= Geode.MaxGenOffset; LX++)
			{
				const FIntVector Pos = Origin + FIntVector(LX, LY, LZ);
				const double Noise = Params.Underground->GeodeNoise.Sample(Pos.X, Pos.Z + McYOffset, Pos.Y) * Geode.NoiseMultiplier;
				double Shape = 0.0;
				for (const TPair<FIntVector, int32>& Point : Distribution)
				{
					Shape += 1.0 / FMath::Sqrt(DistSqr(Pos - Point.Key) + Point.Value) + Noise;
				}
				if (Shape < OuterThreshold)
				{
					continue;
				}
				double CrackShape = 0.0;
				for (const FIntVector& Point : CrackPoints)
				{
					CrackShape += 1.0 / FMath::Sqrt(DistSqr(Pos - Point) + Geode.CrackPointOffset) + Noise;
				}

				EGeodeCell& Cell = Cells[GridIndex(Pos)];
				if (bCrack && CrackShape >= CrackThreshold && Shape < FillingThreshold)
				{
					Cell = EGeodeCell::Crack;
				}
				else if (Shape >= FillingThreshold)
				{
					Cell = EGeodeCell::Filling;
				}
				else if (Shape >= InnerThreshold)
				{
					const bool bAlternate = CellRandom(Seed, Pos, 1) < Geode.UseAlternateLayer0Chance;
					Cell = bAlternate ? EGeodeCell::AlternateInner : EGeodeCell::Inner;
					if ((!Geode.bPlacementsRequireLayer0Alternate || bAlternate) && CellRandom(Seed, Pos, 2) < Geode.UsePotentialPlacementsChance)
					{
						Potential.Add(Pos);
					}
				}
				else if (Shape >= MiddleThreshold)
				{
					Cell = EGeodeCell::Middle;
				}
				else
				{
					Cell = EGeodeCell::Outer;
				}
			}
		}
	}

	// Pupoljci: nasumicni oblik, pa prvi smjer redom Direction.values() u kojem je susjed zrak
	// (BuddingAmethystBlock.canClusterGrowAtState); pupoljak gleda u taj smjer
	TMap<FIntVector, uint16> Buds;
	for (const FIntVector& Pos : Potential)
	{
		const int32 Kind = FMath::Min((int32)(CellRandom(Seed, Pos, 3) * Geode.InnerPlacements.Num()), Geode.InnerPlacements.Num() - 1);
		for (int32 Direction = 0; Direction < 6 && Kind >= 0; Direction++)
		{
			const FIntVector Next = Pos + GeodeDirections[Direction];
			if (Buds.Contains(Next))
			{
				continue;
			}
			const EGeodeCell NextCell = InBox(Next) ? Cells[GridIndex(Next)] : EGeodeCell::None;
			const bool bOpen = NextCell == EGeodeCell::Crack || (NextCell == EGeodeCell::Filling && Geode.Filling == EBlockType::Air)
				|| (NextCell == EGeodeCell::None && IsOpenCell(Params, Next));
			if (bOpen)
			{
				Buds.Add(Next, (uint16)(Kind * 6 + Direction));
				break;
			}
		}
	}
	if (OutBuds)
	{
		Buds.GetKeys(*OutBuds);
	}

	// Upis samo celija ovog chunka; safeSetBlock ne dira blokove s oznakom features_cannot_replace
	const FIntVector ChunkMin = ChunkOrigin(Coord);
	const auto SafeSet = [&](const FIntVector& Pos, EBlockType Type, uint16 State)
	{
		const FIntVector Local = Pos - ChunkMin;
		if (Local.X < 0 || Local.X >= ChunkSize || Local.Y < 0 || Local.Y >= ChunkSize || !IsValidZ(Pos.Z))
		{
			return;
		}
		const int32 Index = LocalIndex(FIntVector(Local.X, Local.Y, Pos.Z));
		if (Geode.CannotReplace.Contains(Blocks[Index]))
		{
			return;
		}
		Blocks[Index] = Type;
		if (OutStates && (State != 0 || OutStates->Num() == BlocksPerChunk))
		{
			if (OutStates->Num() != BlocksPerChunk)
			{
				OutStates->SetNumZeroed(BlocksPerChunk);
			}
			(*OutStates)[Index] = State;
		}
	};
	const EBlockType CellTypes[] = { EBlockType::Air, EBlockType::Air, Geode.Filling, Geode.Inner, Geode.AlternateInner,
		Geode.Middle, Geode.Outer };
	const int32 MinX = FMath::Max(ChunkMin.X, Origin.X + Geode.MinGenOffset);
	const int32 MaxX = FMath::Min(ChunkMin.X + ChunkSize - 1, Origin.X + Geode.MaxGenOffset);
	const int32 MinY = FMath::Max(ChunkMin.Y, Origin.Y + Geode.MinGenOffset);
	const int32 MaxY = FMath::Min(ChunkMin.Y + ChunkSize - 1, Origin.Y + Geode.MaxGenOffset);
	for (int32 Y = MinY; Y <= MaxY; Y++)
	{
		for (int32 X = MinX; X <= MaxX; X++)
		{
			for (int32 Z = Origin.Z + Geode.MinGenOffset; Z <= Origin.Z + Geode.MaxGenOffset; Z++)
			{
				const EGeodeCell Cell = Cells[GridIndex(FIntVector(X, Y, Z))];
				if (Cell != EGeodeCell::None)
				{
					SafeSet(FIntVector(X, Y, Z), CellTypes[(int32)Cell], 0);
				}
			}
		}
	}
	for (const TPair<FIntVector, uint16>& Bud : Buds)
	{
		const int32 Kind = Bud.Value / 6;
		const uint16 State = Geode.PlacementStates.IsValidIndex(Bud.Value) ? Geode.PlacementStates[Bud.Value] : 0;
		SafeSet(Bud.Key, Geode.InnerPlacements[Kind], State);
	}
	return true;
}
