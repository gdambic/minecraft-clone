// Gradevine po nacrtu (Docs/PLAN_Structures.md): nacrt je JSON u
// Content/Data/Structures (pise ga Scripts/grabcraft_import.py), a svijet ga
// slaze sloj po sloj ispred igraca (voxel.build). Nacrt ucitava VoxelStructure.h, test je u Tests/BuildTest.cpp.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "VoxelStructure.h"
#include "BlockRegistry.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** Razmak izmedu slojeva pri gradnji, u sekundama */
	constexpr float StructureLayerSeconds = 0.5f;

	/** Koliko blokova ispred igraca pocinje gradevina */
	constexpr int32 StructureDistance = 3;

	/** Gradnja u tijeku: slojevi se postavljaju jedan po jedan na timeru */
	struct FStructureJob
	{
		FString Name;
		FVoxelStructure Structure;
		FIntVector Origin = FIntVector::ZeroValue;
		int32 NextLayer = 0;
		int32 Placed = 0;

		/** Blokovi kojima oslonac jos nije postavljen (gumb na stropu bloka iz visega sloja) */
		TArray<FStructureBlock> Waiting;
		FTimerHandle Timer;
	};

	AVoxelWorld* FindVoxelWorldForStructures(UWorld* World)
	{
		for (TActorIterator<AVoxelWorld> It(World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	}
}

/**
 * voxel.build <ime> [instant] - slozi gradevinu iz Content/Data/Structures/<ime>.json
 * ispred igraca, sloj po sloj ([BUILD] u logu). Bez imena ispise dostupne nacrte.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelBuildCmd(
	TEXT("voxel.build"),
	TEXT("Slozi gradevinu po nacrtu ispred igraca: voxel.build <ime> [instant]. Bez imena ispise nacrte."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			AVoxelWorld* VoxelWorld = World ? FindVoxelWorldForStructures(World) : nullptr;
			if (!VoxelWorld)
			{
				return;
			}
			if (Args.Num() == 0)
			{
				TArray<FString> Files;
				IFileManager::Get().FindFiles(Files, *(VoxelStructure::Directory() / TEXT("*.json")), true, false);
				UE_LOG(LogVoxelBlocks, Log, TEXT("[BUILD] nacrti u %s: %s"), *VoxelStructure::Directory(),
					Files.Num() > 0 ? *FString::Join(Files, TEXT(", ")).Replace(TEXT(".json"), TEXT("")) : TEXT("nema nijednog"));
				return;
			}
			VoxelWorld->BuildStructure(Args[0], Args.Num() > 1 && Args[1].Equals(TEXT("instant"), ESearchCase::IgnoreCase));
		}));

bool AVoxelWorld::FindStructureOrigin(const FIntVector& Size, FIntVector& OutOrigin) const
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!Player)
	{
		return false;
	}

	// Gradevina se ne zakrece (smjerovi blokova ostaju kao u nacrtu): stoji
	// StructureDistance blokova od igraca u vodoravnom smjeru njegovog pogleda,
	// poravnata po sredini na drugoj osi
	const FIntVector PlayerCell = WorldToGrid(Player->GetActorLocation());
	const FVector Look = Player->GetControlRotation().Vector();
	FIntVector Origin = PlayerCell;
	if (FMath::Abs(Look.X) >= FMath::Abs(Look.Y))
	{
		Origin.X = Look.X >= 0. ? PlayerCell.X + StructureDistance : PlayerCell.X - StructureDistance - (Size.X - 1);
		Origin.Y = PlayerCell.Y - Size.Y / 2;
	}
	else
	{
		Origin.Y = Look.Y >= 0. ? PlayerCell.Y + StructureDistance : PlayerCell.Y - StructureDistance - (Size.Y - 1);
		Origin.X = PlayerCell.X - Size.X / 2;
	}

	// Najnizi sloj stoji na najvisem bloku pod tlocrtom, da nista ne zavrsi u tlu
	int32 Top = WorldMinZ;
	for (int32 X = 0; X < Size.X; X++)
	{
		for (int32 Y = 0; Y < Size.Y; Y++)
		{
			const int32 Start = FMath::Min(PlayerCell.Z + 16, WorldMaxZ);
			for (int32 Z = Start; Z >= FMath::Max(Start - 64, WorldMinZ); Z--)
			{
				if (GetBlockTypeAt(FIntVector(Origin.X + X, Origin.Y + Y, Z)) != EBlockType::Air)
				{
					Top = FMath::Max(Top, Z);
					break;
				}
			}
		}
	}
	Origin.Z = Top + 1;
	if (Origin.Z + Size.Z - 1 > WorldMaxZ)
	{
		return false;
	}
	OutOrigin = Origin;
	return true;
}

bool AVoxelWorld::BuildStructure(const FString& Name, bool bInstant)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	TSharedRef<FStructureJob> Job = MakeShared<FStructureJob>();
	Job->Name = Name;
	FString Error;
	if (!Registry || !VoxelStructure::Load(Registry, Name, Job->Structure, Error))
	{
		UE_LOG(LogVoxelBlocks, Error, TEXT("[BUILD] %s: %s"), *Name, Registry ? *Error : TEXT("nema registryja"));
		return false;
	}
	if (!FindStructureOrigin(Job->Structure.Size, Job->Origin))
	{
		UE_LOG(LogVoxelBlocks, Error, TEXT("[BUILD] %s: nema igraca ili gradevina ne stane ispod vrha svijeta"), *Name);
		return false;
	}

	const FVoxelStructure& Structure = Job->Structure;
	UE_LOG(LogVoxelBlocks, Log, TEXT("[BUILD] %s (%s): %d x %d x %d, slojeva %d, blokova %d, ugao na (%d,%d,%d)"),
		*Name, *Structure.DisplayName, Structure.Size.X, Structure.Size.Y, Structure.Size.Z,
		Structure.Layers.Num(), Structure.NumBlocks(), Job->Origin.X, Job->Origin.Y, Job->Origin.Z);

	TWeakObjectPtr<AVoxelWorld> WeakThis(this);
	const auto Step = [WeakThis, Job]()
	{
		AVoxelWorld* World = WeakThis.Get();
		const UBlockRegistry* StepRegistry = World ? UBlockRegistry::Get(World) : nullptr;
		if (!StepRegistry)
		{
			return true;
		}
		const TArray<FStructureBlock>& Layer = Job->Structure.Layers[Job->NextLayer];
		const int32 Placed = VoxelStructure::PlaceLayer(World, StepRegistry, Job->Origin, Layer, Job->Waiting);
		Job->Placed += Placed;
		Job->NextLayer++;
		UE_LOG(LogVoxelBlocks, Log, TEXT("[BUILD] %s sloj %d od %d: blokova u sloju %d, postavljeno %d, ceka oslonac %d"),
			*Job->Name, Job->NextLayer, Job->Structure.Layers.Num(), Layer.Num(), Placed, Job->Waiting.Num());
		if (Job->NextLayer < Job->Structure.Layers.Num())
		{
			return false;
		}

		for (const FStructureBlock& Block : Job->Waiting)
		{
			const FIntVector Pos = Job->Origin + Block.Offset;
			UE_LOG(LogVoxelBlocks, Warning, TEXT("[BUILD] %s: %s nije postavljen na (%d,%d,%d) - mjesto je zauzeto ili blok nema oslonac"),
				*Job->Name, *VoxelStructure::DescribeBlock(StepRegistry, Block.Type, Block.State), Pos.X, Pos.Y, Pos.Z);
		}
		UE_LOG(LogVoxelBlocks, Log, TEXT("[BUILD] %s GOTOVO: postavljeno %d od %d blokova"),
			*Job->Name, Job->Placed, Job->Structure.NumBlocks());
		return true;
	};

	if (bInstant)
	{
		while (!Step())
		{
		}
		return Job->Placed == Structure.NumBlocks();
	}

	// Prvi sloj odmah, svaki sljedeci nakon StructureLayerSeconds
	if (!Step())
	{
		GetWorldTimerManager().SetTimer(Job->Timer, FTimerDelegate::CreateLambda([WeakThis, Job, Step]()
		{
			if (Step())
			{
				if (AVoxelWorld* World = WeakThis.Get())
				{
					World->GetWorldTimerManager().ClearTimer(Job->Timer);
				}
			}
		}), StructureLayerSeconds, true);
	}
	return true;
}
