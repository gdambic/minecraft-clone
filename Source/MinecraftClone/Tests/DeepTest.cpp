// voxel.deeptest: vizuali podzemlja ([DEEP] u logu, Docs/PLAN_Underground.md) - igrac se spusti u najblizu spilju, pa
// se provjeri da svaki izlozeni blok u krugu 24 bloka ima vizual i da daleki odsjecci nisu izgradeni; zatim se vrati na
// povrsinu i provjeri da su odsjecci oko spilje uklonjeni. Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"
#include "VoxelChunkMap.h"

#if !UE_BUILD_SHIPPING

#include "FirstPersonCharacter.h"
#include "MinecraftClone.h"
#include "VoxelWorld.h"
#include "VoxelChunkRenderer.h"

using namespace VoxelGrid;

class FDeepTest : public FVoxelTest
{
public:
	FDeepTest() : FVoxelTest(TEXT("[DEEP]"), LogVoxelGen) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;

private:
	/** Broj izgradenih odsjecaka podzemlja i njihovih instanci u svim ucitanim chunkovima */
	void CountSections(int32& OutBuilt, int32& OutInstances) const;

	/** Nakon 3 s u spilji: svaki izlozeni blok u krugu 24 bloka mora imati vizual */
	void CheckInCave();

	/** Nakon jos 3 s na povrsini: odsjecak spilje mora biti uklonjen */
	void CheckOnSurface();

	FIntVector Cave = FIntVector::ZeroValue;
	bool bCaveOk = false;
};

static TVoxelTestCommand<FDeepTest> GDeepTestCommand(
	TEXT("voxel.deeptest"),
	TEXT("Provjeri da se vizuali spilja grade oko igraca i uklanjaju kad ode."));

void FDeepTest::CountSections(int32& OutBuilt, int32& OutInstances) const
{
	OutBuilt = 0;
	OutInstances = 0;
	for (const TPair<FIntPoint, TUniquePtr<FVoxelChunk>>& Pair : *VoxelWorld->ChunkMap)
	{
		OutInstances += VoxelWorld->Renderer->CountInstances(Pair.Key, false, true);
	}
	OutBuilt = VoxelWorld->Renderer->CountDeepSections();
}

float FDeepTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	AFirstPersonCharacter* P = Player.Get();
	if (!P)
	{
		Warn(TEXT("test: nema igraca"));
		return 0.f;
	}
	const FIntVector Start = World->WorldToGrid(P->GetActorLocation());
	const FIntPoint StartChunk = GridToChunk(Start);

	// Najblize mjesto u spilji: dvije prazne celije nad cvrstom, barem 30
	// blokova ispod praga podzemlja (trazi se u ucitanim chunkovima oko igraca)
	int64 BestDistSq = TNumericLimits<int64>::Max();
	for (const TPair<FIntPoint, TUniquePtr<FVoxelChunk>>& Pair : *World->ChunkMap)
	{
		const FVoxelChunk& Chunk = *Pair.Value;
		const FChunkRenderData* Render = World->Renderer->FindChunkData(Chunk.Coord);
		if (ChunkDistance(Chunk.Coord, StartChunk) > 4 || !Render || Render->DeepThreshold.Num() != ColumnsPerChunk)
		{
			continue;
		}
		const FIntVector Origin = ChunkOrigin(Chunk.Coord);
		for (int32 LocalY = 0; LocalY < ChunkSize; LocalY++)
		{
			for (int32 LocalX = 0; LocalX < ChunkSize; LocalX++)
			{
				const int64 DX = Origin.X + LocalX - Start.X;
				const int64 DY = Origin.Y + LocalY - Start.Y;
				if (DX * DX + DY * DY >= BestDistSq)
				{
					continue;
				}
				for (int32 Z = Render->DeepThreshold[ColumnIndex(LocalX, LocalY)] - 30; Z > WorldMinZ + 8; Z--)
				{
					if (Chunk.GetBlock(FIntVector(LocalX, LocalY, Z)) == EBlockType::Air
						&& Chunk.GetBlock(FIntVector(LocalX, LocalY, Z + 1)) == EBlockType::Air
						&& Chunk.GetBlock(FIntVector(LocalX, LocalY, Z - 1)) != EBlockType::Air)
					{
						BestDistSq = DX * DX + DY * DY;
						Cave = Origin + FIntVector(LocalX, LocalY, Z);
						break;
					}
				}
			}
		}
	}
	if (BestDistSq == TNumericLimits<int64>::Max())
	{
		Warn(TEXT("test: nema spilje u ucitanim chunkovima oko igraca"));
		return 0.f;
	}

	int32 BuiltBefore = 0;
	int32 InstancesBefore = 0;
	CountSections(BuiltBefore, InstancesBefore);
	UE_LOG(LogVoxelGen, Log, TEXT("[DEEP] test: igrac na povrsini (%d,%d,%d): %d odsjecaka podzemlja, %d instanci; spilja na (%d,%d,%d); UndergroundVisualRadius %d"),
		Start.X, Start.Y, Start.Z, BuiltBefore, InstancesBefore, Cave.X, Cave.Y, Cave.Z, World->UndergroundVisualRadius);

	// Teleport tek nakon 1 s: prvi streaming tick nakon starta vraca igraca
	// koji je ispod povrsine natrag na nju. Let ga drzi na mjestu u spilji.
	Schedule(1.0f, [this]()
	{
		if (AFirstPersonCharacter* Flyer = Player.Get())
		{
			Flyer->SetCreativeFlying(true);
			Flyer->SetActorLocation(VoxelWorld->GridToWorld(Cave.X, Cave.Y, Cave.Z) + FVector(0.f, 0.f, 50.f),
				false, nullptr, ETeleportType::TeleportPhysics);
		}
	});
	Schedule(4.0f, [this]() { CheckInCave(); });
	Schedule(7.0f, [this]() { CheckOnSurface(); });

	return 7.5f;
}

void FDeepTest::CheckInCave()
{
	AVoxelWorld* World = VoxelWorld.Get();
	AFirstPersonCharacter* P = Player.Get();
	if (!World || !P)
	{
		return;
	}
	constexpr int32 Reach = 24;
	int32 Exposed = 0;
	int32 Missing = 0;
	for (int32 Z = FMath::Max(Cave.Z - Reach, WorldMinZ); Z <= FMath::Min(Cave.Z + Reach, WorldMaxZ); Z++)
	{
		for (int32 Y = Cave.Y - Reach; Y <= Cave.Y + Reach; Y++)
		{
			for (int32 X = Cave.X - Reach; X <= Cave.X + Reach; X++)
			{
				const FIntVector Pos(X, Y, Z);
				if (World->GetBlockTypeAt(Pos) != EBlockType::Air && World->IsBlockExposed(Pos) && !World->Blocks.Contains(Pos))
				{
					Exposed++;
					Missing += World->HasBlockInstance(Pos) ? 0 : 1;
				}
			}
		}
	}

	// Nijedan izgradeni odsjecak ne smije biti dalje od radijusa + 1
	const FIntVector PlayerGrid = World->WorldToGrid(P->GetActorLocation());
	const FIntPoint PlayerChunk = GridToChunk(PlayerGrid);
	const int32 PlayerSection = SectionIndex(FMath::Clamp(PlayerGrid.Z, WorldMinZ, WorldMaxZ));
	int32 FarBuilt = 0;
	for (const TPair<FIntPoint, TUniquePtr<FVoxelChunk>>& Pair : *World->ChunkMap)
	{
		const FChunkRenderData* Render = World->Renderer->FindChunkData(Pair.Key);
		for (int32 Section = 0; Section < SectionsPerChunk && Render; Section++)
		{
			if ((Render->DeepBuiltMask & (1u << Section))
				&& FMath::Max(ChunkDistance(Pair.Key, PlayerChunk), FMath::Abs(Section - PlayerSection)) > World->UndergroundVisualRadius + 1)
			{
				FarBuilt++;
			}
		}
	}
	int32 Built = 0;
	int32 Instances = 0;
	CountSections(Built, Instances);
	bCaveOk = Missing == 0 && FarBuilt == 0 && Exposed > 0;
	UE_LOG(LogVoxelGen, Log, TEXT("[DEEP] u spilji: igrac na Z=%d (spilja Z=%d), %d odsjecaka podzemlja, %d instanci; izlozenih blokova u krugu %d: %d, bez vizuala %d (ocekivano 0); predalekih odsjecaka %d (ocekivano 0)"),
		PlayerGrid.Z, Cave.Z, Built, Instances, Reach, Exposed, Missing, FarBuilt);

	// Natrag nad povrsinu, vodoravno dovoljno daleko da odsjecak spilje izade
	// iz radijusa + 1 pri bilo kojoj postavci UndergroundVisualRadius
	const int32 AwayX = Cave.X + (World->UndergroundVisualRadius + 3) * ChunkSize;
	P->SetActorLocation(World->GridToWorld(AwayX, Cave.Y, World->GetGroundHeightAt(AwayX, Cave.Y) + 12),
		false, nullptr, ETeleportType::TeleportPhysics);
}

void FDeepTest::CheckOnSurface()
{
	AVoxelWorld* World = VoxelWorld.Get();
	AFirstPersonCharacter* P = Player.Get();
	if (!World || !P)
	{
		return;
	}
	const FChunkRenderData* CaveChunk = World->Renderer->FindChunkData(GridToChunk(Cave));
	const bool bCaveSectionBuilt = CaveChunk && (CaveChunk->DeepBuiltMask & (1u << SectionIndex(Cave.Z)));
	const int32 PlayerZ = World->WorldToGrid(P->GetActorLocation()).Z;
	int32 Built = 0;
	int32 Instances = 0;
	CountSections(Built, Instances);
	UE_LOG(LogVoxelGen, Log, TEXT("[DEEP] opet na povrsini: igrac na Z=%d, %d odsjecaka podzemlja, %d instanci; odsjecak spilje %s"),
		PlayerZ, Built, Instances, bCaveSectionBuilt ? TEXT("JOS IZGRADEN") : TEXT("uklonjen"));
	P->SetCreativeFlying(false);
	UE_LOG(LogVoxelGen, Log, TEXT("[DEEP] test GOTOVO: vizuali u spilji %s, uklanjanje %s -> %s"),
		bCaveOk ? TEXT("potpuni") : TEXT("NEPOTPUNI"), bCaveSectionBuilt ? TEXT("NIJE radilo") : TEXT("radi"),
		bCaveOk && !bCaveSectionBuilt ? TEXT("OK") : TEXT("FAIL"));
}

#endif
