#pragma once

#include "CoreMinimal.h"
#include "BlockType.h"
#include "CaveGenerator.h"

class UBlockRegistry;
struct FChunkGenParams;
struct FTreeCandidate;

/**
 * Minecraftov SimplexNoise (2D dio): permutacija iz streama, tri kuta trokuta,
 * doprinos kuta (0.5 - d^2)^4 * gradijent, zbroj puta 70. Konstante procitane iz
 * bytecodea klase SimplexNoise; pomak xo/yo 2D getValue ne koristi.
 */
struct FSimplexNoise
{
	int32 Permutation[512];

	void Init(FRandomStream& Stream);
	double Sample(double X, double Y) const;
};

/** Blok koji nakupina postavlja: vrsta, stanje i tezina (weighted_state_provider). */
struct FVegetationBlock
{
	EBlockType Type = EBlockType::Air;
	uint16 State = 0;
	int32 Weight = 1;

	/** Svojstva stanja iz Vegetation.json; stanje se racuna kad se zna definicija bloka */
	TMap<FString, FString> Properties;
};

enum class EVegetationProvider : uint8
{
	Simple,     // simple_state_provider
	Weighted,   // weighted_state_provider
	Noise,      // noise_threshold_provider (cvijece ravnice)
};

/**
 * Jedna biljna znacajka iz Content/Data/WorldGen/Vegetation.json (Scripts/build_vegetation_config.py):
 * placed_feature (broj, rijetkost, karta visina, biomi) + random_patch sa simple_block.
 */
struct FVegetationFeature
{
	FString Name;
	bool bBeforeTrees = false;
	TArray<FName> BiomeNames;
	TArray<int32> Biomes;

	/** count; noise_threshold_count kad je bNoiseCount (BIOME_INFO_NOISE na kutu chunka / 200) */
	int32 Count = 1;
	bool bNoiseCount = false;
	double NoiseLevel = 0.0;
	int32 BelowNoise = 0;
	int32 AboveNoise = 0;

	/** rarity_filter: 1 / OneInChunks po polozaju; 0 = bez filtra */
	int32 OneInChunks = 0;

	/** heightmap: MOTION_BLOCKING (true) ili WORLD_SURFACE_WG */
	bool bMotionBlocking = true;

	int32 Tries = 0;
	int32 XZSpread = 0;
	int32 YSpread = 0;

	EVegetationProvider Provider = EVegetationProvider::Simple;
	TArray<FVegetationBlock> Blocks;       // simple: jedan, weighted: unosi, noise: default_state
	TArray<FVegetationBlock> LowBlocks;    // noise: ispod praga
	TArray<FVegetationBlock> HighBlocks;   // noise: iznad praga s vjerojatnoscu HighChance
	int32 NoiseSeed = 0;
	double NoiseScale = 1.0;
	int32 NoiseFirstOctave = 0;
	TArray<double> NoiseAmplitudes;
	double Threshold = 0.0;
	float HighChance = 0.f;
	TSharedPtr<FVoxelNormalNoise, ESPMode::ThreadSafe> Noise;

	/** matching_blocks s pomakom (0, -1, 0): blok ispod mora biti jedan od ovih; prazno = bez uvjeta */
	TArray<EBlockType> Below;
};

/** Sve sto generacija biljaka treba; gradi se jednom (AVoxelWorld::MakeChunkGenParams), dalje nepromjenjivo. */
struct FVegetationGenData
{
	TArray<FVegetationFeature> Features;

	/** Biome.BIOME_INFO_NOISE: PerlinSimplexNoise s jednom oktavom i fiksnim seedom 2345 */
	FSimplexNoise CountNoise;

	/** Na cemu biljka moze stajati (VegetationBlock.mayPlaceOn); vrsta koje nema stoji bilo gdje (bundeva) */
	TMap<EBlockType, TSet<EBlockType>> SurviveOn;

	/** Gornja polovica dvostruke biljke (DoublePlantBlock.placeAt): vrsta -> stanje half=upper */
	TMap<EBlockType, uint16> UpperStates;

	/** Oznaka replaceable_by_trees bez lisca: stablo u generaciji zauzme mjesto takve biljke */
	TSet<EBlockType> ReplaceableByTrees;
};

/**
 * Biljke na povrsini po Minecraftovom koraku vegetal_decoration (Docs/PLAN_AllBlocks.md, dio 10c).
 * Kao stabla i rude: chunk racuna nakupine sebe i osam susjeda fiksnim redom, a upisuje samo
 * svoje celije. Blok ispod biljke je u istom stupcu, pa i u istom chunku.
 */
class MINECRAFTCLONE_API FVegetationGenerator
{
public:
	/** Ucita Vegetation.json (RelativePath je u Content/Data) i razrijesi vrste, stanja, biome i oslonce iz registryja. */
	static TSharedPtr<const FVegetationGenData, ESPMode::ThreadSafe> Build(const UBlockRegistry* Registry,
		const FString& RelativePath = TEXT("WorldGen/Vegetation.json"));

	/**
	 * Postavi znacajke jedne faze (prije ili poslije stabala) u chunk Coord. OwnHeights = visina
	 * terena 16x16 stupaca chunka (VoxelGrid::ColumnIndex), Trees = stabla 5x5 chunkova oko Coord
	 * (karta visina nakon stabala broji lisce).
	 */
	static void Apply(const FChunkGenParams& Params, const FIntPoint& Coord, TArray<EBlockType>& Blocks,
		TArray<uint16>* OutStates, bool bBeforeTrees, const TArray<int32>& OwnHeights, const TArray<FTreeCandidate>& Trees);

	/** Prva slobodna celija stupca po karti visina (Heightmap.getFirstAvailable) - isto za svaki chunk */
	static int32 GetSurfaceZ(const FChunkGenParams& Params, int32 X, int32 Y, const TArray<FTreeCandidate>* Trees);
};
