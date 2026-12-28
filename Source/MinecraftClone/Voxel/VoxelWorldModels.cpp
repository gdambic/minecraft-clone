// Model bloka po stanju (Docs/PLAN_AllBlocks.md, korak 2): voxel.modeltest.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "Block.h"
#include "BlockRegistry.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

/**
 * voxel.modeltest - provjeri modele po stanju ([MODEL] u logu): ploca s tri
 * modela i ograda slozena iz dijelova. Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelModelTestCmd(
	TEXT("voxel.modeltest"),
	TEXT("Provjeri modele blokova po stanju: plocu i ogradu slozenu iz dijelova."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunModelTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunModelTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Player || !Registry)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[MODEL] test: nema igraca ili registryja"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[MODEL] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const auto BoxText = [](const FBox& Box)
	{
		return FString::Printf(TEXT("(%.1f,%.1f,%.1f)..(%.1f,%.1f,%.1f)"), Box.Min.X, Box.Min.Y, Box.Min.Z, Box.Max.X, Box.Max.Y, Box.Max.Z);
	};
	const auto BoxIs = [](const FBox& Box, const FVector& Min, const FVector& Max)
	{
		return Box.Min.Equals(Min, 0.1) && Box.Max.Equals(Max, 0.1);
	};
	// U kojem je setu chunka instanca na poziciji; INDEX_NONE ako je nema
	const auto InstanceModel = [this](const FIntVector& Pos, UStaticMesh*& OutMesh, FVector& OutLocation)
	{
		OutMesh = nullptr;
		const FVoxelChunk* Chunk = FindChunk(GridToChunk(Pos));
		if (!Chunk)
		{
			return (int32)INDEX_NONE;
		}
		int32 Found = INDEX_NONE;
		int32 Count = 0;
		for (const TPair<FBlockVisualKey, FChunkInstanceSet>& Pair : Chunk->InstanceSets)
		{
			const int32* Index = Pair.Value.GridToInstance.Find(Pos);
			if (Index && Pair.Value.Component)
			{
				Found = Pair.Key.Model;
				Count++;
				OutMesh = Pair.Value.Component->GetStaticMesh();
				FTransform Transform;
				Pair.Value.Component->GetInstanceTransform(*Index, Transform, /*bWorldSpace=*/true);
				OutLocation = Transform.GetLocation();
			}
		}
		// Celija smije imati najvise jednu instancu
		return Count == 1 ? Found : (Count == 0 ? (int32)INDEX_NONE : -2);
	};

	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 12));
	const float Half = BlockSize * 0.5f;

	// 1. Ploca: tri stanja, tri modela, obris svakog prema Minecraftovom obliku
	const EBlockType Slab = EBlockType::SmoothStoneSlab;
	const FBlockDefinition* SlabDef = Registry->GetBlockDefinition(Slab);
	const uint16 Bottom = SlabDef ? SlabDef->WithStatePropertyValue(0, TEXT("type"), TEXT("bottom")) : 0;
	const uint16 Top = SlabDef ? SlabDef->WithStatePropertyValue(0, TEXT("type"), TEXT("top")) : 0;
	const uint16 Double = SlabDef ? SlabDef->WithStatePropertyValue(0, TEXT("type"), TEXT("double")) : 0;
	Check(SlabDef && SlabDef->Models.Num() == 3 && SlabDef->GetNumStates() == 3
		&& SlabDef->GetStateModel(Bottom) != SlabDef->GetStateModel(Top) && SlabDef->GetStateModel(Top) != SlabDef->GetStateModel(Double)
		&& SlabDef->GetStateModel(Bottom) != SlabDef->GetStateModel(Double),
		FString::Printf(TEXT("ploca: stanja %d (3), modela %d (3), model po stanju %d/%d/%d (razliciti)"),
			SlabDef ? SlabDef->GetNumStates() : 0, SlabDef ? SlabDef->Models.Num() : 0,
			SlabDef ? SlabDef->GetStateModel(Bottom) : -1, SlabDef ? SlabDef->GetStateModel(Top) : -1, SlabDef ? SlabDef->GetStateModel(Double) : -1));
	if (!SlabDef)
	{
		return 0.f;
	}

	const FBox BottomBox = GetBlockOutlineBox(Slab, Bottom);
	const FBox TopBox = GetBlockOutlineBox(Slab, Top);
	const FBox DoubleBox = GetBlockOutlineBox(Slab, Double);
	Check(BoxIs(BottomBox, FVector(-Half, -Half, -Half), FVector(Half, Half, 0.))
		&& BoxIs(TopBox, FVector(-Half, -Half, 0.), FVector(Half, Half, Half))
		&& BoxIs(DoubleBox, FVector(-Half), FVector(Half)),
		FString::Printf(TEXT("obris ploce: donja %s, gornja %s, dvostruka %s"), *BoxText(BottomBox), *BoxText(TopBox), *BoxText(DoubleBox)));

	// 2. Promjena stanja seli instancu u set drugog modela; polozaj instance je srediste celije
	const FIntVector SlabPos = Base;
	UStaticMesh* Mesh = nullptr;
	FVector Location = FVector::ZeroVector;
	const bool bSlabPlaced = PlaceBlockAt(SlabPos, Slab, Bottom);
	const int32 ModelPlaced = InstanceModel(SlabPos, Mesh, Location);
	const bool bPlacedMesh = Mesh && Mesh == GetModelMesh(Slab, SlabDef->GetStateModel(Bottom));
	const bool bToTop = SetBlockStateAt(SlabPos, Top);
	const int32 ModelTop = InstanceModel(SlabPos, Mesh, Location);
	const bool bTopMesh = Mesh && Mesh == GetModelMesh(Slab, SlabDef->GetStateModel(Top));
	Check(bSlabPlaced && bToTop && ModelPlaced == SlabDef->GetStateModel(Bottom) && ModelTop == SlabDef->GetStateModel(Top)
		&& bPlacedMesh && bTopMesh && Location.Equals(GridToWorld(SlabPos.X, SlabPos.Y, SlabPos.Z), 0.1),
		FString::Printf(TEXT("ploca u svijetu: donja u setu modela %d (%d), nakon promjene stanja u setu %d (%d), mesh %s, pomak instance %.1f (0)"),
			ModelPlaced, SlabDef->GetStateModel(Bottom), ModelTop, SlabDef->GetStateModel(Top),
			bPlacedMesh && bTopMesh ? TEXT("odgovara modelu") : TEXT("NE odgovara modelu"),
			FVector::Dist(Location, GridToWorld(SlabPos.X, SlabPos.Y, SlabPos.Z))));

	// 3. Fokusirani blok (actor) nosi mesh svog stanja i mijenja ga sa stanjem
	ABlock* Promoted = PromoteToActor(SlabPos);
	const bool bPromotedMesh = Promoted && Promoted->MeshComponent
		&& Promoted->MeshComponent->GetStaticMesh() == GetModelMesh(Slab, SlabDef->GetStateModel(Top));
	const bool bNoInstanceWhilePromoted = !HasBlockInstance(SlabPos);
	SetBlockStateAt(SlabPos, Double);
	const bool bDoubleMesh = Promoted && Promoted->MeshComponent
		&& Promoted->MeshComponent->GetStaticMesh() == GetModelMesh(Slab, SlabDef->GetStateModel(Double));
	DemoteToInstance(SlabPos);
	const int32 ModelDouble = InstanceModel(SlabPos, Mesh, Location);
	Check(bPromotedMesh && bNoInstanceWhilePromoted && bDoubleMesh && ModelDouble == SlabDef->GetStateModel(Double),
		FString::Printf(TEXT("fokusirana ploca: mesh gornje %s, bez instance dok je actor %s, mesh dvostruke %s, nakon fokusa u setu modela %d (%d)"),
			bPromotedMesh ? TEXT("da") : TEXT("NE"), bNoInstanceWhilePromoted ? TEXT("da") : TEXT("NE"),
			bDoubleMesh ? TEXT("da") : TEXT("NE"), ModelDouble, SlabDef->GetStateModel(Double)));

	// 4. Ograda: 16 stanja, 16 slozenih modela; precka ide na stranu koju svojstvo imenuje
	const EBlockType Fence = EBlockType::OakFence;
	const FBlockDefinition* FenceDef = Registry->GetBlockDefinition(Fence);
	if (!FenceDef)
	{
		Check(false, TEXT("ograda: nema definicije"));
		return 0.f;
	}
	TSet<int32> FenceModels;
	for (int32 State = 0; State < FenceDef->GetNumStates(); State++)
	{
		FenceModels.Add(FenceDef->GetStateModel((uint16)State));
	}
	Check(FenceDef->GetNumStates() == 16 && FenceModels.Num() == 16,
		FString::Printf(TEXT("ograda: stanja %d (16), razlicitih modela %d (16)"), FenceDef->GetNumStates(), FenceModels.Num()));

	// Stup je 4 piksela sirok (6..10), precka seze do ruba celije
	const double Post = BlockSize * 2.0 / 16.0;
	struct FFenceCase
	{
		const TCHAR* Name;
		const TCHAR* Sides;   // koja su svojstva true
		FVector Min;
		FVector Max;
	};
	const FFenceCase Cases[] = {
		{ TEXT("bez spoja"), TEXT(""), FVector(-Post, -Post, -Half), FVector(Post, Post, Half) },
		{ TEXT("north"), TEXT("north"), FVector(-Post, -Half, -Half), FVector(Post, Post, Half) },
		{ TEXT("east"), TEXT("east"), FVector(-Post, -Post, -Half), FVector(Half, Post, Half) },
		{ TEXT("south"), TEXT("south"), FVector(-Post, -Post, -Half), FVector(Post, Half, Half) },
		{ TEXT("west"), TEXT("west"), FVector(-Half, -Post, -Half), FVector(Post, Post, Half) },
		{ TEXT("sve cetiri"), TEXT("north,east,south,west"), FVector(-Half, -Half, -Half), FVector(Half, Half, Half) },
	};
	const auto FenceState = [FenceDef](const FString& Sides)
	{
		uint16 State = 0;
		TArray<FString> Names;
		Sides.ParseIntoArray(Names, TEXT(","));
		for (const FString& Name : Names)
		{
			State = FenceDef->WithStatePropertyValue(State, Name, TEXT("true"));
		}
		return State;
	};
	for (const FFenceCase& Case : Cases)
	{
		const FBox Box = GetBlockOutlineBox(Fence, FenceState(Case.Sides));
		Check(BoxIs(Box, Case.Min, Case.Max), FString::Printf(TEXT("obris ograde, %s: %s"), Case.Name, *BoxText(Box)));
	}

	// 5. Ograda u svijetu: jedna instanca u setu modela svog stanja; nakon ponovnog ucitavanja chunka isto
	const FIntVector FencePos = Base + FIntVector(2, 0, 0);
	const uint16 Corner = FenceState(TEXT("north,east"));
	const bool bFencePlaced = PlaceBlockAt(FencePos, Fence, Corner);
	const int32 FenceModelPlaced = InstanceModel(FencePos, Mesh, Location);
	const FIntPoint Coord = GridToChunk(FencePos);
	UnloadChunk(Coord);
	ApplyChunkVisuals(LoadChunkData(Coord));
	const int32 FenceModelReloaded = InstanceModel(FencePos, Mesh, Location);
	const int32 SlabModelReloaded = GridToChunk(SlabPos) == Coord ? InstanceModel(SlabPos, Mesh, Location) : SlabDef->GetStateModel(Double);
	Check(bFencePlaced && FenceModelPlaced == FenceDef->GetStateModel(Corner) && FenceModelReloaded == FenceModelPlaced
		&& GetBlockStateAt(FencePos) == Corner && SlabModelReloaded == SlabDef->GetStateModel(Double),
		FString::Printf(TEXT("ograda u svijetu: u setu modela %d (%d), nakon ponovnog ucitavanja chunka %d, ploca %d (%d)"),
			FenceModelPlaced, FenceDef->GetStateModel(Corner), FenceModelReloaded, SlabModelReloaded, SlabDef->GetStateModel(Double)));

	// 6. Lom uklanja instancu iz seta u kojem jest
	DestroyBlockAt(FencePos, /*bDropItems=*/false);
	DestroyBlockAt(SlabPos, /*bDropItems=*/false);
	Check(!HasBlockInstance(FencePos) && !HasBlockInstance(SlabPos) && GetBlockTypeAt(FencePos) == EBlockType::Air,
		FString::Printf(TEXT("nakon loma: instanca ograde %s, instanca ploce %s"),
			HasBlockInstance(FencePos) ? TEXT("OSTALA") : TEXT("uklonjena"), HasBlockInstance(SlabPos) ? TEXT("OSTALA") : TEXT("uklonjena")));

	UE_LOG(LogVoxelBlocks, Log, TEXT("[MODEL] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 1.0f;
}
