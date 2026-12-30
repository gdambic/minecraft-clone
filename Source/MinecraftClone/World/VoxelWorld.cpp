#include "VoxelWorld.h"
#include "VoxelChunkStreamer.h"
#include "BlockLightEngine.h"
#include "VoxelChunkMap.h"
#include "BlockTickScheduler.h"
#include "MinecraftCloneSettings.h"
#include "VoxelInstancedMesh.h"
#include "Block.h"
#include "ItemDrop.h"
#include "ChunkGenerator.h"
#include "LootTable.h"
#include "UndergroundConfig.h"
#include "TimerManager.h"
#include "Zombie.h"
#include "MobBase.h"
#include "BlockRegistry.h"
#include "BlockSoundLibrary.h"
#include "BlockCrackComponent.h"
#include "BlockParticleComponent.h"
#include "AI/NavigationSystemBase.h"
#include "NavigationSystem.h"
#include "NavMesh/RecastNavMesh.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "CreatureBase.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PawnMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/PostProcessComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "VoxelWaterComponent.h"
#include "VoxelChunkRenderer.h"
#include "BlockEntityRenderers.h"
#include "VoxelNavigation.h"
#include "VoxelWorldSubsystem.h"
#include "GameClockSubsystem.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Math/RandomStream.h"
#include "Materials/MaterialParameterCollection.h"
#include "Tasks/Task.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

/**
 * voxel.tp <X> <Y> - teleportiraj igraca na grid stupac (X,Y), na visinu
 * terena. Za rucni test streaminga (20 chunkova hoda je sporo).
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelTeleportCmd(
	TEXT("voxel.tp"),
	TEXT("Teleportiraj igraca na grid (X Y), na visinu terena."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() < 2 || !World)
		{
			UE_LOG(LogVoxelWorld, Warning, TEXT("voxel.tp: ocekujem 2 argumenta (grid X Y)"));
			return;
		}
		APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0);
		AVoxelWorld* VoxelWorld = UVoxelWorldSubsystem::GetVoxelWorld(World);
		if (!Player || !VoxelWorld)
		{
			return;
		}
		const int32 GX = FCString::Atoi(*Args[0]);
		const int32 GY = FCString::Atoi(*Args[1]);
		const int32 GZ = VoxelWorld->GetGroundHeightAt(GX, GY) + 3;
		Player->SetActorLocation(
			VoxelWorld->GridToWorld(GX, GY, GZ) + FVector(50.f, 50.f, 0.f),
			false, nullptr, ETeleportType::TeleportPhysics);
		UE_LOG(LogVoxelWorld, Log, TEXT("voxel.tp: igrac na grid (%d,%d,%d)"), GX, GY, GZ);
	}));

AVoxelWorld::AVoxelWorld()
{
	// Tick: vizuali chunkova po budzetu i pogled ispod vode (UpdateUnderwater); nakon kamere da prati njen frame
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	// Default vrijednosti - mogu se override-ati u BP_VoxelWorld
	VisualRadius = 6;
	ChunkApplyBudgetMs = 3.0f;
	StreamingIntervalSeconds = 0.25f;
	BootstrapRadius = 2;
	UndergroundVisualRadius = 2;
	SurfaceVisualDepth = 8;

	// More je na Z=0: kopno iznad, oceani ispod (Docs/PLAN_Oceans.md); kopanje
	// ide u minus do WorldMinZ (-128), zrak za stabla/gradnju do WorldMaxZ (127).
	SeaLevel = 0;
	WorldSeed = 1337;
	NoiseScale = 0.08f;
	HeightAmplitude = 6;
	Octaves = 3;
	BiomeNoiseScale = 0.012f;
	// Pragovi kontinentalnosti iz Minecrafta (ocean < -0.19, obala do -0.11);
	// krivulja: duboki ocean do -24, crta obale na pragu oceana, unutrasnjost do +10
	ContinentNoiseScale = 0.0015f;
	ContinentOctaves = 4;
	ContinentNoiseGain = 2.3f;
	ContinentHeightCurve = {
		FVector2D(-1.0f, -24.f), FVector2D(-0.455f, -16.f), FVector2D(-0.19f, -1.f),
		FVector2D(-0.11f, 2.f), FVector2D(0.03f, 4.f), FVector2D(0.3f, 7.f), FVector2D(1.0f, 10.f) };
	OceanContinentalness = -0.19f;
	CoastContinentalness = -0.11f;
	InlandContinentalness = 0.3f;
	UnderwaterAmplitudeScale = 0.3f;
	ShallowWaterDepth = 5;
	MountainNoiseScale = 0.0025f;
	MountainOctaves = 3;
	MountainNoiseStart = 0.15f;
	MountainNoiseFull = 0.55f;
	MountainMaxLift = 70.f;
	PeakBiomeLift = 30.f;
	PeakBorderJitter = 8.f;
	PeakBorderNoiseScale = 0.06f;
	StripeNoiseScale = 0.02f;
	StripeOctaves = 2;
	StripeHalfWidth = 0.025f;
	SurfaceSecondaryNoiseScale = 1.f / 64.f;
	SurfaceSecondaryOctaves = 3;
	SurfaceSecondaryGain = 2.7f;
	// ~0.25 stabla po chunku = gustoca starog svijeta (10 stabala na 100x100)
	TreeAttemptsPerChunk = 1;
	TreeChancePerChunk = 0.25f;

	CrackComponent = CreateDefaultSubobject<UBlockCrackComponent>(TEXT("BlockCracks"));
	Particles = CreateDefaultSubobject<UBlockParticleComponent>(TEXT("BlockParticles"));
	Water = CreateDefaultSubobject<UVoxelWaterComponent>(TEXT("Water"));

	ChunkMap = MakePimpl<FVoxelChunkMap>();
	Streamer = MakePimpl<FVoxelChunkStreamer>();
	LightEngine = MakePimpl<FBlockLightEngine>(*ChunkMap);
	BlockTicks = MakePimpl<FBlockTickScheduler>();
	Renderer = CreateDefaultSubobject<UVoxelChunkRenderer>(TEXT("ChunkRenderer"));
	BlockEntityRenderers = CreateDefaultSubobject<UBlockEntityRenderDispatcher>(TEXT("BlockEntityRenderers"));
}

void AVoxelWorld::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	Registry = UBlockRegistry::Get(this);
	Clock = UGameClockSubsystem::Get(this);
	if (UVoxelWorldSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UVoxelWorldSubsystem>() : nullptr)
	{
		Subsystem->Register(this);
	}
}

void AVoxelWorld::BeginPlay()
{
	Super::BeginPlay();
	if (FPerfRecorder::IsEnabled())
	{
		PerfRecorder.Start();
	}
	Streamer->VisualRadius = VisualRadius;
	GenerateWorld();
	Water->SetupUnderwater();
	RegisterGameTicks();
}

void AVoxelWorld::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (PerfRecorder.IsRecording())
	{
		PerfRecorder.AddEvent(TEXT("kraj"), TEXT(""));
		PerfRecorder.Save();
		PerfRecorder.Stop();
	}
	if (UVoxelWorldSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UVoxelWorldSubsystem>() : nullptr)
	{
		Subsystem->Unregister(this);
	}
	if (Clock)
	{
		Clock->Unregister(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AVoxelWorld::Tick(float DeltaSeconds)
{
	const double TickStart = FPlatformTime::Seconds();
	FPerfFrameSample& Perf = PerfRecorder.Current();
	Super::Tick(DeltaSeconds);
	{
		FScopedPerfMs Timer(Perf.VisualsMs);
		ApplyPendingChunkVisuals();
	}
	// Tickovi su vec odradeni: sat ih pokrece prije tickova actora (UGameClockSubsystem)
	const float Partial = Clock ? Clock->GetPartialTick() : 0.f;
	// Prikaz sadrzaja nastaje prije animacije, pa novi poklopac ili tijelo zvona vec u ovom frameu stoji na mjestu
	UpdateBlockEntityDisplays();
	UpdateBlockTickVisuals(Partial);
	{
		FScopedPerfMs Timer(Perf.LightMs);
		FlushLightDirty();
		UpdateLightIntensity();
	}
	{
		FScopedPerfMs Timer(Perf.ParticlesMs);
		UpdateBlockParticles(Partial);
	}
	{
		FScopedPerfMs Timer(Perf.WaterMs);
		Water->UpdateFrame(DeltaSeconds);
	}
	Perf.WorldTickMs += (float)((FPlatformTime::Seconds() - TickStart) * 1000.0);
	RecordPerfFrame(DeltaSeconds);
}

bool AVoxelWorld::GetSeaSurfaceAt(const FVector& WorldLocation, float& OutSurfaceZ) const
{
	return Water->GetSeaSurfaceAt(WorldLocation, OutSurfaceZ);
}

float AVoxelWorld::GetWaterSurfaceZ() const
{
	return Water->GetSurfaceZ();
}

// === CHUNKS ===

FVoxelChunk* AVoxelWorld::FindChunk(const FIntPoint& Coord)
{
	return ChunkMap->Find(Coord);
}

const FVoxelChunk* AVoxelWorld::FindChunk(const FIntPoint& Coord) const
{
	return ChunkMap->Find(Coord);
}

EBlockType AVoxelWorld::GetBlockTypeAt(FIntVector GridPosition) const
{
	return ChunkMap->GetBlockType(GridPosition);
}

uint16 AVoxelWorld::GetBlockStateAt(FIntVector GridPosition) const
{
	return ChunkMap->GetState(GridPosition);
}

bool AVoxelWorld::SetBlockData(const FIntVector& GridPos, EBlockType Type, bool bMarkModified, uint16 State)
{
	if (!IsValidZ(GridPos.Z))
	{
		UE_LOG(LogVoxelWorld, Warning, TEXT("SetBlockData: Z=%d izvan svijeta (%d..%d)"), GridPos.Z, WorldMinZ, WorldMaxZ);
		return false;
	}

	FVoxelChunk* Chunk = FindChunk(GridToChunk(GridPos));
	if (!Chunk || Chunk->State != EChunkState::Applied)
	{
		UE_LOG(LogVoxelWorld, Warning, TEXT("SetBlockData: chunk za (%d,%d,%d) nije ucitan/primijenjen - mutacija odbijena"),
			GridPos.X, GridPos.Y, GridPos.Z);
		return false;
	}

	Chunk->SetBlock(GridToLocal(GridPos), Type, State);
	// Prikaz sadrzaja ovisi o vrsti i stanju bloka (smjer police, zakret znaka, lom)
	if (BlockEntities.Contains(GridPos))
	{
		BlockEntityRenderers->MarkDirty(GridPos);
	}
	if (bMarkModified)
	{
		Chunk->bModified = true;
	}
	return true;
}

// === GENERACIJA ===

FChunkGenParams AVoxelWorld::MakeChunkGenParams() const
{
	FChunkGenParams Params;
	Params.WorldSeed = WorldSeed;
	Params.NoiseOffsetX = NoiseOffsetX;
	Params.NoiseOffsetY = NoiseOffsetY;
	Params.NoiseScale = NoiseScale;
	Params.Octaves = Octaves;
	Params.SeaLevel = SeaLevel;
	Params.HeightAmplitude = HeightAmplitude;
	Params.ContinentOffsetX = ContinentOffsetX;
	Params.ContinentOffsetY = ContinentOffsetY;
	Params.ContinentNoiseScale = ContinentNoiseScale;
	Params.ContinentOctaves = ContinentOctaves;
	Params.ContinentNoiseGain = ContinentNoiseGain;
	Params.ContinentHeightCurve = ContinentHeightCurve;
	Params.ContinentHeightCurve.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X; });
	Params.OceanContinentalness = OceanContinentalness;
	Params.CoastContinentalness = CoastContinentalness;
	Params.InlandContinentalness = InlandContinentalness;
	Params.UnderwaterAmplitudeScale = UnderwaterAmplitudeScale;
	Params.ShallowWaterDepth = ShallowWaterDepth;
	Params.BiomeOffsetX = BiomeOffsetX;
	Params.BiomeOffsetY = BiomeOffsetY;
	Params.BiomeNoiseScale = BiomeNoiseScale;
	Params.MountainOffsetX = MountainOffsetX;
	Params.MountainOffsetY = MountainOffsetY;
	Params.MountainNoiseScale = MountainNoiseScale;
	Params.MountainOctaves = MountainOctaves;
	Params.MountainNoiseStart = MountainNoiseStart;
	Params.MountainNoiseFull = MountainNoiseFull;
	Params.MountainMaxLift = MountainMaxLift;
	Params.PeakBiomeLift = PeakBiomeLift;
	Params.PeakBorderOffsetX = PeakBorderOffsetX;
	Params.PeakBorderOffsetY = PeakBorderOffsetY;
	Params.PeakBorderNoiseScale = PeakBorderNoiseScale;
	Params.PeakBorderJitter = PeakBorderJitter;
	Params.StripeOffsetX = StripeOffsetX;
	Params.StripeOffsetY = StripeOffsetY;
	Params.StripeNoiseScale = StripeNoiseScale;
	Params.StripeOctaves = StripeOctaves;
	Params.StripeHalfWidth = StripeHalfWidth;
	Params.SurfaceSecondaryOffsetX = SurfaceSecondaryOffsetX;
	Params.SurfaceSecondaryOffsetY = SurfaceSecondaryOffsetY;
	Params.SurfaceSecondaryNoiseScale = SurfaceSecondaryNoiseScale;
	Params.SurfaceSecondaryOctaves = SurfaceSecondaryOctaves;
	Params.SurfaceSecondaryGain = SurfaceSecondaryGain;

	// Biomi po nacinu postavljanja: "noise" dijele biome noise jednakim
	// pragovima (redom iz JSON-a), "peaks" dobiva vrhove planina, "ocean" more, "coast" obalu
	if (Registry)
	{
		Params.NoiseBiomes.Reset();
		const int32 BiomeCount = FMath::Min(Registry->GetBiomeCount(), 256);   // indeks se sprema kao uint8
		for (int32 Index = 0; Index < BiomeCount; Index++)
		{
			const FBiomeDefinition& Biome = Registry->GetBiome(Index);
			FBiomeGenData& GenData = Params.BiomeGenData.AddDefaulted_GetRef();
			GenData.Surface = Biome.SurfaceBlock;
			GenData.Subsurface = Biome.SubsurfaceBlock;
			GenData.SubsurfaceDepth = Biome.SubsurfaceDepth;
			GenData.Stripe = Biome.StripeBlock;
			GenData.TreeDensity = Biome.TreeDensity;
			GenData.Deep = Biome.DeepBlock;
			GenData.DeepDepthRange = Biome.DeepDepthRange;
			GenData.Ceiling = Biome.CeilingBlock;
			GenData.ShallowWater = Biome.ShallowWaterBlock;

			const EBiomePlacement Placement = Biome.Placement;
			if (Placement == EBiomePlacement::Peaks)
			{
				if (Params.PeakBiome >= 0)
				{
					UE_LOG(LogVoxelWorld, Warning, TEXT("VoxelWorld: vise bioma s placement 'peaks' - koristim prvi (%s)"),
						*Registry->GetBiome(Params.PeakBiome).Name.ToString());
					continue;
				}
				Params.PeakBiome = Index;
			}
			else if (Placement == EBiomePlacement::Ocean)
			{
				if (Params.OceanBiome >= 0)
				{
					UE_LOG(LogVoxelWorld, Warning, TEXT("VoxelWorld: vise bioma s placement 'ocean' - koristim prvi (%s)"),
						*Registry->GetBiome(Params.OceanBiome).Name.ToString());
					continue;
				}
				Params.OceanBiome = Index;
			}
			else if (Placement == EBiomePlacement::Coast)
			{
				if (Params.CoastBiome >= 0)
				{
					UE_LOG(LogVoxelWorld, Warning, TEXT("VoxelWorld: vise bioma s placement 'coast' - koristim prvi (%s)"),
						*Registry->GetBiome(Params.CoastBiome).Name.ToString());
					continue;
				}
				Params.CoastBiome = Index;
			}
			else
			{
				Params.NoiseBiomes.Add((uint8)Index);
			}
		}
		if (Params.NoiseBiomes.IsEmpty())
		{
			Params.NoiseBiomes.Add(0);
		}
	}
	Params.TreeAttemptsPerChunk = TreeAttemptsPerChunk;
	Params.TreeChancePerChunk = TreeChancePerChunk;

	// Podzemlje: postavke iz Content/Data/WorldGen/Underground.json, noiseovi iz seeda
	const FUndergroundConfig Underground = FUndergroundConfig::Load();
	Params.Caves = FCaveGenerator::Build(WorldSeed, SeaLevel, Underground.Caves);

	TSharedPtr<FUndergroundGenData, ESPMode::ThreadSafe> UndergroundData = MakeShared<FUndergroundGenData, ESPMode::ThreadSafe>();
	UndergroundData->Layers = Underground.Layers;
	UndergroundData->Features = Underground.Features;
	UndergroundData->Disks = Underground.Disks;
	UndergroundData->Geodes = Underground.Geodes;
	const double GeodeAmplitude = 1.0;
	UndergroundData->GeodeNoise.Init(WorldSeed, -4, MakeArrayView(&GeodeAmplitude, 1));
	for (FOreFeature& Feature : UndergroundData->Features)
	{
		// Imena bioma -> indeksi u registryju; nakupina s nepoznatim biomom se nigdje ne pojavljuje
		for (const FName& BiomeName : Feature.BiomeNames)
		{
			int32 Found = INDEX_NONE;
			for (int32 Index = 0; Registry && Index < Registry->GetBiomeCount(); Index++)
			{
				if (Registry->GetBiome(Index).Name == BiomeName)
				{
					Found = Index;
					break;
				}
			}
			if (Found == INDEX_NONE)
			{
				UE_LOG(LogVoxelWorld, Error, TEXT("[CAVE] Underground.json: nakupina '%s' trazi nepoznat biom '%s'"),
					*Feature.Name, *BiomeName.ToString());
			}
			Feature.Biomes.Add(Found);
		}
	}
	// Stanje pupoljka geode za svaki smjer (facing), redom Direction.values(): down, up, north, south, west, east
	static const FIntVector GeodeFacings[6] = {
		FIntVector(0, 0, -1), FIntVector(0, 0, 1), FIntVector(0, -1, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0), FIntVector(1, 0, 0)
	};
	for (FGeodeFeature& Geode : UndergroundData->Geodes)
	{
		for (EBlockType Bud : Geode.InnerPlacements)
		{
			const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Bud) : nullptr;
			for (const FIntVector& Facing : GeodeFacings)
			{
				Geode.PlacementStates.Add(Def && Def->HasProperty(BlockStateProperties::Facing)
					? Def->SetValue(0, BlockStateProperties::Facing, Facing) : 0);
			}
		}
	}
	Params.Underground = UndergroundData;

	// Biljke na povrsini: Content/Data/WorldGen/Vegetation.json (Scripts/build_vegetation_config.py)
	Params.Vegetation = FVegetationGenerator::Build(Registry);

	// Showcase red za chunk (0,0) - po jedan blok svake definicije,
	// sortirano po enum vrijednosti (TMap redoslijed nije garantiran)
	if (Registry)
	{
		TArray<FBlockDefinition> Definitions;
		Registry->GetBlocks().GetAll().GenerateValueArray(Definitions);
		Definitions.Sort([](const FBlockDefinition& A, const FBlockDefinition& B)
		{
			return (uint16)A.BlockType < (uint16)B.BlockType;
		});
		for (const FBlockDefinition& Def : Definitions)
		{
			// Zidni blok ne moze stajati sam u redu: ide na stup iza redova
			// Na stupu je samo prva zidna baklja (obicna); bakrena stoji u redu kao stojeca
			if (Def.Behavior == EBlockBehavior::WallTorch && Params.ShowcaseWallBlock != EBlockType::Air)
			{
				continue;
			}
			if (Def.Behavior == EBlockBehavior::WallTorch)
			{
				static const FIntVector Sides[4] = {
					FIntVector(1, 0, 0), FIntVector(-1, 0, 0), FIntVector(0, 1, 0), FIntVector(0, -1, 0)
				};
				Params.ShowcaseWallBlock = Def.BlockType;
				for (int32 Side = 0; Side < 4; Side++)
				{
					Params.ShowcaseWallStates[Side] = Def.SetValue(0, BlockStateProperties::Facing, Sides[Side]);
				}
				continue;
			}
			// Ostali zidni blokovi (redstone baklja, znakovi) u redu ne bi imali oslonac
			// Zidna glava ne bi pala, ali u redu bi lebdjela bez zida
			if (Def.Behavior == EBlockBehavior::RedstoneWallTorch || Def.Behavior == EBlockBehavior::WallSign
				|| Def.Behavior == EBlockBehavior::WallHangingSign || Def.Behavior == EBlockBehavior::WallSkull)
			{
				continue;
			}
			Params.ShowcaseBlocks.Add(Def.BlockType);

			// Redovi izlozbe su sjeverno od mjesta na kojem igrac pocinje, pa pec, skrinja i bacva gledaju na jug, prema njemu.
			// Lisce u izlozbi nema debla, pa je postavljeno kao da ga je postavio igrac (ne trune)
			// Polica gleda prema igracu, a ukrasna posuda kao da ju je postavio igrac koji gleda na sjever
			Params.ShowcaseStates.Add(Def.Behavior == EBlockBehavior::Furnace || Def.Behavior == EBlockBehavior::Chest || Def.Behavior == EBlockBehavior::Barrel
				|| Def.Behavior == EBlockBehavior::Shelf
				? Def.SetValue(0, BlockStateProperties::Facing, FIntVector(0, 1, 0))
				: Def.Behavior == EBlockBehavior::DecoratedPot ? Def.SetValue(0, BlockStateProperties::Facing, FIntVector(0, -1, 0))
				: Def.Behavior == EBlockBehavior::Skull ? Def.SetValue(0, BlockStateProperties::Rotation, 8)
				: Def.Behavior == EBlockBehavior::Leaves ? Def.SetValue(0, BlockStateProperties::Persistent, true)
				: 0);
		}

		// Lisce stabala: stanje za svaku udaljenost do debla (hrast i breza imaju ista svojstva)
		if (const FBlockDefinition* Leaves = Registry->GetBlockDefinition(EBlockType::OakLeaves))
		{
			for (int32 Distance = 1; Distance <= 7; Distance++)
			{
				Params.LeafDistanceStates[Distance] = Leaves->SetValue(0, BlockStateProperties::Distance, Distance);
			}
		}
	}

	return Params;
}

void AVoxelWorld::GenerateWorld()
{
	// Provjeri je li registry dostupan
	if (!Registry)
	{
		UE_LOG(LogVoxelWorld, Error, TEXT("VoxelWorld: BlockRegistry not found!"));
		return;
	}

	// Profil visine (krivulja kontinenata +- amplituda + planine) mora stati u WorldMinZ..WorldMaxZ
	float CurveMin = 0.f;
	float CurveMax = 0.f;
	for (int32 i = 0; i < ContinentHeightCurve.Num(); i++)
	{
		CurveMin = i == 0 ? ContinentHeightCurve[i].Y : FMath::Min(CurveMin, ContinentHeightCurve[i].Y);
		CurveMax = i == 0 ? ContinentHeightCurve[i].Y : FMath::Max(CurveMax, ContinentHeightCurve[i].Y);
	}
	if (SeaLevel + CurveMax + HeightAmplitude + MountainMaxLift + 8 > WorldMaxZ + 1)
	{
		UE_LOG(LogVoxelWorld, Warning, TEXT("VoxelWorld: SeaLevel=%d + kopno %.0f + amplituda %d + planine %.0f ostavlja premalo zraka do stropa %d (stabla trebaju ~8)"),
			SeaLevel, CurveMax, HeightAmplitude, MountainMaxLift, WorldMaxZ + 1);
	}
	if (SeaLevel + CurveMin - HeightAmplitude < WorldMinZ)
	{
		UE_LOG(LogVoxelWorld, Warning, TEXT("VoxelWorld: SeaLevel=%d + dno oceana %.0f - amplituda %d pada ispod dna svijeta %d"),
			SeaLevel, CurveMin, HeightAmplitude, WorldMinZ);
	}

	// === [PERF] Početak mjerenja - vidi Docs/PLAN_UbrzanjePokretanja.md, sekcija 2 ===
	UE_LOG(LogVoxelWorld, Warning, TEXT("[PERF] ================================================"));
	UE_LOG(LogVoxelWorld, Warning, TEXT("[PERF] GenerateWorld  seed=%d, SeaLevel=%d, amplituda +/-%d, WorldHeight=%d, VisualRadius=%d (data %d, unload %d)"),
		WorldSeed, SeaLevel, HeightAmplitude, WorldHeight, VisualRadius, Streamer->GetDataRadius(), Streamer->GetUnloadRadius());

	const double T0 = FPlatformTime::Seconds();

	EnsureNavMeshStepHeight();

	// --- Faza 1: assets (fiksni trosak, NE skalira s velicinom svijeta) ---
	// Razrijesi mesh/materijale JEDNOM i spremi u cache - petlje ispod koriste gotove pointere
	BuildBlockAssetCache();

	const double T1 = FPlatformTime::Seconds();

	// Seed odreduje pomak uzorkovanja noisea; globalni RandInit ostaje SAMO za
	// spawn mobova (stabla su presla na deterministicki chunk stream).
	FMath::RandInit(WorldSeed);
	const FRandomStream NoiseSeedStream(WorldSeed);
	NoiseOffsetX = NoiseSeedStream.FRandRange(-100000.f, 100000.f);
	NoiseOffsetY = NoiseSeedStream.FRandRange(-100000.f, 100000.f);
	BiomeOffsetX = NoiseSeedStream.FRandRange(-100000.f, 100000.f);
	BiomeOffsetY = NoiseSeedStream.FRandRange(-100000.f, 100000.f);
	MountainOffsetX = NoiseSeedStream.FRandRange(-100000.f, 100000.f);
	MountainOffsetY = NoiseSeedStream.FRandRange(-100000.f, 100000.f);
	StripeOffsetX = NoiseSeedStream.FRandRange(-100000.f, 100000.f);
	StripeOffsetY = NoiseSeedStream.FRandRange(-100000.f, 100000.f);
	PeakBorderOffsetX = NoiseSeedStream.FRandRange(-100000.f, 100000.f);
	PeakBorderOffsetY = NoiseSeedStream.FRandRange(-100000.f, 100000.f);
	ContinentOffsetX = NoiseSeedStream.FRandRange(-100000.f, 100000.f);
	ContinentOffsetY = NoiseSeedStream.FRandRange(-100000.f, 100000.f);
	SurfaceSecondaryOffsetX = NoiseSeedStream.FRandRange(-100000.f, 100000.f);
	SurfaceSecondaryOffsetY = NoiseSeedStream.FRandRange(-100000.f, 100000.f);

	// Snapshot parametara NAKON postavljanja offseta - streaming ga koristi do kraja igre
	ChunkMap->SetGenParams(MakeChunkGenParams());
	Water->Init(*ChunkMap, SeaLevel);
	LogBiomeDiagnostics();

	// --- Faza 2: bootstrap spawn podrucja (sinkrono - igrac ne smije propasti) ---
	// Centar je PlayerStart iz levele; podaci se generiraju prsten sire od
	// vizuala da je exposure na rubu bootstrapa tocan (data ring princip).
	FIntVector SpawnGrid(ChunkSize / 2, ChunkSize / 2, 0);
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		SpawnGrid = WorldToGrid(It->GetActorLocation());
		break;
	}
	// PlayerStart u oceanu: kao Minecraft, igrac krece s najblizeg kopna
	bSpawnMovedToLand = false;
	if (!IsLandColumn(SpawnGrid.X, SpawnGrid.Y))
	{
		FIntPoint Land;
		if (FindNearestLandColumn(FIntPoint(SpawnGrid.X, SpawnGrid.Y), Land))
		{
			UE_LOG(LogVoxelWorld, Warning, TEXT("[BIOME] spawn (%d,%d) je u oceanu (Z=%d) -> najblize kopno (%d,%d) Z=%d"),
				SpawnGrid.X, SpawnGrid.Y, GetTerrainHeightAt(SpawnGrid.X, SpawnGrid.Y),
				Land.X, Land.Y, GetTerrainHeightAt(Land.X, Land.Y));
			SpawnGrid = FIntVector(Land.X, Land.Y, SpawnGrid.Z);
			SpawnLandColumn = Land;
			bSpawnMovedToLand = true;
		}
		else
		{
			UE_LOG(LogVoxelWorld, Warning, TEXT("[BIOME] spawn (%d,%d) je u oceanu, a kopna nema unutar +-1024 - ostajem"),
				SpawnGrid.X, SpawnGrid.Y);
		}
	}
	// Spawn nad ulazom u spilju: igrac bi propao u rupu, pa krece s najblizeg cijelog tla
	if (IsLandColumn(SpawnGrid.X, SpawnGrid.Y) && !IsOpenGroundColumn(SpawnGrid.X, SpawnGrid.Y))
	{
		bool bFound = false;
		for (int32 Radius = 1; Radius <= 24 && !bFound; Radius++)
		{
			for (int32 DY = -Radius; DY <= Radius && !bFound; DY++)
			{
				for (int32 DX = -Radius; DX <= Radius && !bFound; DX++)
				{
					// Samo rub kvadrata - unutrasnjost su pregledali manji radijusi
					if (FMath::Max(FMath::Abs(DX), FMath::Abs(DY)) == Radius
						&& IsOpenGroundColumn(SpawnGrid.X + DX, SpawnGrid.Y + DY))
					{
						UE_LOG(LogVoxelWorld, Warning, TEXT("[CAVE] spawn (%d,%d) je nad ulazom u spilju -> najblize cijelo tlo (%d,%d)"),
							SpawnGrid.X, SpawnGrid.Y, SpawnGrid.X + DX, SpawnGrid.Y + DY);
						SpawnGrid = FIntVector(SpawnGrid.X + DX, SpawnGrid.Y + DY, SpawnGrid.Z);
						SpawnLandColumn = FIntPoint(SpawnGrid.X, SpawnGrid.Y);
						bSpawnMovedToLand = true;
						bFound = true;
					}
				}
			}
		}
	}
	SpawnCenterChunk = GridToChunk(SpawnGrid);

	for (int32 DY = -BootstrapRadius - 1; DY <= BootstrapRadius + 1; DY++)
	{
		for (int32 DX = -BootstrapRadius - 1; DX <= BootstrapRadius + 1; DX++)
		{
			LoadChunkData(SpawnCenterChunk + FIntPoint(DX, DY));
		}
	}

	const double T2 = FPlatformTime::Seconds();
	UE_LOG(LogVoxelWorld, Warning, TEXT("[PERF] 2/4 Podaci     %8.1f ms   %d chunkova (bootstrap oko chunka (%d,%d))"),
		(T2 - T1) * 1000.0, ChunkMap->Num(), SpawnCenterChunk.X, SpawnCenterChunk.Y);

	// --- Faza 3: vizuali bootstrap podrucja ---
	for (int32 DY = -BootstrapRadius; DY <= BootstrapRadius; DY++)
	{
		for (int32 DX = -BootstrapRadius; DX <= BootstrapRadius; DX++)
		{
			if (FVoxelChunk* Chunk = FindChunk(SpawnCenterChunk + FIntPoint(DX, DY)))
			{
				ApplyChunkVisuals(*Chunk);
			}
		}
	}

	const double T3 = FPlatformTime::Seconds();
	int32 TotalInstances = 0;
	for (const TPair<FIntPoint, TUniquePtr<FVoxelChunk>>& Pair : *ChunkMap)
	{
		TotalInstances += Renderer->CountInstances(Pair.Key, true, true);
	}
	UE_LOG(LogVoxelWorld, Warning, TEXT("[PERF] 3/4 Vizuali    %8.1f ms   %6d instanci"),
		(T3 - T2) * 1000.0, TotalInstances);
	Water->LogDiagnostics([this](const FIntPoint& Coord) { return Renderer->HasVisuals(Coord); });

	// Drugi ispis: dio stupaca sad cita biom spremljen u ucitanim chunkovima - CRC mora ostati isti
	LogBiomeDiagnostics();

	// --- Faza 4: mobovi (oko spawna - dalje od toga zive buduci per-chunk spawn, vidi BACKLOG) ---
	SpawnEnemies();
	SpawnMobs();
	SpawnShowcaseItems();

	const double T4 = FPlatformTime::Seconds();
	UE_LOG(LogVoxelWorld, Warning, TEXT("[PERF] 4/4 Mobovi     %8.1f ms"), (T4 - T3) * 1000.0);

	// --- Sazetak ---
	const double AssetMs = (T1 - T0) * 1000.0;
	const double TotalMs = (T4 - T0) * 1000.0;
	UE_LOG(LogVoxelWorld, Warning, TEXT("[PERF] ------------------------------------------------"));
	UE_LOG(LogVoxelWorld, Warning, TEXT("[PERF] UKUPNO        %8.1f ms   (%d chunkova, %d instanci; ostatak puni streaming)"),
		TotalMs, ChunkMap->Num(), TotalInstances);
	UE_LOG(LogVoxelWorld, Warning, TEXT("[PERF]   fiksni (assets)      %8.1f ms  (%.0f%%)"),
		AssetMs, TotalMs > 0.0 ? AssetMs / TotalMs * 100.0 : 0.0);
	UE_LOG(LogVoxelWorld, Warning, TEXT("[PERF] ================================================"));

	// Streaming petlja - puni svijet oko igraca do punih radijusa i dalje ga odrzava
	GetWorld()->GetTimerManager().SetTimer(
		StreamingTimerHandle,
		this,
		&AVoxelWorld::UpdateStreaming,
		StreamingIntervalSeconds,
		true // Looping
	);

	// Soak validacija (headless): -VoxelSoakTest teleportira igraca u hopovima
	// pa natrag i provjerava da regeneracija daje bit-identicne chunkove
	bSoakTest = FParse::Param(FCommandLine::Get(), TEXT("VoxelSoakTest"));
	if (bSoakTest)
	{
		// Iskopaj jedan blok na spawnu - na kraju testa (nakon unload + reload
		// spawn podrucja) mora i dalje biti Air (retained-modified put)
		const FIntVector Base = ChunkOrigin(SpawnCenterChunk);
		SoakDigPos = FIntVector(Base.X + 3, Base.Y + 3, GetGroundHeightAt(Base.X + 3, Base.Y + 3));
		DestroyBlockAt(SoakDigPos);
		UE_LOG(LogVoxelWorld, Warning, TEXT("[SOAK] pokrecem soak test (hop svakih 12 s); iskopan blok na (%d,%d,%d)"),
			SoakDigPos.X, SoakDigPos.Y, SoakDigPos.Z);
		GetWorld()->GetTimerManager().SetTimer(
			SoakTimerHandle, this, &AVoxelWorld::SoakTestHop, 12.0f, true);
	}
}

// === SOAK VALIDACIJA ===

void AVoxelWorld::SoakVerifyChunkData(const FVoxelChunk& Chunk)
{
	if (!bSoakTest || Chunk.bModified)
	{
		return;
	}

	const uint32 Crc = FCrc::MemCrc32(Chunk.Blocks.GetData(), Chunk.Blocks.Num() * sizeof(EBlockType));
	if (const uint32* Known = SoakChunkHashes.Find(Chunk.Coord))
	{
		if (*Known == Crc)
		{
			SoakRehashOk++;
		}
		else
		{
			SoakRehashFail++;
			UE_LOG(LogVoxelWorld, Error, TEXT("[SOAK] DETERMINIZAM FAIL: chunk (%d,%d) regeneriran s drugim sadrzajem (crc %08x != %08x)"),
				Chunk.Coord.X, Chunk.Coord.Y, Crc, *Known);
		}
	}
	else
	{
		SoakChunkHashes.Add(Chunk.Coord, Crc);
	}
}

void AVoxelWorld::SoakTestHop()
{
	APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!Player)
	{
		return;
	}

	// Stanje oko prethodnog hopa (12 s je dovoljno da se vizuali izgrade)
	Water->LogDiagnostics([this](const FIntPoint& Coord) { return Renderer->HasVisuals(Coord); });

	SoakHop++;

	if (SoakHop > 5)
	{
		// Iskopani blok je preizivio unload spawn chunka i regeneraciju?
		const bool bRetainedOk = GetBlockTypeAt(SoakDigPos) == EBlockType::Air;
		UE_LOG(LogVoxelWorld, Warning, TEXT("[SOAK] RETAINED %s: iskopani blok (%d,%d,%d) je %s"),
			bRetainedOk ? TEXT("OK") : TEXT("FAIL"),
			SoakDigPos.X, SoakDigPos.Y, SoakDigPos.Z, bRetainedOk ? TEXT("Air") : TEXT("regeneriran!"));
		UE_LOG(LogVoxelWorld, Warning, TEXT("[PERF] najsporiji vizual chunka u streamingu: %.2f ms, chunk (%d,%d), %d instanci (budzet %.1f ms)"),
			Streamer->MaxApplyMs, Streamer->MaxApplyCoord.X, Streamer->MaxApplyCoord.Y, Streamer->MaxApplyInstances, ChunkApplyBudgetMs);
		UE_LOG(LogVoxelWorld, Warning, TEXT("[PERF] vizuali u streamingu: %d chunkova, prosjek %.2f ms i %d instanci po chunku, sporijih od %.0f ms: %d"),
			Streamer->ApplyCount, Streamer->ApplyCount > 0 ? Streamer->ApplyMsTotal / Streamer->ApplyCount : 0.0,
			Streamer->ApplyCount > 0 ? (int32)(Streamer->ApplyInstancesTotal / Streamer->ApplyCount) : 0, FVoxelChunkStreamer::SlowApplyMs,
			Streamer->ApplySlowCount);
		UE_LOG(LogVoxelWorld, Warning, TEXT("[PERF] vizuali podzemlja: izgradeno %d odsjecaka (prosjek %.2f ms, najsporiji %.2f ms), uklonjeno %d"),
			Renderer->DeepSectionBuildCount,
			Renderer->DeepSectionBuildCount > 0 ? Renderer->DeepSectionBuildMsTotal / Renderer->DeepSectionBuildCount : 0.0,
			Renderer->DeepSectionBuildMsMax, Renderer->DeepSectionRemoveCount);
		UE_LOG(LogVoxelWorld, Warning, TEXT("[SOAK] GOTOVO: rehash OK=%d, FAIL=%d, hashirano %d chunkova, ucitano %d, zadrzano %d"),
			SoakRehashOk, SoakRehashFail, SoakChunkHashes.Num(), ChunkMap->Num(), ChunkMap->NumRetained());
		GetWorld()->GetTimerManager().ClearTimer(SoakTimerHandle);
		return;
	}

	// Hop 1: istok; hop 2: NEGATIVNE koordinate (floor-division test!); hop 3:
	// daleki istok; hop 4: najblizi vrh planine (streaming visokih chunkova);
	// hop 5: povratak na start (retained + rehash provjera)
	const FIntVector Base = ChunkOrigin(SpawnCenterChunk) + FIntVector(ChunkSize / 2, ChunkSize / 2, 0);
	int32 GX = Base.X;
	int32 GY = Base.Y;
	switch (SoakHop)
	{
	case 1: GX += 10 * ChunkSize; break;
	case 2: GX -= 12 * ChunkSize; GY -= 12 * ChunkSize; break;
	case 3: GX += 24 * ChunkSize; break;
	case 4:
	{
		FIntPoint Peak;
		if (FindNearestBiomeColumn(ChunkMap->GetGenParams().PeakBiome, Peak))
		{
			GX = Peak.X;
			GY = Peak.Y;
		}
		break;
	}
	default: break;
	}
	const int32 GZ = GetGroundHeightAt(GX, GY) + 3;

	Player->SetActorLocation(GridToWorld(GX, GY, GZ) + FVector(50.f, 50.f, 0.f),
		false, nullptr, ETeleportType::TeleportPhysics);
	UE_LOG(LogVoxelWorld, Warning, TEXT("[SOAK] hop %d -> grid (%d,%d,%d), ucitano %d chunkova"),
		SoakHop, GX, GY, GZ, ChunkMap->Num());

	// Teren se async generira ispod igraca koji vec pada - za 1 s ga vrati na povrsinu
	GetWorld()->GetTimerManager().SetTimer(
		SoakSnapTimerHandle, this, &AVoxelWorld::SoakSnapPlayerToGround, 1.0f, false);
}

void AVoxelWorld::SoakSnapPlayerToGround()
{
	APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!Player)
	{
		return;
	}

	const FIntVector Grid = WorldToGrid(Player->GetActorLocation());
	const int32 GZ = GetGroundHeightAt(Grid.X, Grid.Y) + 2;
	Player->SetActorLocation(GridToWorld(Grid.X, Grid.Y, GZ) + FVector(50.f, 50.f, 0.f),
		false, nullptr, ETeleportType::TeleportPhysics);
	if (UPawnMovementComponent* Movement = Player->GetMovementComponent())
	{
		Movement->Velocity = FVector::ZeroVector;
	}
}

// === STREAMING ===

FIntVector AVoxelWorld::WorldToGrid(const FVector& WorldPos) const
{
	// GridToWorld je srediste celije (kocka centrirana na pivotu), pa celija k pokriva
	// k - 0.5 .. k + 0.5 blokova od ishodista
	const FVector Rel = (WorldPos - GetActorLocation()) / BlockSize;
	return FIntVector(FMath::FloorToInt(Rel.X + 0.5), FMath::FloorToInt(Rel.Y + 0.5), FMath::FloorToInt(Rel.Z + 0.5));
}

FVoxelChunk& AVoxelWorld::LoadChunkData(const FIntPoint& Coord)
{
	bool bCreated = false;
	FVoxelChunk& Chunk = ChunkMap->LoadSync(Coord, bCreated);
	if (bCreated)
	{
		SoakVerifyChunkData(Chunk);
		LightEngine->InitChunk(Chunk);
	}
	return Chunk;
}

void AVoxelWorld::DrainCompletedChunkData()
{
	ChunkMap->DrainCompleted([this](FVoxelChunk& Chunk, double GenMs)
	{
		SoakVerifyChunkData(Chunk);
		LightEngine->InitChunk(Chunk);
		UE_LOG(LogVoxelWorld, Verbose, TEXT("[PERF] Chunk (%d,%d) gen=%.2fms (worker)"), Chunk.Coord.X, Chunk.Coord.Y, GenMs);
	});
}

void AVoxelWorld::UnloadChunk(const FIntPoint& Coord)
{
	FVoxelChunk* Chunk = FindChunk(Coord);
	if (!Chunk)
	{
		return;
	}

	// Promovirani actor u chunku koji nestaje - unisti bez dropa (fokus je ionako daleko)
	for (auto It = Blocks.CreateIterator(); It; ++It)
	{
		if (GridToChunk(It.Key()) == Coord)
		{
			if (It.Value())
			{
				It.Value()->Destroy();
			}
			It.RemoveCurrent();
		}
	}

	if (CrackComponent)
	{
		CrackComponent->ClearCracksInChunk(Coord);
	}
	UnloadBlockEntitiesInChunk(Coord);

	Water->RemoveChunk(Coord);

	Renderer->RemoveChunk(Coord);

	BlockTicks->StashChunk(Coord, GetGameTime());

	ChunkMap->Unload(Coord);
}

void AVoxelWorld::UpdateStreaming()
{
	FScopedPerfMs PerfTimer(PerfRecorder.Current().StreamingMs);
	APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!Player)
	{
		return;
	}

	if (!bPlayerPlacedOnSurface)
	{
		bPlayerPlacedOnSurface = true;
		if (bSpawnMovedToLand)
		{
			// Bootstrap je generiran oko kopna, a ne oko PlayerStarta u oceanu
			Player->SetActorLocation(GridToWorld(SpawnLandColumn.X, SpawnLandColumn.Y,
				GetGroundHeightAt(SpawnLandColumn.X, SpawnLandColumn.Y) + 2) + FVector(50.f, 50.f, 0.f),
				false, nullptr, ETeleportType::TeleportPhysics);
		}
		const FIntVector Grid = WorldToGrid(Player->GetActorLocation());
		const int32 SurfaceZ = GetGroundHeightAt(Grid.X, Grid.Y);
		if (Grid.Z <= SurfaceZ)
		{
			Player->SetActorLocation(GridToWorld(Grid.X, Grid.Y, SurfaceZ + 2) + FVector(50.f, 50.f, 0.f),
				false, nullptr, ETeleportType::TeleportPhysics);
			UE_LOG(LogVoxelWorld, Warning, TEXT("[BIOME] spawn (%d,%d) je ispod povrsine Z=%d - igrac podignut na povrsinu"),
				Grid.X, Grid.Y, SurfaceZ);
		}
	}

	const FIntPoint PlayerChunk = GridToChunk(WorldToGrid(Player->GetActorLocation()));
	const bool bChunkChanged = !bHasLastPlayerChunk || PlayerChunk != LastPlayerChunk;

	// 0. Preuzmi gotove worker rezultate (Generating -> DataReady)
	DrainCompletedChunkData();

	// 1. Unload svega iza histereze
	TArray<FIntPoint> ToUnload;
	Streamer->CollectUnload(*ChunkMap, PlayerChunk, ToUnload);
	for (const FIntPoint& Coord : ToUnload)
	{
		UnloadChunk(Coord);
	}
	const int32 Unloaded = ToUnload.Num();

	// 2. Mobovi bez tla ispod sebe bi propali kroz svijet
	DespawnFarCreatures(PlayerChunk);

	// 3. Nav prostor prati igraca (samo na promjeni chunka)
	if (bChunkChanged)
	{
		UpdateNavBoundsVolume(PlayerChunk);
	}

	// 4. Data ring: zahtjevi za sve chunkove unutar DataRadius. Generacija ide
	// na worker (plan 3.4); iznimka su sacuvani izmijenjeni chunkovi - njihov
	// povratak je samo premjestanje arraya pa ide sinkrono.
	TArray<FIntPoint> Missing;
	Streamer->CollectMissingData(*ChunkMap, PlayerChunk, Missing);
	for (const FIntPoint& Coord : Missing)
	{
		if (ChunkMap->IsRetained(Coord))
		{
			LoadChunkData(Coord);
		}
		else
		{
			ChunkMap->RequestAsync(Coord);
		}
	}

	// 5. Visual ring gradi Tick svaki frame (ApplyPendingChunkVisuals): uz
	// samo ovaj timer stizalo je ~8 chunkova/s, a sprint-let treba ~18/s
	const int32 Applied = Streamer->AppliedSinceLog;
	Streamer->AppliedSinceLog = 0;

	if (Unloaded > 0 || Applied > 0)
	{
		UE_LOG(LogVoxelWorld, Log, TEXT("VoxelWorld streaming: igrac u chunku (%d,%d), +%d vizuala, -%d unload, %d ucitano (%d zadrzano)"),
			PlayerChunk.X, PlayerChunk.Y, Applied, Unloaded, ChunkMap->Num(), ChunkMap->NumRetained());
	}

	LastPlayerChunk = PlayerChunk;
	bHasLastPlayerChunk = true;
}

void AVoxelWorld::ApplyPendingChunkVisuals()
{
	APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!Player || !bHasLastPlayerChunk)
	{
		return;
	}
	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntPoint PlayerChunk = GridToChunk(PlayerGrid);
	const double BudgetEnd = FPlatformTime::Seconds() + ChunkApplyBudgetMs / 1000.0;

	// Podzemlje tik uz igraca ide prvo: bez njega bi igrac koji ulazi u spilju
	// propao kroz zidove koji jos nemaju koliziju
	Renderer->UpdateDeepSections(PlayerGrid, BudgetEnd, 1);

	// Izgradnja instanci je skupa (~4 ms/chunk) pa ide s vremenskim budzetom
	// po frameu, najblizi chunkovi prvi. Uvjet su podaci sva 4 bocna susjeda -
	// inace bi exposure na rubu vidio Air i ostavio trajno visak instanci na granici.
	TArray<FIntPoint> PendingVisuals;
	Streamer->CollectPendingVisuals(*ChunkMap, [this](const FIntPoint& Coord) { return Renderer->HasVisuals(Coord); },
		PlayerChunk, PendingVisuals);

	for (const FIntPoint& Coord : PendingVisuals)
	{
		const double ApplyStart = FPlatformTime::Seconds();
		ApplyChunkVisuals(*FindChunk(Coord));
		const double ApplyMs = (FPlatformTime::Seconds() - ApplyStart) * 1000.0;
		const int32 ChunkInstances = Renderer->CountInstances(Coord, true, false);
		Streamer->RecordApply(Coord, ApplyMs, ChunkInstances);
		if (PerfRecorder.IsRecording())
		{
			PerfRecorder.Current().ChunksApplied++;
			PerfRecorder.AddEvent(TEXT("vizual"), FString::Printf(TEXT("chunk (%d,%d) %.2f ms %d instanci"),
				Coord.X, Coord.Y, ApplyMs, ChunkInstances));
		}
		if (FPlatformTime::Seconds() >= BudgetEnd)
		{
			break;
		}
	}

	// Ostatak podzemlja u radijusu, ako je od budzeta ista ostalo
	Renderer->UpdateDeepSections(PlayerGrid, BudgetEnd, UndergroundVisualRadius);
}

bool AVoxelWorld::HasBlockInstance(FIntVector Pos) const
{
	return Renderer->HasInstance(Pos);
}

void AVoxelWorld::DespawnFarCreatures(const FIntPoint& PlayerChunk)
{
	int32 Despawned = 0;
	for (TActorIterator<ACreatureBase> It(GetWorld()); It; ++It)
	{
		// Igracev pawn nije ACreatureBase pa ovdje prolaze samo mobovi
		const FIntPoint CreatureChunk = GridToChunk(WorldToGrid(It->GetActorLocation()));
		if (ChunkDistance(CreatureChunk, PlayerChunk) > Streamer->GetUnloadRadius())
		{
			It->Destroy();
			Despawned++;
		}
	}

	if (Despawned > 0)
	{
		UE_LOG(LogVoxelWorld, Log, TEXT("VoxelWorld streaming: despawnano %d mobova izvan radijusa"), Despawned);
	}
}

void AVoxelWorld::UpdateNavBoundsVolume(const FIntPoint& PlayerChunk)
{
	if (!bNavBoundsVolumeSearched)
	{
		bNavBoundsVolumeSearched = true;
		for (TActorIterator<ANavMeshBoundsVolume> It(GetWorld()); It; ++It)
		{
			NavBoundsVolume = *It;
			// Brush actor je Static - bez ovoga SetActorLocation tiho ne radi
			if (USceneComponent* Root = It->GetRootComponent())
			{
				Root->SetMobility(EComponentMobility::Movable);
			}
			break;
		}
		if (!NavBoundsVolume.IsValid())
		{
			UE_LOG(LogVoxelWorld, Warning, TEXT("VoxelWorld: NavMeshBoundsVolume nije naden - navmesh nece pratiti igraca"));
		}
		else
		{
			const FBox Bounds = NavBoundsVolume->GetComponentsBoundingBox(true);
			UE_LOG(LogVoxelWorld, Warning, TEXT("[BIOME] NavMesh volumen pokriva Z %.0f..%.0f (grid %d..%d)"),
				Bounds.Min.Z, Bounds.Max.Z, WorldToGrid(Bounds.Min).Z, WorldToGrid(Bounds.Max).Z);
		}
	}

	ANavMeshBoundsVolume* Volume = NavBoundsVolume.Get();
	if (!Volume)
	{
		return;
	}

	const FIntVector Center = ChunkOrigin(PlayerChunk) + FIntVector(ChunkSize / 2, ChunkSize / 2, 0);
	FVector NewLocation = GridToWorld(Center.X, Center.Y, 0);
	NewLocation.Z = Volume->GetActorLocation().Z;   // visinu odreduje levela
	Volume->SetActorLocation(NewLocation);

	// Sam SetActorLocation ne obavjestava nav sustav da se adresabilni prostor pomaknuo
	if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		NavSys->OnNavigationBoundsUpdated(Volume);
	}
}

void AVoxelWorld::ApplyChunkVisuals(FVoxelChunk& Chunk)
{
	if (Chunk.State == EChunkState::Generating)
	{
		UE_LOG(LogVoxelWorld, Error, TEXT("ApplyChunkVisuals: chunk (%d,%d) jos nema podatke"), Chunk.Coord.X, Chunk.Coord.Y);
		return;
	}
	if (Renderer->HasVisuals(Chunk.Coord))
	{
		Chunk.State = EChunkState::Applied;
		return;
	}

	Renderer->BuildChunk(Chunk);
	Water->BuildChunk(Chunk);

	Chunk.State = EChunkState::Applied;
	MarkBlockEntityDisplaysInChunk(Chunk.Coord);
}

bool AVoxelWorld::FindNearestSeaColumn(const FIntPoint& Center, int32 MinDepth, FIntPoint& OutColumn) const
{
	constexpr int32 SearchHalf = 512;
	constexpr int32 Step = 4;
	int64 BestDistSq = TNumericLimits<int64>::Max();
	for (int32 DY = -SearchHalf; DY <= SearchHalf; DY += Step)
	{
		for (int32 DX = -SearchHalf; DX <= SearchHalf; DX += Step)
		{
			const int64 DistSq = (int64)DX * DX + (int64)DY * DY;
			if (DistSq < BestDistSq && GetTerrainHeightAt(Center.X + DX, Center.Y + DY) <= SeaLevel - MinDepth)
			{
				BestDistSq = DistSq;
				OutColumn = FIntPoint(Center.X + DX, Center.Y + DY);
			}
		}
	}
	return BestDistSq != TNumericLimits<int64>::Max();
}

void AVoxelWorld::EnsureNavMeshStepHeight() const
{
	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!NavSys)
	{
		return;
	}

	ARecastNavMesh* RecastNavMesh = Cast<ARecastNavMesh>(NavSys->GetDefaultNavDataInstance());
	if (!RecastNavMesh)
	{
		return;
	}

	const float RequiredStepHeight = BlockSize + 10.0f;
	if (RecastNavMesh->GetAgentMaxStepHeight(ENavigationDataResolution::Default) < RequiredStepHeight)
	{
		RecastNavMesh->SetAgentMaxStepHeight(ENavigationDataResolution::Default, RequiredStepHeight);

		// SetAgentMaxStepHeight sam po sebi NE utjece na vec izgradjeni generator -
		// FRecastNavMeshGenerator::Init() svoju kopiju (walkableClimb) snimi JEDNOM
		// pri konstrukciji, prije nego ovaj kod uopce stigne promijeniti postavku.
		// Rekonstrukcija generatora tjera ga da ponovno procita novu vrijednost.
		RecastNavMesh->ConditionalConstructGenerator();

		UE_LOG(LogVoxelWorld, Log, TEXT("VoxelWorld: NavMesh AgentMaxStepHeight -> %.1f (BlockSize=%.1f), generator rekonstruiran"), RequiredStepHeight, BlockSize);
	}
}

bool AVoxelWorld::IsBlockExposed(FIntVector Pos) const
{
	static const FIntVector Neighbors[6] = {
		FIntVector(1, 0, 0), FIntVector(-1, 0, 0),
		FIntVector(0, 1, 0), FIntVector(0, -1, 0),
		FIntVector(0, 0, 1), FIntVector(0, 0, -1)
	};

	for (const FIntVector& Offset : Neighbors)
	{
		const FIntVector N = Pos + Offset;

		// Donju stranu svijeta (ispod WorldMinZ) nitko ne vidi - tretiraj kao
		// cvrsto. Bocne strane prema neucitanom chunku se racunaju kao izlozene
		// (GetBlockTypeAt vraca Air) - data ring u fazi 2 garantira da
		// vizualni chunkovi uvijek imaju susjede s pravim podacima.
		if (N.Z < WorldMinZ)
		{
			continue;
		}

		// Blok koji nije puna kocka (zrak, baklja) ne sakriva stranicu
		if (!IsFullCube(GetBlockTypeAt(N)))
		{
			return true;
		}
	}

	return false;
}

FBox AVoxelWorld::GetBlockOutlineBox(EBlockType Type, uint16 State)
{
	// Blok s vlastitim obrisom (baklja): obris je zadan za stanje bez zakreta,
	// a polozaj stanja ga zakrece i pomice (gumb na zidu, gornja ploca)
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	// Obris stanja bloka slozenog iz dijelova (latice, lisaj): Minecraftov getShape, ne kutija oko modela
	if (Def && Def->StateShapes.IsValidIndex(State) && Def->StateShapes[State].IsValid)
	{
		return FBox(Def->StateShapes[State].Min * BlockSize, Def->StateShapes[State].Max * BlockSize);
	}
	if (Def && Def->Models.Num() > 0)
	{
		return GetModelShape(*Def, Def->GetStateModel(State)).TransformBy(Def->GetStateTransform(State, BlockSize));
	}

	// Mesh je izvor istine o tome gdje blok vizualno pocinje i gdje zavrsava:
	// i ISM instanca i promovirani actor stoje na GridToWorld(Pos), pa su
	// bounds mesha u lokalnom prostoru upravo kutija koju treba obrubiti.
	BuildBlockAssetCache();
	if (const UStaticMesh* Mesh = GetModelMesh(Type, GetVisualKey(Type, State).Model))
	{
		// Izmjereno za /Engine/BasicShapes/Cube: min (-50,-50,-50),
		// max (50,50,50) - kocka je centrirana na pivotu.
		const FBox Bounds = Mesh->GetBoundingBox();
		return Def && Def->StateTransform.Num() > 0 ? Bounds.TransformBy(Def->GetStateTransform(State, BlockSize)) : Bounds;
	}

	const float Half = BlockSize * 0.5f;
	return FBox(FVector(-Half), FVector(Half));
}

ABlock* AVoxelWorld::PromoteToActor(FIntVector Pos)
{
	if (ABlock* Existing = Blocks.FindRef(Pos))
	{
		return Existing;
	}

	const EBlockType Type = GetBlockTypeAt(Pos);
	if (Type == EBlockType::Air)
	{
		return nullptr;
	}

	if (!Registry)
	{
		return nullptr;
	}

	const FBlockDefinition* BlockDefinition = Registry->GetBlockDefinition(Type);
	if (!BlockDefinition)
	{
		UE_LOG(LogVoxelWorld, Warning, TEXT("BlockRegistry: No definition for block type %d"), (int32)Type);
		return nullptr;
	}

	// Gotovi pointeri iz cachea - bez TryLoad-a po bloku
	const FBlockAssets& BlockAssets = GetBlockAssets(Type, *BlockDefinition);

	FVector WorldPos = GridToWorld(Pos.X, Pos.Y, Pos.Z);

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// Spawn generički ABlock i inicijaliziraj iz registry-a; zakret i pomak dolaze iz stanja bloka
	const FTransform StateTransform = BlockDefinition->GetStateTransform(GetBlockStateAt(Pos), BlockSize);
	ABlock* NewBlock = GetWorld()->SpawnActor<ABlock>(ABlock::StaticClass(),
		WorldPos + StateTransform.GetLocation() + GetBlockOffset(*BlockDefinition, Pos), StateTransform.Rotator(), SpawnParams);

	if (NewBlock)
	{
		// Invarijanta: instanca i actor nikad istovremeno - ukloni instancu
		// tek nakon uspjesnog spawna (neuspjeh ne smije "izbrisati" vizual)
		RemoveBlockInstance(Pos);

		// Actor nije ISM instanca pa custom data za njega ne postoji - tint i
		// svjetlo blokova idu kroz parametre (TintFallback, LightFallbackPos/Neg).
		// Na ISM putu su parametri neutralni, ovdje custom data pada na default.
		UMaterialInterface* Material = BlockAssets.Material;
		if (Material)
		{
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Material, NewBlock);
			if (BlockDefinition->BiomeTint != EBiomeTintType::None)
			{
				MID->SetVectorParameterValue(TEXT("TintFallback"), GetBiomeTintAt(Pos, BlockDefinition->BiomeTint));
			}
			MID->SetScalarParameterValue(TEXT("VariantFallback"), GetVariant(Type, GetBlockStateAt(Pos)));
			Material = MID;
		}

		NewBlock->SetGridPosition(Pos);
		NewBlock->InitializeFromRegistry(Type, *BlockDefinition,
			GetModelMesh(Type, GetVisualKey(Type, GetBlockStateAt(Pos)).Model), Material);

		// Blok bez kolizije: igrac prolazi, pogada ga samo zraka nisana
		if (IsModelPassable(*BlockDefinition, GetVisualKey(Type, GetBlockStateAt(Pos)).Model) && NewBlock->MeshComponent)
		{
			NewBlock->MeshComponent->SetCollisionResponseToAllChannels(ECR_Ignore);
			NewBlock->MeshComponent->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
			NewBlock->MeshComponent->SetCanEverAffectNavigation(false);
		}

		Blocks.Add(Pos, NewBlock);
		RefreshBlockLightVisual(Pos);
	}

	return NewBlock;
}

void AVoxelWorld::DemoteToInstance(FIntVector Pos)
{
	ABlock* Actor = Blocks.FindRef(Pos);
	if (!Actor)
	{
		return;
	}

	Blocks.Remove(Pos);
	Actor->Destroy();

	// Blok jos postoji u podacima -> vrati instancu (fokus je samo otisao dalje)
	const EBlockType Type = GetBlockTypeAt(Pos);
	if (Type != EBlockType::Air)
	{
		AddBlockInstance(Pos, Type);
	}
}

// === ISM INSTANCE ===

void AVoxelWorld::AddBlockInstance(FIntVector Pos, EBlockType Type)
{
	Renderer->AddInstance(Pos, Type);
}

void AVoxelWorld::RemoveBlockInstance(FIntVector Pos)
{
	Renderer->RemoveInstance(Pos);
}

void AVoxelWorld::EnsureBlockVisual(FIntVector Pos)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	if (Type == EBlockType::Air || Blocks.Contains(Pos))
	{
		return;
	}

	// No-op ako instanca vec postoji
	AddBlockInstance(Pos, Type);
}

bool AVoxelWorld::ResolveHitToGrid(const FHitResult& Hit, FIntVector& OutPos, EBlockType& OutType) const
{
	// Promovirani actor
	if (const ABlock* Block = Cast<ABlock>(Hit.GetActor()))
	{
		OutPos = Block->GridPosition;
		OutType = Block->BlockType;
		return true;
	}
	return Renderer->ResolveHit(Hit, OutPos, OutType);
}

void AVoxelWorld::DestroyBlockAt(FIntVector Pos, bool bDropItems, EItemType Tool, bool bByEntity)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	if (Type == EBlockType::Air)
	{
		return;
	}

	// Lik koji lomi ukrasnu posudu alatom je prvo razbije (DecoratedPotBlock.playerWillDestroy)
	if (bByEntity)
	{
		ShatterDecoratedPot(Pos, Tool);
	}

	if (bDropItems)
	{
		TArray<FLootDrop> Drops;
		GetBlockDrops(Type, GetBlockStateAt(Pos), Tool, Drops, nullptr, bByEntity, &Pos);

		// GridToWorld je srediste bloka (kocka centrirana na pivotu). Kao u
		// Minecraftu (Block.popResource) drop dobije pomak do ±0.25 bloka po osi.
		const float Jitter = BlockSize * 0.25f;
		for (const FLootDrop& Drop : Drops)
		{
			for (int32 i = 0; i < Drop.Count; i++)
			{
				const FVector DropLocation = GridToWorld(Pos.X, Pos.Y, Pos.Z)
					+ FVector(FMath::FRandRange(-Jitter, Jitter),
					          FMath::FRandRange(-Jitter, Jitter),
					          FMath::FRandRange(-Jitter, Jitter));
				AItemDrop::SpawnItemDrop(this, Drop.Item, DropLocation);
			}
		}
	}

	NotifyBlockDestroyed(Pos, Type);
}

void AVoxelWorld::GetBlockDrops(EBlockType Type, uint16 State, EItemType Tool, TArray<FLootDrop>& OutDrops, FRandomStream* Random,
	bool bByEntity, const FIntVector* AtPos) const
{
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return;
	}
	const FLootTable* Table = Registry->GetLootTable(Type);
	if (!Table)
	{
		// Blok kojeg u Minecraftu nema (Limestone); Bedrock nema ni tablicu ni predmet
		if (Def->DropItemType != EItemType::None)
		{
			OutDrops.Add({ Def->DropItemType, 1 });
		}
		return;
	}

	FRandomStream LocalRandom(FMath::Rand());
	FLootContext Context;
	Context.Block = Type;
	Context.State = State;
	Context.BlockDef = Def;
	if (Def->Behavior == EBlockBehavior::DecoratedPot)
	{
		// DecoratedPotBlock.getDrops: krhotine su strane posude (PotDecorations.ordered: back, left, right, front);
		// strana bez krhotine daje ciglu, a igra krhotina nema
		Context.DynamicDrops = [](const FString& Name, TArray<FLootDrop>& Out)
		{
			if (Name == TEXT("sherds"))
			{
				for (int32 Side = 0; Side < 4; Side++)
				{
					Out.Add({ EItemType::Brick, 1 });
				}
			}
		};
	}
	Context.Tool = Tool;
	Context.bHasEntity = bByEntity;
	Context.Random = Random ? Random : &LocalRandom;
	if (AtPos)
	{
		// location_check: blok na pomaku od razbijenog (visoka trava gleda svoju drugu polovicu)
		const FIntVector Origin = *AtPos;
		Context.CheckLocation = [this, Origin](const FIntVector& Offset, EBlockType Block, const TArray<FLootStateMatch>& Properties)
		{
			const FIntVector At = Origin + Offset;
			if (GetBlockTypeAt(At) != Block)
			{
				return false;
			}
			const uint16 AtState = GetBlockStateAt(At);
			for (const FLootStateMatch& Property : Properties)
			{
				if (!Property.Matches(AtState))
				{
					return false;
				}
			}
			return true;
		};
	}
	Table->GetRandomItems(Context, OutDrops);
}

void AVoxelWorld::SetBlockCrack(uint32 BreakerId, FIntVector Pos, int32 Stage)
{
	if (CrackComponent)
	{
		CrackComponent->SetCrack(BreakerId, Pos, GridToWorld(Pos.X, Pos.Y, Pos.Z), Stage);
	}
}

void AVoxelWorld::EnsureNeighborVisuals(const FIntVector& GridPosition)
{
	// No-op za pozicije bez podataka ili s vec postojecim vizualom
	static const FIntVector Neighbors[6] = {
		FIntVector(1, 0, 0), FIntVector(-1, 0, 0),
		FIntVector(0, 1, 0), FIntVector(0, -1, 0),
		FIntVector(0, 0, 1), FIntVector(0, 0, -1)
	};
	for (const FIntVector& Offset : Neighbors)
	{
		EnsureBlockVisual(GridPosition + Offset);
	}
}

void AVoxelWorld::NotifyBlockDestroyed(FIntVector GridPosition, EBlockType DestroyedType)
{
	PerfRecorder.AddEvent(TEXT("lom"), FString::Printf(TEXT("%s (%d,%d,%d)"),
		*StaticEnum<EBlockType>()->GetNameStringByValue((int64)DestroyedType), GridPosition.X, GridPosition.Y, GridPosition.Z));
	// Jedina tocka kroz koju prolazi svako unistenje (kopanje, DestroyBlockAt,
	// leaf decay), a chunk unload ne ide kroz nju - zato zvuk loma stoji ovdje.
	UBlockSoundLibrary::PlayBlockSound(this, DestroyedType, EBlockSoundEvent::Break,
		GridToWorld(GridPosition.X, GridPosition.Y, GridPosition.Z), GetStateSoundGroup(GridPosition, DestroyedType));

	// Razbijen blok sa sadrzajem (pec) ispusti sve sto je u njemu, cime god bio
	// razbijen (BaseContainerBlockEntity.preRemoveSideEffects)
	RemoveBlockEntityAt(GridPosition, /*bDropContents=*/true);

	SetBlockData(GridPosition, EBlockType::Air, /*bMarkModified=*/true);
	LightEngine->UpdateForBlockChange(GridPosition, EBlockType::Air);

	// Pukotina ne smije ostati u zraku, ni kad blok srusi netko drugi
	if (CrackComponent)
	{
		CrackComponent->ClearCracksAt(GridPosition);
	}

	// Vizual je bio ili instanca (npr. leaf decay) ili promovirani actor (kopanje)
	RemoveBlockInstance(GridPosition);
	if (ABlock* Actor = Blocks.FindRef(GridPosition))
	{
		Blocks.Remove(GridPosition);
		Actor->Destroy();
	}

	// Susjedi su mozda upravo postali izlozeni -> lazy instanca
	EnsureNeighborVisuals(GridPosition);

	// Baklja koja se oslanjala na ovaj blok otpada
	NotifyNeighborsChanged(GridPosition);
}

ABlock* AVoxelWorld::GetBlock(int32 X, int32 Y, int32 Z)
{
	FIntVector GridPos(X, Y, Z);
	ABlock** FoundBlock = Blocks.Find(GridPos);
	return FoundBlock ? *FoundBlock : nullptr;
}

int32 AVoxelWorld::GetTerrainHeightAt(int32 X, int32 Y) const
{
	return FChunkGenerator::GetTerrainHeight(ChunkMap->GetGenParams(), X, Y);
}

int32 AVoxelWorld::GetGroundHeightAt(int32 X, int32 Y) const
{
	return FChunkGenerator::GetGroundHeight(ChunkMap->GetGenParams(), X, Y);
}

bool AVoxelWorld::IsCaveCellAt(FIntVector GridPosition) const
{
	return FChunkGenerator::IsCaveCell(ChunkMap->GetGenParams(), GridPosition.X, GridPosition.Y, GridPosition.Z);
}

int32 AVoxelWorld::GetBiomeIndexAt(int32 X, int32 Y) const
{
	// Ucitani chunk nosi biom koji je zapisao generator; formula samo za neucitano
	const FVoxelChunk* Chunk = FindChunk(GridToChunk(X, Y));
	if (Chunk && Chunk->Biomes.Num() == ColumnsPerChunk)
	{
		return Chunk->Biomes[ColumnIndex(X & ChunkSizeMask, Y & ChunkSizeMask)];
	}
	return FChunkGenerator::GetBiomeIndex(ChunkMap->GetGenParams(), X, Y);
}

FBiomeDefinition AVoxelWorld::GetBiomeAt(int32 X, int32 Y) const
{
	if (!Registry)
	{
		return FBiomeDefinition();
	}
	return Registry->GetBiome(GetBiomeIndexAt(X, Y));
}

FLinearColor AVoxelWorld::GetBiomeTintAt(FIntVector Pos, EBiomeTintType TintType) const
{
	FLinearColor Fixed;
	if (GetFixedTint(TintType, Fixed))
	{
		return Fixed;
	}
	const FBiomeDefinition Biome = GetBiomeAt(Pos.X, Pos.Y);
	return Biome.GetTint(TintType);
}

void AVoxelWorld::SetBlockType(int32 X, int32 Y, int32 Z, EBlockType NewType, uint16 NewState)
{
	const FIntVector GridPos(X, Y, Z);
	const bool bRemoving = NewType == EBlockType::Air;
	if (bRemoving)
	{
		NewState = 0;
	}

	// Redoslijed kao Level.setBlock: sadrzaj bloka, podaci, svjetlo, tick postavljanja, prikaz, susjedi. Uklanjanje
	// ide do kraja i kad podaci nisu upisani (chunk nije primijenjen), da ne ostane prikaz bloka kojeg nema.
	if (bRemoving)
	{
		RemoveBlockEntityAt(GridPos, /*bDropContents=*/false);
	}
	if (!SetBlockData(GridPos, NewType, /*bMarkModified=*/true, NewState) && !bRemoving)
	{
		return;
	}
	LightEngine->UpdateForBlockChange(GridPos, NewType, NewState);
	if (!bRemoving)
	{
		OnBlockPlacedForTicks(GridPos, NewType);
	}
	UpdateBlockVisual(GridPos, NewType);
	NotifyNeighborsChanged(GridPos);
}

void AVoxelWorld::UpdateBlockVisual(const FIntVector& Pos, EBlockType Type)
{
	if (ABlock* Actor = Blocks.FindRef(Pos))
	{
		// Promovirani blok (fokus) mora dobiti mesh, materijal i koliziju nove vrste:
		// actor se gradi iznova kao pri fokusiranju (lik u sljedecem frameu fokusira novi)
		Blocks.Remove(Pos);
		Actor->Destroy();
		if (Type != EBlockType::Air)
		{
			PromoteToActor(Pos);
			return;
		}
	}

	// Tip se mozda promijenio -> instanca mora u drugi set
	RemoveBlockInstance(Pos);
	if (Type == EBlockType::Air)
	{
		// Susjedi su mozda upravo postali izlozeni (kao u NotifyBlockDestroyed): bez
		// instance nemaju ni koliziju, pa bi igrac propao kroz tlo ispod uklonjenog bloka
		EnsureNeighborVisuals(Pos);
		return;
	}
	if (!IsFullCube(Type) || IsBlockExposed(Pos))
	{
		AddBlockInstance(Pos, Type);
	}
	if (!IsFullCube(Type))
	{
		EnsureNeighborVisuals(Pos);
	}
}

FVector AVoxelWorld::GridToWorld(int32 X, int32 Y, int32 Z)
{
	// X i Y su širina/duljina, Z je visina
	return GetActorLocation() + FVector(X * BlockSize, Y * BlockSize, Z * BlockSize);
}

bool AVoxelWorld::SetBlockStateAt(FIntVector GridPosition, uint16 NewState)
{
	const EBlockType Type = GetBlockTypeAt(GridPosition);
	if (Type == EBlockType::Air || GetBlockStateAt(GridPosition) == NewState
		|| !SetBlockData(GridPosition, Type, /*bMarkModified=*/true, NewState))
	{
		return false;
	}
	if (StateChangeProbe)
	{
		StateChangeProbe(GridPosition, NewState);
	}
	LightEngine->UpdateForBlockChange(GridPosition, Type, NewState);

	// Izgled: promovirani actor dobiva zakret i inacicu kroz parametar, instanca se stvara iznova
	if (ABlock* Actor = Blocks.FindRef(GridPosition))
	{
		const FTransform StateTransform = GetBlockInstanceTransform(GridPosition, Type, NewState);
		Actor->SetActorLocationAndRotation(StateTransform.GetLocation(), StateTransform.GetRotation());
		// Stanje s drugim modelom (gornja ploca, ograda s novim spojem)
		UStaticMesh* StateMesh = GetModelMesh(Type, GetVisualKey(Type, NewState).Model);
		if (Actor->MeshComponent && StateMesh && Actor->MeshComponent->GetStaticMesh() != StateMesh)
		{
			Actor->MeshComponent->SetStaticMesh(StateMesh);
			// Vrata ograde se otvore dok su u fokusu: prolaznost prati model stanja
			const FBlockDefinition* StateDef = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
			if (StateDef && IsModelPassable(*StateDef, GetVisualKey(Type, NewState).Model))
			{
				Actor->MeshComponent->SetCollisionResponseToAllChannels(ECR_Ignore);
				Actor->MeshComponent->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
			}
			else
			{
				Actor->MeshComponent->SetCollisionResponseToAllChannels(ECR_Block);
			}
		}
		UMaterialInstanceDynamic* MID = Actor->MeshComponent
			? Cast<UMaterialInstanceDynamic>(Actor->MeshComponent->GetMaterial(0)) : nullptr;
		if (MID)
		{
			MID->SetScalarParameterValue(TEXT("VariantFallback"), GetVariant(Type, NewState));
		}
		RefreshBlockLightVisual(GridPosition);
	}
	else if (HasBlockInstance(GridPosition))
	{
		RemoveBlockInstance(GridPosition);
		AddBlockInstance(GridPosition, Type);
	}
	return true;
}

bool AVoxelWorld::PlaceBlockAt(FIntVector GridPosition, EBlockType Type, uint16 State)
{
	PerfRecorder.AddEvent(TEXT("postavljanje"), FString::Printf(TEXT("%s (%d,%d,%d)"),
		*StaticEnum<EBlockType>()->GetNameStringByValue((int64)Type), GridPosition.X, GridPosition.Y, GridPosition.Z));
	if (!IsValidZ(GridPosition.Z))
	{
		return false;
	}

	// Zauzetost se provjerava u podacima (Air actori vise ne postoje)
	if (GetBlockTypeAt(GridPosition) != EBlockType::Air)
	{
		return false;
	}

	FVoxelChunk* Chunk = FindChunk(GridToChunk(GridPosition));
	if (!Chunk || Chunk->State != EChunkState::Applied)
	{
		UE_LOG(LogVoxelWorld, Warning, TEXT("PlaceBlockAt: chunk za (%d,%d,%d) nije ucitan - blok odbijen"),
			GridPosition.X, GridPosition.Y, GridPosition.Z);
		return false;
	}

	// Pokriva pozive prije GenerateWorld (no-op nakon prvog uspjesnog builda)
	BuildBlockAssetCache();

	// Bez mesha (nema registry definicije) ne ostavljaj "duh" podatke
	const FBlockAssets* Assets = BlockAssetCache.Find(Type);
	if (!Assets || !Assets->Mesh)
	{
		UE_LOG(LogVoxelWorld, Error, TEXT("PlaceBlockAt: No mesh for block type %d at (%d,%d,%d)"),
			(int32)Type, GridPosition.X, GridPosition.Y, GridPosition.Z);
		return false;
	}

	// Blok s uvjetom opstanka (baklja) se ne postavlja gdje bi odmah otpao
	if (!CanBlockSurvive(Type, State, GridPosition))
	{
		return false;
	}

	Chunk->SetBlock(GridToLocal(GridPosition), Type, State);
	Chunk->bModified = true;
	LightEngine->UpdateForBlockChange(GridPosition, Type, State);

	// Postavljeni blok je po definiciji izlozen - odmah dodaj instancu
	AddBlockInstance(GridPosition, Type);

	UBlockSoundLibrary::PlayBlockSound(this, Type, EBlockSoundEvent::Place,
		GridToWorld(GridPosition.X, GridPosition.Y, GridPosition.Z));

	OnBlockPlacedForTicks(GridPosition, Type);
	NotifyNeighborsChanged(GridPosition);
	return true;
}

TArray<EBlockType> AVoxelWorld::GetPlaceableBlockTypes() const
{
	TArray<EBlockType> Result;

	if (Registry)
	{
		for (const TPair<EBlockType, FBlockDefinition>& BlockEntry : Registry->GetBlocks().GetAll())
		{
			const FBlockDefinition& BlockDef = BlockEntry.Value;
			// Blok se može postaviti ako ima PlaceableFromItem definiran
			if (BlockDef.PlaceableFromItem != EItemType::None)
			{
				Result.Add(BlockDef.BlockType);
			}
		}
	}

	return Result;
}

// === [BIOME] DIJAGNOSTIKA ===

void AVoxelWorld::LogBiomeDiagnostics() const
{
	// Fiksno podrucje oko ishodista (ne oko PlayerStarta) - brojke se mogu
	// usporedivati izmedu runova i izmedu verzija koda.
	constexpr int32 HalfSize = 128;
	constexpr int32 TerrainChunkRadius = 2;

	TArray<int32> ColumnsPerBiome;
	uint32 ColumnCrc = 0;
	int32 MinHeight = TNumericLimits<int32>::Max();
	int32 MaxHeight = TNumericLimits<int32>::Lowest();
	int32 ColumnsFromChunks = 0;
	for (int32 Y = -HalfSize; Y < HalfSize; Y++)
	{
		for (int32 X = -HalfSize; X < HalfSize; X++)
		{
			ColumnsFromChunks += FindChunk(GridToChunk(X, Y)) ? 1 : 0;
			const int32 Column[2] = { GetTerrainHeightAt(X, Y), GetBiomeIndexAt(X, Y) };
			ColumnCrc = FCrc::MemCrc32(Column, sizeof(Column), ColumnCrc);
			MinHeight = FMath::Min(MinHeight, Column[0]);
			MaxHeight = FMath::Max(MaxHeight, Column[0]);
			if (!ColumnsPerBiome.IsValidIndex(Column[1]))
			{
				ColumnsPerBiome.SetNumZeroed(Column[1] + 1);
			}
			ColumnsPerBiome[Column[1]]++;
		}
	}

	// Teren + provjera da biom koji generator zapise u chunk odgovara formuli
	uint32 TerrainCrc = 0;
	int32 BiomeMismatches = 0;
	for (int32 CY = -TerrainChunkRadius; CY < TerrainChunkRadius; CY++)
	{
		for (int32 CX = -TerrainChunkRadius; CX < TerrainChunkRadius; CX++)
		{
			TArray<uint8> ChunkBiomes;
			const TArray<EBlockType> ChunkBlocks =
				FChunkGenerator::GenerateChunkData(ChunkMap->GetGenParams(), FIntPoint(CX, CY), ChunkBiomes);
			TerrainCrc = FCrc::MemCrc32(ChunkBlocks.GetData(), ChunkBlocks.Num() * sizeof(EBlockType), TerrainCrc);

			const FIntVector Origin = ChunkOrigin(FIntPoint(CX, CY));
			for (int32 LocalY = 0; LocalY < ChunkSize; LocalY++)
			{
				for (int32 LocalX = 0; LocalX < ChunkSize; LocalX++)
				{
					const int32 Formula = FChunkGenerator::GetBiomeIndex(ChunkMap->GetGenParams(), Origin.X + LocalX, Origin.Y + LocalY);
					BiomeMismatches += ChunkBiomes[ColumnIndex(LocalX, LocalY)] != Formula ? 1 : 0;
				}
			}
		}
	}

	FString Counts;
	for (int32 Index = 0; Index < ColumnsPerBiome.Num(); Index++)
	{
		const FString Name = Registry ? Registry->GetBiome(Index).Name.ToString() : FString::FromInt(Index);
		Counts += FString::Printf(TEXT(" %s=%d"), *Name, ColumnsPerBiome[Index]);
	}
	UE_LOG(LogVoxelWorld, Warning, TEXT("[BIOME] %dx%d stupaca oko (0,0):%s | visina %d..%d"),
		HalfSize * 2, HalfSize * 2, *Counts, MinHeight, MaxHeight);
	UE_LOG(LogVoxelWorld, Warning, TEXT("[BIOME] CRC stupci=%08X teren(%dx%d chunkova)=%08X | biom iz ucitanih chunkova za %d stupaca, chunk!=formula: %d"),
		ColumnCrc, TerrainChunkRadius * 2, TerrainChunkRadius * 2, TerrainCrc, ColumnsFromChunks, BiomeMismatches);

	// Siroko podrucje (planine su rijetke na 256x256): udio bioma, najvisa
	// tocka i najblizi vrh - koordinate za voxel.tp
	constexpr int32 WideHalf = 1024;
	constexpr int32 WideStep = 8;
	TArray<int32> WidePerBiome;
	WidePerBiome.SetNumZeroed(ColumnsPerBiome.Num());
	int32 WideSamples = 0;
	int32 LiftedSamples = 0;
	TMap<EBlockType, int32> PeakTopBlocks;
	FIntVector Highest(0, 0, TNumericLimits<int32>::Lowest());
	int32 UnderwaterSamples = 0;
	int32 LandBiomeUnderwater = 0;   // lokve: stupac kopnenog bioma s vrhom ispod mora
	int32 DeepestFloor = TNumericLimits<int32>::Max();
	TArray<float> ContinentSamples;
	ContinentSamples.Reserve((WideHalf * 2 / WideStep) * (WideHalf * 2 / WideStep));
	for (int32 Y = -WideHalf; Y < WideHalf; Y += WideStep)
	{
		for (int32 X = -WideHalf; X < WideHalf; X += WideStep)
		{
			WideSamples++;
			const int32 Biome = FChunkGenerator::GetBiomeIndex(ChunkMap->GetGenParams(), X, Y);
			if (!WidePerBiome.IsValidIndex(Biome))
			{
				WidePerBiome.SetNumZeroed(Biome + 1);
			}
			WidePerBiome[Biome]++;
			LiftedSamples += FChunkGenerator::GetMountainLift(ChunkMap->GetGenParams(), X, Y) > 0.f ? 1 : 0;
			const int32 Height = GetTerrainHeightAt(X, Y);
			ContinentSamples.Add(FChunkGenerator::GetContinentalness(ChunkMap->GetGenParams(), X, Y));
			if (FChunkGenerator::IsSeaWater(ChunkMap->GetGenParams(), X, Y, SeaLevel))
			{
				UnderwaterSamples++;
				LandBiomeUnderwater += Biome != ChunkMap->GetGenParams().OceanBiome && Biome != ChunkMap->GetGenParams().CoastBiome ? 1 : 0;
				DeepestFloor = FMath::Min(DeepestFloor, Height);
			}
			if (Biome == ChunkMap->GetGenParams().PeakBiome)
			{
				const FBiomeGenData& Surface = FChunkGenerator::GetBiomeGenData(ChunkMap->GetGenParams(), Biome);
				const EBlockType Top = FChunkGenerator::GetColumnBlock(Surface,
					FChunkGenerator::IsStripeColumn(ChunkMap->GetGenParams(), X, Y), Height, Height);
				PeakTopBlocks.FindOrAdd(Top)++;
			}
			if (Height > Highest.Z)
			{
				Highest = FIntVector(X, Y, Height);
			}
		}
	}

	FString WideShares;
	for (int32 Index = 0; Index < WidePerBiome.Num(); Index++)
	{
		const FString Name = Registry ? Registry->GetBiome(Index).Name.ToString() : FString::FromInt(Index);
		WideShares += FString::Printf(TEXT(" %s=%.1f%%"), *Name, WidePerBiome[Index] * 100.f / WideSamples);
	}
	UE_LOG(LogVoxelWorld, Warning, TEXT("[BIOME] %dx%d (uzorak svakih %d):%s | planina dize %.1f%% | najvise Z=%d na (%d,%d)"),
		WideHalf * 2, WideHalf * 2, WideStep, *WideShares, LiftedSamples * 100.f / WideSamples,
		Highest.Z, Highest.X, Highest.Y);

	// More: udio stupaca pod vodom, lokve u kopnenim biomima i raspodjela
	// kontinentalnosti (za ugadanje pragova - nas noise nije Minecraftov)
	ContinentSamples.Sort();
	auto Percentile = [&ContinentSamples](float P)
	{
		return ContinentSamples[FMath::Clamp(FMath::FloorToInt32(P * ContinentSamples.Num()), 0, ContinentSamples.Num() - 1)];
	};
	UE_LOG(LogVoxelWorld, Warning, TEXT("[BIOME] more (SeaLevel=%d): pod vodom %.1f%% stupaca, od toga lokve u kopnenim biomima %.1f%% | najdublje dno Z=%d"),
		SeaLevel, UnderwaterSamples * 100.f / WideSamples, LandBiomeUnderwater * 100.f / WideSamples,
		UnderwaterSamples > 0 ? DeepestFloor : SeaLevel);
	UE_LOG(LogVoxelWorld, Warning, TEXT("[BIOME] kontinentalnost: min %.3f p10 %.3f p25 %.3f p50 %.3f p75 %.3f p90 %.3f max %.3f (ocean < %.2f, obala < %.2f)"),
		ContinentSamples[0], Percentile(0.1f), Percentile(0.25f), Percentile(0.5f), Percentile(0.75f), Percentile(0.9f),
		ContinentSamples.Last(), OceanContinentalness, CoastContinentalness);

	int32 PeakTopTotal = 0;
	for (const TPair<EBlockType, int32>& Pair : PeakTopBlocks)
	{
		PeakTopTotal += Pair.Value;
	}
	FString PeakTops;
	for (const TPair<EBlockType, int32>& Pair : PeakTopBlocks)
	{
		PeakTops += FString::Printf(TEXT(" %s=%.1f%%"),
			*StaticEnum<EBlockType>()->GetNameStringByValue((int64)Pair.Key), Pair.Value * 100.f / PeakTopTotal);
	}
	UE_LOG(LogVoxelWorld, Warning, TEXT("[BIOME] povrsina vrhova (%d uzoraka):%s"), PeakTopTotal, *PeakTops);

	TArray<int32> TreesPerBiome;
	TreesPerBiome.SetNumZeroed(WidePerBiome.Num());
	TArray<FTreeCandidate> Trees;
	for (int32 CY = -WideHalf / ChunkSize; CY < WideHalf / ChunkSize; CY++)
	{
		for (int32 CX = -WideHalf / ChunkSize; CX < WideHalf / ChunkSize; CX++)
		{
			FChunkGenerator::GetTreeCandidates(ChunkMap->GetGenParams(), FIntPoint(CX, CY), Trees);
		}
	}
	for (const FTreeCandidate& Tree : Trees)
	{
		const int32 Biome = FChunkGenerator::GetBiomeIndex(ChunkMap->GetGenParams(), Tree.Base.X, Tree.Base.Y);
		if (TreesPerBiome.IsValidIndex(Biome))
		{
			TreesPerBiome[Biome]++;
		}
	}
	FString TreeCounts;
	for (int32 Index = 0; Index < TreesPerBiome.Num(); Index++)
	{
		const FString Name = Registry ? Registry->GetBiome(Index).Name.ToString() : FString::FromInt(Index);
		TreeCounts += FString::Printf(TEXT(" %s=%d"), *Name, TreesPerBiome[Index]);
	}
	UE_LOG(LogVoxelWorld, Warning, TEXT("[BIOME] stabla u %dx%d:%s"), WideHalf * 2, WideHalf * 2, *TreeCounts);

	FIntPoint Ocean;
	if (FindNearestBiomeColumn(ChunkMap->GetGenParams().OceanBiome, Ocean))
	{
		UE_LOG(LogVoxelWorld, Warning, TEXT("[BIOME] najblizi ocean od (0,0): (%d,%d) dno Z=%d, udaljenost %.0f blokova -> voxel.tp %d %d"),
			Ocean.X, Ocean.Y, GetTerrainHeightAt(Ocean.X, Ocean.Y), FVector2D(Ocean).Size(), Ocean.X, Ocean.Y);
	}
	else
	{
		UE_LOG(LogVoxelWorld, Warning, TEXT("[BIOME] nema oceana unutar +-1024 od (0,0)"));
	}

	FIntPoint Coast;
	if (FindNearestBiomeColumn(ChunkMap->GetGenParams().CoastBiome, Coast))
	{
		UE_LOG(LogVoxelWorld, Warning, TEXT("[BIOME] najbliza obala od (0,0): (%d,%d) Z=%d, udaljenost %.0f blokova -> voxel.tp %d %d"),
			Coast.X, Coast.Y, GetTerrainHeightAt(Coast.X, Coast.Y), FVector2D(Coast).Size(), Coast.X, Coast.Y);
	}

	FIntPoint Peak;
	if (FindNearestBiomeColumn(ChunkMap->GetGenParams().PeakBiome, Peak))
	{
		UE_LOG(LogVoxelWorld, Warning, TEXT("[BIOME] najblizi vrh od (0,0): (%d,%d) Z=%d, udaljenost %.0f blokova -> voxel.tp %d %d"),
			Peak.X, Peak.Y, GetTerrainHeightAt(Peak.X, Peak.Y), FVector2D(Peak).Size(), Peak.X, Peak.Y);
	}
	else
	{
		UE_LOG(LogVoxelWorld, Warning, TEXT("[BIOME] nema bioma vrhova unutar +-1024 od (0,0)"));
	}
}

bool AVoxelWorld::FindNearestBiomeColumn(int32 Biome, FIntPoint& OutColumn) const
{
	if (Biome < 0)
	{
		return false;
	}

	constexpr int32 SearchHalf = 1024;
	constexpr int32 Step = 8;
	int64 BestDistSq = TNumericLimits<int64>::Max();
	for (int32 Y = -SearchHalf; Y <= SearchHalf; Y += Step)
	{
		for (int32 X = -SearchHalf; X <= SearchHalf; X += Step)
		{
			const int64 DistSq = (int64)X * X + (int64)Y * Y;
			if (DistSq < BestDistSq && FChunkGenerator::GetBiomeIndex(ChunkMap->GetGenParams(), X, Y) == Biome)
			{
				BestDistSq = DistSq;
				OutColumn = FIntPoint(X, Y);
			}
		}
	}
	return BestDistSq != TNumericLimits<int64>::Max();
}

bool AVoxelWorld::FindNearestLandColumn(const FIntPoint& Center, FIntPoint& OutColumn) const
{
	constexpr int32 SearchHalf = 1024;
	constexpr int32 Step = 4;
	int64 BestDistSq = TNumericLimits<int64>::Max();
	for (int32 DY = -SearchHalf; DY <= SearchHalf; DY += Step)
	{
		for (int32 DX = -SearchHalf; DX <= SearchHalf; DX += Step)
		{
			const int64 DistSq = (int64)DX * DX + (int64)DY * DY;
			if (DistSq < BestDistSq && IsLandColumn(Center.X + DX, Center.Y + DY))
			{
				BestDistSq = DistSq;
				OutColumn = Center + FIntPoint(DX, DY);
			}
		}
	}
	return BestDistSq != TNumericLimits<int64>::Max();
}

bool AVoxelWorld::IsLandColumn(int32 X, int32 Y) const
{
	return GetTerrainHeightAt(X, Y) >= SeaLevel;
}

bool AVoxelWorld::IsOpenGroundColumn(int32 X, int32 Y) const
{
	const int32 Height = GetTerrainHeightAt(X, Y);
	return Height >= SeaLevel && !FChunkGenerator::IsCaveCell(ChunkMap->GetGenParams(), X, Y, Height);
}

// === [PERF] DIJAGNOSTIKA ===

void AVoxelWorld::BindStateCache(const FBlockStateCache& Cache)
{
	StateCache = &Cache;
	LightEngine->BindStateCache(Cache);
	bFullCubeByType = Cache.bFullCube;
	bStateTransformByType = Cache.bStateTransform;
	BehaviorByType = Cache.Behavior;
	BlockBehaviorByType = Cache.Behaviors;
	StateVariantByType = Cache.StateVariant;
	StateRotationByType = Cache.StateRotation;
	StateModelByType = Cache.StateModel;
	bRandomTicksByType = Cache.bRandomTicks;
}

void AVoxelWorld::BuildBlockAssetCache()
{
	if (bAssetCacheReady)
	{
		return;
	}

	if (!Registry)
	{
		UE_LOG(LogVoxelWorld, Warning, TEXT("[PERF] 1/4 Assets     -- registry nedostupan --"));
		return;
	}

	const TMap<EBlockType, FBlockDefinition>& AllBlocks = Registry->GetBlocks().GetAll();
	BindStateCache(Registry->GetStateCache());

	const double Start = FPlatformTime::Seconds();

	// ISM komponente chunkova se attachaju na root - osiguraj da postoji
	// (BP_VoxelWorld ima DefaultSceneRoot, ali cisti C++ spawn nema)
	if (!GetRootComponent())
	{
		USceneComponent* Root = NewObject<USceneComponent>(this, TEXT("VoxelWorldRoot"));
		SetRootComponent(Root);
		Root->RegisterComponent();
	}

	int32 Resolved = 0;
	int32 Failed = 0;
	for (const TPair<EBlockType, FBlockDefinition>& BlockEntry : AllBlocks)
	{
		const FBlockDefinition& Def = BlockEntry.Value;
		FBlockAssets Assets;
		Assets.Material = Cast<UMaterialInterface>(Def.Material.TryLoad());
		if (Def.Model.IsValid())
		{
			// Blok s modelom (baklja): mesh se gradi iz Blocks.json. Ostali modeli
			// bloka nastaju pri prvoj upotrebi (GetModelMesh)
			Assets.ModelMeshes.SetNum(Def.Models.Num());
			BlockAssetCache.Add(Def.BlockType, Assets);
			Assets.Mesh = GetModelMesh(Def.BlockType, 0);
			Assets.ModelMeshes[0] = Assets.Mesh;
		}
		else
		{
			Assets.Mesh = Cast<UStaticMesh>(Def.Mesh.TryLoad());
		}
		BlockAssetCache.Add(Def.BlockType, Assets);

		// Statistika za [PERF] log
		const FSoftObjectPath* Paths[2] = { &Def.Mesh, &Def.Material };
		const UObject* Loaded[2] = { Assets.Mesh, Assets.Material };
		for (int32 i = 0; i < 2; i++)
		{
			if (Paths[i]->IsNull())
			{
				continue;
			}
			if (Loaded[i])
			{
				Resolved++;
			}
			else
			{
				Failed++;
				UE_LOG(LogVoxelWorld, Warning, TEXT("[PERF]     NEUSPJEH: %s"), *Paths[i]->ToString());
			}
		}
	}

	// Jacina svjetla blokova u materijalima (Scripts/build_block_materials.py)
	BlockLightCollection = GetDefault<UMinecraftCloneSettings>()->BlockLightCollection.LoadSynchronous();
	if (!BlockLightCollection)
	{
		UE_LOG(LogVoxelWorld, Error, TEXT("VoxelWorld: nema MPC_BlockLight - pokreni Tools > MinecraftClone > Build Block Materials"));
	}

	Water->LoadMaterial();

	bAssetCacheReady = true;

	const double ElapsedMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	UE_LOG(LogVoxelWorld, Warning, TEXT("[PERF] 1/4 Assets     %8.1f ms   %6d ucitano, %d neuspjelo (%d definicija)"),
		ElapsedMs, Resolved, Failed, AllBlocks.Num());
}

UStaticMesh* AVoxelWorld::GetModelMesh(EBlockType Type, int32 ModelIndex)
{
	FBlockAssets* Assets = BlockAssetCache.Find(Type);
	if (!Assets)
	{
		return nullptr;
	}
	if (!Assets->ModelMeshes.IsValidIndex(ModelIndex))
	{
		// Blok bez modela (kocka) ili nepoznat indeks
		return Assets->Mesh;
	}
	if (Assets->ModelMeshes[ModelIndex])
	{
		return Assets->ModelMeshes[ModelIndex];
	}

	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def || !Def->Models.IsValidIndex(ModelIndex))
	{
		return Assets->Mesh;
	}

	// Kolizija mesha je obris za ciljanje
	const FBlockModel& Model = *Def->Models[ModelIndex];
	const FBox Shape = GetModelShape(*Def, ModelIndex);
	const FString MeshName = FString::Printf(TEXT("SM_BlockModel_%s%s"),
		*StaticEnum<EBlockType>()->GetNameStringByValue((int64)Type),
		ModelIndex != 0 ? *FString::Printf(TEXT("_%d"), ModelIndex) : TEXT(""));
	// Kolizija prvog stanja koje koristi ovaj model (stanja istog modela imaju isti oblik)
	TArray<FBox> Boxes;
	for (int32 State = 0; State < Def->StateCollision.Num(); State++)
	{
		if (Def->GetStateModel(State) == ModelIndex)
		{
			for (const FBox& Box : Def->StateCollision[State])
			{
				Boxes.Add(FBox(Box.Min * BlockSize, Box.Max * BlockSize));
			}
			break;
		}
	}
	UStaticMesh* Mesh = BlockModel::BuildStaticMesh(this, FName(*MeshName), Model, Assets->Material, Shape, BlockSize, &Boxes);
	Assets->ModelMeshes[ModelIndex] = Mesh;
	return Mesh;
}

FBox AVoxelWorld::GetModelShape(const FBlockDefinition& Def, int32 ModelIndex) const
{
	const FBlockModel* Model = Def.Models.IsValidIndex(ModelIndex) ? Def.Models[ModelIndex].Get() : nullptr;
	if (Model && Model->bHasShape)
	{
		return FBox(Model->Shape.Min * BlockSize, Model->Shape.Max * BlockSize);
	}
	if (Def.bHasShape)
	{
		return FBox(Def.Shape.Min * BlockSize, Def.Shape.Max * BlockSize);
	}
	if (Model)
	{
		// Blok s modelom bez zadanog obrisa (ploca, ograda, tepih, lanac): kutija oko modela stanja
		return BlockModel::GetBounds(*Model, BlockSize);
	}
	const float Half = BlockSize * 0.5f;
	return FBox(FVector(-Half), FVector(Half));
}

const FBlockAssets& AVoxelWorld::GetBlockAssets(EBlockType Type, const FBlockDefinition& BlockDefinition)
{
	if (const FBlockAssets* Cached = BlockAssetCache.Find(Type))
	{
		return *Cached;
	}

	// Lazy fallback - npr. ako se blok postavlja prije nego je GenerateWorld izgradio cache
	FBlockAssets Assets;
	Assets.Mesh = Cast<UStaticMesh>(BlockDefinition.Mesh.TryLoad());
	Assets.Material = Cast<UMaterialInterface>(BlockDefinition.Material.TryLoad());
	return BlockAssetCache.Add(Type, Assets);
}

// === ENEMIES ===

void AVoxelWorld::SpawnEnemies()
{
	const TSubclassOf<ACreatureBase> ZombieClass = GetCreatureClass(TEXT("zombie"));
	if (!ZombieClass)
	{
		return;
	}

	// Spawn zombie na nasumičnoj poziciji na površini spawn podrucja
	// (uvijek unutar bootstrap chunkova - teren garantirano postoji)
	const FIntVector SpawnCenter = ChunkOrigin(SpawnCenterChunk) + FIntVector(ChunkSize / 2, ChunkSize / 2, 0);
	// Samo kopno - spawn podrucje moze dodirivati obalu
	int32 RandX = SpawnCenter.X;
	int32 RandY = SpawnCenter.Y;
	for (int32 Attempt = 0; Attempt < 10; Attempt++)
	{
		RandX = SpawnCenter.X + FMath::RandRange(-20, 20);
		RandY = SpawnCenter.Y + FMath::RandRange(-20, 20);
		if (IsOpenGroundColumn(RandX, RandY))
		{
			break;
		}
	}
	if (!IsOpenGroundColumn(RandX, RandY))
	{
		UE_LOG(LogVoxelWorld, Warning, TEXT("VoxelWorld: nema kopna za zombija oko spawna - preskacem"));
		return;
	}
	int32 SpawnZ = GetGroundHeightAt(RandX, RandY) + 1;

	FVector WorldPos = GridToWorld(RandX, RandY, SpawnZ);
	// Podignuti malo iznad površine da izbjegnemo collision
	WorldPos.Z += 88.0f;

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	AZombie* Zombie = GetWorld()->SpawnActor<AZombie>(ZombieClass, WorldPos, FRotator::ZeroRotator, SpawnParams);

	if (Zombie)
	{
		UE_LOG(LogVoxelWorld, Log, TEXT("VoxelWorld: Spawned zombie at (%d, %d, %d)"), RandX, RandY, SpawnZ);
	}
}

// === MOBS ===

void AVoxelWorld::SpawnMobs()
{
	if (MobSpawns.Num() == 0)
	{
		UE_LOG(LogVoxelWorld, Warning, TEXT("VoxelWorld: MobSpawns list is empty, skipping mob spawn"));
		return;
	}

	for (const FMobSpawnEntry& Entry : MobSpawns)
	{
		if (!Entry.MobClass)
		{
			UE_LOG(LogVoxelWorld, Warning, TEXT("VoxelWorld: MobSpawns entry has no class set, skipping"));
			continue;
		}

		int32 SpawnedCount = 0;

		const FIntVector SpawnCenter = ChunkOrigin(SpawnCenterChunk) + FIntVector(ChunkSize / 2, ChunkSize / 2, 0);

		for (int32 i = 0; i < Entry.Count; i++)
		{
			// Random pozicija na kopnu spawn podrucja (unutar bootstrap chunkova)
			int32 RandX = SpawnCenter.X;
			int32 RandY = SpawnCenter.Y;
			for (int32 Attempt = 0; Attempt < 10; Attempt++)
			{
				RandX = SpawnCenter.X + FMath::RandRange(-20, 20);
				RandY = SpawnCenter.Y + FMath::RandRange(-20, 20);
				if (IsOpenGroundColumn(RandX, RandY))
				{
					break;
				}
			}
			if (!IsOpenGroundColumn(RandX, RandY))
			{
				continue;
			}
			int32 SpawnZ = GetGroundHeightAt(RandX, RandY) + 1;

			FVector WorldPos = GridToWorld(RandX, RandY, SpawnZ);
			// Podignuti iznad površine da izbjegnemo collision
			WorldPos.Z += 50.0f;

			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

			AMobBase* Mob = GetWorld()->SpawnActor<AMobBase>(Entry.MobClass, WorldPos, FRotator::ZeroRotator, SpawnParams);

			if (Mob)
			{
				SpawnedCount++;
			}
		}

		UE_LOG(LogVoxelWorld, Log, TEXT("VoxelWorld: Spawned %d/%d %s"),
			SpawnedCount, Entry.Count, *Entry.MobClass->GetName());
	}
}

