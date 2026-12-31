// voxel.boundstest: granice konacnog svijeta ([BOUNDS] u logu, Docs/PLAN_Stargate.md). Pokrece se s -VoxelWorld=World2:
// granice i seed iz JSON-a, nijedan ucitan chunk izvan granica, stupci izvan granica prazni, a rubni puni i s
// vizualima odrezane stijene, visine izvan granica, postavljanje bloka i nevidljiv zid koji zaustavi igraca.
// Pocinje 6 s nakon starta, kad je streaming oko igraca gotov. Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "Components/CapsuleComponent.h"
#include "ChunkGenerator.h"
#include "FirstPersonCharacter.h"
#include "MinecraftClone.h"
#include "VoxelChunkMap.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"

using namespace VoxelGrid;

class FBoundsTest : public FVoxelTest
{
public:
	FBoundsTest() : FVoxelTest(TEXT("[BOUNDS]"), LogVoxelWorld) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;

private:
	/** Provjere podataka, vizuala i postavljanja; zatim igrac krene prema zidu */
	void Begin();

	/** Stupac u kojem igrac hoda prema zidu X = MinX */
	FIntVector WalkStart = FIntVector::ZeroValue;
};

static TVoxelTestCommand<FBoundsTest> GBoundsTestCommand(
	TEXT("voxel.boundstest"),
	TEXT("Provjeri granice konacnog svijeta (pokrenuti s -VoxelWorld=World2): generacija, streaming, postavljanje, zid."));

float FBoundsTest::Run(const TArray<FString>& Args)
{
	Schedule(6.0f, [this]() { Begin(); });
	return 10.0f;
}

void FBoundsTest::Begin()
{
	AVoxelWorld* World = VoxelWorld.Get();
	AFirstPersonCharacter* P = Player.Get();
	if (!World || !P)
	{
		Check(false, TEXT("test: nema svijeta ili igraca"));
		Finish();
		return;
	}

	// 1. Granice i seed iz Content/Data/Worlds/World2.json
	const FWorldBounds& Bounds = World->GetWorldBounds();
	Check(Bounds.bLimitX && Bounds.MinX == 0 && Bounds.MaxX == 99 && Bounds.bLimitY && Bounds.MinY == 0 && Bounds.MaxY == 9999
		&& World->WorldSeed == 20261228,
		FString::Printf(TEXT("JSON svijeta: X %d..%d, Y %d..%d, seed %d (ocekivano 0..99, 0..9999, 20261228)"),
			Bounds.MinX, Bounds.MaxX, Bounds.MinY, Bounds.MaxY, World->WorldSeed));

	const FIntVector PlayerGrid = World->WorldToGridPublic(P->GetActorLocation());
	Log(FString::Printf(TEXT("igrac u (%d,%d,%d), unutar granica %s"), PlayerGrid.X, PlayerGrid.Y, PlayerGrid.Z,
		World->IsInWorldBounds(PlayerGrid.X, PlayerGrid.Y) ? TEXT("da") : TEXT("NE")));

	// 2. Streaming: nijedan ucitan chunk nije cijeli izvan granica
	int32 Loaded = 0;
	int32 Outside = 0;
	for (const TPair<FIntPoint, TUniquePtr<FVoxelChunk>>& Pair : *World->ChunkMap)
	{
		Loaded++;
		Outside += Bounds.IntersectsChunk(Pair.Key) ? 0 : 1;
	}
	Check(Loaded > 0 && Outside == 0, FString::Printf(TEXT("streaming: ucitano %d chunkova, izvan granica %d"), Loaded, Outside));

	// 3. Rubni chunkovi: stupci izvan granica prazni, rubni stupci unutar granica imaju tlo. Redak Y igraca,
	// rub X = 0 (chunk 0) i X = 99 (chunk 6, stupci 100-111 su izvan)
	const int32 Y = FMath::Clamp(PlayerGrid.Y, Bounds.MinY, Bounds.MaxY);
	int32 FilledOutside = 0;
	int32 CheckedOutside = 0;
	for (int32 X = Bounds.MaxX + 1; X < (GridToChunk(Bounds.MaxX, Y).X + 1) * ChunkSize; X++)
	{
		if (!World->FindChunk(GridToChunk(X, Y)))
		{
			continue;
		}
		CheckedOutside++;
		for (int32 Z = WorldMinZ; Z <= WorldMaxZ; Z++)
		{
			FilledOutside += World->GetBlockTypeAt(FIntVector(X, Y, Z)) != EBlockType::Air ? 1 : 0;
		}
	}
	const bool bEdgeLoaded = World->FindChunk(GridToChunk(Bounds.MaxX, Y)) != nullptr;
	const int32 GroundMin = World->GetGroundHeightAt(Bounds.MinX, Y);
	const int32 GroundMax = World->GetGroundHeightAt(Bounds.MaxX, Y);
	const bool bGroundMin = World->GetBlockTypeAt(FIntVector(Bounds.MinX, Y, GroundMin)) != EBlockType::Air;
	const bool bGroundMax = World->GetBlockTypeAt(FIntVector(Bounds.MaxX, Y, GroundMax)) != EBlockType::Air;
	Check(bEdgeLoaded && CheckedOutside == ChunkSize - 1 - (Bounds.MaxX & ChunkSizeMask) && FilledOutside == 0
		&& bGroundMin && bGroundMax,
		FString::Printf(TEXT("rub: rubni chunk %s, stupaca izvan granica %d s %d blokova, tlo na X=%d %s (Z=%d), na X=%d %s (Z=%d)"),
			bEdgeLoaded ? TEXT("ucitan") : TEXT("NIJE ucitan"), CheckedOutside, FilledOutside,
			Bounds.MinX, bGroundMin ? TEXT("da") : TEXT("NE"), GroundMin, Bounds.MaxX, bGroundMax ? TEXT("da") : TEXT("NE"), GroundMax));

	// 4. Visine i more izvan granica
	const int32 TerrainOut = World->GetTerrainHeightAt(Bounds.MinX - 1, Y);
	const int32 GroundOut = World->GetGroundHeightAt(Bounds.MinX - 1, Y);
	const int32 SeaY = FMath::Clamp(PlayerGrid.Y, Bounds.MinY, Bounds.MaxY);
	const bool bSeaOut = FChunkGenerator::IsSeaWater(World->ChunkMap->GetGenParams(), Bounds.MinX - 1, SeaY, WorldMinZ + 1);
	Check(TerrainOut == WorldMinZ - 1 && GroundOut == WorldMinZ - 1 && !bSeaOut,
		FString::Printf(TEXT("izvan granica: visina terena %d, tla %d (ocekivano %d), more %s"),
			TerrainOut, GroundOut, WorldMinZ - 1, bSeaOut ? TEXT("DA") : TEXT("ne")));

	// 5. Odrezana stijena na rubu ima vizuale: puni blok 20 ispod tla u rubnom stupcu je izlozen zraku izvan granica
	int32 CliffZ = GroundMin - 20;
	while (CliffZ > WorldMinZ && !World->IsFullCube(World->GetBlockTypeAt(FIntVector(Bounds.MinX, Y, CliffZ))))
	{
		CliffZ--;
	}
	const bool bCliffVisual = World->HasBlockInstance(FIntVector(Bounds.MinX, Y, CliffZ));
	Check(bCliffVisual, FString::Printf(TEXT("odrezana stijena: blok (%d,%d,%d) %s ima vizual"),
		Bounds.MinX, Y, CliffZ, bCliffVisual ? TEXT("") : TEXT("NE")));

	// 6. Postavljanje: izvan granica odbijeno, na rubnom stupcu prolazi
	const bool bPlacedOutside = World->PlaceBlockAt(FIntVector(Bounds.MinX - 1, Y, GroundMin + 1), EBlockType::Stone);
	const bool bItemOutside = World->PlaceItemAt(FIntVector(Bounds.MinX - 1, Y, GroundMin + 1), EItemType::Stone,
		FIntVector(0, 0, 1), FVector(0.0, 0.0, -1.0));
	const FIntVector Inside(Bounds.MinX, Y, GroundMin + 1);
	const bool bPlacedInside = World->GetBlockTypeAt(Inside) == EBlockType::Air && World->PlaceBlockAt(Inside, EBlockType::Stone);
	if (bPlacedInside)
	{
		World->SetBlockType(Inside.X, Inside.Y, Inside.Z, EBlockType::Air);
	}
	Check(!bPlacedOutside && !bItemOutside && bPlacedInside,
		FString::Printf(TEXT("postavljanje: izvan granica blok %s, predmet %s; na rubu %s"),
			bPlacedOutside ? TEXT("POSTAVLJEN") : TEXT("odbijen"), bItemOutside ? TEXT("POSTAVLJEN") : TEXT("odbijen"),
			bPlacedInside ? TEXT("postavljen") : TEXT("NIJE postavljen")));

	// 7. Zid: cetiri nevidljiva zida; igrac hoda prema X = MinX po ravnom podu od tri bloka i stane uz zid
	Check(World->BoundaryWalls.Num() == 4, FString::Printf(TEXT("zidovi: %d (ocekivano 4)"), World->BoundaryWalls.Num()));
	WalkStart = FIntVector(Bounds.MinX + 2, Y, GroundMin + 1);
	for (int32 X = Bounds.MinX; X <= WalkStart.X; X++)
	{
		World->SetBlockType(X, Y, GroundMin, EBlockType::Stone);
		for (int32 Z = GroundMin + 1; Z <= GroundMin + 3; Z++)
		{
			World->SetBlockType(X, Y, Z, EBlockType::Air);
		}
	}
	P->SetActorLocation(World->GridToWorld(WalkStart.X, WalkStart.Y, WalkStart.Z)
		+ FVector(0.f, 0.f, P->GetDefaultHalfHeight() - VoxelConstants::BlockSize * 0.5f + 2.f));
	if (AController* Controller = P->GetController())
	{
		Controller->SetControlRotation(FRotator(0.f, 180.f, 0.f));
	}
	Schedule(0.3f, [this]() { if (Player.IsValid()) { Player->SimulateInput(ESimulatedInput::MoveForward, true); } });
	Schedule(3.0f, [this]()
	{
		AVoxelWorld* W = VoxelWorld.Get();
		AFirstPersonCharacter* Walker = Player.Get();
		if (!W || !Walker)
		{
			Check(false, TEXT("zid: nema svijeta ili igraca"));
			Finish();
			return;
		}
		Walker->SimulateInput(ESimulatedInput::MoveForward, false);

		// Unutarnja stranica zida je pola bloka ispred srediste rubnog stupca; srediste lika staje polumjer kapsule dalje
		const double WallFace = W->GridToWorld(W->GetWorldBounds().MinX, 0, 0).X - VoxelConstants::BlockSize * 0.5;
		const double Radius = Walker->GetCapsuleComponent()->GetScaledCapsuleRadius();
		const double Gap = Walker->GetActorLocation().X - WallFace - Radius;
		Check(Gap > -2.0 && Gap < 15.0,
			FString::Printf(TEXT("zid: igrac je krenuo s X=%d i stao %.1f UU od zida (ocekivano 0..15)"), WalkStart.X, Gap));
		Finish();
	});
}

#endif
