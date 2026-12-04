#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "UObject/ObjectMacros.h"
#include "BlockType.h"
#include "CaveGenerator.h"

struct FChunkGenParams;

/** Raspodjela visine nakupine: ravnomjerna ili trokutasta (Minecraftov trapezoid bez platoa - najgusce u sredini raspona). */
enum class EOreHeightType : uint8
{
	Uniform,
	Triangle
};

/** Koje blokove nakupina smije zamijeniti i cime ("targets" u Underground.json). */
struct FOreTarget
{
	TArray<EBlockType> Replace;
	EBlockType Block = EBlockType::Air;
};

/**
 * Jedna nakupina kamena ili rude iz Underground.json ("features"). Vrijednosti
 * za Minecraftove nakupine upisuje Scripts/build_underground_config.py iz jara.
 */
struct FOreFeature
{
	FString Name;

	/** Broj pokusaja po chunku: nasumicno izmedu Min i Max, ukljucivo ("attempts" ili "attemptsMin"/"attemptsMax"). */
	int32 AttemptsMin = 1;
	int32 AttemptsMax = 1;

	/** Nakupina se pojavljuje u prosjeku u jednom od ovoliko chunkova ("oneInChunks"); 1 = u svakom. */
	int32 OneInChunks = 1;

	/** Najveci broj blokova nakupine (Minecraftov "size"). */
	int32 Size = 8;

	/** Vjerojatnost (0..1) da se blok nakupine koji dodiruje zrak odbaci. */
	float DiscardOnAirExposure = 0.f;

	EOreHeightType HeightType = EOreHeightType::Uniform;
	int32 MinZ = 0;
	int32 MaxZ = 0;

	TArray<FOreTarget> Targets;

	/** Imena bioma iz JSON-a i njihovi indeksi u registryju (upisuje ih AVoxelWorld). Prazno = svi biomi. */
	TArray<FName> BiomeNames;
	TArray<int32> Biomes;
};

/** Slojevi kamena iz Underground.json ("layers"). Air kao blok = sloj je iskljucen. */
struct FStoneLayers
{
	/** Neprobojno dno: najdonji sloj je pun, sljedeci sve rjedi, kroz BedrockLayers slojeva. */
	EBlockType BedrockBlock = EBlockType::Air;
	int32 BedrockLayers = 5;

	/** Duboki kamen: zamjenjuje DeepReplaces na i ispod DeepFullAtAndBelow, iznad toga sve rjede do DeepNoneAtAndAbove. */
	EBlockType DeepBlock = EBlockType::Air;
	EBlockType DeepReplaces = EBlockType::Stone;
	int32 DeepFullAtAndBelow = -63;
	int32 DeepNoneAtAndAbove = -55;
};

/**
 * Disk pijeska, gline ili sljunka na dnu pod vodom iz Underground.json ("disks"): Minecraftov
 * DiskFeature s placementom count, in_square, heightmap OCEAN_FLOOR_WG i filtrom vode.
 * Vrijednosti upisuje Scripts/build_underground_config.py iz jara.
 */
struct FDiskFeature
{
	FString Name;

	/** Pokusaja po chunku (placement "count") */
	int32 Attempts = 1;

	/** Polumjer: nasumicno izmedu Min i Max, ukljucivo (UniformInt) */
	int32 RadiusMin = 2;
	int32 RadiusMax = 2;

	/** Disk seze HalfHeight iznad ishodista i HalfHeight ispod bloka ispod njega */
	int32 HalfHeight = 1;

	EBlockType Block = EBlockType::Air;

	/** Blok umjesto Block kad je ispod celije zrak ("belowAir"; pijesak -> pjescenjak); Air = bez pravila */
	EBlockType BelowAirBlock = EBlockType::Air;

	/** Sto disk smije zamijeniti ("replace") */
	TArray<EBlockType> Targets;
};

/**
 * Ametistna geoda iz Underground.json ("geodes"): Minecraftov GeodeFeature s placementom rarity_filter,
 * in_square i height_range. Vrijednosti upisuje Scripts/build_underground_config.py iz jara.
 */
struct FGeodeFeature
{
	FString Name;
	int32 OneInChunks = 1;
	int32 MinZ = 0;
	int32 MaxZ = 0;

	/** Slojevi od unutra prema van: ispuna, unutarnji (i zamjenski), srednji, vanjski */
	EBlockType Filling = EBlockType::Air;
	EBlockType Inner = EBlockType::Air;
	EBlockType AlternateInner = EBlockType::Air;
	EBlockType Middle = EBlockType::Air;
	EBlockType Outer = EBlockType::Air;

	/** Pupoljci uz zamjenski unutarnji sloj i njihovo stanje za svaki smjer (indeks = vrsta * 6 + smjer, Direction.values()) */
	TArray<EBlockType> InnerPlacements;
	TArray<uint16> PlacementStates;

	/** features_cannot_replace i geode_invalid_blocks (samo blokovi koje igra ima) */
	TArray<EBlockType> CannotReplace;
	TArray<EBlockType> InvalidBlocks;

	double FillingLayer = 1.7;
	double InnerLayer = 2.2;
	double MiddleLayer = 3.2;
	double OuterLayer = 4.2;

	double CrackChance = 1.0;
	double CrackBaseSize = 2.0;
	int32 CrackPointOffset = 2;

	double UsePotentialPlacementsChance = 0.35;
	double UseAlternateLayer0Chance = 0.0;
	bool bPlacementsRequireLayer0Alternate = true;

	int32 OuterWallDistanceMin = 4;
	int32 OuterWallDistanceMax = 7;
	int32 DistributionPointsMin = 3;
	int32 DistributionPointsMax = 4;
	int32 PointOffsetMin = 1;
	int32 PointOffsetMax = 2;
	int32 MinGenOffset = -16;
	int32 MaxGenOffset = 16;
	double NoiseMultiplier = 0.05;
	int32 InvalidBlocksThreshold = 1;
};

/** Jedan postavljen disk: ishodiste (celija vode tik iznad dna) i polumjer. */
struct FDiskPlacement
{
	int32 Feature = 0;
	FIntVector Origin = FIntVector::ZeroValue;
	int32 Radius = 0;
};

/** Ishodiste geode u chunku i sjeme njenih slucajnih brojeva */
struct FGeodePlacement
{
	int32 Feature = 0;
	FIntVector Origin = FIntVector::ZeroValue;
	uint32 Seed = 0;
};

/** Nepromjenjivi podaci podzemlja koje dijele worker threadovi (FChunkGenParams::Underground). */
struct FUndergroundGenData
{
	FStoneLayers Layers;
	TArray<FOreFeature> Features;
	TArray<FDiskFeature> Disks;
	TArray<FGeodeFeature> Geodes;

	/** Noise oblika geode: NormalNoise iz seeda svijeta, prva oktava -4, amplituda 1 (GeodeFeature.place) */
	FVoxelNormalNoise GeodeNoise;
};

/**
 * Slojevi kamena i nakupine (Docs/PLAN_Underground.md). Kao i ostatak
 * generacije, cista funkcija seeda i koordinata.
 *
 * Nakupine preko granica chunka rade kao stabla: chunk izracuna nakupine sebe
 * i svojih 8 susjeda, a upise samo blokove koji padaju u njega. Nakupina seze
 * najvise 13 blokova od svog ishodista, pa je 3x3 susjedstvo dovoljno.
 */
class MINECRAFTCLONE_API FUndergroundGenerator
{
public:
	/** Bedrock na dnu i Deepslate u dubini - Minecraftov vertical_gradient (nasumican prijelaz po celiji). */
	static void ApplyLayers(const FChunkGenParams& Params, const FIntPoint& Coord, TArray<EBlockType>& Blocks);

	/** Sve nakupine redom iz FUndergroundGenData::Features; MaxHeight = najvisa povrsina chunka (rano odbacivanje). */
	static void ApplyFeatures(const FChunkGenParams& Params, const FIntPoint& Coord, TArray<EBlockType>& Blocks, int32 MaxHeight);

	/**
	 * Diskovi na dnu pod vodom (FUndergroundGenData::Disks), nakon nakupina kao u Minecraftovom koraku
	 * underground_ores. Disk seze najvise 6 blokova od ishodista, pa je 3x3 susjedstvo dovoljno.
	 */
	static void ApplyDisks(const FChunkGenParams& Params, const FIntPoint& Coord, TArray<EBlockType>& Blocks);

	/**
	 * Ametistne geode (FUndergroundGenData::Geodes), nakon slojeva a prije nakupina, kao Minecraftov korak
	 * local_modifications ispred underground_ores. Geoda seze 16 blokova od ishodista, pa je 3x3 susjedstvo dovoljno.
	 */
	static void ApplyGeodes(const FChunkGenParams& Params, const FIntPoint& Coord, TArray<EBlockType>& Blocks,
		TArray<uint16>* OutStates);

	/**
	 * Jedna geoda s ishodistem Origin - port GeodeFeature.place; pise samo u chunk Coord. Cijela geoda se racuna
	 * u svakom chunku koji dodiruje, pa je ista bez obzira koji se chunk generirao prvi. Slucajni brojevi celija
	 * (zamjenski sloj, pupoljak) vezani su uz polozaj celije. false = geoda odbacena (previse tocaka u zraku).
	 * OutBuds (ako je zadan) dobiva polozaje svih pupoljaka geode.
	 */
	/** Geode kojima je ishodiste u chunku Source (rarity_filter, in_square, height_range), redom kojim se postavljaju */
	static void GetGeodePlacements(const FChunkGenParams& Params, const FIntPoint& Source, TArray<FGeodePlacement>& Out);

	static bool PlaceGeode(const FChunkGenParams& Params, const FGeodeFeature& Geode, const FIntVector& Origin, uint32 Seed,
		const FIntPoint& Coord, TArray<EBlockType>& Blocks, TArray<uint16>* OutStates, TArray<FIntVector>* OutBuds = nullptr);

	/** Diskovi kojima je ishodiste u chunku Source, redom kojim se postavljaju (disk po disk, pa pokusaj po pokusaj). */
	static void GetDiskPlacements(const FChunkGenParams& Params, const FIntPoint& Source, TArray<FDiskPlacement>& Out);

private:
	/** Jedna nakupina s ishodistem Origin - port Minecraftovog OreFeature.place/doPlace; pise samo u chunk Coord. */
	static void PlaceBlob(const FChunkGenParams& Params, const FOreFeature& Feature, uint32 FeatureSeed,
		const FIntVector& Origin, FRandomStream& Random, const FIntPoint& Coord, TArray<EBlockType>& Blocks, int32 MaxHeight);
};
