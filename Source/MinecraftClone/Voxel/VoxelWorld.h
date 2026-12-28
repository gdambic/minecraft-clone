#pragma once

#include "CoreMinimal.h"
#include "Containers/Queue.h"
#include "GameFramework/Actor.h"
#include "BlockType.h"
#include "BlockDefinition.h"
#include "VoxelChunk.h"
#include "ChunkGenerator.h"
#include "BlockEntity.h"
#include "LootTable.h"
#include "Math/RandomStream.h"
#include "VoxelPerfRecorder.h"
#include "VoxelConstants.h"
#include "VoxelWorld.generated.h"

class ABlock;
class AZombie;
class AMobBase;
class UInstancedStaticMeshComponent;
class ANavMeshBoundsVolume;
class UBlockCrackComponent;
class AFallingBlock;
class ASignTextActor;
class ABlockPartActor;
class AShelfItemsActor;
class ASpawnerDisplayActor;
class ACreatureBase;
class ACharacter;
class UAudioComponent;
class USoundAttenuation;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UMaterialParameterCollection;
class UStaticMesh;
class UPostProcessComponent;
class USoundBase;
class AVoxelWaterVolume;
struct FHitResult;

/**
 * Cestica bloka (plamen ili dim baklje, iskra kostanog brasna), u Minecraftovim jedinicama: pozicija
 * i brzina u blokovima (srediste celije je cijeli broj), vrijeme u tickovima.
 */
struct FBlockParticle
{
	FVector Position = FVector::ZeroVector;
	FVector PreviousPosition = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	int32 Age = 0;
	int32 Lifetime = 1;
	float QuadSize = 0.1f;
	float Gravity = 0.f;
	/** Brzina se po ticku mnozi s ovim (plamen i dim 0.96, SuspendedTownParticle.tick 0.99) */
	float Friction = 0.96f;
	/** Gravitacija i trenje se po ticku mnoze s ovim (DustPlumeParticle.tick 0.88 i 0.92); ostale cestice 1 */
	float GravityDecay = 1.f;
	float FrictionDecay = 1.f;
	bool bCollides = false;
	/** BaseAshSmokeParticle.getQuadSize: dim naraste u prvoj 1/32 trajanja; oblak stvorenja (ExplodeParticle) ne */
	bool bGrowIn = true;
	FLinearColor Color = FLinearColor::White;
};

/**
 * Vrste cestica blokova: plamen, dim (i oblak prasine ukrasne posude, iste slicice), iskra kostanog brasna,
 * spora koja pada, spora u zraku (cvijet spora) i nota gramofona
 */
constexpr int32 NumBlockParticleKinds = 8;
constexpr int32 SmokeParticleKind = 1;
constexpr int32 SporeFallParticleKind = 3;
constexpr int32 SporeAirParticleKind = 4;
constexpr int32 NoteParticleKind = 5;
/** Vosak i struganje bakra (GlowParticle, slicica glow) */
constexpr int32 GlowParticleKind = 6;
/** Plamen bakrene baklje (copper_fire_flame): gibanje kao plamen (vrsta 0), druga slicica */
constexpr int32 CopperFlameParticleKind = 7;

/** Cestice na stranicama bakrenog bloka (LevelEventHandler 3003, 3004, 3005: WAX_ON, WAX_OFF, SCRAPE) */
enum class ECopperParticle : uint8
{
	WaxOn,
	WaxOff,
	Scrape
};

/** ComposterBlock: puno kompostiste (razina 7) postaje spremno nakon 20 tickova (addItem, onPlace) */
constexpr int32 ComposterReadyTicks = 20;

/** Jedan unos u spawn listi pasivnih mobova: koja klasa i koliko komada. */
USTRUCT(BlueprintType)
struct FMobSpawnEntry
{
	GENERATED_BODY()

	/** Blueprint klasa moba (BP_Sheep, BP_Pig...) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob")
	TSubclassOf<AMobBase> MobClass;

	/** Broj primjeraka za spawnati */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob")
	int32 Count = 3;
};

/** Ishod desnog klika na znak (SignBlock.useItemOn i useWithoutItem) */
enum class ESignUse : uint8
{
	Pass,        // klik nije za znak (nije znak, ili je tekst zakljucan voskom)
	Applied,     // predmet je djelovao na tekst (boja); trosi se jedan
	OpenEditor   // otvori prozor za upis za stranu bOutFront
};

/**
 * Voxel svijet organiziran u chunkove (Docs/PLAN_Chunks.md).
 * Teren = ISM instance po chunku; ABlock actor postoji samo za fokusirani blok.
 * Izvor istine je Blocks array pojedinog chunka - jedini javni put do njega
 * je GetBlockTypeAt / SetBlockType / PlaceBlockAt / DestroyBlockAt.
 */
UCLASS()
class MINECRAFTCLONE_API AVoxelWorld : public AActor
{
	GENERATED_BODY()

public:
	AVoxelWorld();

	/**
	 * Razina mora (Minecraftov Y=63): prazne celije na otvorenom do ukljucivo
	 * ove visine su more. Kopno je iznad nje za ContinentHeightCurve, oceani
	 * ispod; kopanje ide do WorldMinZ (-128). Docs/PLAN_Oceans.md.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World")
	int32 SeaLevel;

	/** Velicina jednog bloka u UE jedinicama (VoxelConstants) */
	static constexpr float BlockSize = VoxelConstants::BlockSize;

	// === STREAMING (plan 3.2/3.3) ===

	/** Radijus (u chunkovima, Chebyshev) unutar kojeg chunkovi imaju vizuale. Podaci idu prsten sire, unload dva. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Streaming", meta = (ClampMin = "2", ClampMax = "16"))
	int32 VisualRadius;

	/** Vremenski budzet (ms) izgradnje vizuala chunkova po frameu - sprjecava stucanje, a prati i sprint-let (~18 chunkova/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Streaming", meta = (ClampMin = "1.0"))
	float ChunkApplyBudgetMs;

	/** Period streaming provjere u sekundama. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Streaming", meta = (ClampMin = "0.05"))
	float StreamingIntervalSeconds;

	/** Radijus sinkrone generacije oko spawna - vizuali gotovi PRIJE prvog framea (igrac ne smije propasti). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Streaming", meta = (ClampMin = "1", ClampMax = "4"))
	int32 BootstrapRadius;

	/**
	 * Vizuali podzemlja (blokovi spilja) grade se samo u kocki oko igraca: ovoliko
	 * odsjecaka od 16 blokova u svakom smjeru, i vodoravno i po visini. Dalje od
	 * toga spilje ostaju samo podaci. 2 = igrac vidi i dodiruje najmanje 32 bloka.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Streaming", meta = (ClampMin = "1", ClampMax = "6"))
	int32 UndergroundVisualRadius;

	/**
	 * Koliko blokova ispod povrsine (najnize od stupca i 4 susjeda) se jos gradi
	 * zajedno s povrsinom - pokriva litice i gornji dio ulaza u spilje.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Streaming", meta = (ClampMin = "1", ClampMax = "64"))
	int32 SurfaceVisualDepth;

	// === WATER (Docs/PLAN_Water.md) ===

	/** Materijal plohe mora: MI_Water (instanca M_Water) iz Scripts/build_water_material.py. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Water")
	TSoftObjectPtr<UMaterialInterface> WaterMaterial;

	/** Broj kvadrata mreze vode po rubu bloka - valovi (faza 2) pomicu tocke, pa ih treba vise od jedne po bloku. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Water", meta = (ClampMin = "1", ClampMax = "8"))
	int32 WaterSubdivisions;

	/** Visina povrsine vode unutar bloka na razini mora (0 = dno bloka, 1 = vrh); Minecraft 14/16. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Water", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WaterSurfaceHeight;

	/** Post-process ispod vode: MI_Underwater (instanca M_Underwater) iz Scripts/build_water_material.py. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Water")
	TSoftObjectPtr<UMaterialInterface> UnderwaterMaterial;

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Snimka performansi (voxel.perf.record): u memoriji dok igra traje, na disk na kraju igre */
	FPerfRecorder PerfRecorder;

	/** Upisi igraca i stanje svijeta u uzorak framea i predaj ga snimci */
	void RecordPerfFrame(float DeltaSeconds);
	float PerfSlowSampleTimer = 1.f;

	/**
	 * voxel.perfprobe: postavi radijus vizuala podzemlja, igraca u zraku na (X,Y,Z) s pogledom (Yaw, Pitch),
	 * pa nakon smirivanja izmjeri render thread, GPU i instance ([PERFPROBE] u logu) i ugasi igru.
	 */
	void RunPerfProbe(const FIntVector& Target, float Yaw, float Pitch, int32 DeepRadius, float SettleSeconds, float MeasureSeconds);

	/** Chunkovi s podacima - prsten sire od vizuala da je exposure na rubu vizualnog ringa uvijek tocan. */
	int32 GetDataRadius() const { return VisualRadius + 1; }

	/** Histereza: unload tek dva prstena iza vizuala da setnja po granici chunka ne treperi load/unload. */
	int32 GetUnloadRadius() const { return VisualRadius + 2; }

	// === TERRAIN (noise) ===

	/** Seed generiranja - isti seed uvijek daje isti teren te raspored stabala/mobova. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Terrain")
	int32 WorldSeed;

	/** "Zoom" terenskog noisea - manje = razvučenija, blaža brda. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Terrain")
	float NoiseScale;

	/** Maksimalno odstupanje sitnih neravnina od visine kontinenta (u blokovima), puna vrijednost u unutrasnjosti. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Terrain")
	int32 HeightAmplitude;

	/** Broj oktava fraktalnog noisea - više = detaljniji, ali skuplji teren. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Terrain")
	int32 Octaves;

	/**
	 * "Zoom" biome noisea - mora biti znatno manji od NoiseScale da biomi budu
	 * regije od desetaka blokova (brda zive UNUTAR bioma, ne obrnuto).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Terrain")
	float BiomeNoiseScale;

	// === CONTINENTS (Docs/PLAN_Oceans.md) ===

	/** "Zoom" noisea kontinentalnosti - mora biti manji od BiomeNoiseScale da oceani budu veci od bioma. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Continents")
	float ContinentNoiseScale;

	/** Broj oktava noisea kontinentalnosti - vise = razvedenija obala. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Continents")
	int32 ContinentOctaves;

	/**
	 * Mnozitelj noisea kontinentalnosti. Fraktalni Perlin s 4 oktave pada u
	 * ~-0.4..0.4; pojacanje ga razvuce na ~-1..1 kao Minecraftov, pa
	 * Minecraftovi pragovi daju slican udio oceana. Vece = vise oceana i kopna u unutrasnjosti.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Continents")
	float ContinentNoiseGain;

	/**
	 * Visina terena od SeaLevel po kontinentalnosti: X = kontinentalnost, Y =
	 * blokovi iznad (+) ili ispod (-) mora; izmedu tocaka linearno. Tocke moraju
	 * biti sortirane po X.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Continents")
	TArray<FVector2D> ContinentHeightCurve;

	/** Kontinentalnost ispod koje je stupac biom Ocean (Minecraft: -0.19). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Continents")
	float OceanContinentalness;

	/** Kontinentalnost na kojoj pocinje kopno (Minecraft: -0.11) - odatle planine smiju rasti. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Continents")
	float CoastContinentalness;

	/** Kontinentalnost od koje su planine i sitne neravnine u punoj mjeri. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Continents")
	float InlandContinentalness;

	/** Udio amplitude sitnih neravnina na dnu oceana (0..1) - manje = mirnije dno. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Continents", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float UnderwaterAmplitudeScale;

	/** Dubina vode (u blokovima) do koje je dno Dirt; dublje je Gravel na Stoneu. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Continents", meta = (ClampMin = "0"))
	int32 ShallowWaterDepth;

	// === MOUNTAINS (Docs/PLAN_StonyPeaks.md) ===

	/**
	 * "Zoom" noisea planina - odreduje velicinu i razmak planina. Vece = manje
	 * i cesce planine (za testiranje), manje = vece i rjede.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Mountains")
	float MountainNoiseScale;

	/** Broj oktava noisea planina - 1 = glatka kupola, vise = grbe i grebeni. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Mountains")
	int32 MountainOctaves;

	/** Vrijednost noisea planina (-1..1) od koje teren pocinje rasti - vise = manji dio svijeta su planine. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Mountains")
	float MountainNoiseStart;

	/** Vrijednost noisea planina na kojoj je dosegnuto puno podizanje (MountainMaxLift). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Mountains")
	float MountainNoiseFull;

	/** Najvece podizanje terena planinom, u blokovima. 0 = svijet bez planina. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Mountains")
	float MountainMaxLift;

	/** Podizanje (u blokovima) od kojeg stupac pripada biomu s placement "peaks". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Mountains")
	float PeakBiomeLift;

	/** Za koliko blokova podizanja noise pomice granicu vrhova gore-dolje. 0 = granica je ravna izohipsa. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Mountains")
	float PeakBorderJitter;

	/** "Zoom" noisea granice vrhova - vece = sitniji zupci, manje = veci jezici kamena i trave. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Mountains")
	float PeakBorderNoiseScale;

	// === SURFACE STRIPES (kalcit na Stony Peaksu, "stripeBlock" u Biomes.json) ===

	/** "Zoom" noisea pruga - vece = gusce i krace pruge. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Surface")
	float StripeNoiseScale;

	/** Broj oktava noisea pruga - vise = vijugavije pruge. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Surface")
	int32 StripeOctaves;

	/** Pola sirine raspona oko nule u kojem je stupac na pruzi - vece = sire pruge. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Surface")
	float StripeHalfWidth;

	/** "Zoom" noisea surface_secondary (debljina pjescenjka ispod pijeska, "deepBlock" u Biomes.json); Minecraft 2^-6. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Surface")
	float SurfaceSecondaryNoiseScale;

	/** Broj oktava noisea surface_secondary. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Surface")
	int32 SurfaceSecondaryOctaves;

	/** Pojacanje noisea surface_secondary - nas Perlin ima uzi raspon od Minecraftovog NormalNoisea (voxel.worldtest mjeri percentile). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Surface")
	float SurfaceSecondaryGain;

	// === TREES ===

	/** Broj pokusaja sadnje stabla po chunku (deterministicki iz chunk seeda). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Trees")
	int32 TreeAttemptsPerChunk;

	/** Vjerojatnost (0-1) da pojedini pokusaj zaista posadi stablo. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Trees", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TreeChancePerChunk;

	// === ENEMIES ===

	/** Blueprint klasa za zombija - postaviti BP_Zombie */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Enemies")
	TSubclassOf<AZombie> ZombieClass;

	// === MOBS (Passive) ===

	/** Pasivni mobovi koji se spawnaju pri generiranju svijeta */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World|Mobs")
	TArray<FMobSpawnEntry> MobSpawns;

	/**
	 * Vraca ABlock actor na poziciji - postoji SAMO za trenutno promovirani
	 * (fokusirani) blok. Za tip bloka na proizvoljnoj poziciji koristiti
	 * GetBlockTypeAt.
	 */
	UFUNCTION(BlueprintCallable, Category = "World")
	ABlock* GetBlock(int32 X, int32 Y, int32 Z);

	/**
	 * Prevedi hit (ISM instanca ili promovirani ABlock) u grid poziciju i tip.
	 * Vraca false ako hit nije blok ovog svijeta.
	 */
	bool ResolveHitToGrid(const FHitResult& Hit, FIntVector& OutPos, EBlockType& OutType) const;

	/**
	 * Kutija za obrub bloka, u lokalnom prostoru bloka (ishodiste = pozicija
	 * koju vrati GridToWorld). Dolazi iz bounds samog mesha, pa obrub prati
	 * vizual bez pretpostavke o pivotu; ako tip nema mesh, vraca punu kocku.
	 * Blok s poljem "shape" u Blocks.json (baklja) vraca taj obris, zakrenut
	 * prema stanju bloka.
	 */
	FBox GetBlockOutlineBox(EBlockType Type, uint16 State = 0);

	/**
	 * Ukloni instancu i spawnaj ABlock actor za fokusirani blok. Vraca
	 * postojeci actor ako je pozicija vec promovirana.
	 * Invarijanta: za jednu poziciju postoji ILI instanca ILI actor, nikad oboje.
	 */
	ABlock* PromoteToActor(FIntVector Pos);

	/** Unisti promovirani actor (bez dropa) i vrati instancu. Poziva se kad fokus ode s bloka. */
	void DemoteToInstance(FIntVector Pos);

	/**
	 * Unisti blok na poziciji bez promoviranja u actor; ispadne ono sto kaze
	 * tablica plijena bloka (GetBlockDrops) za predmet Tool. Koriste ga kopanje i
	 * leaf decay. bDropItems=false je lom bez dropa (kopanje bez alata koji blok
	 * zahtijeva). Sadrzaj bloka (pec) ispadne uvijek.
	 */
	void DestroyBlockAt(FIntVector Pos, bool bDropItems = true, EItemType Tool = EItemType::None, bool bByEntity = false);

	/**
	 * Plijen bloka razbijenog predmetom Tool (Block.getDrops): Minecraftova tablica
	 * plijena iz Content/Data/LootTables, a za blok bez nje jedan "dropItemType".
	 * Random je za voxel.loottest; nullptr = nasumicno.
	 */
	void GetBlockDrops(EBlockType Type, uint16 State, EItemType Tool, TArray<FLootDrop>& OutDrops, FRandomStream* Random = nullptr,
		bool bByEntity = true, const FIntVector* AtPos = nullptr) const;

	/** Provjera tablica plijena i sadrzaja bloka ([LOOT] u logu). Vraca trajanje testa. */
	float RunLootTest();

	/** Provjera kocaka iz Minecrafta ([CUBE] u logu, VoxelWorldCubes.cpp). Vraca trajanje testa. */
	float RunCubeTest();

	/** Provjera blokova s modelom iz koraka 4 ([SHAPE] u logu, VoxelWorldShapes.cpp). Vraca trajanje testa. */
	float RunShapeTest();

	/** Provjera spajanja ograda, zidova i ploca ([CONNECT] u logu, VoxelWorldConnections.cpp). */
	float RunConnectTest();

	/** Provjera stepenica ([STAIRS] u logu, VoxelWorldConnections.cpp). */
	float RunStairTest();

	/** Provjera vrata, poklopaca i vrata ograde ([DOOR] u logu, VoxelWorldDoors.cpp). */
	float RunDoorTest();

	/** Provjera ljestava i penjanja ([CLIMB] u logu, VoxelWorldClimb.cpp). */
	float RunClimbTest();

	// === SKELA (VoxelWorldScaffolding.cpp, Docs/PLAN_AllBlocks.md, dio 4e2) ===

	/**
	 * ScaffoldingBlock.getDistance: 0 na skeli ispod koje je puna gornja stranica, inace skela
	 * ispod daje svoju udaljenost, a vodoravna susjedna skela svoju + 1; najvise 7
	 */
	int32 GetScaffoldingDistance(const FIntVector& Pos) const;

	/** ScaffoldingBlock.isBottom: udaljenost > 0 i ispod nije skela */
	bool IsScaffoldingBottom(const FIntVector& Pos, int32 Distance) const;

	/**
	 * Pod koji skela daje liku (ScaffoldingBlock.getCollisionShape po EntityCollisionContext): vrh
	 * skele ako su stopala iznad njega i lik se ne spusta (Shift), donja ploca (2 piksela) skele
	 * bez oslonca ako su stopala iznad dna celije. Vraca najvisi takav pod izmedu MinZ i stopala
	 * za lika s tlocrtom polumjera Radius, ili -MAX_flt ako ga nema.
	 */
	float FindScaffoldingFloorZ(const FVector& Feet, float Radius, bool bDescending, float MinZ) const;

	/** Provjera koraka 5: pijesak, snijeg, zemljani put ([GROUND] u logu, VoxelWorldGround.cpp). */
	float RunGroundTest();

	/** Provjera dijela 6a: lisce i sadnice ([LEAF] u logu, VoxelWorldPlants.cpp). */
	float RunLeafTest();

	/** Provjera dijela 6b: trava, cvijece, dvostruke biljke, skare ([PLANT] u logu, VoxelWorldPlants.cpp). */
	float RunPlantTest();

	/**
	 * Kostano brasno na blok (BoneMealItem.useOn -> growCrop, Docs/PLAN_AllBlocks.md, dio 6c): blok s
	 * pravilom "bonemeal" naraste, a cestice i zvuk dolaze kao Minecraftov dogadaj 1505. Vraca true ako se
	 * brasno potrosilo. Voda (morska trava, koralji) nije blok u igri, pa je growWaterPlant izostavljen.
	 */
	bool ApplyBoneMeal(FIntVector Pos);

	/** Provjera dijela 6c: kostano brasno ([BONEMEAL] u logu, VoxelWorldBoneMeal.cpp). */
	float RunBoneMealTest();

	/** voxel.plantblocktest: bundeva i skare, lubenica, gljive, mahovina s brasnom, korijenje mangrove ([PLANTBLOCK]) */
	float RunPlantBlockTest();

	/** voxel.lanterntest: fenjer (stojeci i viseci, oslonac, otpadanje), svjetiljka od bundeve, svjetlo, recepti ([LANTERN]) */
	float RunLanternTest();

	/** voxel.amethysttest: ametist (pupoljci, rast, plijen), smola, kapljicnjak i teska jezgra (dio 9c, [AMETHYST]) */
	float RunAmethystTest();

	/** voxel.slimetest: blok sluzi i paucina (odbijanje, hod, pad kroz paucinu, igrac i zombi), led (dio 9d, [SLIME]) */
	float RunSlimeTest();

	/** voxel.belltest: zvono (postavljanje, oslonac, zidovi, zvonjava po strani, ljuljanje; dio 9e, [BELL]) */
	float RunBellTest();

	/** voxel.skulltest: glave mobova (podaci, model, obris, postavljanje na pod i zid, opstanak, plijen; dio 9f, [SKULL]) */
	float RunSkullTest();

	/** voxel.bowtest: luk i strijele, kositar i bronca (Docs/PLAN_Bow.md, [BOW]) */
	float RunBowTest();
	void StartBowTest();

	/** voxel.worldtest: blokovi u svijetu (korak 10: pijesak i pjescenjak pustinje i obale, [WORLD]) */
	float RunWorldGenTest();

	/** voxel.worldtest, dio 10c: biljke na povrsini ravnice, pustinje i obale */
	void RunVegetationChecks(TFunctionRef<void(bool, const FString&)> Check);

	/** voxel.worldtest, dio 10d: ametistne geode */
	void RunGeodeChecks(TFunctionRef<void(bool, const FString&)> Check);

	// === ZVONO (VoxelWorldBell.cpp, Docs/PLAN_AllBlocks.md, dio 9e) ===

	/**
	 * Desni klik na zvono (BellBlock.useWithoutItem -> onHit): HitLocation i HitNormal su tocka i stranica pogotka.
	 * Zazvoni samo klik po pravoj strani (isProperHit). true = klik je potrosen.
	 */
	bool RingBellAt(const FIntVector& Pos, const FVector& HitLocation, const FVector& HitNormal);

	/** BellBlock.attemptToRing: zvuk i ljuljanje u smjeru Direction (stranica pogotka); false = na Pos nije zvono */
	bool AttemptToRingBell(const FIntVector& Pos, const FIntVector& Direction);

	/** Tijelo zvona koje se ljulja (actor) ili nullptr; za testove */
	ABlockPartActor* GetBellBodyActor(const FIntVector& Pos) const;

	/** voxel.coppertest: bakrene kocke, oksidacija, struganje, vosak i cestice (dio 9a); vraca trajanje u sekundama */
	float RunCopperTest();

	/** voxel.coppershapetest: bakreni oblici, skrinje i baklja (dio 9b); vraca trajanje u sekundama */
	float RunCopperShapeTest();

	/** voxel.flatplanttest: latice, lisce na tlu, blijedi tepih, lisaj, povijusa i visece biljke ([FLATPLANT]) */
	float RunFlatPlantTest();

	/** voxel.caveplanttest: kakao, spiljske vrijeze, bambus, veliki i mali kapljicasti list ([CAVEPLANT]) */
	float RunCavePlantTest();

	/**
	 * Nasumicni pomak modela biljke na Pos u jedinicama svijeta (Minecraftov OffsetType, lambde u
	 * BlockBehaviour.Properties.offsetType): Mth.getSeed(x, 0, z), pa obje polovice visoke trave imaju isti.
	 */
	FVector GetBlockOffset(const FBlockDefinition& Def, const FIntVector& Pos) const;

	/**
	 * Celija u koju ide predmet kliknut na stranicu ClickedFace bloka Clicked (BlockPlaceContext): kliknuti
	 * blok koji se moze zamijeniti (trava) zauzme sam, inace susjedna celija.
	 */
	FIntVector GetPlacePosition(const FIntVector& Clicked, const FIntVector& ClickedFace, EItemType Item) const;

	/**
	 * BlockBehaviour.canBeReplaced(context): zamjenjiv blok (trava) osim kad se postavlja predmet tog istog bloka;
	 * latice primaju komad svog predmeta (bez Shifta), lisaj i povijusa stranicu
	 */
	bool IsReplaceableFor(const FIntVector& Pos, EItemType Item, bool bSecondaryUse = false) const;

	/**
	 * Doba dana u tickovima (Minecraftov dayTime, 24000 po danu, 0 = jutro). Citaju ga pravila (oko-cvijet je
	 * otvoren od 12600 do 23401, timeline/day.json, gameplay/eyeblossom_open) i ADayNightCycle (sunce i mjesec).
	 * voxel.time [ticks] ga cita i postavlja.
	 */
	int64 DayTime = 0;

	/** Provjera skele ([SCAFFOLD] u logu, VoxelWorldScaffolding.cpp). */
	float RunScaffoldTest();

	/** Drugi dio voxel.scaffoldtest: igrac na tornju skele i spustanje Shiftom */
	void RunScaffoldMovementTest(TFunction<void(bool, const FString&)> Check, TSharedRef<int32> Failures);

	/** Provjera stojecih, zidnih i visecih znakova ([SIGN] u logu, VoxelWorldSigns.cpp). */
	float RunSignTest();

	/** Pocetak voxel.climbtest kad igrac stoji na tlu */
	void StartClimbTest();
	void StartSlimeTest();

	/** IsClimbableAt za svjetsku poziciju (stopala lika) */
	bool IsClimbableAtWorld(const FVector& WorldPosition, FIntVector* OutFacing = nullptr) const;

	/** WorldToGrid za kod izvan svijeta (testovi) */
	FIntVector WorldToGridPublic(const FVector& WorldPosition) const;

	/**
	 * Stanje ograde, zida ili ploce na Pos po susjedima (Minecraftov updateShape);
	 * za ostale blokove vraca State.
	 */
	uint16 GetConnectedState(const FIntVector& Pos, EBlockType Type, uint16 State) const;

	/** Oblik stepenica na Pos u stanju State: straight, inner_left/right, outer_left/right */
	FString GetStairsShape(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State) const;

	/**
	 * Je li celija penjalica (LivingEntity.onClimbable): blok s oznakom climbable (ljestve) ili
	 * otvoren poklopac iznad ljestava istog smjera (trapdoorUsableAsLadder). OutFacing = smjer
	 * od zida na kojem penjalica stoji (nula kad je nema).
	 */
	bool IsClimbableAt(const FIntVector& Pos, FIntVector* OutFacing = nullptr) const;

	/** Je li model bloka prolazan: blok bez kolizije ili stanje s praznom Minecraftovom kolizijom */
	bool IsModelPassable(const FBlockDefinition& Def, int32 ModelIndex) const;

	/** DoorBlock.getHinge: lijeva ili desna sarka po punim blokovima i vratima uz mjesto, pa po tocki klika */
	bool IsDoorHingeRight(const FIntVector& Pos, const FIntVector& Horizontal, const FVector* HitLocation) const;

	/** Zvuk desnog klika bloka (vrata, poklopac, vrata ograde, gumb, poluga) s Minecraftovom glasnocom i visinom */
	void PlayUseSound(const FIntVector& Pos, EBlockType Type, bool bOn, float Volume, float Pitch);

	/** Isto, na zadanom mjestu u svijetu (dvostruka skrinja svira izmedu polovica, bacva na prednjoj stranici) */
	void PlayUseSoundAt(const FVector& Location, EBlockType Type, bool bOn, float Volume, float Pitch);

	/** Broj zvukova iz PlayUseSoundAt i mjesto zadnjeg (za testove; headless run zvuk ne svira) */
	int32 UseSoundsPlayed = 0;
	FVector LastUseSoundLocation = FVector::ZeroVector;

	/**
	 * Minecraftov zvucni dogadaj (Generated/SoundEvents.json) u sredini bloka, npr. ui.stonecutter.take_result;
	 * Volume i Pitch su iz poziva Level.playSound (zvono 2.0 i 1.0) i mnoze vrijednosti iz sounds.json
	 */
	void PlayEventSoundAt(const FIntVector& Pos, FName Event, float Volume = 1.f, float Pitch = 1.f);

	/** Isto, na tocki u svijetu (strijela; Docs/PLAN_Bow.md) */
	void PlayEventSoundAtLocation(const FVector& Location, FName Event, float Volume = 1.f, float Pitch = 1.f);

	/** Broj zvukova iz PlayEventSoundAt i dogadaj zadnjeg (za testove) */
	int32 EventSoundsPlayed = 0;
	FName LastEventSound;

	/** Broj odradenih tickova blokova od pocetka igre (Minecraftov getGameTime) */
	int64 GetBlockTickCount() const { return BlockTickCount; }

	/** Postavi blok na Pos u stanje po susjedima; promjena se javlja susjedima */
	void UpdateConnections(const FIntVector& Pos);

	/** Pokriva li donja stranica bloka na Pos pravokutnik Rect (x1, z1, x2, z2 u Minecraftovim pikselima) */
	bool IsBottomFaceCovering(const FIntVector& Pos, const float Rect[4]) const;

	/**
	 * Pukotina kopaca na bloku: Stage 0..9, -1 je brise. BreakerId razlikuje
	 * kopace (svaki ima najvise jednu pukotinu). Docs/PLAN_BlockDamage.md.
	 */
	void SetBlockCrack(uint32 BreakerId, FIntVector Pos, int32 Stage);

	/** Tip bloka iz podataka chunka; Air ako chunk nije ucitan ili je celija prazna. */
	UFUNCTION(Category = "World")
	EBlockType GetBlockTypeAt(FIntVector GridPosition) const;

	/**
	 * Stanje bloka na poziciji: indeks stanja unutar njegove vrste (npr. smjer
	 * zidne baklje). 0 ako chunk nije ucitan ili blok nema svojstava.
	 */
	uint16 GetBlockStateAt(FIntVector GridPosition) const;

	/**
	 * Razina svjetla blokova u celiji, 0..15 (Minecraft block light): baklja
	 * daje 14, svaki korak kroz zrak jedan manje, kroz pune blokove ne prolazi.
	 */
	UFUNCTION(BlueprintPure, Category = "World")
	int32 GetBlockLightAt(FIntVector GridPosition) const;

	/**
	 * Svjetlina od svjetla blokova na mjestu u svijetu, po Minecraftovoj krivulji
	 * (0 = mrak, 1.17 = razina 14). Za sve sto nije blok: stvorenja, dropove i
	 * igracevu ruku (UBlockLightReceiverComponent).
	 */
	float GetBlockLightBrightnessAt(const FVector& WorldLocation) const;

	/**
	 * Provjera svjetla na stvorenjima i dropovima ([ENTITYLIGHT] u logu): uz
	 * baklju dobivaju svjetlinu svog mjesta, bez nje nulu. Vraca trajanje testa.
	 */
	float RunEntityLightTest();

	/** Je li stranica Face bloka na poziciji cvrst oslonac (Minecraft isFaceSturdy); zrak i lisce nisu. */
	bool IsFaceSturdy(FIntVector GridPosition, FIntVector Face) const;

	/**
	 * Block.canSupportCenter: drzi li sredina gornje (bTop) ili donje stranice bloka na poziciji baklju, fenjer ili
	 * viseci znak. Po stanju kad ga blok ima (StateCenterSupport), inace puna stranica ili SupportType.CENTER vrste.
	 */
	bool CanSupportCenter(const FIntVector& GridPosition, bool bTop) const;

	/** Block.isFaceFull(getCollisionShape, UP): pokriva li kolizija bloka cijelu gornju stranicu celije */
	bool IsCollisionTopFaceFull(const FIntVector& GridPosition) const;

	/** DirtPathBlock.canSurvive: iznad nije cvrsta tvar (ili su to vrata ograde) */
	bool DirtPathCanSurvive(const FIntVector& GridPosition) const;

	/** Moze li blok te vrste i stanja opstati na poziciji (Minecraft canSurvive): baklja treba oslonac. */
	bool CanBlockSurvive(EBlockType Type, uint16 State, FIntVector GridPosition) const;

	/**
	 * Visina površine na stupcu (X,Y) PRIJE špilja - FChunkGenerator::GetTerrainHeight
	 * nad CachedGenParams. Jeftina; za more i pretrage kopna. Valjana nakon GenerateWorld.
	 */
	UFUNCTION(BlueprintPure, Category = "World")
	int32 GetTerrainHeightAt(int32 X, int32 Y) const;

	/**
	 * Z najvišeg čvrstog generiranog bloka stupca (X,Y) - na mjestu ulaza u
	 * špilju niže od GetTerrainHeightAt. Za postavljanje igrača i mobova na tlo.
	 */
	UFUNCTION(BlueprintPure, Category = "World")
	int32 GetGroundHeightAt(int32 X, int32 Y) const;

	/** Je li generirana ćelija izdubljena špiljom (FChunkGenerator::IsCaveCell). */
	bool IsCaveCellAt(FIntVector GridPosition) const;

	/**
	 * Provjera špilja ([CAVE] u logu, Docs/PLAN_Underground.md): generira 9x9
	 * chunkova oko igrača i mjeri udio šupljina po dubini, otvore na površini,
	 * dodire mora i špilja (mora biti 0), stabla nad rupom (0) te slaganje
	 * upita za točku s generacijom chunka.
	 */
	void RunCaveTest();

	/**
	 * Provjera vizuala podzemlja ([DEEP] u logu): igrač se spusti u najbližu
	 * špilju, pa se provjeri da svaki izloženi blok u krugu 24 bloka ima vizual
	 * i da daleki odsječci nisu izgrađeni; zatim se vrati na površinu i provjeri
	 * da su odsječci oko špilje uklonjeni. Vraća trajanje testa u sekundama.
	 */
	float RunDeepVisualTest();

	/**
	 * Snimi presjek svijeta kroz igrača kao PNG u Saved/VoxelSlices (jedan
	 * piksel = jedan blok). Axis 'x' ili 'y' = okomiti rez duž te osi (512x256),
	 * 'z' = vodoravni rez na visini Level (512x512). Vraća putanju ili prazno.
	 */
	FString SaveSlice(TCHAR Axis, int32 Level);

	/** Indeks bioma stupca (X,Y) u registry listi - iz ucitanog chunka (zapisao ga generator), inace FChunkGenerator::GetBiomeIndex. */
	UFUNCTION(BlueprintPure, Category = "World")
	int32 GetBiomeIndexAt(int32 X, int32 Y) const;

	/** Definicija bioma stupca (X,Y). Jedina tocka kroz koju ostatak koda pita za biom. */
	UFUNCTION(BlueprintPure, Category = "World")
	FBiomeDefinition GetBiomeAt(int32 X, int32 Y) const;

	/**
	 * Poziva DestroyBlockAt nakon što je drop već spawnan.
	 * Uklanja podatke i actor, lazy-spawna izložene susjede i pokreće leaf decay.
	 */
	void NotifyBlockDestroyed(FIntVector GridPosition, EBlockType DestroyedType);

	/** Susjedi koji su upravo postali izlozeni dobivaju instancu (i koliziju) */
	void EnsureNeighborVisuals(const FIntVector& GridPosition);

	UFUNCTION(Category = "World")
	void SetBlockType(int32 X, int32 Y, int32 Z, EBlockType NewType, uint16 NewState = 0);

	UFUNCTION(BlueprintCallable, Category = "World")
	FVector GridToWorld(int32 X, int32 Y, int32 Z);

	/**
	 * Postavi novi blok na zadanu grid poziciju (kao instancu). Vraca false ako
	 * je pozicija zauzeta, chunk nije ucitan ili blok tu ne moze opstati.
	 */
	UFUNCTION(Category = "World")
	bool PlaceBlockAt(FIntVector GridPosition, EBlockType Type, uint16 State = 0);

	/**
	 * Postavi blok iz predmeta u celiju GridPosition, kao Minecraftov BlockItem.
	 * Predmet sa zidnom inacicom (baklja) bira izmedu stojeceg i zidnog bloka
	 * redom smjerova najblizih pogledu, s tim da je smjer suprotan kliknutoj
	 * stranici prvi (StandingAndWallBlockItem). Vraca false ako nista nije postavljeno.
	 * bSecondaryUse: igrac drzi Shift (isSecondaryUseActive; stropni viseci znak tada visi na V-lancima).
	 */
	bool PlaceItemAt(FIntVector GridPosition, EItemType Item, FIntVector ClickedFace, FVector LookDirection,
		const FVector* HitLocation = nullptr, bool bSecondaryUse = false);

	/** PlaceItemAt u zadanoj celiji; bReplacingClicked: celija je kliknuti blok koji predmet zamjenjuje */
	bool PlaceItemInCell(FIntVector GridPosition, EItemType Item, FIntVector ClickedFace, FVector LookDirection,
		const FVector* HitLocation, bool bSecondaryUse, bool bReplacingClicked);

	/** RotationSegment.convertToSegment: kut u stupnjevima -> jedan od 16 smjerova znaka */
	static int32 SignRotationSegment(float Degrees);

	/** WallHangingSignBlock.canPlace: ima li greda zidnog viseceg znaka oslonac lijevo ili desno */
	bool CanWallHangingSignAttach(EBlockType Type, uint16 State, const FIntVector& GridPosition) const;

	/** CeilingHangingSignBlock.getStateForPlacement: attached i rotation za pogled YRot (Minecraftov yRot) */
	uint16 GetCeilingHangingSignState(const FBlockDefinition& Def, const FIntVector& GridPosition, float YRot, bool bSecondaryUse) const;

	/**
	 * Desni klik na blok bez postavljanja (Minecraftov useWithoutItem): poluga
	 * se prebaci, gumb pritisne. Vraca true ako je blok klik potrosio; tada se
	 * predmet iz ruke ne postavlja.
	 */
	bool UseBlockAt(FIntVector Pos, FVector LookDirection = FVector::ZeroVector);

	/**
	 * Desni klik predmetom na blok (Minecraftov Item.useOn): sjekira oguli deblo i
	 * drvo u "strippedBlock" istog stanja (AxeItem), skare izrezbare bundevu ("shearsCarve",
	 * PumpkinBlock.useItemOn). Vraca true ako je klik potrosen.
	 */
	bool UseItemOnBlock(FIntVector Pos, EItemType Item, FIntVector ClickedFace = FIntVector::ZeroValue, FVector LookDirection = FVector::ZeroVector);

	/** HoneycombItem.useOn: bakar dobije vosak; true = sace se potrosi (VoxelWorldCopper.cpp) */
	bool ApplyHoneycomb(FIntVector Pos);

	/**
	 * Provjera desnog klika ([USE] u logu, Docs/PLAN_AllBlocks.md): poluga, gumb
	 * koji se sam vraca i slaganje ploca prema mjestu klika. Vraca trajanje testa.
	 */
	float RunUseTest();

	/**
	 * Promijeni stanje bloka na Pos (vrsta ostaje ista): podaci, svjetlo koje
	 * blok daje i izgled. Pec time pali i gasi vatru. Vraca false ako se nista nije promijenilo.
	 */
	bool SetBlockStateAt(FIntVector GridPosition, uint16 NewState);

	// === SADRZAJ BLOKA (VoxelWorldFurnace.cpp) ===

	/**
	 * Sadrzaj bloka na Pos (Minecraft BlockEntity). Nastaje pri prvom pristupu
	 * (bCreate) s brojem polja iz "containerSize"; nullptr ako vrsta bloka na Pos
	 * nema sadrzaj ili chunk nije ucitan. Pokazivac vrijedi dok se ne doda ili ne
	 * ukloni neki drugi sadrzaj.
	 */
	FBlockEntity* GetBlockEntity(FIntVector GridPosition, bool bCreate = true);

	// === TEKST NA ZNAKU (VoxelWorldSignText.cpp, Docs/PLAN_AllBlocks.md, dio 4f2) ===

	/** Tekst znaka na Pos; nullptr ako tamo nije znak ili chunk nije ucitan */
	FSignData* GetSignData(const FIntVector& Pos, bool bCreate = true);

	/**
	 * Desni klik na znak predmetom Item, s igracem na PlayerLocation (SignBlock.useItemOn, pa
	 * useWithoutItem). bOutFront: strana okrenuta igracu (SignBlockEntity.isFacingFrontText).
	 */
	ESignUse UseSignAt(const FIntVector& Pos, EItemType Item, const FVector& PlayerLocation, bool& bOutFront);

	/** SignBlockEntity.isFacingFrontText: je li igrac s prednje strane znaka */
	bool IsFacingFrontText(const FIntVector& Pos, const FVector& PlayerLocation);

	/** Upisi retke na stranu znaka (iz prozora za upis; SignBlockEntity.updateSignText) */
	bool SetSignText(const FIntVector& Pos, bool bFront, const TArray<FString>& Lines);

	/** Actor koji crta tekst znaka na Pos (nullptr ako ga nema); za testove */
	ASignTextActor* GetSignTextActor(const FIntVector& Pos) const;

	/**
	 * Cetverokuti teksta strane znaka u celiji (Minecraftovi pikseli, kao FBlockModelQuad),
	 * po AbstractSignRenderer.renderSignText. Retci su centrirani, boja je getDarkColor.
	 */
	void BuildSignTextQuads(const FBlockDefinition& Def, uint16 State, const FSignText& Text, bool bFront, TArray<FBlockModelQuad>& Out) const;

	/** Provjera teksta na znaku ([SIGNTEXT] u logu, VoxelWorldSignText.cpp). */
	float RunSignTextTest();

	// === SPREMNICI (VoxelWorldContainers.cpp, Docs/PLAN_AllBlocks.md, dio 7a) ===

	/**
	 * Blokovi spremnika koji se otvara desnim klikom na Pos, redom kojim slijede njihova polja: skrinja
	 * jedan blok, dvostruka desna pa lijeva polovica (ChestBlock.combine), bacva jedan blok. False ako na
	 * Pos nije spremnik ili je skrinja blokirana: iznad neke polovice je vodic redstonea (isChestBlockedAt).
	 */
	bool GetContainerPositions(const FIntVector& Pos, TArray<FIntVector>& OutPositions) const;

	/**
	 * Igrac otvara ili zatvara prozor spremnika (BaseContainerBlockEntity.startOpen, stopOpen preko
	 * ContainerOpenersCounter): prvo otvaranje svira zvuk i dize poklopac skrinje ili otvara bacvu,
	 * zadnje zatvaranje obrnuto.
	 */
	void StartOpenContainer(const TArray<FIntVector>& Positions);
	void StopOpenContainer(const TArray<FIntVector>& Positions);

	/** Otvorenost poklopca skrinje na Pos u zadnjem ticku, 0..1 (ChestLidController); za testove */
	float GetChestLidOpenness(const FIntVector& Pos) const;

	/** Actor podignutog poklopca skrinje na Pos (nullptr dok je zatvoren); za testove */
	ABlockPartActor* GetChestLidActor(const FIntVector& Pos) const;

	/** ChestBlock.getStateForPlacement: smjer prema igracu, spoj sa susjednom skrinjom (Shift: s kliknutom) */
	uint16 GetChestPlacementState(const FBlockDefinition& Def, EBlockType Type, const FIntVector& Pos,
		const FIntVector& Horizontal, const FIntVector& ClickedFace, bool bSecondaryUse) const;

	/** ChestBlock.updateShape: polovica bez para postaje jednostruka, jednostruka se spoji sa skrinjom koja je trazi */
	uint16 GetChestConnectedState(const FBlockDefinition& Def, EBlockType Type, const FIntVector& Pos, uint16 State) const;

	/** Provjera skrinje i bacve ([CHEST] u logu). Vraca trajanje testa. */
	float RunChestTest();

	/** Provjera rezaca kamena ([STONECUTTER] u logu). Vraca trajanje testa. */
	float RunStonecutterTest();

	// === KOMPOSTISTE I TEGLE (VoxelWorldComposter.cpp, Docs/PLAN_AllBlocks.md, dio 7d) ===

	/**
	 * Desni klik predmetom iz ruke na kompostiste ili teglu (ComposterBlock i FlowerPotBlock.useItemOn, pa
	 * useWithoutItem). OutConsumed = koliko predmeta ode iz ruke, OutReturned = predmet koji igrac dobije
	 * (biljka iz tegle). true = klik je potrosen i nista se dalje ne postavlja.
	 */
	bool UseBlockWithItem(FIntVector Pos, EItemType Held, int32& OutConsumed, EItemType& OutReturned);

	/** Provjera kompostista i tegli ([COMPOST] u logu). Vraca trajanje testa. */
	float RunCompostTest();

	// === POLICA, GRAMOFON I UKRASNA POSUDA (VoxelWorldShelves.cpp, Docs/PLAN_AllBlocks.md, dio 7e) ===

	/**
	 * Desni klik hrpom iz ruke na policu, gramofon ili ukrasnu posudu (useItemOn, pa useWithoutItem).
	 * HitLocation i HitNormal su tocka i stranica pogotka (polje police). InOutHeld je hrpa u ruci prije
	 * i poslije klika. true = klik je potrosen i nista se dalje ne postavlja.
	 */
	bool UseBlockWithStack(FIntVector Pos, const FVector& HitLocation, const FVector& HitNormal, FInventorySlot& InOutHeld);

	/** SelectableSlotContainer.getHitSlot police: polje 0-2 pod tockom pogotka na prednjoj stranici; -1 = nije prednja */
	int32 GetShelfHitSlot(const FIntVector& Pos, const FVector& HitLocation, const FVector& HitNormal);

	/** Zvucna grupa stanja bloka (DecoratedPotBlock.getSoundType: razbijena posuda); None = grupa bloka */
	EBlockSoundGroup GetStateSoundGroup(const FIntVector& Pos, EBlockType Type) const;

	/** Natpis "Now Playing" iznad hotbara (Gui.setNowPlaying): tekst i preostali tickovi (60 na pocetku); false = nema ga */
	bool GetNowPlayingOverlay(FString& OutText, float& OutTicksLeft) const;

	/** Provjera police, gramofona i ukrasne posude ([SHELF] u logu). Vraca trajanje testa. */
	float RunShelfTest();

	// === STVARATELJ (VoxelWorldSpawner.cpp, Docs/PLAN_AllBlocks.md, dio 7f) ===

	/**
	 * SpawnEggItem.useOn: jaje na stvaratelju mu zadaje vrstu (setEntityId), drugdje stvori stvorenje na kliknutom
	 * bloku ili do njega (EntityType.spawn s pomakom po koliziji). false = predmet nije jaje; bOutConsume = jaje
	 * se trosi (uspjeh), inace je klik potrosen bez ucinka (FAIL).
	 */
	bool UseSpawnEgg(const FIntVector& Clicked, EItemType Item, const FIntVector& ClickedFace, bool& bOutConsume);

	/** Klasa stvorenja za vrstu iz jaja (sheep -> BP_Sheep iz MobSpawns, zombie -> ZombieClass); nullptr = igra je nema */
	TSubclassOf<ACreatureBase> GetCreatureClass(FName Entity) const;

	/** Podaci jaja za vrstu stvorenja (dimenzije, kategorija); nullptr = igra nema jaje te vrste */
	const FSpawnEggDefinition* FindSpawnEgg(FName Entity) const;

	/** Provjera stvaratelja i jaja ([SPAWNER] u logu). Vraca trajanje testa. */
	float RunSpawnerTest();

	// === PEC (VoxelWorldFurnace.cpp, Docs/PLAN_Furnace.md) ===

	/**
	 * Sadrzaj peci na Pos. Nastaje pri prvom pristupu (bCreate); nullptr ako na
	 * Pos nije pec ili chunk nije ucitan. Pokazivac vrijedi dok se ne doda ili
	 * ne ukloni neka druga pec.
	 */
	FBlockEntity* GetFurnaceData(FIntVector GridPosition, bool bCreate = true);

	/**
	 * Predmet na ulazu peci je zamijenjen drugim ili uzet (Minecraft
	 * AbstractFurnaceBlockEntity.setItem): taljenje krece ispocetka.
	 */
	void ResetFurnaceCooking(FIntVector GridPosition);

	/** Koliko tickova predmet gori u peci (0 = nije gorivo); visoka pec i dimilica ga trose upola brze */
	int32 GetFuelBurnTime(EItemType Item) const;

	/** Postoji li recept taljenja zadane vrste za predmet (pec smelting, visoka pec blasting, dimilica smoking) */
	bool CanSmeltItem(EItemType Item, ECookingRecipeType Type = ECookingRecipeType::Smelting) const;

	/** Vrsta recepata koje prima pec na Pos (Smelting i kad na Pos nije pec) */
	ECookingRecipeType GetFurnaceRecipeType(const FIntVector& Pos) const;

	/** Jedan tick (1/20 s) jedne peci, po AbstractFurnaceBlockEntity.serverTick */
	void StepFurnace(const FIntVector& Pos, FBlockEntity& Data);

	/** Jedan tick sadrzaja blokova ciji je chunk ucitan; vraca koliko je peci izracunato */
	int32 StepLoadedFurnaces();

	/**
	 * Provjera peci ([FURNACE] u logu): recepti, postavljanje, taljenje, gorivo,
	 * pravila polja, ispadanje sadrzaja i ponovno ucitavanje chunka. Vraca trajanje testa.
	 */
	float RunFurnaceTest();

	/**
	 * Provjera visoke peci i dimilice te plijena svinje i ovce ([BLAST] u logu, dio 7b):
	 * podaci i recepti, taljenje po vrsti recepta, gorivo upola krace, cestice i tablice plijena.
	 * Vraca trajanje testa.
	 */
	float RunBlastFurnaceTest();

	/**
	 * Slozi gradevinu iz Content/Data/Structures/<Name>.json ispred igraca
	 * (Docs/PLAN_Structures.md; [BUILD] u logu). Slojevi se postavljaju odozdo
	 * prema gore, jedan svakih pola sekunde, ili svi odjednom uz bInstant.
	 * Vraca false ako nacrt nije ucitan ili nema mjesta.
	 */
	bool BuildStructure(const FString& Name, bool bInstant = false);

	/**
	 * Provjera gradnje po nacrtu ([BUILD] u logu): asseti blokova, obrisi blokova
	 * koji vise na susjedu i svaki blok na svom mjestu u svom stanju, odmah i
	 * nakon 2 s. Vraca trajanje testa u sekundama.
	 */
	float RunBuildTest(const FString& Name);

	/**
	 * Provjera baklji ([TORCH] u logu, Docs/PLAN_Torches.md): postavljanje na pod
	 * i zid, odbijanje bez oslonca i na liscu, prolaznost, razine svjetla i
	 * otpadanje kad nestane oslonac. Vraca trajanje testa u sekundama.
	 */
	float RunTorchTest();

	/**
	 * Provjera modela po stanju ([MODEL] u logu, Docs/PLAN_AllBlocks.md): ploca s tri
	 * modela, ograda slozena iz dijelova, selidba instance izmedu setova pri promjeni
	 * stanja i ponovno ucitavanje chunka. Vraca trajanje testa u sekundama.
	 */
	float RunModelTest();

	/**
	 * Provjera tickova blokova ([TICK] u logu, Docs/PLAN_AllBlocks.md): odgodeni
	 * tick, pad sljunka po Minecraftovoj formuli, stupac bez oslonca, pad na
	 * baklju, chunk izvan memorije i nasumicni tick. Vraca trajanje testa.
	 */
	float RunTickTest();

	// === TICKOVI BLOKOVA (Docs/PLAN_AllBlocks.md) ===

	/**
	 * Odgodeni tick (Minecraftov LevelTicks): blok na Pos bit ce pozvan za
	 * DelayTicks tickova (20 u sekundi), ako tada na tom mjestu jos bude ista
	 * vrsta bloka. Isti blok ceka najvise jedan tick.
	 */
	void ScheduleBlockTick(const FIntVector& Pos, int32 DelayTicks);

	/** Koliko nasumicnih celija po odsjecku chunka dobije priliku u svakom ticku (Minecraftov randomTickSpeed) */
	UPROPERTY(EditAnywhere, Category = "World|Ticks")
	int32 RandomTickSpeed = 3;

	/**
	 * Provjera cestica baklje ([PARTICLE] u logu): mjesto nastanka plamena i
	 * dima, trajanje, gibanje i ucestalost. Vraca trajanje testa u sekundama.
	 */
	float RunParticleTest();

	/** Vraća listu svih tipova blokova koji se mogu postaviti (bez Air) */
	UFUNCTION(Category = "World")
	TArray<EBlockType> GetPlaceableBlockTypes() const;

	/**
	 * Mjerenje plivanja ([WATER] swim u logu): igrac lebdi nad najblizim
	 * dubokim morem dok se chunkovi ne ucitaju, padne u vodu, tone, pa drzi
	 * skok (plivanje gore) i pusti ga. Vraca trajanje testa u sekundama.
	 */
	float RunSwimTest();

	/**
	 * Provjera da mobovi ne ulaze u more ([WATER] mob u logu): igrac stane na
	 * najblizu obalu s plitkim morem, kraj njega se stvori 6 ovaca na kopnu
	 * (bjeze od igraca prema moru) i jedna u moru (mora izaci). Vraca trajanje.
	 */
	float RunMobWaterTest();

	/**
	 * Mjerenje leta ([FLY] u logu, Docs/PLAN_Flying.md): dvostruki skok,
	 * dizanje, lebdenje, let i sprint-let, klizanje nakon pustanja, 20 s
	 * sprint-leta uz provjeru streaminga, slijetanje Shiftom i prekid leta u
	 * moru. Vraca trajanje testa u sekundama.
	 */
	float RunFlyTest();

	/**
	 * Je li stupac ispod WorldLocation more (FChunkGenerator::IsSeaWater, isto
	 * pravilo kao ploha). OutSurfaceZ = Z plohe mora prije valova.
	 */
	bool GetSeaSurfaceAt(const FVector& WorldLocation, float& OutSurfaceZ) const;

protected:
	virtual void BeginPlay() override;

private:
	// Strijela (Docs/PLAN_Bow.md) pogada kutije kolizije blokova i stvorenja kao padajuci blok i stvaratelj
	friend class AArrowProjectile;

	// === CHUNKS (izvor istine) ===

	/**
	 * Svi ucitani chunkovi. TUniquePtr da FVoxelChunk* ostane stabilan kroz
	 * rehash mape (bookkeeping i petlje smiju drzati pointer unutar framea).
	 * ISM komponente unutar chunka od GC-a cuva OwnedComponents actora.
	 */
	TMap<FIntPoint, TUniquePtr<FVoxelChunk>> Chunks;

	/**
	 * "Samo memorija" perzistencija (plan 3.1): unload IZMIJENJENOG chunka
	 * spremi njegov Blocks array ovdje; reload ga vraca umjesto regeneracije.
	 * Neizmijenjeni chunkovi se bacaju u cijelosti (formula ih vraca identicne).
	 */
	TMap<FIntPoint, FRetainedChunkData> RetainedModifiedChunks;

	/** Hit komponenta -> (chunk, tip) za ResolveHitToGrid. Unosi zive tocno koliko i komponente. */
	TMap<const UPrimitiveComponent*, TPair<FIntPoint, FBlockVisualKey>> ComponentToChunk;

	/** Promovirani actori - u praksi najvise 1 (blok koji igrac gleda). */
	UPROPERTY()
	TMap<FIntVector, ABlock*> Blocks;

	/** Crta pukotine blokova koji se kopaju */
	UPROPERTY()
	TObjectPtr<UBlockCrackComponent> CrackComponent;

	FVoxelChunk* FindChunk(const FIntPoint& Coord);
	const FVoxelChunk* FindChunk(const FIntPoint& Coord) const;

	/** Upisi tip u podatke chunka (bez vizuala). Vraca false ako chunk nije ucitan ili je Z izvan svijeta. */
	bool SetBlockData(const FIntVector& GridPos, EBlockType Type, bool bMarkModified, uint16 State = 0);

	// === GENERACIJA ===

	/** Bootstrap: sinkrono generira spawn podrucje, spawna mobove i pokrece streaming timer. */
	void GenerateWorld();

	/** Snapshot parametara generacije - kopira se po vrijednosti u (buduci) worker task. */
	FChunkGenParams MakeChunkGenParams() const;

	/**
	 * Izgradi ISM instance izlozenih blokova POVRSINE chunka (podaci moraju
	 * postojati, i susjedni) i izracuna DeepThreshold. Podzemlje grade
	 * BuildDeepSection pozivi iz UpdateDeepVisuals.
	 */
	void ApplyChunkVisuals(FVoxelChunk& Chunk);

	/** Izgradi vizuale podzemlja jednog odsjecka chunka (chunk mora imati vizuale povrsine). */
	void BuildDeepSection(FVoxelChunk& Chunk, int32 Section);

	/** Ukloni vizuale podzemlja jednog odsjecka (unisti njegove ISM komponente). */
	void RemoveDeepSection(FVoxelChunk& Chunk, int32 Section);

	/**
	 * Odrzava vizuale podzemlja oko igraca: uklanja odsjecke izvan
	 * UndergroundVisualRadius + 1 i gradi one unutar radijusa, najblize prve,
	 * dok ne istekne BudgetEnd. MaxDistance ogranicava prolaz na najblize
	 * odsjecke (prioritet ispred vizuala povrsine).
	 */
	void UpdateDeepVisuals(const FIntVector& PlayerGrid, double BudgetEnd, int32 MaxDistance);

	/** Pripada li blok vizualima podzemlja (ispod DeepThreshold svog stupca). */
	bool IsDeepVisualCell(const FVoxelChunk& Chunk, const FIntVector& Pos) const;

	/** Ima li blok na poziciji ISM instancu (povrsinsku ili podzemnu). */
	bool HasBlockInstance(FIntVector Pos) const;

	/** Broj ISM instanci chunka: povrsina + podzemlje. */
	static int32 CountChunkInstances(const FVoxelChunk& Chunk, bool bSurface, bool bDeep);

	/** Statistika vizuala podzemlja od starta ([PERF] u soak sazetku). */
	int32 DeepSectionBuildCount = 0;
	double DeepSectionBuildMsTotal = 0.0;
	double DeepSectionBuildMsMax = 0.0;
	int32 DeepSectionRemoveCount = 0;

	/**
	 * Izgradi plohu mora chunka: mreza na razini mora samo nad stupcima koje
	 * FChunkGenerator::IsSeaWater proglasi morem. Vertex color R = 1 na tockama
	 * uz kopno (materijal tamo stisava valove, faza 2).
	 */
	void BuildChunkWater(FVoxelChunk& Chunk);

	/**
	 * Stupce mora chunka (IsSea(CX, CY), lokalno 0..ChunkSize-1) pokrij sto manje
	 * pravokutnika i za svaki postavi kutiju - dinamicku prepreku s
	 * UNavArea_Water od dna mora do plohe. Mobovi s UNavFilter_NoWater tamo ne idu.
	 */
	void BuildChunkWaterNav(FVoxelChunk& Chunk, TFunctionRef<bool(int32, int32)> IsSea);

	/** [WATER] dijagnostika bootstrap podrucja: stupci s vodom iz mesha vs. iz podataka chunka. */
	void LogWaterDiagnostics() const;

	/** Ucitani WaterMaterial (jednom, u BuildBlockAssetCache) - nullptr = default materijal + Error u logu. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> WaterMaterialLoaded = nullptr;

	/** Z plohe mora u svijetu (prije valova) - isto kao u BuildChunkWater. */
	float GetWaterSurfaceZ() const;

	/** Stvori unbound post-process s MI_Underwater (iskljucen dok kamera nije blizu vode). */
	void SetupUnderwater();

	/**
	 * Svaki frame: ukljuci post-process kad je kamera nad stupcem mora i ispod
	 * najviseg vrha vala, i prepisi valove iz MI_Water u njega (stimanje MI_Water
	 * se tako vidi i ispod vode). Crtu vode piksel po piksel radi materijal.
	 */
	void UpdateUnderwater();

	UPROPERTY(Transient)
	TObjectPtr<UPostProcessComponent> UnderwaterPostProcess = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> UnderwaterMID = nullptr;

	bool bUnderwaterActive = false;

	/** Kutija vode oko igraca (faza 4) - ukljucena samo kad je ispod igraca more. */
	void UpdateWaterVolume();

	UPROPERTY(Transient)
	TObjectPtr<AVoxelWaterVolume> WaterVolume = nullptr;

	/** Zadnje logirano stanje plivanja igraca ([WATER] igrac PLIVA). */
	bool bPlayerSwimming = false;

	/** [WATER] svakih 10 s: koliko stvorenja je u moru (faza 5, mobovi izbjegavaju vodu) */
	void LogCreaturesInSea(float DeltaSeconds);
	float CreatureSeaLogTimer = 0.f;

	/** Ukupno vrijeme i broj izgradnji plohe mora od starta ([WATER] u logu). */
	double WaterBuildMsTotal = 0.0;
	int32 WaterBuildCount = 0;

	// === STREAMING ===

	/** Periodicka petlja (plan 3.3): unload dalekih, despawn mobova, load podataka, apply vizuala s budzetom. */
	void UpdateStreaming();

	/** Izgradi vizuale chunkova u VisualRadius kojima su podaci gotovi, unutar ChunkApplyBudgetMs (svaki frame). */
	void ApplyPendingChunkVisuals();

	/** Broj izgradenih vizuala od zadnjeg streaming loga ("+N vizuala") */
	int32 AppliedVisualsSinceLog = 0;

	/** SINKRONO ucitaj podatke chunka: vrati sacuvane izmijenjene (pobjeduju!) ili generiraj iz seeda. Za bootstrap i retained. */
	FVoxelChunk& LoadChunkData(const FIntPoint& Coord);

	/** ASYNC: kreiraj chunk u stanju Generating i posalji generaciju na worker thread (plan 3.4). */
	void RequestChunkDataAsync(const FIntPoint& Coord);

	/** Preuzmi gotove worker rezultate (pocetak streaming ticka). Zastarjeli (unload pa novi zahtjev) se bacaju. */
	void DrainCompletedChunkData();

	/** Imaju li sva 4 bocna susjeda podatke - uvjet za vizuale (exposure na rubu treba prave podatke, ne Air). */
	bool AreNeighborsDataReady(const FIntPoint& Coord) const;

	/** Unisti vizuale i promovirane actore chunka; izmijenjene podatke spremi u RetainedModifiedChunks. */
	void UnloadChunk(const FIntPoint& Coord);

	/** Despawnaj mobove ciji je chunk izvan unload radijusa (MC-ov 128-blok princip preko chunkova). */
	void DespawnFarCreatures(const FIntPoint& PlayerChunk);

	/** Pomakni NavMeshBoundsVolume na igracev chunk - navmesh prostor putuje s igracem (plan 3.7). */
	void UpdateNavBoundsVolume(const FIntPoint& PlayerChunk);

	/** World pozicija -> grid koordinata bloka (floor). */
	FIntVector WorldToGrid(const FVector& WorldPos) const;

	/**
	 * Ugao gradevine velicine Size: tri bloka ispred igraca u vodoravnom smjeru
	 * pogleda, na najvisem bloku pod tlocrtom. False ako nema igraca ili mjesta.
	 */
	bool FindStructureOrigin(const FIntVector& Size, FIntVector& OutOrigin) const;

	/** Snapshot parametara generacije - gradi se JEDNOM nakon seed offseta (GenerateWorld). */
	FChunkGenParams CachedGenParams;

	FTimerHandle StreamingTimerHandle;

	/** Centar spawn podrucja (chunk igracevog starta) - oko njega se spawnaju mobovi. */
	FIntPoint SpawnCenterChunk = FIntPoint::ZeroValue;

	/** Zadnji igracev chunk - nav volumen i dio posla rade samo na promjeni. */
	FIntPoint LastPlayerChunk = FIntPoint::ZeroValue;
	bool bHasLastPlayerChunk = false;

	/** Nav volumen iz levele (nadje se jednom, mobility se digne na Movable da ga streaming smije micati). */
	TWeakObjectPtr<ANavMeshBoundsVolume> NavBoundsVolume;
	bool bNavBoundsVolumeSearched = false;

	// === SOAK VALIDACIJA (aktivna samo uz -VoxelSoakTest na command lineu) ===

	/** Automatski test: teleportira igraca u hopovima pa natrag i provjerava determinizam regeneracije. */
	bool bSoakTest = false;
	FTimerHandle SoakTimerHandle;
	FTimerHandle SoakSnapTimerHandle;
	int32 SoakHop = 0;

	/** Pozicija bloka iskopanog na pocetku soak testa - na kraju mora ostati Air (retained put). */
	FIntVector SoakDigPos = FIntVector::ZeroValue;

	/** CRC podataka svakog generiranog nemodificiranog chunka - reload MORA dati isti (determinizam). */
	TMap<FIntPoint, uint32> SoakChunkHashes;
	int32 SoakRehashOk = 0;
	int32 SoakRehashFail = 0;

	/** Usporedi/zapamti CRC podataka chunka (no-op bez soak moda ili za izmijenjene chunkove). */
	void SoakVerifyChunkData(const FVoxelChunk& Chunk);

	/** [BIOME] dijagnostika: stupci po biomu + CRC visina/bioma/terena oko ishodista (Docs/PLAN_StonyPeaks.md). */
	void LogBiomeDiagnostics() const;

	/** Jedan hop: teleport igraca (3 istocno pa povratak), na kraju [SOAK] sazetak. */
	void SoakTestHop();

	/** 1 s nakon hopa: vrati igraca na povrsinu (teren se async generirao ispod njega dok je padao). */
	void SoakSnapPlayerToGround();

	/**
	 * Red gotovih worker rezultata (MPSC: workeri pisu, game thread cita).
	 * TSharedPtr da task u letu ostane valjan i ako actor umre prije njega.
	 */
	TSharedPtr<TQueue<FCompletedChunkData, EQueueMode::Mpsc>, ESPMode::ThreadSafe> CompletedChunkQueue;

	/** Brojac async zahtjeva - za odbacivanje zastarjelih rezultata. */
	uint64 NextGenRequestId = 1;

	/**
	 * Recastov default AgentMaxStepHeight (35uu) je manji od BlockSize (100uu),
	 * pa svaki rub bloka NavMesh vidi kao litice - mobovi ostanu zarobljeni na
	 * jednoj "polici" terena. Podigni step height na BlockSize prije nego se
	 * doda ijedna instanca (Dynamic generation voxelizira tile-ove kako geometrija
	 * dolazi, pa postavka mora biti gotova prije prve AddInstance).
	 */
	void EnsureNavMeshStepHeight() const;

	/** Pomak uzorkovanja terenskog noisea izveden iz WorldSeed - postavlja ga GenerateWorld() prije generacije terena. */
	float NoiseOffsetX = 0.f;
	float NoiseOffsetY = 0.f;

	/** Pomak uzorkovanja biome noisea - takodjer iz WorldSeed (GenerateWorld). */
	float BiomeOffsetX = 0.f;
	float BiomeOffsetY = 0.f;

	/** Pomak uzorkovanja noisea planina - iz WorldSeed, izvlaci se NAKON ostalih da ih ne pomakne. */
	float MountainOffsetX = 0.f;
	float MountainOffsetY = 0.f;

	/** Pomak uzorkovanja noisea pruga - iz WorldSeed, nakon planina. */
	float StripeOffsetX = 0.f;
	float StripeOffsetY = 0.f;

	/** Pomak uzorkovanja noisea granice vrhova - iz WorldSeed, nakon pruga. */
	float PeakBorderOffsetX = 0.f;
	float PeakBorderOffsetY = 0.f;

	/** Pomak uzorkovanja noisea kontinentalnosti - iz WorldSeed, nakon granice vrhova. */
	float ContinentOffsetX = 0.f;
	float ContinentOffsetY = 0.f;

	/** Pomak uzorkovanja noisea surface_secondary - iz WorldSeed, nakon kontinentalnosti. */
	float SurfaceSecondaryOffsetX = 0.f;
	float SurfaceSecondaryOffsetY = 0.f;

	/** Stupac kopna na koji se stavlja igrac kad PlayerStart padne u ocean; vrijedi uz bSpawnMovedToLand. */
	FIntPoint SpawnLandColumn = FIntPoint::ZeroValue;
	bool bSpawnMovedToLand = false;

	/** Je li igrac nakon starta postavljen na povrsinu (planina moze prekriti PlayerStart). */
	bool bPlayerPlacedOnSurface = false;

	/** Najsporija izgradnja vizuala jednog chunka od starta ([PERF] u soak sazetku). */
	double MaxChunkApplyMs = 0.0;
	FIntPoint MaxChunkApplyCoord = FIntPoint::ZeroValue;
	int32 MaxChunkApplyInstances = 0;

	/** Statistika izgradnje vizuala u streamingu: broj, zbroj ms i instanci, broj sporijih od SlowChunkApplyMs. */
	static constexpr double SlowChunkApplyMs = 8.0;
	int32 ChunkApplyCount = 0;
	double ChunkApplyMsTotal = 0.0;
	int64 ChunkApplyInstancesTotal = 0;
	int32 ChunkApplySlowCount = 0;

	/** Najblizi stupac bioma Biome oko ishodista (pretraga ±1024, korak 8); false = nema ga ili Biome < 0. */
	bool FindNearestBiomeColumn(int32 Biome, FIntPoint& OutColumn) const;

	/** Najblizi stupac kopna (povrsina na ili iznad SeaLevel) oko Center (pretraga ±1024, korak 4). */
	bool FindNearestLandColumn(const FIntPoint& Center, FIntPoint& OutColumn) const;

	/** Najblizi stupac mora s dnom barem MinDepth ispod SeaLevel oko Center (pretraga ±512, korak 4). */
	bool FindNearestSeaColumn(const FIntPoint& Center, int32 MinDepth, FIntPoint& OutColumn) const;

	/** Je li stupac kopno - povrsina na ili iznad razine mora (spawn igraca i mobova). */
	bool IsLandColumn(int32 X, int32 Y) const;

	/** Kopno cija povrsina nije izdubljena ulazom u spilju - na takav stupac se smije postaviti igrac ili mob. */
	bool IsOpenGroundColumn(int32 X, int32 Y) const;

	/**
	 * Tint bioma na poziciji za zadani tip tinta (Grass/Foliage); bijelo za
	 * None. Racuna se iz (X,Y) na zahtjev - nula stanja po bloku.
	 */
	FLinearColor GetBiomeTintAt(FIntVector Pos, EBiomeTintType TintType) const;

	// === SVOJSTVA VRSTA BLOKOVA (Docs/PLAN_Torches.md) ===

	/**
	 * Tablice po vrsti bloka, popunjene iz registryja u BuildBlockAssetCache.
	 * Citaju ih vruce petlje (izlozenost, svjetlo) pa ne idu kroz mapu definicija.
	 * Zive na heapu: unutar actora bi polja iza njih dobila pomak veci od 64 KB,
	 * a Unreal pomak UPROPERTY-ja sprema u dva bajta.
	 */
	struct FBlockTypeTables
	{
		bool bFullCube[VoxelGrid::MaxBlockTypes];
		bool bBlocksLight[VoxelGrid::MaxBlockTypes];
		uint8 Emission[VoxelGrid::MaxBlockTypes];
		bool bStateTransform[VoxelGrid::MaxBlockTypes];
		EBlockBehavior Behavior[VoxelGrid::MaxBlockTypes];
		TArray<uint8> StateEmission[VoxelGrid::MaxBlockTypes];
		TArray<float> StateVariant[VoxelGrid::MaxBlockTypes];
		TArray<FQuat> StateRotation[VoxelGrid::MaxBlockTypes];
		TArray<uint16> StateModel[VoxelGrid::MaxBlockTypes];
		bool bRandomTicks[VoxelGrid::MaxBlockTypes];
	};
	TUniquePtr<FBlockTypeTables> BlockTypeTables = MakeUnique<FBlockTypeTables>();

	bool* bFullCubeByType = BlockTypeTables->bFullCube;                // puna kocka: sakriva stranice susjeda (JSON "fullCube")
	bool* bBlocksLightByType = BlockTypeTables->bBlocksLight;          // ne propusta svjetlo blokova
	uint8* EmissionByType = BlockTypeTables->Emission;                 // razina svjetla koju blok daje
	bool* bStateTransformByType = BlockTypeTables->bStateTransform;    // stanje bloka zakrece model
	EBlockBehavior* BehaviorByType = BlockTypeTables->Behavior;

	/** Po stanju, samo za vrste kojima se to mijenja sa stanjem (pec); prazno = vrijedi tablica po vrsti */
	TArray<uint8>* StateEmissionByType = BlockTypeTables->StateEmission;
	TArray<float>* StateVariantByType = BlockTypeTables->StateVariant;
	TArray<FQuat>* StateRotationByType = BlockTypeTables->StateRotation;   // zakret modela po stanju (yaw i x iz "variants")

	/** Indeks modela po stanju, samo za vrste s vise modela (ploca, ograda); prazno = model 0 */
	TArray<uint16>* StateModelByType = BlockTypeTables->StateModel;

	/** Reagira li vrsta na nasumicni tick (JSON "randomTicks") */
	bool* bRandomTicksByType = BlockTypeTables->bRandomTicks;

	/** Postoji li ijedna takva vrsta; dok ne postoji, nasumicni tick se ne vrti */
	bool bAnyRandomTickTypes = false;

	/** Kljuc ISM seta u kojem je blok vrste Type u stanju State */
	FBlockVisualKey GetVisualKey(EBlockType Type, uint16 State) const
	{
		const TArray<uint16>& ByState = StateModelByType[(uint16)Type];
		return FBlockVisualKey(Type, ByState.IsValidIndex(State) ? ByState[State] : 0);
	}

	/**
	 * Mesh modela ModelIndex vrste Type (FBlockDefinition::Models). Model 0 gradi
	 * BuildBlockAssetCache, ostali nastaju pri prvoj upotrebi: zid ima vise od sto
	 * slozenih modela, a u svijetu ih se pojavi nekoliko.
	 */
	UStaticMesh* GetModelMesh(EBlockType Type, int32 ModelIndex);

	/** Razina svjetla koju daje blok vrste Type u stanju State */
	uint8 GetEmission(EBlockType Type, uint16 State) const
	{
		const TArray<uint8>& ByState = StateEmissionByType[(uint16)Type];
		return ByState.IsValidIndex(State) ? ByState[State] : EmissionByType[(uint16)Type];
	}

	uint8 GetEmissionAt(const FIntVector& Pos) const { return GetEmission(GetBlockTypeAt(Pos), GetBlockStateAt(Pos)); }

	/** Inacica izgleda (custom data 9): materijal njome bira slicicu, npr. prednju stranicu peci koja gori */
	float GetVariant(EBlockType Type, uint16 State) const
	{
		const TArray<float>& ByState = StateVariantByType[(uint16)Type];
		return ByState.IsValidIndex(State) ? ByState[State] : 0.f;
	}

	bool IsFullCube(EBlockType Type) const { return bFullCubeByType[(uint16)Type]; }

	/** Transformacija ISM instance bloka: pozicija celije i zakret prema stanju. */
	FTransform GetBlockInstanceTransform(const FIntVector& Pos, EBlockType Type, uint16 State);

	/**
	 * Nakon promjene bloka na Pos pitaj 6 susjeda mogu li jos opstati (Minecraft
	 * updateShape); onaj koji ne moze se unisti i ispusti predmet.
	 */
	void NotifyNeighborsChanged(const FIntVector& Pos);

	// === SVJETLO BLOKOVA ===

	/**
	 * Broj custom data floatova po instanci: 3 tint + 6 svjetlina stranica
	 * (+X +Y +Z -X -Y -Z, u prostoru instance) + inacica izgleda.
	 */
	static constexpr int32 NumBlockCustomFloats = 10;
	static constexpr int32 VariantCustomFloat = 9;

	void SetBlockLightAt(const FIntVector& Pos, uint8 Level);

	/** Sirenje svjetla iz celija u Queue (Minecraftov flood fill: susjed dobiva razinu manju za 1). */
	void PropagateLight(TArray<FIntVector>& Queue);

	/** Ugasi svjetlo celije i svega sto je iz nje dobilo svjetlo; celije s drugim izvorom idu u OutRelight. */
	void RemoveLight(const FIntVector& Pos, TArray<FIntVector>& OutRelight);

	/** Preracunaj svjetlo nakon sto je blok na Pos zamijenjen blokom NewType u stanju NewState. */
	void UpdateLightForBlockChange(const FIntVector& Pos, EBlockType NewType, uint16 NewState = 0);

	/** Svjetlo tek ucitanog chunka: iz izvora u njemu i iz svjetla na rubu susjednih chunkova. */
	void InitChunkLight(FVoxelChunk& Chunk);

	/** Ima li chunk ili neki od 4 susjeda ikakvo svjetlo - inace su svjetline stranica nule. */
	bool ChunkMayHaveLight(const FVoxelChunk& Chunk) const;

	/** Svjetlina 6 stranica bloka (red kao custom data); blok koji nije puna kocka svijetli razinom svoje celije. */
	void ComputeFaceLights(const FIntVector& Pos, EBlockType Type, float* OutSix) const;

	/** Upisi svjetline stranica u vizual bloka (ISM instanca ili promovirani actor). */
	void RefreshBlockLightVisual(const FIntVector& Pos);

	/** Osvjezi vizuale blokova uz celije kojima se svjetlo promijenilo (jednom po frameu). */
	void FlushLightDirty();

	/** Prenesi voxel.light.intensity u MPC_BlockLight kad se promijeni. */
	void UpdateLightIntensity();

	TSet<FIntVector> DirtyLightCells;

	// === CESTICE BLOKOVA (VoxelWorldParticles.cpp) ===

	/** Svaki frame: Minecraftovi tickovi simulacije (20 u sekundi) i osvjezavanje vizuala. */
	void TickBlockParticles(float DeltaSeconds);

	/** ClientLevel.animateTick: nasumicne celije oko Center; vraca koliko ih je ispustilo cestice. */
	int32 AnimateTickAround(const FIntVector& Center);

	/** animateTick bloka: baklja i pec koja gori ispuste cesticu dima i cesticu plamena. Vraca false za blok bez cestica. */
	bool AnimateBlock(const FIntVector& Pos);

	// === PEC ===

	/** Sadrzaj blokova po polozaju. Prezivi unload chunka; pec u neucitanom chunku miruje. */
	TMap<FIntVector, FBlockEntity> BlockEntities;

	/**
	 * Actori teksta na znakovima: postoje za znak s tekstom dok mu je chunk vidljiv. SyncSignTexts
	 * ih svaki frame uskladi sa sadrzajem blokova (novi tekst, promjena stanja, lom, unload).
	 */
	UPROPERTY(Transient)
	TMap<FIntVector, TObjectPtr<ASignTextActor>> SignTextActors;

	void SyncSignTexts();

	/** Poklopac skrinje (ChestLidController) i broj igraca koji je drze otvorenom (ContainerOpenersCounter) */
	struct FChestLid
	{
		float Openness = 0.f;
		float PrevOpenness = 0.f;
		bool bShouldBeOpen = false;
		TWeakObjectPtr<ABlockPartActor> Actor;
	};
	TMap<FIntVector, FChestLid> ChestLids;

	/** Broj otvorenih prozora po bloku spremnika */
	TMap<FIntVector, int32> ContainerOpeners;

	/** Meshevi poklopca po vrsti skrinje i vrsti (single, left, right), u prostoru sarke */
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UStaticMesh>> ChestLidMeshes;

	/** Tick poklopaca (0.1 po ticku prema otvoreno ili zatvoreno); stanje lid i actor prate otvorenost */
	void TickChestLids();

	/**
	 * Zvono koje se ljulja (BellBlockEntity: ticks, shaking, clickDirection). Dok traje, blok je u stanju shaking=true
	 * (okvir bez tijela), a tijelo crta Actor. Ne sprema se: chunk koji ode zaustavi ljuljanje.
	 */
	struct FBellSwing
	{
		int32 Ticks = 0;
		FIntVector Direction = FIntVector::ZeroValue;
		TWeakObjectPtr<ABlockPartActor> Actor;
	};
	TMap<FIntVector, FBellSwing> BellSwings;

	/** Mesh tijela zvona po vrsti bloka, u prostoru tocke ljuljanja */
	UPROPERTY(Transient)
	TMap<EBlockType, TObjectPtr<UStaticMesh>> BellBodyMeshes;

	/** BellBlockEntity.clientTick: ljuljanje traje 50 tickova; stanje shaking i actor prate ljuljanje */
	void TickBells();

	/** Zvono pocne ili nastavi ljuljanje: stanje shaking=true i actor s meshom tijela */
	void StartBellBody(const FIntVector& Pos, FBellSwing& Swing);

	/** BellModel.setupAnim: zakret tijela izmedu dva ticka (Partial 0..1), svaki frame */
	void UpdateBellVisuals(float Partial);

	/** Chunk se unistava: zvona u njemu prestanu se ljuljati */
	void StopBellsInChunk(const FIntPoint& Coord);

	/** BellBlock.updateShape: zvono na dva zida bez jednog zida visi o drugom, zvono na zidu uz novi zid nasuprot visi o oba */
	uint16 GetBellConnectedState(const FBlockDefinition& Def, const FIntVector& Pos, uint16 State) const;

	/** Zakret poklopaca izmedu dva ticka (Partial 0..1), svaki frame */
	void UpdateChestLidVisuals(float Partial);

	/** Chunk se unistava: poklopci u njemu se zatvore bez animacije */
	void CloseChestLidsInChunk(const FIntPoint& Coord);

	float FurnaceTickAccumulator = 0.f;

	// === TICKOVI BLOKOVA ===

	struct FScheduledBlockTick
	{
		FIntVector Pos = FIntVector::ZeroValue;
		EBlockType Type = EBlockType::Air;
		int64 DueTick = 0;
		int64 Order = 0;

		/** Prvo raniji rok, pa redoslijed kojim su zatrazeni */
		bool operator<(const FScheduledBlockTick& Other) const
		{
			return DueTick != Other.DueTick ? DueTick < Other.DueTick : Order < Other.Order;
		}
	};

	struct FScheduledTickKey
	{
		FIntVector Pos;
		EBlockType Type;

		bool operator==(const FScheduledTickKey& Other) const { return Pos == Other.Pos && Type == Other.Type; }
		friend uint32 GetTypeHash(const FScheduledTickKey& Key) { return HashCombine(GetTypeHash(Key.Pos), (uint32)Key.Type); }
	};

	/** Nakupi vrijeme framea i izvrsi dospjele tickove (20 u sekundi) */
	void TickBlocks(float DeltaSeconds);

	/** Jedan tick: odgodeni tickovi, nasumicni tickovi, blokovi koji padaju */
	void StepBlockTick();

	void RunDueScheduledTicks();
	void RunScheduledBlockTick(const FIntVector& Pos, EBlockType Type, uint16 State);

	/** Tickovi chunka koji izlazi iz memorije cekaju njegov povratak */
	void StashBlockTicksOfChunk(const FIntPoint& Coord);
	void RestoreStashedBlockTicks();

	void RunRandomTicks();
	int32 RunRandomTicksInChunk(FVoxelChunk& Chunk);
	void RunRandomBlockTick(const FIntVector& Pos, EBlockType Type, uint16 State);

	/** BuddingAmethystBlock.randomTick: na susjednoj stranici nastane pupoljak ili naraste za stupanj (VoxelWorldAmethyst.cpp) */
	void TickBuddingAmethyst(const FIntVector& Pos);

	/** ChangeOverTimeBlock.changeOverTime: bakar u nasumicnom ticku prijede u sljedeci stupanj oksidacije */
	void TickWeathering(const FIntVector& Pos, const FBlockDefinition& Def);

	/**
	 * Bakreni blok postane NewType sa svojstvima istog imena (Block.withPropertiesOf). Druga polovica vrata
	 * (UpdateConnections, DoorBlock.updateShape) i dvostruke bakrene skrinje (SyncChestPartner) postane isti blok, a
	 * sadrzaj bakrene skrinje ostaje (CopperChestBlock.shouldChangedStateKeepBlockEntity).
	 */
	void ChangeCopperBlock(const FIntVector& Pos, const FBlockDefinition& Def, EBlockType NewType);

	/** ChestBlock.chestCanConnectTo: ista skrinja, a bakrena sa svakom bakrenom (oznaka copper_chests) */
	bool ChestCanConnectTo(EBlockType Type, EBlockType Other) const;

	/**
	 * CopperChestBlock.getStateForPlacement: polovica postavljena uz bakrenu skrinju postane manje oksidirana od
	 * dvije (bez voska ako ga ima samo jedna); vraca vrstu, a State prilagodi njoj
	 */
	EBlockType ResolveCopperChestPlacement(const FBlockDefinition& Def, const FIntVector& Pos, uint16& InOutState) const;

	/** CopperChestBlock.updateShape: druga polovica dvostruke bakrene skrinje postane isti blok kao ova */
	void SyncChestPartner(const FIntVector& Pos);

	/** Stupanj oksidacije bakrenog bloka, i s voskom (CopperChestBlock.weatherState); -1 = nije bakar */
	int32 GetCopperAge(EBlockType Type) const;

	/** AxeItem.evaluateNewBlockState: sjekira ostruze stupanj oksidacije ili skine vosak; true = blok se promijenio */
	bool UseAxeOnCopper(const FIntVector& Pos, EItemType Item);

	/** ParticleUtils.spawnParticlesOnBlockFaces: 3-5 cestica voska ili struganja na svakoj stranici bloka */
	void SpawnCopperParticles(const FIntVector& Pos, ECopperParticle Kind);

	/** GlowParticle s brzinom Speed (getRandomSpeedRanges) prije mnozenja providera */
	void SpawnGlowParticle(ECopperParticle Kind, const FVector& Position, const FVector& Speed);
	void UpdateRandomTickMask(FVoxelChunk& Chunk) const;

	/** Blok je upravo postavljen (onPlace) ili mu se promijenio susjed (updateShape) */
	void OnBlockPlacedForTicks(const FIntVector& Pos, EBlockType Type);
	void OnNeighborChangedForTicks(const FIntVector& Pos, EBlockType Type, const FIntVector& From);

	/** Smije li blok koji pada uci u celiju (FallingBlock.isFree) */
	bool IsFreeForFalling(const FIntVector& Pos) const;

	/** Pretvori blok u entitet koji pada (FallingBlockEntity.fall) */
	void StartFalling(const FIntVector& Pos);

	/** ScaffoldingBlock.tick: nova udaljenost i bottom; na 7 skela pada (ako je vec bila 7) ili se lomi */
	void TickScaffolding(const FIntVector& Pos, uint16 State);

	/** LeavesBlock.getDistanceAt: deblo (oznaka logs) 0, blok sa svojstvom distance njegova vrijednost, inace 7 */
	int32 GetLeafDistanceSource(const FIntVector& Pos) const;

	/** LeavesBlock.updateDistance: najmanja udaljenost susjeda + 1, najvise 7 */
	int32 ComputeLeafDistance(const FIntVector& Pos) const;

	/** LeavesBlock.tick: upisi novu udaljenost (setBlock s obavijesti susjedima) */
	void TickLeaves(const FIntVector& Pos, uint16 State);

	/** LeavesBlock.decaying: lisce koje nije postavio igrac na udaljenosti 7 */
	bool IsLeafDecaying(EBlockType Type, uint16 State) const;

	/** EnvironmentAttributes.EYEBLOSSOM_OPEN u trenutnom DayTime */
	bool IsEyeblossomOpenTime() const;

	/**
	 * EyeblossomBlock.tryChangingState (nasumicni tick s dugim zvukom, odgodeni s kratkim): cvijet koji ne
	 * odgovara dobu dana se otvori ili zatvori i zakaze tick istim cvjetovima u kvadru 7 x 5 x 7
	 */
	void TickEyeblossom(const FIntVector& Pos, EBlockType Type, bool bLongSound);

	// === KOSTANO BRASNO (VoxelWorldBoneMeal.cpp) ===

	/** BonemealableBlock.isValidBonemealTarget */
	bool IsValidBoneMealTarget(const FIntVector& Pos, EBlockType Type, uint16 State) const;

	/** BonemealableBlock.performBonemeal */
	void PerformBoneMeal(const FIntVector& Pos, EBlockType Type, uint16 State);

	/** GrassBlock.performBonemeal: 128 pokusaja niske trave i cvijeca oko bloka */
	void GrowGrassBoneMeal(const FIntVector& Pos);

	/** Cvijet koji brasno stvori na Pos u biomu Biome (Biome.getFlowerFeatures); Air = biom nema cvijeca */
	EBlockType PickBoneMealFlower(FName Biome, const FIntVector& Pos);

	/** Block.isCollisionShapeFullBlock: kolizija bloka na Pos je puna kocka */
	bool IsCollisionFullBlock(const FIntVector& Pos) const;

	/** SimpleBlockFeature.place: blok samo gdje opstaje, dvostruka biljka s obje polovice */
	bool PlaceFeatureBlock(const FIntVector& Pos, EBlockType Type, uint16 State = 0);

	/**
	 * VegetationPatchFeature.place s povrsinom floor (mahovina): podloga na stupcima oko Origin, pa vegetacija.
	 * Vraca polozaje podloge (Set<BlockPos> iz placeGroundPatch); prazno = feature nije uspio.
	 */
	TArray<FIntVector> PlaceVegetationPatch(const FIntVector& Origin, const FBoneMealFeature& Feature);

	/** BoneMealItem.addGrowthParticles po bloku prije rasta (klijent dogadaj dobije prije promjene bloka) */
	void SpawnBoneMealParticles(const FIntVector& Pos, EBlockType Type, uint16 State, int32 Count);

	// === PLOSNATE I VISECE BILJKE (VoxelWorldFlatPlants.cpp, dio 6e) ===

	/** Block.isFaceFull kolizije: pokriva li kolizija bloka na Pos cijelu stranicu Face (vanjska normala stranice) */
	bool IsCollisionFaceFull(const FIntVector& Pos, const FIntVector& Face) const;

	/** MultifaceBlock.canAttachTo: blok u smjeru Direction od Pos ima punu stranicu okrenutu prema Pos */
	bool CanMultifaceAttach(const FIntVector& Pos, const FIntVector& Direction) const;

	/** VineBlock.canSupportAtFace: stranica Direction povijuse na Pos ima oslonac (susjed ili povijusa iznad) */
	bool CanVineSupportAtFace(const FIntVector& Pos, const FIntVector& Direction) const;

	/**
	 * Stanje bloka slozenog iz stranica nakon promjene susjeda: VineBlock.getUpdatedState, MultifaceBlock.updateShape
	 * (stranica bez oslonca otpada), MossyCarpetBlock.getUpdatedState (bCreateSides pri postavljanju).
	 */
	uint16 GetFacesUpdatedState(const FBlockDefinition& Def, const FIntVector& Pos, uint16 State, bool bCreateSides = false) const;

	/** Ima li stanje ijednu stranicu (VineBlock.hasFaces, MultifaceBlock.hasAnyFace, MossyCarpetBlock.hasFaces) */
	bool HasAnyFace(const FBlockDefinition& Def, uint16 State) const;

	/** MossyCarpetBlock.createTopperWithSideChance: stanje tepiha za celiju iznad Pos ili -1 (zrak) */
	int32 GetMossyCarpetTopper(const FBlockDefinition& Def, const FIntVector& Pos, TFunctionRef<bool()> KeepSide) const;

	/**
	 * getStateForPlacement latica i lisca na tlu (SegmentableBlock: komad vise na istom bloku, facing prema igracu),
	 * lisaja (MultifaceBlock) i povijuse (VineBlock): prvi smjer s popisa na kojem stranica ima oslonac. -1 = ne moze.
	 */
	int32 GetFlatPlantPlacementState(const FBlockDefinition& Def, const FIntVector& Pos, const TArray<FIntVector>& Directions,
		const FIntVector& Horizontal) const;

	/** Predmet se na celiji Pos spaja s istim blokom (komad latica, stranica lisaja ili povijuse) umjesto da ga zamijeni */
	bool IsMergingPlacement(const FIntVector& Pos, EItemType Item, bool bSecondaryUse) const;

	/** MultifaceSpreader.getSpreadFromFaceTowardDirection s DefaultSpreaderConfig.canSpreadInto: celija i stranica ili false */
	bool GetMultifaceSpreadTarget(const FBlockDefinition& Def, const FIntVector& Pos, uint16 State, int32 StartFace, int32 SpreadFace,
		FIntVector& OutPos, int32& OutFace) const;

	/** MultifaceSpreader.spreadFromRandomFaceTowardRandomDirection (lisaj s brasnom); true = dodana je stranica */
	bool SpreadMultifaceRandomly(const FBlockDefinition& Def, const FIntVector& Pos, uint16 State);

	/** VineBlock.randomTick: povijusa raste u stranu, gore i dolje */
	void TickVine(const FIntVector& Pos, uint16 State);

	/** HangingMossBlock.getTip: najnizi blok niza iste mahovine od Pos */
	FIntVector GetHangingMossTip(const FIntVector& Pos) const;

	/** animateTick cvijeta spora (cestice) i blijede visece mahovine (zvuk); true = ispustio je cestice */
	bool AnimateFlatPlant(const FIntVector& Pos, EBlockType Type);

	/** Koliko je puta blijeda viseca mahovina zasumjela (za voxel.flatplanttest) */
	int32 PaleMossIdleSounds = 0;

	// === BILJKE KOJE RASTU BEZ NEBA (VoxelWorldCavePlants.cpp, dio 6f) ===

	/**
	 * getStateForPlacement kakaa (CocoaBlock), spiljske vrijeze (GrowingPlantBlock), bambusa (BambooStalkBlock: na
	 * podlozi mladica, na bambusu bambus) i velikog kapljicastog lista: vrsta i stanje bloka koji predmet postavi.
	 */
	bool GetCavePlantPlacement(const FBlockDefinition& Def, const FIntVector& Pos, const TArray<FIntVector>& Directions,
		const FIntVector& Horizontal, EBlockType& OutType, uint16& OutState);

	/**
	 * updateShape koji mijenja vrstu ili stanje: vrh vrijeze nad vrijezom postaje tijelo i obrnuto, mladica pod
	 * bambusom bambus, list pod listom stabljika, bambus pod starijim bambusom stari. true = blok je zamijenjen.
	 */
	bool UpdateCavePlantShape(const FIntVector& Pos, EBlockType Type, uint16 State);

	/** isValidBonemealTarget kakaa, vrijeza, bambusa, mladice i kapljicastih listova */
	bool IsValidCavePlantBoneMeal(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State) const;

	/** performBonemeal kakaa, vrijeza, bambusa, mladice i kapljicastih listova */
	void PerformCavePlantBoneMeal(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State);

	/** CocoaBlock.randomTick: u 1 od 5 tickova kakao odraste za jedan */
	void TickCocoa(const FIntVector& Pos, uint16 State);

	/** GrowingPlantHeadBlock.randomTick: vrh vrijeze s vjerojatnoscu 0.1 naraste u zrak ispod sebe */
	void TickCaveVines(const FIntVector& Pos, uint16 State);

	/** BigDripleafBlock.tick: nagib lista ide dalje (unstable -> partial -> full -> none) */
	void TickBigDripleaf(const FIntVector& Pos, uint16 State);

	/** BigDripleafBlock.entityInside: likovi na tlu stoje na listu -> list se pocne naginjati */
	void TickDripleafEntities();

	/** BigDripleafBlock.setTiltAndScheduleTick: nagib, zvuk (nullptr = bez) i tick za sljedeci nagib */
	void SetDripleafTilt(const FIntVector& Pos, uint16 State, const FString& Tilt, const TCHAR* Sound);

	/** Zvucni dogadaj bloka s visinom 0.8-1.2 (branje bobica, nagib lista) */
	void PlayCavePlantSound(const FIntVector& Pos, FName Event);

	/** CaveVines.use: branje bobica desnim klikom; false = vrijeza nema bobica (klik ide dalje) */
	bool HarvestCaveVines(const FIntVector& Pos);

	/** BambooStalkBlock.getHeightAboveUpToMax / getHeightBelowUpToMax: koliko je bambusa iznad ili ispod Pos (najvise 16) */
	int32 GetBambooHeight(const FIntVector& Pos, int32 Direction) const;

	/** BambooStalkBlock.growBamboo: iznad Pos nastane bambus, lisce i starost po bambusu ispod */
	void GrowBamboo(const FIntVector& Pos, uint16 State, int32 Age);

	/** BigDripleafBlock.canPlaceAt: celija je u svijetu i zrak ili mali kapljicasti list (vode nema) */
	bool CanPlaceBigDripleafAt(const FIntVector& Pos) const;

	/** BigDripleafBlock.placeWithRandomHeight: stabljika i list visine 2-5 koliko ima mjesta */
	void PlaceBigDripleafWithRandomHeight(const FIntVector& Pos, const FString& Facing);

	/** ComposterBlock.addItem: razina raste sa sansom predmeta (prazno kompostiste uvijek); true = razina je porasla */
	bool AddCompost(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State, float Chance);

	/** ComposterBlock.handleFill (dogadaj 1500): zvuk punjenja i deset iskri iznad sadrzaja */
	void PlayComposterFill(const FIntVector& Pos, bool bSuccess);

	/** ComposterBlock.extractProduce: kostano brasno iskoci iznad kompostista, kompostiste se isprazni */
	void ExtractComposterProduce(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State);

	/** ComposterBlock.tick: puno kompostiste (razina 7) postaje spremno (8) */
	void TickComposter(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State);

	/** FlowerPotBlock.randomTick: oko-cvijet u tegli se otvori ili zatvori po dobu dana */
	void TickPottedEyeblossom(const FIntVector& Pos, EBlockType Type);

	/** Slucajnost kompostista (Minecraftov level.random); test ga postavlja za ponovljive brojke */
	FRandomStream ComposterRandom;

	/** JukeboxBlockEntity.setTheItem s plocom: pjesma krene od nule, has_record, natpis "Now Playing" */
	void StartJukeboxSong(const FIntVector& Pos, FBlockEntity& Entity);

	/** JukeboxSongPlayer.stop: pjesma stane (dogadaj 1011 gasi zvuk) */
	void StopJukeboxSong(const FIntVector& Pos, FBlockEntity& Entity);

	/** JukeboxBlockEntity.popOutTheItem: ploca iskoci iznad gramofona, has_record se ugasi */
	void PopOutJukeboxItem(const FIntVector& Pos, FBlockEntity& Entity);

	/** JukeboxSongPlayer.tick (20 puta u sekundi dok je chunk ucitan): nota svakih 20 tickova, kraj pjesme */
	void StepJukebox(const FIntVector& Pos, FBlockEntity& Entity);

	/** Gasi zvuk gramofona ciji sadrzaj vise ne svira ili chunk nije u memoriji (BlockEntity.setRemoved) */
	void SyncJukeboxAudio();

	/** DecoratedPotBlockEntity.wobble: posuda se zaljulja (0 POSITIVE 7 tickova, 1 NEGATIVE 10 tickova) */
	void WobbleDecoratedPot(const FIntVector& Pos, FBlockEntity& Entity, int32 Style);

	/** DecoratedPotRenderer: zakret posude koja se ljulja, izmedu tickova (Partial 0..1) */
	void UpdatePotWobbles(float Partial);

	/** Transform vizuala bloka (instanca ili fokusirani actor) mimo stanja; posuda koja se ljulja */
	void SetBlockVisualTransform(const FIntVector& Pos, const FTransform& Transform);

	/** Predmeti na policama (ShelfRenderer): actor za svaku policu s predmetom u ucitanom chunku */
	void SyncShelfItems();

	/** SpawnerBlockEntity.serverTick i clientTick (20 puta u sekundi dok je chunk ucitan) */
	void StepSpawner(const FIntVector& Pos, FBlockEntity& Entity);

	/** BaseSpawner.serverTick: kasnjenje, do SpawnCount pokusaja stvaranja, granica stvorenja u blizini */
	void ServerTickSpawner(const FIntVector& Pos, FSpawnerData& Spawner, bool bNearPlayer);

	/** BaseSpawner.clientTick: dim i plamen u kavezu, vrtnja stvorenja */
	void ClientTickSpawner(const FIntVector& Pos, FSpawnerData& Spawner, bool bNearPlayer);

	/** BaseSpawner.delay: novo kasnjenje MinSpawnDelay..MaxSpawnDelay - 1 i dogadaj 1 klijentu */
	void DelaySpawner(FSpawnerData& Spawner);

	/** BaseSpawner.isNearPlayer: igrac (stopala) blize od RequiredPlayerRange sredini stvaratelja */
	bool IsPlayerNearSpawner(const FIntVector& Pos, int32 Range) const;

	/** Stvorenje u kavezu (SpawnerRenderer): actor za svaki stvaratelj s vrstom u ucitanom chunku, vrtnja izmedu tickova */
	void SyncSpawnerDisplays();

	/**
	 * Kolizijske kutije bloka na Pos u blokovima, u koordinatama mreze (celija X ide od X - 0.5 do X + 0.5);
	 * kolizija po stanju iz dumpa, inace obris modela, inace puna kocka. Prolazan blok ne daje nista.
	 */
	void GetCellCollisionBoxes(const FIntVector& Pos, TArray<FBox>& Out);

	/** Level.noCollision za kutiju u blokovima: ne sijece ni jednu kutiju kolizije blokova */
	bool IsBoxFreeOfBlocks(const FBox& Box);

	/** Kutija lika u blokovima, u koordinatama mreze (kapsula) */
	FBox GetCharacterBox(const ACharacter* Character) const;

	/** Stvori stvorenje sa stopalima na Feet (blokovi, mreza) i Minecraftovim kutom yRot */
	ACreatureBase* SpawnCreatureAtFeet(TSubclassOf<ACreatureBase> Class, const FVector& Feet, float McYaw);

	/** Mob.spawnAnim -> LivingEntity.makePoofParticles: 20 oblaka oko stvorenja (ExplodeParticle) */
	void SpawnPoofParticles(const FVector& Feet, const FSpawnEggDefinition& Egg);

	/** ExplodeParticle (POOF) na Position s brzinom Velocity (blokovi po ticku) */
	void SpawnPoofParticle(const FVector& Position, const FVector& Velocity);

	/** DecoratedPotBlock.playerWillDestroy: alat iz ShatterTools razbije posudu (cracked) prije loma */
	void ShatterDecoratedPot(const FIntVector& Pos, EItemType Tool);

	/** Nota gramofona (NoteParticle) iznad bloka; NotePitch 0..1 zadaje boju */
	void SpawnNoteParticle(const FVector& Position, float NotePitch);

	/** Oblak prasine iz ukrasne posude (DustPlumeParticle) */
	void SpawnDustPlumeParticle(const FVector& Position);

	/** Particle(level, x, y, z, xa, ya, za): pocetna brzina cestice s nasumicnim smjerom, u blokovima po ticku */
	FVector RandomParticleVelocity(const FVector& InitialVelocity);

	/** Dio ticka proteklog od zadnjeg ticka blokova (0..1), za crtanje izmedu tickova */
	float LastTickPartial = 0.f;

	/** Visina tona zadnjeg zvuka punjenja posude (0.7 + 0.5 * punoca), za testove */
	float LastPotInsertPitch = 0.f;

	/** Zvuk pjesme po gramofonu dok svira */
	UPROPERTY(Transient)
	TMap<FIntVector, TObjectPtr<UAudioComponent>> JukeboxAudio;

	/** LINEAR pad zvuka pjesme do 64 blokova (SimpleSoundInstance.forJukeboxSong, glasnoca 4 * 16) */
	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> JukeboxAttenuation;

	/** Predmeti na polici po polozaju police */
	UPROPERTY(Transient)
	TMap<FIntVector, TObjectPtr<AShelfItemsActor>> ShelfItemActors;

	/** Stvorenje u kavezu po polozaju stvaratelja */
	UPROPERTY(Transient)
	TMap<FIntVector, TObjectPtr<ASpawnerDisplayActor>> SpawnerDisplays;

	/** Minecraftov level.random za stvaratelje (polozaj, kasnjenje, pravila svjetla); test ga postavlja za ponovljive brojke */
	FRandomStream SpawnerRandom;

	/** Broj stvorenja koja su stvaratelji stvorili (za testove) */
	int32 SpawnerSpawnedCount = 0;

	/**
	 * Stopala (blokovi mreze) zadnjeg stvorenja iz SpawnCreatureAtFeet, za testove: UE-ov CharacterMovement lik pri
	 * stvaranju odmah spusti na pod ispod sebe (AdjustFloorHeight), a Minecraftovo stvorenje padne tek u svom ticku
	 */
	FVector LastCreatureSpawnFeet = FVector::ZeroVector;

	/** Jaja po vrsti stvorenja, iz Items.json pri prvom upitu */
	mutable TMap<FName, FSpawnEggDefinition> SpawnEggCache;
	mutable bool bSpawnEggCacheBuilt = false;

	/** Posude koje se ljuljaju */
	TSet<FIntVector> WobblingPots;

	/** Gui.overlayMessageString i overlayMessageTime za "Now Playing" */
	FString NowPlayingText;
	int32 NowPlayingTicks = 0;

	/** Broj pjesama koje su krenule (za testove; headless run zvuk ne svira) */
	int32 JukeboxSongsStarted = 0;

	/** Promjene nagiba lista (BlockTickCount, polozaj, nagib) za voxel.caveplanttest */
	TArray<TTuple<int64, FIntVector, FString>> DripleafTiltLog;

	/** Slucajnost brasna (Minecraftov level.random); test ga postavlja za ponovljive brojke */
	FRandomStream BoneMealRandom;

	float BlockTickAccumulator = 0.f;

	/** Vrati pritisnut gumb (ButtonBlock.tick) */
	void ReleaseButton(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State);

	/** Klik poluge i gumba (Minecraftov dogadaj bloka iz BlockUseSounds.json); bOn = ukljucivanje */
	void PlayClickSound(const FIntVector& Pos, EBlockType Type, bool bOn);

	/** Obris modela u lokalnom prostoru bloka, bez zakreta stanja: vlastiti obris modela, obris bloka, kutija oko modela ili cijela celija */
	FBox GetModelShape(const FBlockDefinition& Def, int32 ModelIndex) const;

	/** Broj odradenih tickova od pocetka igre */
	int64 BlockTickCount = 0;

	/** Hrpa po roku */
	TArray<FScheduledBlockTick> ScheduledTicks;
	TSet<FScheduledTickKey> ScheduledTickKeys;
	int64 NextScheduledTickOrder = 0;

	/** Tickovi neucitanih chunkova; DueTick je ovdje preostali broj tickova */
	TMap<FIntPoint, TArray<FScheduledBlockTick>> StashedBlockTicks;

	/** Brojaci za voxel.ticktest */
	int64 ScheduledTicksRun = 0;
	int64 ScheduledTicksSkipped = 0;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AFallingBlock>> FallingBlocks;

	FRandomStream BlockTickRandom;

	/** Samo za voxel.ticktest: broji nasumicne tickove po celiji */
	TMap<FIntVector, int32>* RandomTickProbe = nullptr;

	/** Svaki frame: tickovi peci (20 u sekundi) */
	void TickFurnaces(float DeltaSeconds);

	/** Blok je nestao: njegov sadrzaj ispada kao dropovi (bDropContents) i brise se */
	void RemoveBlockEntityAt(const FIntVector& Pos, bool bDropContents);

	/** Pucketanje vatre (Minecraft block.furnace.fire_crackle) */
	void PlayFurnaceCrackle(const FVector& WorldLocation);

	UPROPERTY()
	TArray<TObjectPtr<USoundBase>> FurnaceCrackleSounds;

	bool bFurnaceCrackleLoaded = false;

	/** Stvori cesticu (0 = plamen, 1 = dim, 2 = iskra brasna) na poziciji u blokovima; Velocity je Minecraftov xa, ya, za. */
	void SpawnBlockParticle(int32 Kind, const FVector& Position, const FVector& Velocity = FVector::ZeroVector);

	/** Jedan tick gibanja i starenja svih cestica. */
	void StepBlockParticles();

	/** Postavi instance cestica licem prema kameri; PartialTick 0..1 izgladuje gibanje izmedu tickova. */
	void UpdateBlockParticleVisuals(float PartialTick);

	void EnsureParticleComponents();

	/** 0 = plamen, 1 = dim, 2 = iskra kostanog brasna (HAPPY_VILLAGER) */
	TArray<FBlockParticle> BlockParticles[NumBlockParticleKinds];

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> ParticleComponents[8];  // NumBlockParticleKinds (UHT trazi broj)

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> ParticleQuadMesh = nullptr;

	float ParticleTickAccumulator = 0.f;
	FRandomStream ParticleRandom;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> BlockLightCollection = nullptr;

	float AppliedLightIntensity = -1.f;

	/** Ima li blok barem jednu izloženu (vidljivu) stranu. Dno svijeta (Z<WorldMinZ) se tretira kao čvrsto. */
	bool IsBlockExposed(FIntVector Pos) const;

	/**
	 * Isto sto IsBlockExposed, ali susjede unutar chunka cita izravno iz
	 * Chunk.Blocks (bez lookupa u mapi chunkova) - vruca petlja ApplyChunkVisuals
	 * prolazi svaki cvrsti blok chunka. Samo susjedi preko ruba chunka idu
	 * kroz GetBlockTypeAt.
	 */
	bool IsBlockExposedInChunk(const FVoxelChunk& Chunk, const FIntVector& Local) const;

	// === ISM INSTANCE (vizuali) ===

	/**
	 * Dohvati/kreiraj instance set tipa i modela u chunku (lazy: ISM komponenta
	 * nastaje kad chunk prvi put dobije takav blok). nullptr ako tip nema mesh.
	 */
	FChunkInstanceSet* EnsureChunkInstanceSet(FVoxelChunk& Chunk, FBlockVisualKey Key, int32 DeepSection = INDEX_NONE);

	/** Dodaj instancu za poziciju (no-op ako vec postoji, chunk nije ucitan ili tip nema mesh). */
	void AddBlockInstance(FIntVector Pos, EBlockType Type);

	/** Batch dodavanje instanci jednog tipa i modela u jedan chunk (jedan AddInstances poziv) - za generaciju. */
	void AddChunkInstancesBatch(FVoxelChunk& Chunk, FBlockVisualKey Key, const TArray<FIntVector>& Positions, int32 DeepSection = INDEX_NONE);

	/** Ukloni instancu za poziciju (no-op ako ne postoji). Odrzava swap bookkeeping. */
	void RemoveBlockInstance(FIntVector Pos);

	/** Osiguraj vizual (instancu) za blok iz podataka ako nema ni instance ni actora. */
	void EnsureBlockVisual(FIntVector Pos);

	// === [PERF] DIJAGNOSTIKA ===

	/**
	 * Razriješi sve FSoftObjectPath iz registry-a i izmjeri koliko to traje.
	 * Poziva se PRIJE generiranja terena da izolira fiksni trošak (sinkroni load
	 * Megascans materijala) od skalirajućeg (spawn po bloku).
	 * Rezultate sprema u BlockAssetCache pa se TryLoad NE poziva po bloku.
	 * Idempotentno (bAssetCacheReady). ISM komponente se NE kreiraju ovdje
	 * nego lazy po chunku (EnsureChunkInstanceSet).
	 */
	void BuildBlockAssetCache();

	/** Je li BuildBlockAssetCache vec uspjesno odradjen */
	bool bAssetCacheReady = false;

	/** Dohvati razrijesene assete za tip bloka (lazy fallback ako cache jos nije izgraden) */
	const FBlockAssets& GetBlockAssets(EBlockType Type, const FBlockDefinition& BlockDefinition);

	/** Cache razrijesenih asseta po tipu bloka - puni ga BuildBlockAssetCache() */
	UPROPERTY()
	TMap<EBlockType, FBlockAssets> BlockAssetCache;

	// === ENEMIES ===
	void SpawnEnemies();

	// === MOBS ===
	void SpawnMobs();

	/**
	 * Izlozba predmeta uz showcase blokova u chunku (0,0): po jedan drop svake
	 * krampe, u redu iza stupa s bakljama. Dropovi se pokupe kad im igrac pride.
	 */
	void SpawnShowcaseItems();

};
