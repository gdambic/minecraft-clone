#pragma once

#include "CoreMinimal.h"
#include "BlockType.h"
#include "TreeGenerator.h"
#include "VoxelChunk.h"
#include "WorldBounds.h"
#include "CaveGenerator.h"
#include "UndergroundGenerator.h"
#include "VegetationGenerator.h"

/** Polja jednog bioma koja generacija cita - kopija iz FBiomeDefinition (worker ne cita registry). */
struct FBiomeGenData
{
	EBlockType Surface = EBlockType::Grass;
	EBlockType Subsurface = EBlockType::Dirt;
	int32 SubsurfaceDepth = 3;
	EBlockType Stripe = EBlockType::Air;
	float TreeDensity = 1.f;
	EBlockType Deep = EBlockType::Air;
	int32 DeepDepthRange = 0;
	EBlockType Ceiling = EBlockType::Air;
	EBlockType ShallowWater = EBlockType::Dirt;
};

/**
 * Ulazni parametri generacije chunka - snapshot svih postavki AVoxelWorld-a
 * koje generacija koristi. Kopira se po vrijednosti u worker task (faza 3
 * plana): worker NE smije citati actor dok igra tece.
 */
struct FChunkGenParams
{
	int32 WorldSeed = 0;

	/** Granice konacnog svijeta; zadano bez granica */
	FWorldBounds Bounds;

	// Teren (FTerrainGenerator)
	float NoiseOffsetX = 0.f;
	float NoiseOffsetY = 0.f;
	float NoiseScale = 0.08f;
	int32 Octaves = 3;
	int32 SeaLevel = 0;
	int32 HeightAmplitude = 6;

	// Kontinenti (Docs/PLAN_Oceans.md): noise kontinentalnosti -> visina iznad/ispod
	// mora kroz krivulju (X = kontinentalnost, Y = blokovi od SeaLevel), ocean i obala
	float ContinentOffsetX = 0.f;
	float ContinentOffsetY = 0.f;
	float ContinentNoiseScale = 0.0015f;
	int32 ContinentOctaves = 4;
	float ContinentNoiseGain = 2.3f;
	TArray<FVector2D> ContinentHeightCurve;
	float OceanContinentalness = -0.19f;
	float CoastContinentalness = -0.11f;
	float InlandContinentalness = 0.3f;
	float UnderwaterAmplitudeScale = 0.3f;
	int32 ShallowWaterDepth = 5;

	// Planine (FTerrainGenerator::GetMountainLift) - MaxLift 0 = bez planina
	float MountainOffsetX = 0.f;
	float MountainOffsetY = 0.f;
	float MountainNoiseScale = 0.004f;
	int32 MountainOctaves = 3;
	float MountainNoiseStart = 0.1f;
	float MountainNoiseFull = 0.5f;
	float MountainMaxLift = 0.f;

	// Biomi (FBiomeGenerator). NoiseBiomes = indeksi bioma s placement "noise"
	// (redom iz Biomes.json); PeakBiome = biom s placement "peaks", -1 = nema ga.
	float BiomeOffsetX = 0.f;
	float BiomeOffsetY = 0.f;
	float BiomeNoiseScale = 0.012f;
	TArray<uint8> NoiseBiomes = { 0 };
	int32 PeakBiome = -1;
	int32 OceanBiome = -1;   // biom s placement "ocean", -1 = nema ga
	int32 CoastBiome = -1;   // biom s placement "coast", -1 = nema ga
	float PeakBiomeLift = 30.f;

	// Nazubljena granica vrhova: noise pomice PeakBiomeLift za ±PeakBorderJitter po stupcu
	float PeakBorderOffsetX = 0.f;
	float PeakBorderOffsetY = 0.f;
	float PeakBorderNoiseScale = 0.06f;
	float PeakBorderJitter = 8.f;

	// Generacijska polja po biomu (indeks = indeks bioma) + noise pruga (FBiomeGenData::Stripe)
	TArray<FBiomeGenData> BiomeGenData;
	float StripeOffsetX = 0.f;
	float StripeOffsetY = 0.f;
	float StripeNoiseScale = 0.02f;
	int32 StripeOctaves = 2;
	float StripeHalfWidth = 0.025f;

	// Noise surface_secondary: debljina treceg sloja (FBiomeGenData::Deep)
	float SurfaceSecondaryOffsetX = 0.f;
	float SurfaceSecondaryOffsetY = 0.f;
	float SurfaceSecondaryNoiseScale = 1.f / 64.f;
	int32 SurfaceSecondaryOctaves = 3;
	float SurfaceSecondaryGain = 1.f;

	// Stabla - deterministicki po chunku (plan 3.5)
	int32 TreeAttemptsPerChunk = 1;
	float TreeChancePerChunk = 0.25f;

	/** Spilje (Docs/PLAN_Underground.md): postavke + noiseovi; prazno = svijet bez spilja. Nepromjenjivo, dijele ga workeri. */
	TSharedPtr<const FCaveGenData, ESPMode::ThreadSafe> Caves;

	/** Slojevi kamena i nakupine (Docs/PLAN_Underground.md); prazno = samo Stone. Nepromjenjivo, dijele ga workeri. */
	TSharedPtr<const FUndergroundGenData, ESPMode::ThreadSafe> Underground;

	/** Biljke na povrsini (Content/Data/WorldGen/Vegetation.json); prazno = bez biljaka. Nepromjenjivo, dijele ga workeri. */
	TSharedPtr<const FVegetationGenData, ESPMode::ThreadSafe> Vegetation;

	/** Showcase za chunk (0,0): po jedan blok svake registrirane definicije, u redovima po 16. Prazno = bez showcasea. */
	TArray<EBlockType> ShowcaseBlocks;

	/** Stanje svakog bloka iz ShowcaseBlocks (pec gleda prema igracu); prazno = sva stanja 0 */
	TArray<uint16> ShowcaseStates;

	/**
	 * Zidni blok u showcaseu (zidna baklja): ne stoji u redu, nego po jedan na
	 * svakoj bocnoj stranici bloka ShowcaseWallSupport iza redova. Air = nema ga.
	 * ShowcaseWallStates su stanja za strane +X, -X, +Y, -Y (blok gleda od oslonca).
	 */
	EBlockType ShowcaseWallBlock = EBlockType::Air;
	EBlockType ShowcaseWallSupport = EBlockType::Stone;
	uint16 ShowcaseWallStates[4] = { 0, 0, 0, 0 };

	/**
	 * Stanje lisca stabla za udaljenost do debla 1..7 (LeavesBlock distance, persistent=false);
	 * indeks je udaljenost. Hrastovo i brezovo lisce imaju ista svojstva, pa isto stanje.
	 */
	uint16 LeafDistanceStates[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
};

/** Deterministicki kandidat stabla - izracunljiv za BILO KOJI chunk samo iz seeda i koordinate. */
struct FTreeCandidate
{
	FIntVector Base = FIntVector::ZeroValue;   // grid pozicija prvog bloka debla (povrsina + 1)
	ETreeType Type = ETreeType::Oak;
	int32 TrunkHeight = 4;
};

/**
 * Cista generacija podataka jednog chunka: teren + spilje + slojevi kamena i
 * nakupine + showcase + biljke i stabla.
 * Thread-safe (nista od UObjecta, nista od globalnog RNG-a) - isti ulazi
 * uvijek daju isti izlaz, neovisno o redoslijedu generiranja chunkova.
 *
 * Stabla preko granica (plan 3.5): pri generaciji chunka C izracunaju se
 * kandidati za C i svih 8 susjeda (deterministicki iz njihovih seedova) i
 * upisu se SAMO blokovi koji padaju unutar C. Susjed ce kasnije izracunati
 * ISTE kandidate i upisati svoju polovicu - stablo na granici se sastavi
 * identicno bez obzira tko se generirao prvi. Krosnja je <= 2 bloka radijusa
 * pa je 3x3 susjedstvo dovoljno.
 */
class MINECRAFTCLONE_API FChunkGenerator
{
public:
	/**
	 * Blokovi chunka; OutBiomes dobiva biom svakog stupca (VoxelGrid::ColumnIndex).
	 * OutStates (ako je zadan) dobiva stanja blokova samo kad chunk ima blok u
	 * stanju razlicitom od pocetnog (showcase); inace ostaje prazan = sve nule.
	 */
	static TArray<EBlockType> GenerateChunkData(const FChunkGenParams& Params, const FIntPoint& Coord,
		TArray<uint8>& OutBiomes, TArray<uint16>* OutStates = nullptr);

	/** Samo biomi stupaca chunka - za chunk ciji blokovi dolaze iz memorije (izmijenjeni chunk). */
	static TArray<uint8> GenerateChunkBiomes(const FChunkGenParams& Params, const FIntPoint& Coord);

	/**
	 * Visina povrsine stupca PRIJE spilja - JEDINA formula visine: koriste je
	 * generacija, more i pretrage kopna (AVoxelWorld::GetTerrainHeightAt). Na
	 * mjestu ulaza u spilju najgornji blokovi su izdubljeni - za postavljanje
	 * igraca i mobova koristiti GetGroundHeight. Ne gleda granice svijeta (noise
	 * se racuna i za rub); AVoxelWorld::GetTerrainHeightAt ih gleda.
	 */
	static int32 GetTerrainHeight(const FChunkGenParams& Params, int32 X, int32 Y);

	/**
	 * Je li celija izdubljena spiljom: unutar terena je (Z <= GetTerrainHeight),
	 * a generacija je ostavlja praznom. JEDINO pravilo gdje su spilje - isti
	 * odgovor daje i generacija chunka i upit za jednu tocku.
	 */
	static bool IsCaveCell(const FChunkGenParams& Params, int32 X, int32 Y, int32 Z);

	/** Z najviseg cvrstog generiranog bloka stupca: GetTerrainHeight spusten kroz izdubljene celije. */
	static int32 GetGroundHeight(const FChunkGenParams& Params, int32 X, int32 Y);

	/** Najniza povrsina u krugu SeaGuardRadius stupaca - ulaz za zastitu mora (FCaveGenerator::IsSeaProtected). */
	static int32 GetMinNearbyHeight(const FChunkGenParams& Params, int32 X, int32 Y);

	/** Indeks bioma stupca - JEDINA formula bioma (generacija i AVoxelWorld::GetBiomeIndexAt). */
	static int32 GetBiomeIndex(const FChunkGenParams& Params, int32 X, int32 Y);

	/** Kontinentalnost stupca (fraktalni noise, ~-1..1): nisko = ocean, visoko = unutrasnjost. */
	static float GetContinentalness(const FChunkGenParams& Params, int32 X, int32 Y);

	/** Visina terena od SeaLevel za danu kontinentalnost - linearno izmedu tocaka ContinentHeightCurve. */
	static float GetContinentHeight(const FChunkGenParams& Params, float Continentalness);

	/**
	 * Je li celija morska voda: prazna celija na otvorenom (iznad generirane
	 * povrsine stupca) do ukljucivo SeaLevel. JEDINO pravilo gdje je more -
	 * na njega se oslanja prikaz vode (Docs/PLAN_Water.md).
	 */
	static bool IsSeaWater(const FChunkGenParams& Params, int32 X, int32 Y, int32 Z);

	/** Koliko planina podize stupac (u blokovima) - ulazi i u visinu i u odabir bioma. */
	static float GetMountainLift(const FChunkGenParams& Params, int32 X, int32 Y);

	/** Generacijska polja bioma; nepoznat indeks dobiva default (Grass/Dirt/3, bez pruga, gustoca 1). */
	static const FBiomeGenData& GetBiomeGenData(const FChunkGenParams& Params, int32 BiomeIndex);

	/**
	 * Povrsinski sloj stupca s vrhom na visini Height. Vrh pod morem (Height < SeaLevel):
	 * plitko dno je ShallowWater bioma (Dirt, a pijesak u pustinji i na obali), s trecim
	 * slojem i stropom bioma; duboko je Gravel na Stoneu (Minecraft surface pravilo).
	 */
	static FBiomeGenData GetColumnSurface(const FChunkGenParams& Params, int32 BiomeIndex, int32 Height);

	/** Debljina treceg sloja stupca: (int) map(surface_secondary, -1, 1, 0, DeepDepthRange), 0 bez treceg sloja. */
	static int32 GetDeepLayers(const FChunkGenParams& Params, const FBiomeGenData& Surface, int32 X, int32 Y);

	/** Lezi li stupac na pruzi - noise pruga unutar ±StripeHalfWidth oko nule. */
	static bool IsStripeColumn(const FChunkGenParams& Params, int32 X, int32 Y);

	/**
	 * Blok na visini Z stupca s povrsinom Height - JEDINO pravilo slaganja stupca.
	 * DeepLayers = debljina treceg sloja ispod povrsinskog (GetDeepLayers). Strop
	 * (FBiomeGenData::Ceiling) se primjenjuje nakon spilja, kad se zna sto je ispod.
	 */
	static EBlockType GetColumnBlock(const FBiomeGenData& Surface, bool bStripeColumn, int32 Z, int32 Height,
		int32 DeepLayers = 0);

	/** Deterministicki kandidati stabala jednog chunka (bez upisivanja blokova). */
	static void GetTreeCandidates(const FChunkGenParams& Params, const FIntPoint& Coord,
		TArray<FTreeCandidate>& OutCandidates);

private:
	/** Upisi blok u Blocks array chunka Coord ako pozicija pada u taj chunk i celija je Air; true = upisan. */
	static bool WriteBlockIfAir(TArray<EBlockType>& Blocks, const FIntPoint& Coord,
		const FIntVector& GridPos, EBlockType Type);

	/**
	 * Upisi blok stabla ako je celija zrak ili biljka s oznakom replaceable_by_trees
	 * (TreeFeature.validTreePos); zamijenjenoj dvostrukoj biljci nestaje i druga polovica.
	 */
	static bool WriteTreeBlock(const FChunkGenParams& Params, TArray<EBlockType>& Blocks, TArray<uint16>* OutStates,
		const FIntPoint& Coord, const FIntVector& GridPos, EBlockType Type);

	/**
	 * Upisi blokove jednog stabla (deblo + krosnja) - samo dio koji pada u chunk Coord. Lisce dobiva
	 * udaljenost do debla kao u Minecraftovom TreeFeature.updateLeaves (pretraga kroz krosnju od debla).
	 */
	static void WriteTree(const FChunkGenParams& Params, TArray<EBlockType>& Blocks, TArray<uint16>* OutStates,
		const FIntPoint& Coord, const FTreeCandidate& Tree);
};
