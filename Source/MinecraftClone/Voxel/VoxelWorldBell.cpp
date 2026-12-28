// Zvono (Docs/PLAN_AllBlocks.md, korak 9, dio 9e): BellBlock, BellBlockEntity, BellRenderer i BellModel, prepisano iz
// bytecodea 1.21.11. Postavljanje je u PlaceItemInCell, oslonac u CanBlockSurvive; ovdje su zvonjava (onHit, isProperHit,
// attemptToRing), ljuljanje tijela (clientTick, setupAnim), prijelaz izmedu jednog i dva zida (updateShape) i voxel.belltest.
// Signal (redstone), prepad (raideri) i projektili ne postoje u igri. Okvir je model bloka, a tijelo je u modelu stanja
// shaking=false; dok se ljulja, blok je u stanju shaking=true (nije Minecraftovo) i tijelo crta ABlockPartActor.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockModel.h"
#include "BlockPartActor.h"
#include "BlockRegistry.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "LootTable.h"
#include "TimerManager.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** BellBlockEntity.DURATION: ljuljanje traje 50 tickova */
	constexpr int32 GBellDuration = 50;

	/** BellBlock.isProperHit: klik iznad ove visine u bloku (0..1) ne zvoni */
	constexpr double GBellMaxHitHeight = 0.8123999834060669;

	/** Glavna os vektora kao jedinicni smjer (stranica pogotka iz normale) */
	FIntVector DominantDirection(const FVector& Normal)
	{
		const FVector Abs = Normal.GetAbs();
		if (Abs.GetMax() < KINDA_SMALL_NUMBER)
		{
			return FIntVector::ZeroValue;
		}
		if (Abs.X >= Abs.Y && Abs.X >= Abs.Z)
		{
			return FIntVector(Normal.X > 0. ? 1 : -1, 0, 0);
		}
		if (Abs.Y >= Abs.Z)
		{
			return FIntVector(0, Normal.Y > 0. ? 1 : -1, 0);
		}
		return FIntVector(0, 0, Normal.Z > 0. ? 1 : -1);
	}

	/**
	 * BellModel.setupAnim: kut sin(t / pi) / (4 + t / 3); udarac sa sjevera xRot = -kut, s juga xRot = kut, s istoka
	 * zRot = -kut, sa zapada zRot = kut (ModelPart.translateAndRotate, rotationZYX). Minecraftove osi u nasima: x je X,
	 * y je Z, z je Y.
	 */
	FQuat BellBodyRotation(const FIntVector& Direction, float Ticks)
	{
		const float Angle = FMath::Sin(Ticks / UE_PI) / (4.f + Ticks / 3.f);
		float XRot = 0.f;
		float ZRot = 0.f;
		if (Direction == FIntVector(0, -1, 0))
		{
			XRot = -Angle;
		}
		else if (Direction == FIntVector(0, 1, 0))
		{
			XRot = Angle;
		}
		else if (Direction == FIntVector(1, 0, 0))
		{
			ZRot = -Angle;
		}
		else if (Direction == FIntVector(-1, 0, 0))
		{
			ZRot = Angle;
		}
		if (XRot != 0.f)
		{
			// Oko Minecraftove osi x: y' = cy - sz, z' = sy + cz; nasi Y' = cY + sZ, Z' = -sY + cZ
			const float C = FMath::Cos(XRot), S = FMath::Sin(XRot);
			return FQuat(FMatrix(FVector(1., 0., 0.), FVector(0., C, -S), FVector(0., S, C), FVector::ZeroVector));
		}
		if (ZRot != 0.f)
		{
			// Oko Minecraftove osi z: x' = cx - sy, y' = sx + cy; nasi X' = cX - sZ, Z' = sX + cZ
			const float C = FMath::Cos(ZRot), S = FMath::Sin(ZRot);
			return FQuat(FMatrix(FVector(C, 0., S), FVector(0., 1., 0.), FVector(-S, 0., C), FVector::ZeroVector));
		}
		return FQuat::Identity;
	}
}

bool AVoxelWorld::RingBellAt(const FIntVector& Pos, const FVector& HitLocation, const FVector& HitNormal)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry && BehaviorByType[(uint16)Type] == EBlockBehavior::Bell ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return false;
	}

	// BellBlock.isProperHit(state, getDirection, location.y - pos.y): ne odozgo ni odozdo, ne iznad 0.8124 bloka; pod zvoni
	// po osi facing, zid po drugoj vodoravnoj osi, strop sa svake strane
	const FIntVector Direction = DominantDirection(HitNormal);
	const double HitHeight = (HitLocation.Z - GridToWorld(Pos.X, Pos.Y, Pos.Z).Z) / BlockSize + 0.5;
	if (Direction == FIntVector::ZeroValue || Direction.Z != 0 || HitHeight > GBellMaxHitHeight)
	{
		return false;
	}
	const uint16 State = GetBlockStateAt(Pos);
	const FString Attachment = Def->GetStatePropertyValue(State, TEXT("attachment"));
	const FIntVector Facing = Def->GetFacing(State);
	const bool bSameAxis = (Facing.X != 0) == (Direction.X != 0);
	const bool bProper = Attachment == TEXT("ceiling") || (Attachment == TEXT("floor") ? bSameAxis : !bSameAxis);
	if (!bProper)
	{
		return false;
	}
	AttemptToRingBell(Pos, Direction);
	return true;
}

bool AVoxelWorld::AttemptToRingBell(const FIntVector& Pos, const FIntVector& Direction)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	if (BehaviorByType[(uint16)Type] != EBlockBehavior::Bell)
	{
		return false;
	}
	// BellBlockEntity.onHit i triggerEvent: smjer udarca, ljuljanje (iznova od nule ako vec traje)
	FBellSwing& Swing = BellSwings.FindOrAdd(Pos);
	Swing.Ticks = 0;
	Swing.Direction = Direction;
	StartBellBody(Pos, Swing);
	// Level.playSound(BELL_BLOCK, BLOCKS, 2.0, 1.0)
	PlayEventSoundAt(Pos, TEXT("block.bell.use"), 2.f, 1.f);
	return true;
}

ABlockPartActor* AVoxelWorld::GetBellBodyActor(const FIntVector& Pos) const
{
	const FBellSwing* Swing = BellSwings.Find(Pos);
	return Swing ? Swing->Actor.Get() : nullptr;
}

void AVoxelWorld::TickBells()
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Registry)
	{
		return;
	}
	for (auto It = BellSwings.CreateIterator(); It; ++It)
	{
		const FIntVector Pos = It.Key();
		FBellSwing& Swing = It.Value();
		const EBlockType Type = GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = BehaviorByType[(uint16)Type] == EBlockBehavior::Bell ? Registry->GetBlockDefinition(Type) : nullptr;

		// BellBlockEntity.tick: ticks raste dok se ljulja, na 50 ljuljanje stane
		Swing.Ticks++;
		if (!Def || Swing.Ticks >= GBellDuration)
		{
			if (Def)
			{
				SetBlockStateAt(Pos, Def->WithStatePropertyValue(GetBlockStateAt(Pos), TEXT("shaking"), TEXT("false")));
			}
			if (Swing.Actor.IsValid())
			{
				Swing.Actor->Destroy();
			}
			It.RemoveCurrent();
			continue;
		}
		StartBellBody(Pos, Swing);
	}
}

void AVoxelWorld::StartBellBody(const FIntVector& Pos, FBellSwing& Swing)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const EBlockType Type = GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Registry && BehaviorByType[(uint16)Type] == EBlockBehavior::Bell ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return;
	}
	// Okvir bez tijela; tijelo je zaseban mesh u prostoru tocke ljuljanja
	const uint16 State = GetBlockStateAt(Pos);
	const uint16 Wanted = Def->WithStatePropertyValue(State, TEXT("shaking"), TEXT("true"));
	if (Wanted != State)
	{
		SetBlockStateAt(Pos, Wanted);
	}
	UStaticMesh* Mesh = BellBodyMeshes.FindRef(Type);
	const int32* ModelIndex = Def->ModelIndexByName.Find(TEXT("body"));
	const FBlockAssets* Assets = BlockAssetCache.Find(Type);
	if (!Mesh && ModelIndex && Def->Models.IsValidIndex(*ModelIndex) && Assets)
	{
		FBlockModel Model = *Def->Models[*ModelIndex];
		const FVector3f Shift = FVector3f(8.f) - Def->BellPivot;
		for (FBlockModelQuad& Quad : Model.Quads)
		{
			for (FVector3f& Position : Quad.Positions)
			{
				Position += Shift;
			}
		}
		Mesh = BlockModel::BuildStaticMesh(this, FName(*FString::Printf(TEXT("SM_BellBody_%s"),
			*StaticEnum<EBlockType>()->GetNameStringByValue((int64)Type))), Model, Assets->Material,
			FBox(FVector(-BlockSize), FVector(BlockSize)), BlockSize);
		BellBodyMeshes.Add(Type, Mesh);
	}
	if (!Swing.Actor.IsValid())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector Pivot = GridToWorld(Pos.X, Pos.Y, Pos.Z) + BlockModel::McToLocal(Def->BellPivot, BlockSize);
		Swing.Actor = GetWorld()->SpawnActor<ABlockPartActor>(ABlockPartActor::StaticClass(), FTransform(Pivot), Params);
	}
	if (Swing.Actor.IsValid() && Swing.Actor->GetPartComponent()->GetStaticMesh() != Mesh)
	{
		Swing.Actor->SetPartMesh(Mesh);
	}
}

void AVoxelWorld::UpdateBellVisuals(float Partial)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Registry || BellSwings.Num() == 0)
	{
		return;
	}
	for (TPair<FIntVector, FBellSwing>& Pair : BellSwings)
	{
		ABlockPartActor* Actor = Pair.Value.Actor.Get();
		const EBlockType Type = GetBlockTypeAt(Pair.Key);
		const FBlockDefinition* Def = Actor ? Registry->GetBlockDefinition(Type) : nullptr;
		if (!Def || Def->Behavior != EBlockBehavior::Bell)
		{
			continue;
		}
		// BellRenderer.extractRenderState: ticks + partialTick; tijelo se ne okrece po smjeru zvona
		const FVector Pivot = GridToWorld(Pair.Key.X, Pair.Key.Y, Pair.Key.Z) + BlockModel::McToLocal(Def->BellPivot, BlockSize);
		Actor->SetActorLocationAndRotation(Pivot, BellBodyRotation(Pair.Value.Direction, (float)Pair.Value.Ticks + Partial));
	}
}

void AVoxelWorld::StopBellsInChunk(const FIntPoint& Coord)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	for (auto It = BellSwings.CreateIterator(); It; ++It)
	{
		if (GridToChunk(It.Key()) != Coord)
		{
			continue;
		}
		// Podaci chunka ostaju u memoriji: zvono se vrati u mirovanje
		const EBlockType Type = GetBlockTypeAt(It.Key());
		const FBlockDefinition* Def = Registry && BehaviorByType[(uint16)Type] == EBlockBehavior::Bell ? Registry->GetBlockDefinition(Type) : nullptr;
		if (Def)
		{
			SetBlockData(It.Key(), Type, /*bMarkModified=*/true, Def->WithStatePropertyValue(GetBlockStateAt(It.Key()), TEXT("shaking"), TEXT("false")));
		}
		if (It.Value().Actor.IsValid())
		{
			It.Value().Actor->Destroy();
		}
		It.RemoveCurrent();
	}
}

uint16 AVoxelWorld::GetBellConnectedState(const FBlockDefinition& Def, const FIntVector& Pos, uint16 State) const
{
	// BellBlock.updateShape za susjede na osi facing. Zvono na dva zida: susjed u smjeru direction kojem stranica direction
	// (ne ona prema zvonu, kao u jaru) nije cvrsta -> jedan zid, facing suprotno od direction. Zvono na jednom zidu: susjed
	// nasuprot zidu sa cvrstom stranicom facing -> dva zida
	const FString Attachment = Def.GetStatePropertyValue(State, TEXT("attachment"));
	const FIntVector Facing = Def.GetFacing(State);
	if (Facing == FIntVector::ZeroValue)
	{
		return State;
	}
	if (Attachment == TEXT("double_wall"))
	{
		for (const FIntVector& Direction : { Facing, Facing * -1 })
		{
			if (!IsFaceSturdy(Pos + Direction, Direction))
			{
				const uint16 Single = Def.WithStatePropertyValue(State, TEXT("attachment"), TEXT("single_wall"));
				return Def.WithStatePropertyValue(Single, TEXT("facing"), BlockFacing::NameFromDirection(Direction * -1));
			}
		}
	}
	else if (Attachment == TEXT("single_wall") && IsFaceSturdy(Pos - Facing, Facing))
	{
		return Def.WithStatePropertyValue(State, TEXT("attachment"), TEXT("double_wall"));
	}
	return State;
}

/**
 * voxel.belltest - provjeri dio 9e ([BELL] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelBellTestCmd(
	TEXT("voxel.belltest"),
	TEXT("Provjeri dio 9e: zvono (postavljanje, oslonac, jedan i dva zida, zvonjava po strani, ljuljanje, plijen)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunBellTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunBellTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Bell = Registry ? Registry->GetBlockDefinition(EBlockType::Bell) : nullptr;
	if (!Player || !Bell)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[BELL] test: nema igraca ili zvona u registryju"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[BELL] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const auto Describe = [this, Bell](const FIntVector& Pos)
	{
		if (GetBlockTypeAt(Pos) != EBlockType::Bell)
		{
			return StaticEnum<EBlockType>()->GetNameStringByValue((int64)GetBlockTypeAt(Pos));
		}
		const uint16 State = GetBlockStateAt(Pos);
		return FString::Printf(TEXT("%s %s"), *Bell->GetStatePropertyValue(State, TEXT("attachment")), *Bell->GetStatePropertyValue(State, TEXT("facing")));
	};
	TSet<AItemDrop*> Seen;
	for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
	{
		Seen.Add(*It);
	}
	const auto NewDrops = [this, &Seen]()
	{
		FString Text;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			if (!Seen.Contains(*It))
			{
				Text += (Text.IsEmpty() ? TEXT("") : TEXT(",")) + StaticEnum<EItemType>()->GetNameStringByValue((int64)It->ItemType);
				It->Destroy();
			}
		}
		return Text.IsEmpty() ? FString(TEXT("nista")) : Text;
	};

	// 1. Podaci iz dumpa: 4 nacina vjesanja x 4 smjera x powered x shaking, cvrstoca 5 (rukom 7.5 s), krampa bez obveze,
	//    zvuk nakovnja, tocka ljuljanja (8, 12, 8), modeli okvira i tijela, predmet i zvuk zvonjave
	{
		TArray<FString> Wrong;
		const auto Expect = [&Wrong](bool bOk, const TCHAR* What) { if (!bOk) { Wrong.Add(What); } };
		Expect(Bell->Behavior == EBlockBehavior::Bell && Bell->GetNumStates() == 64, TEXT("ponasanje i 64 stanja"));
		Expect(FMath::IsNearlyEqual(Bell->TimeToDestroy, 7.5f) && Bell->ToolClass == EToolClass::Pickaxe && !Bell->bRequiresTool, TEXT("kopanje"));
		Expect(!Bell->bFullCube && !Bell->bBlocksLight && Bell->bHasCollision, TEXT("oblik"));
		Expect(Bell->BellPivot.Equals(FVector3f(8.f, 12.f, 8.f)), TEXT("tocka ljuljanja"));
		Expect(Bell->ModelIndexByName.Contains(TEXT("body")) && Bell->ModelIndexByName.Contains(TEXT("bell_floor"))
			&& Bell->ModelIndexByName.Contains(TEXT("bell_between_walls_y90")), TEXT("modeli"));
		Expect(Registry->GetItemDefinition(EItemType::Bell) != nullptr, TEXT("predmet"));
		Expect(Registry->GetRandomBlockSound(EBlockType::Bell, EBlockSoundEvent::Place) != nullptr, TEXT("zvuk postavljanja"));
		float Volume = 0.f, Pitch = 0.f;
		Expect(Registry->GetEventSound(TEXT("block.bell.use"), Volume, Pitch) != nullptr, TEXT("zvuk block.bell.use"));
		Check(Wrong.Num() == 0, FString::Printf(TEXT("podaci: zvono; krivih %d%s%s"),
			Wrong.Num(), Wrong.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Wrong, TEXT(", "))));
	}

	// 2. Obris i kolizija po stanju (BellBlock.getVoxelShape): pod je okvir 16 x 16 x 8 po osi facing, strop i zid oko tijela
	{
		const uint16 FloorNorth = Bell->WithStatePropertyValue(0, TEXT("facing"), TEXT("north"));
		const uint16 FloorEast = Bell->WithStatePropertyValue(0, TEXT("facing"), TEXT("east"));
		const uint16 Ceiling = Bell->WithStatePropertyValue(0, TEXT("attachment"), TEXT("ceiling"));
		const FBox North = GetBlockOutlineBox(EBlockType::Bell, FloorNorth);
		const FBox East = GetBlockOutlineBox(EBlockType::Bell, FloorEast);
		const FBox Top = GetBlockOutlineBox(EBlockType::Bell, Ceiling);
		const float Px = BlockSize / 16.f;
		const bool bNorth = North.GetSize().Equals(FVector(16.f * Px, 8.f * Px, 16.f * Px), 0.01f);
		const bool bEast = East.GetSize().Equals(FVector(8.f * Px, 16.f * Px, 16.f * Px), 0.01f);
		const bool bTop = Top.Min.Equals(FVector(-4.f * Px, -4.f * Px, -50.f + 4.f * Px), 0.01f) && Top.Max.Equals(FVector(4.f * Px, 4.f * Px, 50.f), 0.01f);
		Check(bNorth && bEast && bTop, FString::Printf(TEXT("obris: pod sjever %s (100 50 100), pod istok %s (50 100 100), strop Z %.2f..%.2f (-25..50)"),
			*North.GetSize().ToCompactString(), *East.GetSize().ToCompactString(), Top.Min.Z, Top.Max.Z));
	}

	// Poligon visoko iznad igraca
	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 12));
	const FIntVector Up(0, 0, 1), East(1, 0, 0), North(0, -1, 0);
	TArray<FIntVector> Built;
	const auto Set = [this, &Built](const FIntVector& Pos, EBlockType Type, uint16 State = 0)
	{
		SetBlockType(Pos.X, Pos.Y, Pos.Z, Type, State);
		Built.Add(Pos);
	};
	const auto ClearAll = [this, &Built]()
	{
		TSet<FIntVector> Cells;
		for (const FIntVector& Pos : Built)
		{
			for (int32 DZ = -2; DZ <= 2; DZ++)
			{
				Cells.Add(Pos + FIntVector(0, 0, DZ));
			}
		}
		TArray<FIntVector> Sorted = Cells.Array();
		Sorted.Sort([](const FIntVector& A, const FIntVector& B) { return A.Z > B.Z; });
		for (const FIntVector& Pos : Sorted)
		{
			if (GetBlockTypeAt(Pos) != EBlockType::Air)
			{
				SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
			}
		}
		Built.Reset();
	};
	const FVector LookEast(0.95f, 0.f, -0.3f), LookNorth(0.f, -0.95f, 0.3f), LookWest(-0.95f, 0.f, -0.2f);

	// 3. Postavljanje (BellBlock.getStateForPlacement): pod i strop s facing po pogledu, zid prema kliknutom bloku, dva zida
	//    kad drze oba susjeda; bok ploce (nije cvrst) daje pod jer je ispod kamen; bez oslonca se ne postavlja
	{
		const FIntVector Floor = Base;
		Set(Floor, EBlockType::Stone);
		PlaceItemAt(Floor + Up, EItemType::Bell, Up, LookEast);
		Built.Add(Floor + Up);
		const FString OnFloor = Describe(Floor + Up);

		const FIntVector Ceiling = Base + North * 3 + Up * 3;
		Set(Ceiling, EBlockType::Stone);
		PlaceItemAt(Ceiling - Up, EItemType::Bell, Up * -1, LookNorth);
		Built.Add(Ceiling - Up);
		const FString UnderCeiling = Describe(Ceiling - Up);

		const FIntVector Wall = Base + North * 6 + Up * 2;
		Set(Wall, EBlockType::Stone);
		PlaceItemAt(Wall + East, EItemType::Bell, East, LookWest);
		Built.Add(Wall + East);
		const FString OnWall = Describe(Wall + East);

		const FIntVector Double = Base + North * 9 + Up * 2;
		Set(Double, EBlockType::Stone);
		Set(Double + East * 2, EBlockType::Stone);
		PlaceItemAt(Double + East, EItemType::Bell, East, LookWest);
		Built.Add(Double + East);
		const FString BetweenWalls = Describe(Double + East);

		const FBlockDefinition* Slab = Registry->GetBlockDefinition(EBlockType::OakSlab);
		const FIntVector SlabPos = Base + North * 12 + Up * 2;
		Set(SlabPos, EBlockType::OakSlab, Slab->WithStatePropertyValue(0, TEXT("type"), TEXT("bottom")));
		Set(SlabPos + East - Up, EBlockType::Stone);
		PlaceItemAt(SlabPos + East, EItemType::Bell, East, LookWest);
		Built.Add(SlabPos + East);
		const FString BySlab = Describe(SlabPos + East);

		const FIntVector Lone = Base + North * 15 + Up * 2;
		Set(Lone, EBlockType::OakSlab, Slab->WithStatePropertyValue(0, TEXT("type"), TEXT("bottom")));
		const bool bLone = PlaceItemAt(Lone + East, EItemType::Bell, East, LookWest);
		const FString LoneCell = Describe(Lone + East);
		Check(OnFloor == TEXT("floor east") && UnderCeiling == TEXT("ceiling north") && OnWall == TEXT("single_wall west")
			&& BetweenWalls == TEXT("double_wall west") && BySlab == TEXT("floor west") && !bLone && LoneCell == TEXT("Air"),
			FString::Printf(TEXT("postavljanje: pod %s (floor east), strop %s (ceiling north), zid %s (single_wall west), dva zida %s (double_wall west), bok ploce nad kamenom %s (floor west), bez oslonca %s (Air)"),
				*OnFloor, *UnderCeiling, *OnWall, *BetweenWalls, *BySlab, *LoneCell));
		ClearAll();
		NewDrops();
	}

	// 4. Zidovi (BellBlock.updateShape): bez zida prema kojem gleda zvono visi o drugom; novi zid nasuprot daje dva zida;
	//    bez oba zvono padne i ispusti sebe. Bez poda i bez stropa isto
	{
		const FIntVector A = Base + North * 18 + Up * 2;
		const FIntVector Cell = A + East;
		const FIntVector B = A + East * 2;
		Set(A, EBlockType::Stone);
		Set(B, EBlockType::Stone);
		PlaceItemAt(Cell, EItemType::Bell, East, LookWest);
		Built.Add(Cell);
		DestroyBlockAt(A, /*bDropItems=*/false);
		const FString WithoutWest = Describe(Cell);
		PlaceBlockAt(A, EBlockType::Stone);
		const FString WestBack = Describe(Cell);
		DestroyBlockAt(B, /*bDropItems=*/false);
		const FString WithoutEast = Describe(Cell);
		NewDrops();
		DestroyBlockAt(A, /*bDropItems=*/false);
		const FString WithoutBoth = Describe(Cell);
		const FString WallDrops = NewDrops();

		const FIntVector Floor = A + North * 3;
		Set(Floor, EBlockType::Stone);
		PlaceItemAt(Floor + Up, EItemType::Bell, Up, LookEast);
		Built.Add(Floor + Up);
		const FIntVector Ceiling = Floor + East * 3 + Up * 3;
		Set(Ceiling, EBlockType::Stone);
		PlaceItemAt(Ceiling - Up, EItemType::Bell, Up * -1, LookNorth);
		Built.Add(Ceiling - Up);
		NewDrops();
		DestroyBlockAt(Floor, /*bDropItems=*/false);
		const FString WithoutFloor = Describe(Floor + Up);
		const FString FloorDrops = NewDrops();
		DestroyBlockAt(Ceiling, /*bDropItems=*/false);
		const FString WithoutCeiling = Describe(Ceiling - Up);
		const FString CeilingDrops = NewDrops();
		Check(WithoutWest == TEXT("single_wall east") && WestBack == TEXT("double_wall east") && WithoutEast == TEXT("single_wall west")
			&& WithoutBoth == TEXT("Air") && WallDrops == TEXT("Bell") && WithoutFloor == TEXT("Air") && FloorDrops == TEXT("Bell")
			&& WithoutCeiling == TEXT("Air") && CeilingDrops == TEXT("Bell"),
			FString::Printf(TEXT("zidovi: bez zapadnog %s (single_wall east), zapadni natrag %s (double_wall east), bez istocnog %s (single_wall west), bez oba %s uz drop %s; bez poda %s uz %s, bez stropa %s uz %s (Air, Bell)"),
				*WithoutWest, *WestBack, *WithoutEast, *WithoutBoth, *WallDrops, *WithoutFloor, *FloorDrops, *WithoutCeiling, *CeilingDrops));
		ClearAll();
		NewDrops();
	}

	// 5. Zvonjava po strani (BellBlock.isProperHit): pod facing=east zvoni s istoka i zapada, ne sa sjevera, odozgo ni s
	//    istoka iznad 0.8124 bloka; strop sa svake strane, ne odozdo; zid facing=west sa sjevera, ne sa zapada
	const auto Hit = [this](const FIntVector& Pos, const FIntVector& Face, double Height)
	{
		const FVector Center = GridToWorld(Pos.X, Pos.Y, Pos.Z);
		return Center + FVector(Face) * (BlockSize * 0.5f) + FVector(0., 0., (Height - 0.5) * BlockSize);
	};
	const FIntVector FloorBell = Base + North * 24 + Up;
	Set(FloorBell - Up, EBlockType::Stone);
	PlaceItemAt(FloorBell, EItemType::Bell, Up, LookEast);
	Built.Add(FloorBell);
	{
		const FIntVector CeilingBell = FloorBell + East * 3 + Up * 2;
		Set(CeilingBell + Up, EBlockType::Stone);
		PlaceItemAt(CeilingBell, EItemType::Bell, Up * -1, LookNorth);
		Built.Add(CeilingBell);
		const FIntVector WallBell = FloorBell + East * 6 + Up * 2;
		Set(WallBell - East, EBlockType::Stone);
		PlaceItemAt(WallBell, EItemType::Bell, East, LookWest);
		Built.Add(WallBell);

		const auto Ring = [this, &Hit](const FIntVector& Pos, const FIntVector& Face, double Height)
		{
			const int32 Before = EventSoundsPlayed;
			const bool bRang = RingBellAt(Pos, Hit(Pos, Face, Height), FVector(Face));
			return bRang && EventSoundsPlayed == Before + 1 && LastEventSound == FName(TEXT("block.bell.use")) ? TEXT("da") : TEXT("ne");
		};
		const FIntVector South(0, 1, 0), West(-1, 0, 0);
		const FString Floor = FString::Printf(TEXT("%s %s %s %s %s"), Ring(FloorBell, East, 0.5), Ring(FloorBell, West, 0.3),
			Ring(FloorBell, North, 0.5), Ring(FloorBell, Up, 1.0), Ring(FloorBell, East, 0.9));
		const FString Top = FString::Printf(TEXT("%s %s %s"), Ring(CeilingBell, North, 0.5), Ring(CeilingBell, East, 0.5), Ring(CeilingBell, Up * -1, 0.0));
		const FString Side = FString::Printf(TEXT("%s %s %s"), Ring(WallBell, North, 0.5), Ring(WallBell, South, 0.5), Ring(WallBell, West, 0.5));
		Check(Floor == TEXT("da da ne ne ne") && Top == TEXT("da da ne") && Side == TEXT("da da ne"),
			FString::Printf(TEXT("strana: pod istok, zapad, sjever, vrh, istok na 0.9 = %s (da da ne ne ne); strop sjever, istok, dno = %s (da da ne); zid sjever, jug, zapad = %s (da da ne)"),
				*Floor, *Top, *Side));
	}

	// 6. Ljuljanje (BellBlockEntity, BellModel.setupAnim): udarac s istoka zaljulja rub tijela prema zapadu, sin(t/pi)/(4+t/3);
	//    novi udarac sa sjevera krene od nule prema jugu; nakon 50 tickova zvono miruje, okvir opet nosi tijelo
	{
		const auto Shaking = [this, Bell](const FIntVector& Pos) { return Bell->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("shaking")); };
		const auto Lip = [this](const FIntVector& Pos)
		{
			UpdateBellVisuals(0.f);
			const ABlockPartActor* Actor = GetBellBodyActor(Pos);
			return Actor ? Actor->GetActorQuat().RotateVector(FVector(0., 0., -1.)) : FVector::ZeroVector;
		};
		const auto Expected = [](float Ticks) { return FMath::Sin(Ticks / UE_PI) / (4.f + Ticks / 3.f); };

		RingBellAt(FloorBell, Hit(FloorBell, East, 0.5), FVector(East));
		const ABlockPartActor* Body = GetBellBodyActor(FloorBell);
		const bool bBody = Body && Body->GetPartComponent()->GetStaticMesh() != nullptr;
		const FString StateAtHit = Shaking(FloorBell);
		const FVector BodyOffset = Body ? Body->GetActorLocation() - GridToWorld(FloorBell.X, FloorBell.Y, FloorBell.Z) : FVector::ZeroVector;
		for (int32 Tick = 0; Tick < 5; Tick++)
		{
			TickBells();
		}
		const FVector EastLip = Lip(FloorBell);
		const bool bEastSwing = FMath::IsNearlyEqual(EastLip.X, -FMath::Sin(Expected(5.f)), 1e-3) && FMath::Abs(EastLip.Y) < 1e-3;

		RingBellAt(FloorBell, Hit(FloorBell, East * -1, 0.5), FVector(-1., 0., 0.));
		const int32 TicksAfterRing = BellSwings.Contains(FloorBell) ? BellSwings[FloorBell].Ticks : -1;
		AttemptToRingBell(FloorBell, North);
		for (int32 Tick = 0; Tick < 3; Tick++)
		{
			TickBells();
		}
		const FVector NorthLip = Lip(FloorBell);
		const bool bNorthSwing = FMath::IsNearlyEqual(NorthLip.Y, FMath::Sin(Expected(3.f)), 1e-3) && FMath::Abs(NorthLip.X) < 1e-3;
		for (int32 Tick = 3; Tick < GBellDuration - 1; Tick++)
		{
			TickBells();
		}
		const FString At49 = Shaking(FloorBell);
		TickBells();
		const FString At50 = Shaking(FloorBell);
		const bool bGone = GetBellBodyActor(FloorBell) == nullptr && !BellSwings.Contains(FloorBell);
		Check(bBody && StateAtHit == TEXT("true") && BodyOffset.Equals(FVector(0., 0., 25.), 0.01) && bEastSwing && TicksAfterRing == 0
			&& bNorthSwing && At49 == TEXT("true") && At50 == TEXT("false") && bGone,
			FString::Printf(TEXT("ljuljanje: tijelo %s, shaking %s (true), tocka %s (0 0 25), rub s istoka t=5 %s (X %.4f), novi udarac ticks %d (0), rub sa sjevera t=3 %s (Y %.4f), t=49 %s, t=50 %s, actor %s"),
				bBody ? TEXT("ima mesh") : TEXT("NEMA"), *StateAtHit, *BodyOffset.ToCompactString(), *EastLip.ToCompactString(), -FMath::Sin(Expected(5.f)),
				TicksAfterRing, *NorthLip.ToCompactString(), FMath::Sin(Expected(3.f)), *At49, *At50, bGone ? TEXT("uklonjen") : TEXT("OSTAO")));

		// Lom dok se ljulja: actor nestane u sljedecem ticku, ispadne zvono
		RingBellAt(FloorBell, Hit(FloorBell, East, 0.5), FVector(East));
		NewDrops();
		DestroyBlockAt(FloorBell, /*bDropItems=*/true);
		TickBells();
		const FString Drops = NewDrops();
		Check(GetBellBodyActor(FloorBell) == nullptr && !BellSwings.Contains(FloorBell) && Drops == TEXT("Bell"),
			FString::Printf(TEXT("lom dok se ljulja: actor %s, drop %s (Bell)"), GetBellBodyActor(FloorBell) ? TEXT("OSTAO") : TEXT("uklonjen"), *Drops));
	}
	ClearAll();
	NewDrops();

	// 7. Plijen (blocks/bell): zvono rukom i krampom
	{
		FRandomStream Random(9);
		const auto DropText = [this, &Random](EItemType Tool)
		{
			TArray<FLootDrop> Out;
			GetBlockDrops(EBlockType::Bell, 0, Tool, Out, &Random);
			FString Text;
			for (const FLootDrop& Drop : Out)
			{
				Text += FString::Printf(TEXT("%s%s x%d"), Text.IsEmpty() ? TEXT("") : TEXT(","),
					*StaticEnum<EItemType>()->GetNameStringByValue((int64)Drop.Item), Drop.Count);
			}
			return Text.IsEmpty() ? FString(TEXT("nista")) : Text;
		};
		const FString Hand = DropText(EItemType::None);
		const FString Pick = DropText(EItemType::WoodenPickaxe);
		Check(Hand == TEXT("Bell x1") && Pick == TEXT("Bell x1"), FString::Printf(TEXT("plijen: rukom %s, krampom %s (Bell x1)"), *Hand, *Pick));
	}

	UE_LOG(LogVoxelBlocks, Log, TEXT("[BELL] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.f;
}
