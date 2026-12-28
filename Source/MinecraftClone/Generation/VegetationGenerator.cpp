#include "VegetationGenerator.h"
#include "ChunkGenerator.h"
#include "BlockRegistry.h"
#include "BlockDefinition.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Class.h"
#include "MinecraftClone.h"

namespace
{
	/** Salt streama biljaka; svaka znacajka dodaje svoj redni broj */
	constexpr uint32 VegetationStreamSalt = 0x9E6E7A1B;

	/** SimplexNoise.GRADIENT */
	constexpr int32 SimplexGradient[16][3] = {
		{ 1, 1, 0 }, { -1, 1, 0 }, { 1, -1, 0 }, { -1, -1, 0 }, { 1, 0, 1 }, { -1, 0, 1 }, { 1, 0, -1 }, { -1, 0, -1 },
		{ 0, 1, 1 }, { 0, -1, 1 }, { 0, 1, -1 }, { 0, -1, -1 }, { 1, 1, 0 }, { 0, -1, 1 }, { -1, 1, 0 }, { 0, -1, -1 }
	};

	/** SimplexNoise.getCornerNoise3D s dvije osi: (0.5 - d^2)^4 * dot(gradijent, d) */
	FORCEINLINE double SimplexCorner(int32 Index, double X, double Y)
	{
		double T = 0.5 - X * X - Y * Y;
		if (T < 0.0)
		{
			return 0.0;
		}
		T *= T;
		return T * T * (SimplexGradient[Index][0] * X + SimplexGradient[Index][1] * Y);
	}

	bool ParseBlock(const FString& Name, EBlockType& Out)
	{
		const int64 Value = StaticEnum<EBlockType>()->GetValueByNameString(Name);
		if (Value == INDEX_NONE)
		{
			UE_LOG(LogVoxelGen, Error, TEXT("[WORLD] Vegetation.json: nepoznat blok '%s'"), *Name);
			return false;
		}
		Out = (EBlockType)Value;
		return true;
	}

	bool ReadBlock(const TSharedPtr<FJsonObject>& Object, FVegetationBlock& Out)
	{
		FString Name;
		if (!Object.IsValid() || !Object->TryGetStringField(TEXT("block"), Name) || !ParseBlock(Name, Out.Type))
		{
			return false;
		}
		Object->TryGetNumberField(TEXT("weight"), Out.Weight);
		const TSharedPtr<FJsonObject>* Properties = nullptr;
		if (Object->TryGetObjectField(TEXT("properties"), Properties))
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Properties)->Values)
			{
				Out.Properties.Add(Pair.Key, Pair.Value->AsString());
			}
		}
		return true;
	}

	void ReadBlockList(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, TArray<FVegetationBlock>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Object->TryGetArrayField(Field, List))
		{
			for (const TSharedPtr<FJsonValue>& Value : *List)
			{
				FVegetationBlock Block;
				if (ReadBlock(Value->AsObject(), Block))
				{
					Out.Add(Block);
				}
			}
		}
	}

	bool ReadFeature(const TSharedPtr<FJsonObject>& Object, FVegetationFeature& Feature)
	{
		if (!Object.IsValid() || !Object->TryGetStringField(TEXT("name"), Feature.Name))
		{
			return false;
		}
		Object->TryGetBoolField(TEXT("beforeTrees"), Feature.bBeforeTrees);
		const TArray<TSharedPtr<FJsonValue>>* Biomes = nullptr;
		if (Object->TryGetArrayField(TEXT("biomes"), Biomes))
		{
			for (const TSharedPtr<FJsonValue>& Biome : *Biomes)
			{
				Feature.BiomeNames.Add(FName(*Biome->AsString()));
			}
		}
		Object->TryGetNumberField(TEXT("count"), Feature.Count);
		const TSharedPtr<FJsonObject>* NoiseCount = nullptr;
		if (Object->TryGetObjectField(TEXT("noiseCount"), NoiseCount))
		{
			Feature.bNoiseCount = true;
			(*NoiseCount)->TryGetNumberField(TEXT("level"), Feature.NoiseLevel);
			(*NoiseCount)->TryGetNumberField(TEXT("below"), Feature.BelowNoise);
			(*NoiseCount)->TryGetNumberField(TEXT("above"), Feature.AboveNoise);
		}
		Object->TryGetNumberField(TEXT("oneInChunks"), Feature.OneInChunks);
		FString Heightmap;
		Object->TryGetStringField(TEXT("heightmap"), Heightmap);
		Feature.bMotionBlocking = Heightmap != TEXT("WORLD_SURFACE_WG");
		Object->TryGetNumberField(TEXT("tries"), Feature.Tries);
		Object->TryGetNumberField(TEXT("xzSpread"), Feature.XZSpread);
		Object->TryGetNumberField(TEXT("ySpread"), Feature.YSpread);

		const TArray<TSharedPtr<FJsonValue>>* Below = nullptr;
		if (Object->TryGetArrayField(TEXT("below"), Below))
		{
			for (const TSharedPtr<FJsonValue>& Name : *Below)
			{
				EBlockType Type;
				if (ParseBlock(Name->AsString(), Type))
				{
					Feature.Below.Add(Type);
				}
			}
		}

		const TSharedPtr<FJsonObject>* Provider = nullptr;
		if (!Object->TryGetObjectField(TEXT("provider"), Provider))
		{
			return false;
		}
		FString Type;
		(*Provider)->TryGetStringField(TEXT("type"), Type);
		if (Type == TEXT("simple"))
		{
			FVegetationBlock Block;
			if (ReadBlock((*Provider)->GetObjectField(TEXT("state")), Block))
			{
				Feature.Blocks.Add(Block);
			}
		}
		else if (Type == TEXT("weighted"))
		{
			Feature.Provider = EVegetationProvider::Weighted;
			ReadBlockList(*Provider, TEXT("entries"), Feature.Blocks);
		}
		else if (Type == TEXT("noise"))
		{
			Feature.Provider = EVegetationProvider::Noise;
			FVegetationBlock Default;
			if (ReadBlock((*Provider)->GetObjectField(TEXT("default")), Default))
			{
				Feature.Blocks.Add(Default);
			}
			ReadBlockList(*Provider, TEXT("low"), Feature.LowBlocks);
			ReadBlockList(*Provider, TEXT("high"), Feature.HighBlocks);
			(*Provider)->TryGetNumberField(TEXT("seed"), Feature.NoiseSeed);
			(*Provider)->TryGetNumberField(TEXT("scale"), Feature.NoiseScale);
			(*Provider)->TryGetNumberField(TEXT("firstOctave"), Feature.NoiseFirstOctave);
			(*Provider)->TryGetNumberField(TEXT("threshold"), Feature.Threshold);
			double HighChance = 0.0;
			(*Provider)->TryGetNumberField(TEXT("highChance"), HighChance);
			Feature.HighChance = (float)HighChance;
			const TArray<TSharedPtr<FJsonValue>>* Amplitudes = nullptr;
			if ((*Provider)->TryGetArrayField(TEXT("amplitudes"), Amplitudes))
			{
				for (const TSharedPtr<FJsonValue>& Amplitude : *Amplitudes)
				{
					Feature.NoiseAmplitudes.Add(Amplitude->AsNumber());
				}
			}
			if (Feature.LowBlocks.IsEmpty() || Feature.HighBlocks.IsEmpty())
			{
				UE_LOG(LogVoxelGen, Error, TEXT("[WORLD] Vegetation.json: %s nema low ili high blokove"), *Feature.Name);
				return false;
			}
		}
		else
		{
			UE_LOG(LogVoxelGen, Error, TEXT("[WORLD] Vegetation.json: %s ima nepoznat izvor bloka '%s'"), *Feature.Name, *Type);
			return false;
		}
		return !Feature.Blocks.IsEmpty();
	}

	/**
	 * Izvor bloka za jedan pokusaj. Slucajni brojevi se vuku uvijek isti broj puta (neovisno o
	 * grani), da svaki chunk koji racuna istu nakupinu dobije iste pokusaje.
	 */
	const FVegetationBlock& PickBlock(const FVegetationFeature& Feature, FRandomStream& Stream, const FIntVector& Pos, int32 SeaLevel)
	{
		switch (Feature.Provider)
		{
		case EVegetationProvider::Weighted:
		{
			int32 Total = 0;
			for (const FVegetationBlock& Block : Feature.Blocks)
			{
				Total += FMath::Max(Block.Weight, 0);
			}
			int32 Roll = Stream.RandRange(0, FMath::Max(Total, 1) - 1);
			for (const FVegetationBlock& Block : Feature.Blocks)
			{
				Roll -= FMath::Max(Block.Weight, 0);
				if (Roll < 0)
				{
					return Block;
				}
			}
			return Feature.Blocks.Last();
		}

		case EVegetationProvider::Noise:
		{
			// NoiseThresholdProvider.getState: noise(x, y, z * scale) < threshold -> nasumicni low;
			// inace s vjerojatnoscu highChance nasumicni high, a inace default. Minecraftov Y je Z + 63.
			const float Chance = Stream.FRand();
			const float Pick = Stream.FRand();
			const double Scale = Feature.NoiseScale;
			const double Value = Feature.Noise->Sample(Pos.X * Scale, (Pos.Z + 63 - SeaLevel) * Scale, Pos.Y * Scale);
			const auto Choose = [Pick](const TArray<FVegetationBlock>& List) -> const FVegetationBlock&
			{
				return List[FMath::Min((int32)(Pick * List.Num()), List.Num() - 1)];
			};
			if (Value < Feature.Threshold)
			{
				return Choose(Feature.LowBlocks);
			}
			return Chance < Feature.HighChance ? Choose(Feature.HighBlocks) : Feature.Blocks[0];
		}

		default:
			return Feature.Blocks[0];
		}
	}

	void SetState(TArray<uint16>* OutStates, int32 Index, uint16 State)
	{
		if (!OutStates || (State == 0 && OutStates->Num() != VoxelGrid::BlocksPerChunk))
		{
			return;
		}
		if (OutStates->Num() != VoxelGrid::BlocksPerChunk)
		{
			OutStates->SetNumZeroed(VoxelGrid::BlocksPerChunk);
		}
		(*OutStates)[Index] = State;
	}
}

void FSimplexNoise::Init(FRandomStream& Stream)
{
	// SimplexNoise(RandomSource): xo, yo, zo (2D ih ne koristi), pa permutacija
	Stream.FRand();
	Stream.FRand();
	Stream.FRand();
	for (int32 i = 0; i < 256; i++)
	{
		Permutation[i] = i;
	}
	for (int32 i = 0; i < 256; i++)
	{
		const int32 j = Stream.RandRange(i, 255);
		Swap(Permutation[i], Permutation[j]);
	}
	for (int32 i = 0; i < 256; i++)
	{
		Permutation[i + 256] = Permutation[i];
	}
}

double FSimplexNoise::Sample(double X, double Y) const
{
	static const double F2 = 0.5 * (FMath::Sqrt(3.0) - 1.0);
	static const double G2 = (3.0 - FMath::Sqrt(3.0)) / 6.0;

	const double Skew = (X + Y) * F2;
	const int32 I = FMath::FloorToInt32(X + Skew);
	const int32 J = FMath::FloorToInt32(Y + Skew);
	const double Unskew = (I + J) * G2;
	const double X0 = X - (I - Unskew);
	const double Y0 = Y - (J - Unskew);
	const int32 I1 = X0 > Y0 ? 1 : 0;
	const int32 J1 = X0 > Y0 ? 0 : 1;
	const double X1 = X0 - I1 + G2;
	const double Y1 = Y0 - J1 + G2;
	const double X2 = X0 - 1.0 + 2.0 * G2;
	const double Y2 = Y0 - 1.0 + 2.0 * G2;

	const auto P = [this](int32 Index) { return Permutation[Index & 255]; };
	const int32 II = I & 255;
	const int32 JJ = J & 255;
	const int32 Gradient0 = P(II + P(JJ)) % 12;
	const int32 Gradient1 = P(II + I1 + P(JJ + J1)) % 12;
	const int32 Gradient2 = P(II + 1 + P(JJ + 1)) % 12;
	return 70.0 * (SimplexCorner(Gradient0, X0, Y0) + SimplexCorner(Gradient1, X1, Y1) + SimplexCorner(Gradient2, X2, Y2));
}

TSharedPtr<const FVegetationGenData, ESPMode::ThreadSafe> FVegetationGenerator::Build(const UBlockRegistry* Registry)
{
	const FString FullPath = FPaths::ProjectContentDir() / TEXT("Data") / TEXT("WorldGen") / TEXT("Vegetation.json");
	FString Text;
	if (!Registry || !FFileHelper::LoadFileToString(Text, *FullPath))
	{
		UE_LOG(LogVoxelGen, Warning, TEXT("[WORLD] nema %s - svijet bez biljaka"), *FullPath);
		return nullptr;
	}
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogVoxelGen, Error, TEXT("[WORLD] Vegetation.json nije ispravan JSON"));
		return nullptr;
	}

	TSharedPtr<FVegetationGenData, ESPMode::ThreadSafe> Data = MakeShared<FVegetationGenData, ESPMode::ThreadSafe>();
	FRandomStream CountStream(2345);
	Data->CountNoise.Init(CountStream);

	// Sve vrste igre, za oslonce i oznaku replaceable_by_trees
	TArray<EBlockType> AllTypes;
	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	for (int32 Index = 0; Index < BlockEnum->NumEnums() - 1; Index++)
	{
		AllTypes.Add((EBlockType)BlockEnum->GetValueByIndex(Index));
	}
	for (EBlockType Type : AllTypes)
	{
		// Lisce je u oznaci, ali stabla igre se medusobno ne preklapaju po njoj (WriteTree: tude lisce ostaje)
		if (Registry->HasBlockTag(Type, TEXT("replaceable_by_trees")) && !Registry->HasBlockTag(Type, TEXT("leaves")))
		{
			Data->ReplaceableByTrees.Add(Type);
		}
	}

	const auto Resolve = [Registry, &AllTypes, &Data](FVegetationBlock& Block)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(Block.Type);
		if (!Def)
		{
			UE_LOG(LogVoxelGen, Error, TEXT("[WORLD] Vegetation.json: blok %s nema definiciju"),
				*StaticEnum<EBlockType>()->GetNameStringByValue((int64)Block.Type));
			return;
		}
		for (const TPair<FString, FString>& Property : Block.Properties)
		{
			Block.State = Def->SetValueByName(Block.State, Property.Key, Property.Value);
		}
		if (Def->Behavior == EBlockBehavior::DoublePlant)
		{
			Data->UpperStates.Add(Block.Type, Def->SetValue(Block.State, BlockStateProperties::DoubleBlockHalf, EDoubleBlockHalf::Upper));
		}
		if (UBlockRegistry::IsPlantOnGround(Def->Behavior) && !Data->SurviveOn.Contains(Block.Type))
		{
			TSet<EBlockType>& Ground = Data->SurviveOn.Add(Block.Type);
			for (EBlockType Type : AllTypes)
			{
				if (Registry->PlantMayPlaceOn(*Def, Type))
				{
					Ground.Add(Type);
				}
			}
		}
	};

	const TArray<TSharedPtr<FJsonValue>>* Features = nullptr;
	if (Root->TryGetArrayField(TEXT("features"), Features))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Features)
		{
			FVegetationFeature Feature;
			if (!ReadFeature(Value->AsObject(), Feature))
			{
				UE_LOG(LogVoxelGen, Error, TEXT("[WORLD] Vegetation.json: neispravna znacajka %s"), *Feature.Name);
				continue;
			}
			for (TArray<FVegetationBlock>* List : { &Feature.Blocks, &Feature.LowBlocks, &Feature.HighBlocks })
			{
				for (FVegetationBlock& Block : *List)
				{
					Resolve(Block);
				}
			}
			for (const FName& BiomeName : Feature.BiomeNames)
			{
				for (int32 Index = 0; Index < Registry->GetBiomeCount(); Index++)
				{
					if (Registry->GetBiome(Index).Name == BiomeName)
					{
						Feature.Biomes.Add(Index);
					}
				}
			}
			if (Feature.Provider == EVegetationProvider::Noise)
			{
				Feature.Noise = MakeShared<FVoxelNormalNoise, ESPMode::ThreadSafe>();
				Feature.Noise->Init(Feature.NoiseSeed, Feature.NoiseFirstOctave, Feature.NoiseAmplitudes);
			}
			Data->Features.Add(MoveTemp(Feature));
		}
	}
	UE_LOG(LogVoxelGen, Log, TEXT("[WORLD] Vegetation.json: %d znacajki biljaka"), Data->Features.Num());
	return Data;
}

int32 FVegetationGenerator::GetSurfaceZ(const FChunkGenParams& Params, int32 X, int32 Y, const TArray<FTreeCandidate>* Trees)
{
	// Najvisi blok koji nije zrak: tlo (kroz ulaze u spilje), more do razine mora, a nakon
	// stabala i deblo i krosnja (oblik iz WriteTree). Biljke iz susjednih chunkova se ne broje,
	// jer ih chunk koji racuna tudu nakupinu ne zna - zato su obje karte visina iste.
	int32 Top = FChunkGenerator::GetGroundHeight(Params, X, Y);
	if (FChunkGenerator::GetTerrainHeight(Params, X, Y) < Params.SeaLevel)
	{
		Top = FMath::Max(Top, Params.SeaLevel);
	}
	for (int32 Index = 0; Trees && Index < Trees->Num(); Index++)
	{
		const FTreeCandidate& Tree = (*Trees)[Index];
		const int32 DX = FMath::Abs(X - Tree.Base.X);
		const int32 DY = FMath::Abs(Y - Tree.Base.Y);
		if (DX <= 1 && DY <= 1)
		{
			Top = FMath::Max(Top, Tree.Base.Z + Tree.TrunkHeight + 1);
		}
		else if (DX <= 2 && DY <= 2 && !(DX == 2 && DY == 2))
		{
			Top = FMath::Max(Top, Tree.Base.Z + Tree.TrunkHeight - 1);
		}
	}
	return Top + 1;
}

void FVegetationGenerator::Apply(const FChunkGenParams& Params, const FIntPoint& Coord, TArray<EBlockType>& Blocks,
	TArray<uint16>* OutStates, bool bBeforeTrees, const TArray<int32>& OwnHeights, const TArray<FTreeCandidate>& Trees)
{
	using namespace VoxelGrid;

	if (!Params.Vegetation)
	{
		return;
	}
	const FVegetationGenData& Data = *Params.Vegetation;
	const FIntVector ChunkMin = ChunkOrigin(Coord);

	// Morska voda nije zrak (Minecraftov uvjet matching_blocks air)
	const auto IsFree = [&](int32 LocalX, int32 LocalY, int32 Z)
	{
		return IsValidZ(Z) && Blocks[LocalIndex(FIntVector(LocalX, LocalY, Z))] == EBlockType::Air
			&& !(Z <= Params.SeaLevel && Z > OwnHeights[ColumnIndex(LocalX, LocalY)]);
	};

	for (int32 FeatureIndex = 0; FeatureIndex < Data.Features.Num(); FeatureIndex++)
	{
		const FVegetationFeature& Feature = Data.Features[FeatureIndex];
		if (Feature.bBeforeTrees != bBeforeTrees)
		{
			continue;
		}

		// Izvori fiksnim redom (Y pa X): isti redoslijed u svakom chunku koji racuna iste nakupine
		for (int32 SourceDY = -1; SourceDY <= 1; SourceDY++)
		{
			for (int32 SourceDX = -1; SourceDX <= 1; SourceDX++)
			{
				const FIntPoint Source = Coord + FIntPoint(SourceDX, SourceDY);
				const FIntVector SourceMin = ChunkOrigin(Source);
				FRandomStream Stream(ChunkSeed(Params.WorldSeed, Source, VegetationStreamSalt + FeatureIndex));

				// NoiseThresholdCountPlacement: BIOME_INFO_NOISE na kutu chunka / 200
				int32 Count = Feature.Count;
				if (Feature.bNoiseCount)
				{
					Count = Data.CountNoise.Sample(SourceMin.X / 200.0, SourceMin.Y / 200.0) < Feature.NoiseLevel
						? Feature.BelowNoise : Feature.AboveNoise;
				}

				for (int32 Attempt = 0; Attempt < Count; Attempt++)
				{
					// RarityFilter, InSquarePlacement, HeightmapPlacement, BiomeFilter
					if (Feature.OneInChunks > 0 && Stream.FRand() >= 1.f / Feature.OneInChunks)
					{
						continue;
					}
					const int32 OriginX = SourceMin.X + Stream.RandRange(0, ChunkSize - 1);
					const int32 OriginY = SourceMin.Y + Stream.RandRange(0, ChunkSize - 1);

					// Pokusaji nakupine imaju svoj stream: preskocena nakupina ne pomice niz sljedecoj,
					// pa svaki chunk dobije iste nakupine bez obzira koje od njih dosezu do njega
					FRandomStream PatchStream((int32)Stream.GetUnsignedInt());
					if (!Feature.Biomes.Contains(FChunkGenerator::GetBiomeIndex(Params, OriginX, OriginY)))
					{
						continue;
					}
					// Nakupina ne seze dalje od XZSpread: izvor koji ne dosize ovaj chunk se preskace
					if (OriginX + Feature.XZSpread < ChunkMin.X || OriginX - Feature.XZSpread >= ChunkMin.X + ChunkSize
						|| OriginY + Feature.XZSpread < ChunkMin.Y || OriginY - Feature.XZSpread >= ChunkMin.Y + ChunkSize)
					{
						continue;
					}
					const int32 OriginZ = GetSurfaceZ(Params, OriginX, OriginY, bBeforeTrees ? nullptr : &Trees);

					// RandomPatchFeature.place: pomak je razlika dva broja do raspona po osi (x, y, z)
					const int32 Spread = Feature.XZSpread + 1;
					const int32 Height = Feature.YSpread + 1;
					for (int32 Try = 0; Try < Feature.Tries; Try++)
					{
						const int32 DX = PatchStream.RandRange(0, Spread - 1) - PatchStream.RandRange(0, Spread - 1);
						const int32 DZ = PatchStream.RandRange(0, Height - 1) - PatchStream.RandRange(0, Height - 1);
						const int32 DY = PatchStream.RandRange(0, Spread - 1) - PatchStream.RandRange(0, Spread - 1);
						const FIntVector Pos(OriginX + DX, OriginY + DY, OriginZ + DZ);
						const FVegetationBlock& Block = PickBlock(Feature, PatchStream, Pos, Params.SeaLevel);

						const int32 LocalX = Pos.X - ChunkMin.X;
						const int32 LocalY = Pos.Y - ChunkMin.Y;
						if (LocalX < 0 || LocalX >= ChunkSize || LocalY < 0 || LocalY >= ChunkSize
							|| !IsFree(LocalX, LocalY, Pos.Z) || !IsValidZ(Pos.Z - 1))
						{
							continue;
						}

						// block_predicate_filter (blok ispod), pa SimpleBlockFeature: canSurvive
						const EBlockType Below = Blocks[LocalIndex(FIntVector(LocalX, LocalY, Pos.Z - 1))];
						if (!Feature.Below.IsEmpty() && !Feature.Below.Contains(Below))
						{
							continue;
						}
						const TSet<EBlockType>* Ground = Data.SurviveOn.Find(Block.Type);
						if (Ground && !Ground->Contains(Below))
						{
							continue;
						}

						// DoublePlantBlock.placeAt: obje polovice, ako je iznad prazno
						const uint16* UpperState = Data.UpperStates.Find(Block.Type);
						if (UpperState && !IsFree(LocalX, LocalY, Pos.Z + 1))
						{
							continue;
						}
						const int32 Index = LocalIndex(FIntVector(LocalX, LocalY, Pos.Z));
						Blocks[Index] = Block.Type;
						SetState(OutStates, Index, Block.State);
						if (UpperState)
						{
							const int32 UpperIndex = LocalIndex(FIntVector(LocalX, LocalY, Pos.Z + 1));
							Blocks[UpperIndex] = Block.Type;
							SetState(OutStates, UpperIndex, *UpperState);
						}
					}
				}
			}
		}
	}
}
