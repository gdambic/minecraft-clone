// Glave mobova (Docs/PLAN_AllBlocks.md, korak 9, dio 9f): SkullBlock, WallSkullBlock, PlayerHeadBlock i SkullBlockRenderer,
// prepisano iz bytecodea 1.21.11. Postavljanje je u PlaceItemInCell (StandingAndWallBlockItem, WallSkullBlock.getStateForPlacement),
// model iz SkullModel slaze build_block_data.py (skull_models). Glava nema uvjet opstanka; svojstvo powered ostaje false jer
// redstonea nema. Ovdje je samo voxel.skulltest.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockModel.h"
#include "BlockRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "LootTable.h"
#include "TimerManager.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

/**
 * voxel.skulltest - provjeri dio 9f ([SKULL] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelSkullTestCmd(
	TEXT("voxel.skulltest"),
	TEXT("Provjeri dio 9f: glave mobova (podaci, model, obris, postavljanje na pod i zid, opstanak, plijen)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunSkullTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunSkullTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Player || !Registry || !Registry->GetBlockDefinition(EBlockType::SkeletonSkull))
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[SKULL] test: nema igraca ili glava u registryju"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[SKULL] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const auto Name = [](EBlockType Type) { return StaticEnum<EBlockType>()->GetNameStringByValue((int64)Type); };

	struct FKind
	{
		EItemType Item;
		EBlockType Standing;
		EBlockType Wall;
		int32 Quads;          // SkullModel: glava 6 ploha, humanoidna i sesir 12
		float TextureHeight;  // createMobHeadLayer 64 x 32, createHumanoidHeadLayer 64 x 64
	};
	const FKind Kinds[4] = {
		{ EItemType::SkeletonSkull, EBlockType::SkeletonSkull, EBlockType::SkeletonWallSkull, 6, 32.f },
		{ EItemType::CreeperHead, EBlockType::CreeperHead, EBlockType::CreeperWallHead, 6, 32.f },
		{ EItemType::ZombieHead, EBlockType::ZombieHead, EBlockType::ZombieWallHead, 12, 64.f },
		{ EItemType::PlayerHead, EBlockType::PlayerHead, EBlockType::PlayerWallHead, 12, 64.f },
	};

	// Smjer lica glave u stanju (nase osi): od sredista kutije oko modela prema sredini plohe s licem. Lice je u SkullModel
	// texOffs(0, 0) prednja ploha kutije 8 x 8 x 8, UV od (8, 8) do (16, 16) u pikselima teksture
	const auto FaceDirection = [this](const FBlockDefinition& Def, uint16 State)
	{
		const FBlockModel& Model = *Def.Models[Def.GetStateModel(State)];
		FBox Bounds(ForceInit);
		FVector Face = FVector::ZeroVector;
		for (const FBlockModelQuad& Quad : Model.Quads)
		{
			FVector Center = FVector::ZeroVector;
			FVector2f Uv = FVector2f::ZeroVector;
			for (int32 Index = 0; Index < 4; Index++)
			{
				const FVector Local = FQuat(Quad.PartRotation).RotateVector(BlockModel::McToLocal(Quad.Positions[Index], BlockSize));
				Bounds += Local;
				Center += Local / 4.0;
				Uv += Quad.UVs[Index] / 4.f;
			}
			if (Uv.Equals(FVector2f(12.f, 12.f), 0.01f))
			{
				Face = Center;
			}
		}
		const FVector Direction = Face - Bounds.GetCenter();
		return Direction.IsNearlyZero() ? FIntVector::ZeroValue
			: FIntVector(FMath::RoundToInt32(Direction.X / Direction.Size()), FMath::RoundToInt32(Direction.Y / Direction.Size()), FMath::RoundToInt32(Direction.Z / Direction.Size()));
	};

	// 1. Podaci iz dumpa: ponasanje, 16 smjerova x powered (32 stanja) i 4 smjera x powered (8), cvrstoca 1 (rukom 1.5 s),
	//    predmet sa zidnom inacicom (StandingAndWallBlockItem), zidna se ne postavlja sama, zvuk, model iz SkullModel
	{
		TArray<FString> Wrong;
		for (const FKind& Kind : Kinds)
		{
			const FBlockDefinition* Standing = Registry->GetBlockDefinition(Kind.Standing);
			const FBlockDefinition* Wall = Registry->GetBlockDefinition(Kind.Wall);
			const FItemDefinition* Item = Registry->GetItemDefinition(Kind.Item);
			const bool bOk = Standing && Wall && Item
				&& Standing->Behavior == EBlockBehavior::Skull && Standing->GetNumStates() == 32
				&& Wall->Behavior == EBlockBehavior::WallSkull && Wall->GetNumStates() == 8
				&& FMath::IsNearlyEqual(Standing->TimeToDestroy, 1.5f) && FMath::IsNearlyEqual(Wall->TimeToDestroy, 1.5f)
				&& Item->WallBlock == Kind.Wall && Standing->PlaceableFromItem == Kind.Item && Wall->PlaceableFromItem == EItemType::None
				&& !Standing->bFullCube && !Standing->bBlocksLight && Standing->bHasCollision
				&& Standing->Model.IsValid() && Standing->Model->Quads.Num() == Kind.Quads && Standing->Model->TextureSize.Equals(FVector2f(64.f, Kind.TextureHeight))
				&& Wall->Model.IsValid() && Wall->Model->Quads.Num() == Kind.Quads
				&& Registry->GetRandomBlockSound(Kind.Standing, EBlockSoundEvent::Place) != nullptr;
			if (!bOk)
			{
				Wrong.Add(Name(Kind.Standing));
			}
		}
		Check(Wrong.Num() == 0, FString::Printf(TEXT("podaci: 4 vrste glave; krivih %d%s%s"),
			Wrong.Num(), Wrong.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Wrong, TEXT(", "))));
	}

	// 2. Model (SkullBlockRenderer.submitSkull): stojeca glava 8 x 8 x 8 na dnu celije, sesir 0.25 piksela veci; zidna u visini 4..12
	//    uz stranicu nasuprot facing. Lice: rotation 0 gleda na sjever, rotation 4 na istok... (yaw = rotation * 22.5), zidna od zida
	{
		const float Px = BlockSize / 16.f;
		const FBlockDefinition* Skeleton = Registry->GetBlockDefinition(EBlockType::SkeletonSkull);
		const FBlockDefinition* PlayerHead = Registry->GetBlockDefinition(EBlockType::PlayerHead);
		const FBlockDefinition* SkeletonWall = Registry->GetBlockDefinition(EBlockType::SkeletonWallSkull);
		const FBox Mob = BlockModel::GetBounds(*Skeleton->Model, BlockSize);
		const FBox Humanoid = BlockModel::GetBounds(*PlayerHead->Model, BlockSize);
		const FBox Wall = BlockModel::GetBounds(*SkeletonWall->Model, BlockSize);
		const bool bMob = Mob.Min.Equals(FVector(-4.f * Px, -4.f * Px, -8.f * Px), 0.01) && Mob.Max.Equals(FVector(4.f * Px, 4.f * Px, 0.), 0.01);
		const bool bHumanoid = Humanoid.Min.Equals(FVector(-4.25f * Px, -4.25f * Px, -8.25f * Px), 0.01) && Humanoid.Max.Equals(FVector(4.25f * Px, 4.25f * Px, 0.25f * Px), 0.01);

		const auto Rotation = [](const FBlockDefinition* Def, int32 Value) { return Def->WithStatePropertyValue(0, TEXT("rotation"), FString::FromInt(Value)); };
		const auto Facing = [](const FBlockDefinition* Def, const TCHAR* Value) { return Def->WithStatePropertyValue(0, TEXT("facing"), Value); };
		const FIntVector Face0 = FaceDirection(*Skeleton, Rotation(Skeleton, 0));
		const FIntVector Face4 = FaceDirection(*Skeleton, Rotation(Skeleton, 4));
		const FIntVector Face8 = FaceDirection(*PlayerHead, Rotation(PlayerHead, 8));
		const FIntVector WallEast = FaceDirection(*SkeletonWall, Facing(SkeletonWall, TEXT("east")));
		const FIntVector WallSouth = FaceDirection(*SkeletonWall, Facing(SkeletonWall, TEXT("south")));
		const bool bFaces = Face0 == FIntVector(0, -1, 0) && Face4 == FIntVector(1, 0, 0) && Face8 == FIntVector(0, 1, 0)
			&& WallEast == FIntVector(1, 0, 0) && WallSouth == FIntVector(0, 1, 0);
		Check(bMob && bHumanoid && bFaces && Wall.Min.Equals(FVector(-4.f * Px, 0., -4.f * Px), 0.01) && Wall.Max.Equals(FVector(4.f * Px, 8.f * Px, 4.f * Px), 0.01),
			FString::Printf(TEXT("model: glava %s..%s, sa sesirom %s..%s, zidna (sjever) %s..%s; lice rotation 0 %s (0,-1,0), 4 %s (1,0,0), 8 %s (0,1,0), zidna istok %s, jug %s"),
				*Mob.Min.ToCompactString(), *Mob.Max.ToCompactString(), *Humanoid.Min.ToCompactString(), *Humanoid.Max.ToCompactString(),
				*Wall.Min.ToCompactString(), *Wall.Max.ToCompactString(), *Face0.ToString(), *Face4.ToString(), *Face8.ToString(),
				*WallEast.ToString(), *WallSouth.ToString()));

		// Obris i kolizija iz dumpa: Block.column(8, 0, 8) i za zidnu Block.boxZ(8, 8, 16) po smjeru
		const FBox Outline = GetBlockOutlineBox(EBlockType::SkeletonSkull, Rotation(Skeleton, 3));
		const FBox WallNorth = GetBlockOutlineBox(EBlockType::SkeletonWallSkull, Facing(SkeletonWall, TEXT("north")));
		const FBox WallWest = GetBlockOutlineBox(EBlockType::SkeletonWallSkull, Facing(SkeletonWall, TEXT("west")));
		Check(Outline.Min.Equals(FVector(-4.f * Px, -4.f * Px, -8.f * Px), 0.01) && Outline.Max.Equals(FVector(4.f * Px, 4.f * Px, 0.), 0.01)
			&& WallNorth.Min.Equals(FVector(-4.f * Px, 0., -4.f * Px), 0.01) && WallNorth.Max.Equals(FVector(4.f * Px, 8.f * Px, 4.f * Px), 0.01)
			&& WallWest.Min.Equals(FVector(0., -4.f * Px, -4.f * Px), 0.01) && WallWest.Max.Equals(FVector(8.f * Px, 4.f * Px, 4.f * Px), 0.01),
			FString::Printf(TEXT("obris: stojeca %s..%s, zidna sjever %s..%s, zapad %s..%s"), *Outline.Min.ToCompactString(), *Outline.Max.ToCompactString(),
				*WallNorth.Min.ToCompactString(), *WallNorth.Max.ToCompactString(), *WallWest.Min.ToCompactString(), *WallWest.Max.ToCompactString()));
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
		TArray<FIntVector> Sorted = Built;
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
	const auto Describe = [this, Registry, &Name](const FIntVector& Pos)
	{
		const EBlockType Type = GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
		if (!Def || (Def->Behavior != EBlockBehavior::Skull && Def->Behavior != EBlockBehavior::WallSkull))
		{
			return Name(Type);
		}
		const uint16 State = GetBlockStateAt(Pos);
		const bool bWall = Def->Behavior == EBlockBehavior::WallSkull;
		return FString::Printf(TEXT("%s %s=%s powered=%s"), *Name(Type), bWall ? TEXT("facing") : TEXT("rotation"),
			*Def->GetStatePropertyValue(State, bWall ? TEXT("facing") : TEXT("rotation")), *Def->GetStatePropertyValue(State, TEXT("powered")));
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
	const FVector LookEastDown(0.95f, 0.f, -0.3f), LookWestDown(-0.95f, 0.f, -0.3f), LookNorthDown(0.f, -0.95f, -0.3f);

	// 3. Postavljanje (StandingAndWallBlockItem, SkullBlock i WallSkullBlock.getStateForPlacement): na pod rotation = segment(yRot),
	//    lice prema igracu; klik na bok bloka daje zidnu glavu koja gleda od njega; zrak i zamjenjiv susjed (trava) nisu zid; klik na pod uvijek daje stojecu
	FIntVector FloorSkull, WallSkull;
	{
		const FIntVector Floor = Base;
		Set(Floor, EBlockType::Stone);
		FloorSkull = Floor + Up;
		PlaceItemAt(FloorSkull, EItemType::SkeletonSkull, Up, LookEastDown);
		Built.Add(FloorSkull);
		const FString OnFloor = Describe(FloorSkull);

		const FIntVector Floor2 = Base + North * 3;
		Set(Floor2, EBlockType::Stone);
		PlaceItemAt(Floor2 + Up, EItemType::ZombieHead, Up, LookNorthDown);
		Built.Add(Floor2 + Up);
		const FString FacingNorth = Describe(Floor2 + Up);

		const FIntVector Wall = Base + North * 6 + Up * 2;
		Set(Wall, EBlockType::Stone);
		WallSkull = Wall + East;
		PlaceItemAt(WallSkull, EItemType::CreeperHead, East, LookWestDown);
		Built.Add(WallSkull);
		const FString OnWall = Describe(WallSkull);

		// Pod uz zid: prvi smjer je suprotan kliknutoj stranici (BlockPlaceContext.getNearestLookingDirections), dolje, pa glava stoji
		const FIntVector Corner = Base + North * 9;
		Set(Corner, EBlockType::Stone);
		Set(Corner + Up + East * -1, EBlockType::Stone);
		PlaceItemAt(Corner + Up, EItemType::PlayerHead, Up, LookWestDown);
		Built.Add(Corner + Up);
		const FString FloorByWall = Describe(Corner + Up);

		// Klik na donju stranicu stropa: gore se preskace, prvi je smjer pogleda (zapad) i zid u njemu nosi zidnu glavu
		const FIntVector Ceiling = Base + North * 12 + Up * 2;
		Set(Ceiling, EBlockType::Stone);
		Set(Ceiling - Up + East * -1, EBlockType::Stone);
		PlaceItemAt(Ceiling - Up, EItemType::PlayerHead, Up * -1, LookWestDown);
		Built.Add(Ceiling - Up);
		const FString UnderCeiling = Describe(Ceiling - Up);

		// Isto, ali je zapadno trava: zamjenjiva je (canBeReplaced), pa nije zid i glava stane na pod (dolje je sljedeci smjer)
		const FIntVector Grass = Base + North * 15 + Up * 2;
		Set(Grass, EBlockType::Stone);
		Set(Grass - Up * 2 + East * -1, EBlockType::Dirt);
		Set(Grass - Up + East * -1, EBlockType::ShortGrass);
		PlaceItemAt(Grass - Up, EItemType::PlayerHead, Up * -1, LookWestDown);
		Built.Add(Grass - Up);
		const FString ByGrass = Describe(Grass - Up);

		Check(OnFloor == TEXT("SkeletonSkull rotation=12 powered=false") && FacingNorth == TEXT("ZombieHead rotation=8 powered=false")
			&& OnWall == TEXT("CreeperWallHead facing=east powered=false") && FloorByWall == TEXT("PlayerHead rotation=4 powered=false")
			&& UnderCeiling == TEXT("PlayerWallHead facing=east powered=false") && ByGrass == TEXT("PlayerHead rotation=4 powered=false"),
			FString::Printf(TEXT("postavljanje: pod pogled istok %s (rotation=12), pod pogled sjever %s (8), bok %s (facing=east), pod uz zid %s (rotation=4), strop i zid %s (facing=east), strop i trava %s (rotation=4)"),
				*OnFloor, *FacingNorth, *OnWall, *FloorByWall, *UnderCeiling, *ByGrass));
	}

	// 4. Opstanak: glava nema canSurvive ni updateShape, pa ostaje kad nestane pod ili zid
	{
		SetBlockType(Base.X, Base.Y, Base.Z, EBlockType::Air);
		const FIntVector Wall = WallSkull - East;
		SetBlockType(Wall.X, Wall.Y, Wall.Z, EBlockType::Air);
		const FString Floor = Describe(FloorSkull);
		const FString OnWall = Describe(WallSkull);
		Check(Floor.StartsWith(TEXT("SkeletonSkull ")) && OnWall.StartsWith(TEXT("CreeperWallHead ")) && NewDrops() == TEXT("nista"),
			FString::Printf(TEXT("opstanak bez poda i zida: %s, %s"), *Floor, *OnWall));
	}

	// 5. Plijen (blocks/<glava>): predmet glave rukom i krampom, i iz zidne inacice; lom u svijetu
	{
		FRandomStream Random(9);
		TArray<FString> Wrong;
		for (const FKind& Kind : Kinds)
		{
			for (const EBlockType Type : { Kind.Standing, Kind.Wall })
			{
				for (const EItemType Tool : { EItemType::None, EItemType::WoodenPickaxe })
				{
					TArray<FLootDrop> Out;
					GetBlockDrops(Type, 0, Tool, Out, &Random);
					if (Out.Num() != 1 || Out[0].Item != Kind.Item || Out[0].Count != 1)
					{
						Wrong.Add(Name(Type));
					}
				}
			}
		}
		NewDrops();
		DestroyBlockAt(WallSkull, /*bDropItems=*/true);
		const FString Drops = NewDrops();
		Check(Wrong.Num() == 0 && Drops == TEXT("CreeperHead"), FString::Printf(TEXT("plijen: krivih tablica %d%s%s, lom zidne glave %s (CreeperHead)"),
			Wrong.Num(), Wrong.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Wrong, TEXT(", ")), *Drops));
	}
	ClearAll();
	NewDrops();

	UE_LOG(LogVoxelBlocks, Log, TEXT("[SKULL] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.f;
}
