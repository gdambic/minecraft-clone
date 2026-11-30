// Biljke (Docs/PLAN_AllBlocks.md, korak 6). Dio 6a: lisce svih drva s udaljenoscu do debla i
// trulenjem, prepisano iz bytecodea LeavesBlock, te sadnice i azaleje kao blokovi (VegetationBlock,
// MangrovePropaguleBlock); i voxel.leaftest. Pravila opstanka su u CanBlockSurvive, postavljanje u
// PlaceItemAt, a tickovi u VoxelWorldTicks.cpp. Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

using namespace VoxelGrid;

namespace
{
	/** LeavesBlock.DECAY_DISTANCE: lisce na toj udaljenosti nema debla u dosegu */
	constexpr int32 GLeafDecayDistance = 7;

	/** Direction.values(): dolje, gore, sjever, jug, zapad, istok (Minecraftov y je nas Z, sjever -Y) */
	const FIntVector GLeafDirections[6] = {
		FIntVector(0, 0, -1), FIntVector(0, 0, 1), FIntVector(0, -1, 0),
		FIntVector(0, 1, 0), FIntVector(-1, 0, 0), FIntVector(1, 0, 0)
	};
}

/**
 * voxel.leaftest - provjeri lisce i sadnice ([LEAF] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelLeafTestCmd(
	TEXT("voxel.leaftest"),
	TEXT("Provjeri dio 6a: lisce svih drva (udaljenost do debla, trulenje, boja) i sadnice kao blokove."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunLeafTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

int32 AVoxelWorld::GetLeafDistanceSource(const FIntVector& Pos) const
{
	// LeavesBlock.getOptionalDistanceAt: oznaka logs daje 0, blok sa svojstvom distance (lisce, ali i
	// skela) svoju vrijednost; getDistanceAt sve ostalo broji kao 7
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const EBlockType Type = GetBlockTypeAt(Pos);
	if (!Registry || Type == EBlockType::Air)
	{
		return GLeafDecayDistance;
	}
	if (Registry->HasBlockTag(Type, TEXT("logs")))
	{
		return 0;
	}
	const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
	const FString Value = Def ? Def->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("distance")) : FString();
	return Value.IsEmpty() ? GLeafDecayDistance : FCString::Atoi(*Value);
}

int32 AVoxelWorld::ComputeLeafDistance(const FIntVector& Pos) const
{
	// LeavesBlock.updateDistance: susjedi redom Direction.values(), staje kad nade deblo
	int32 Distance = GLeafDecayDistance;
	for (const FIntVector& Direction : GLeafDirections)
	{
		Distance = FMath::Min(Distance, GetLeafDistanceSource(Pos + Direction) + 1);
		if (Distance == 1)
		{
			break;
		}
	}
	return Distance;
}

void AVoxelWorld::TickLeaves(const FIntVector& Pos, uint16 State)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(GetBlockTypeAt(Pos)) : nullptr;
	if (!Def)
	{
		return;
	}
	// LeavesBlock.tick: setBlock(updateDistance(state), 3); isto stanje ne mijenja nista
	const uint16 NewState = Def->WithStatePropertyValue(State, TEXT("distance"), FString::FromInt(ComputeLeafDistance(Pos)));
	if (NewState != State)
	{
		SetBlockStateAt(Pos, NewState);
		NotifyNeighborsChanged(Pos);
	}
}

bool AVoxelWorld::IsLeafDecaying(EBlockType Type, uint16 State) const
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	return Def && Def->GetStatePropertyValue(State, TEXT("persistent")) != TEXT("true")
		&& FCString::Atoi(*Def->GetStatePropertyValue(State, TEXT("distance"))) == GLeafDecayDistance;
}

// === voxel.leaftest ===

float AVoxelWorld::RunLeafTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Player || !Registry)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LEAF] test: nema igraca ili registryja"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogTemp, Log, TEXT("[LEAF] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	const auto BlockName = [BlockEnum](EBlockType Type) { return BlockEnum->GetNameStringByValue((int64)Type); };
	const auto CountDrops = [this](const FIntVector& Pos)
	{
		const FVector Center = GridToWorld(Pos.X, Pos.Y, Pos.Z);
		int32 Count = 0;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			Count += FVector::Dist(It->GetActorLocation(), Center) < BlockSize * 2.f ? 1 : 0;
		}
		return Count;
	};

	// Nasumicni tick bi tijekom testa mogao istrunuti lisce u kojem se ceka udaljenost; test ga zove sam
	const int32 SavedRandomTickSpeed = RandomTickSpeed;
	RandomTickSpeed = 0;
	const auto Ticks = [this](int32 Count)
	{
		for (int32 Tick = 0; Tick < Count; Tick++)
		{
			StepBlockTick();
		}
	};

	// 1. Podaci: lisce svih drva ima 14 stanja (distance 1-7, persistent) i reagira na nasumicni tick;
	//    sadnice, azaleje i sadnica mangrove imaju model za svako stanje, koliziju samo azaleje
	{
		int32 LeafTypes = 0;
		int32 Plants = 0;
		TArray<FString> Bad;
		for (const FBlockDefinition& Def : Registry->GetAllBlockDefinitions())
		{
			if (Def.Behavior == EBlockBehavior::Leaves)
			{
				LeafTypes++;
				if (Def.GetNumStates() != 14 || !Def.bRandomTicks || Def.bBlocksLight || Def.bSturdy)
				{
					Bad.Add(BlockName(Def.BlockType));
				}
			}
			else if (Def.Behavior == EBlockBehavior::Vegetation || Def.Behavior == EBlockBehavior::MangrovePropagule)
			{
				Plants++;
				const bool bAzalea = Def.BlockType == EBlockType::Azalea || Def.BlockType == EBlockType::FloweringAzalea;
				bool bOk = Def.bHasCollision == bAzalea;
				for (int32 State = 0; State < Def.GetNumStates(); State++)
				{
					bOk &= GetModelMesh(Def.BlockType, GetVisualKey(Def.BlockType, (uint16)State).Model) != nullptr;
				}
				if (!bOk)
				{
					Bad.Add(BlockName(Def.BlockType));
				}
			}
		}
		Check(LeafTypes == 11 && Plants == 11 && Bad.Num() == 0,
			FString::Printf(TEXT("podaci: vrsta lisca %d (11), biljaka %d (11), neispravnih %d%s%s"),
				LeafTypes, Plants, Bad.Num(), Bad.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Bad, TEXT(", "))));
	}

	// 2. Boja (BlockColors): smreka i breza stalna, hrast boja bioma, tresnja bez boje
	{
		const FIntVector At = WorldToGrid(Player->GetActorLocation());
		const auto Hex = [](const FLinearColor& Color) { return Color.ToFColor(true).ToHex().Left(6); };
		const FString Spruce = Hex(GetBiomeTintAt(At, Registry->GetBlockDefinition(EBlockType::SpruceLeaves)->BiomeTint));
		const FString Birch = Hex(GetBiomeTintAt(At, Registry->GetBlockDefinition(EBlockType::BirchLeaves)->BiomeTint));
		const FString Oak = Hex(GetBiomeTintAt(At, Registry->GetBlockDefinition(EBlockType::OakLeaves)->BiomeTint));
		const FString Foliage = Hex(GetBiomeAt(At.X, At.Y).FoliageTint);
		const FString Cherry = Hex(GetBiomeTintAt(At, Registry->GetBlockDefinition(EBlockType::CherryLeaves)->BiomeTint));
		Check(Spruce == TEXT("619961") && Birch == TEXT("80A755") && Oak == Foliage && Cherry == TEXT("FFFFFF"),
			FString::Printf(TEXT("boja: smreka %s (619961), breza %s (80A755), hrast %s (boja bioma %s), tresnja %s (FFFFFF)"),
				*Spruce, *Birch, *Oak, *Foliage, *Cherry));
	}

	// 3. Stabla iz generatora: svako lisce stabla (ne izlozba, koja ima persistent) u krugu 32 stupca
	//    od igraca ima udaljenost koju bi mu izracunao LeavesBlock.updateDistance, i nijedno nije na 7
	{
		const FIntVector Center = WorldToGrid(Player->GetActorLocation());
		int32 Leaves = 0;
		int32 Wrong = 0;
		int32 Decaying = 0;
		FString FirstWrong;
		for (int32 Y = Center.Y - 32; Y <= Center.Y + 32; Y++)
		{
			for (int32 X = Center.X - 32; X <= Center.X + 32; X++)
			{
				const int32 Top = GetTerrainHeightAt(X, Y);
				for (int32 Z = Top + 1; Z <= FMath::Min(Top + 12, WorldMaxZ); Z++)
				{
					const FIntVector Pos(X, Y, Z);
					const EBlockType Type = GetBlockTypeAt(Pos);
					const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
					if ((Type != EBlockType::OakLeaves && Type != EBlockType::BirchLeaves)
						|| Def->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("persistent")) == TEXT("true"))
					{
						continue;
					}
					Leaves++;
					const int32 Stored = FCString::Atoi(*Def->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("distance")));
					Decaying += IsLeafDecaying(Type, GetBlockStateAt(Pos)) ? 1 : 0;
					if (Stored != ComputeLeafDistance(Pos))
					{
						if (Wrong++ == 0)
						{
							FirstWrong = FString::Printf(TEXT(", prvo %s: %d umjesto %d"), *Pos.ToString(), Stored, ComputeLeafDistance(Pos));
						}
					}
				}
			}
		}
		Check(Leaves > 0 && Wrong == 0 && Decaying == 0,
			FString::Printf(TEXT("stabla iz generatora: lisca %d, krive udaljenosti %d%s, na 7 %d (0)"), Leaves, Wrong, *FirstWrong, Decaying));
	}

	// Poligon visoko iznad igraca
	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 12));
	const FIntVector Up(0, 0, 1), East(1, 0, 0), North(0, 1, 0);
	const FVector LookDown(0.3, 0.1, -0.95);
	const FBlockDefinition* OakLeaves = Registry->GetBlockDefinition(EBlockType::OakLeaves);
	const auto DistanceAt = [this, OakLeaves](const FIntVector& Pos)
	{
		return GetBlockTypeAt(Pos) == EBlockType::OakLeaves
			? OakLeaves->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("distance")) : FString(TEXT("-"));
	};

	// 4. Niz od osam listova kao iz /setblock (distance 7): deblo na pocetku niza preko updateShape i
	//    tickova da redom 1..6, a osmi ostaje na 7. Nasumicni tick istruni samo lisce na 7, s plijenom
	{
		for (int32 Index = 1; Index <= 8; Index++)
		{
			SetBlockType(Base.X + Index, Base.Y, Base.Z, EBlockType::OakLeaves, 0);
		}
		PlaceBlockAt(Base, EBlockType::OakLog);
		Ticks(10);
		TArray<FString> Row;
		for (int32 Index = 1; Index <= 8; Index++)
		{
			Row.Add(DistanceAt(Base + East * Index));
		}
		const FString Distances = FString::Join(Row, TEXT(" "));
		const FIntVector Sixth = Base + East * 6;
		RunRandomBlockTick(Sixth, EBlockType::OakLeaves, GetBlockStateAt(Sixth));
		for (int32 Index = 7; Index <= 8; Index++)
		{
			RunRandomBlockTick(Base + East * Index, EBlockType::OakLeaves, GetBlockStateAt(Base + East * Index));
		}
		const bool bSixthKept = GetBlockTypeAt(Sixth) == EBlockType::OakLeaves;
		const bool bRestGone = GetBlockTypeAt(Base + East * 7) == EBlockType::Air && GetBlockTypeAt(Base + East * 8) == EBlockType::Air;
		Check(Distances == TEXT("1 2 3 4 5 6 7 7") && bSixthKept && bRestGone,
			FString::Printf(TEXT("udaljenost uz deblo: %s (1 2 3 4 5 6 7 7); nasumicni tick: lisce na 6 %s (ostaje), na 7 %s (istrune)"),
				*Distances, bSixthKept ? TEXT("ostaje") : TEXT("NESTALO"), bRestGone ? TEXT("istrunulo") : TEXT("OSTALO")));

		// 5. Bez debla udaljenost naraste do 7 tick po tick i cijeli niz istrune s plijenom; lisce koje
		//    je postavio igrac (persistent) ostaje
		const FIntVector Placed = Base + North;
		PlaceItemAt(Placed, EItemType::OakLeaves, North, LookDown);
		const FString PlacedState = OakLeaves->GetStatePropertyValue(GetBlockStateAt(Placed), TEXT("persistent"))
			+ TEXT("/") + DistanceAt(Placed);
		DestroyBlockAt(Base, false);
		Ticks(10);
		Row.Reset();
		for (int32 Index = 1; Index <= 6; Index++)
		{
			Row.Add(DistanceAt(Base + East * Index));
		}
		Row.Add(DistanceAt(Placed));
		const FString After = FString::Join(Row, TEXT(" "));
		const int32 DropsBefore = CountDrops(Base + East * 4);
		for (int32 Index = 1; Index <= 6; Index++)
		{
			const FIntVector Pos = Base + East * Index;
			RunRandomBlockTick(Pos, EBlockType::OakLeaves, GetBlockStateAt(Pos));
		}
		RunRandomBlockTick(Placed, EBlockType::OakLeaves, GetBlockStateAt(Placed));
		int32 Left = 0;
		for (int32 Index = 1; Index <= 6; Index++)
		{
			Left += GetBlockTypeAt(Base + East * Index) == EBlockType::OakLeaves ? 1 : 0;
		}
		const bool bPlacedKept = GetBlockTypeAt(Placed) == EBlockType::OakLeaves;
		Check(PlacedState == TEXT("true/1") && After == TEXT("7 7 7 7 7 7 7") && Left == 0 && bPlacedKept,
			FString::Printf(TEXT("bez debla: postavljeno lisce persistent/distance %s (true/1), udaljenosti niza i postavljenog %s (sve 7), ostalo lisca %d (0), postavljeno %s (ostaje); plijena oko niza %d"),
				*PlacedState, *After, Left, bPlacedKept ? TEXT("ostaje") : TEXT("NESTALO"), CountDrops(Base + East * 4) - DropsBefore));
		DestroyBlockAt(Placed, false);
	}

	// 6. Sadnice: na travi i zemlji da, na kamenu ne; otpadne (s plijenom) kad nestane zemlje ispod.
	//    Azaleja i sadnica mangrove jos i na glini; postavljena sadnica mangrove ima age 4 i ne visi
	{
		const FIntVector Pos = Base + North * 4;
		const auto PlaceOn = [&](EBlockType Ground, EItemType Item, const FIntVector& At)
		{
			PlaceBlockAt(At, Ground);
			const bool bPlaced = PlaceItemAt(At + Up, Item, Up, LookDown);
			return bPlaced;
		};
		const bool bGrass = PlaceOn(EBlockType::Grass, EItemType::OakSapling, Pos);
		const bool bStone = PlaceOn(EBlockType::Stone, EItemType::SpruceSapling, Pos + East * 2);
		const bool bAzaleaClay = PlaceOn(EBlockType::Clay, EItemType::Azalea, Pos + East * 4);
		const bool bSaplingClay = PlaceOn(EBlockType::Clay, EItemType::BirchSapling, Pos + East * 6);
		const bool bPropagule = PlaceOn(EBlockType::Dirt, EItemType::MangrovePropagule, Pos + East * 8);
		const FBlockDefinition* Propagule = Registry->GetBlockDefinition(EBlockType::MangrovePropagule);
		const FIntVector PropaguleAt = Pos + East * 8 + Up;
		const FString PropaguleState = GetBlockTypeAt(PropaguleAt) == EBlockType::MangrovePropagule
			? Propagule->GetStatePropertyValue(GetBlockStateAt(PropaguleAt), TEXT("age")) + TEXT("/")
				+ Propagule->GetStatePropertyValue(GetBlockStateAt(PropaguleAt), TEXT("hanging"))
			: FString(TEXT("nema"));
		Check(bGrass && !bStone && bAzaleaClay && !bSaplingClay && bPropagule && PropaguleState == TEXT("4/false"),
			FString::Printf(TEXT("postavljanje: hrastova sadnica na travu %s (da), smrekova na kamen %s (ne), azaleja na glinu %s (da), brezova na glinu %s (ne), sadnica mangrove %s, age/hanging %s (4/false)"),
				bGrass ? TEXT("da") : TEXT("ne"), bStone ? TEXT("da") : TEXT("ne"), bAzaleaClay ? TEXT("da") : TEXT("ne"),
				bSaplingClay ? TEXT("da") : TEXT("ne"), bPropagule ? TEXT("da") : TEXT("ne"), *PropaguleState));

		// Visecoj sadnici mangrove treba lisce mangrove iznad (MangrovePropaguleBlock.canSurvive)
		const uint16 Hanging = Propagule->WithStatePropertyValue(0, TEXT("hanging"), TEXT("true"));
		const FIntVector HangAt = Pos + East * 10;
		PlaceBlockAt(HangAt + Up, EBlockType::MangroveLeaves);
		const bool bHangUnderLeaves = CanBlockSurvive(EBlockType::MangrovePropagule, Hanging, HangAt);
		const bool bHangUnderOak = CanBlockSurvive(EBlockType::MangrovePropagule, Hanging, HangAt + East * 2);
		Check(bHangUnderLeaves && !bHangUnderOak,
			FString::Printf(TEXT("viseca sadnica mangrove: pod liscem mangrove %s (da), pod niceg %s (ne)"),
				bHangUnderLeaves ? TEXT("da") : TEXT("ne"), bHangUnderOak ? TEXT("da") : TEXT("ne")));
		DestroyBlockAt(HangAt + Up, false);

		const int32 DropsBefore = CountDrops(Pos + Up);
		DestroyBlockAt(Pos, false);
		const bool bGone = GetBlockTypeAt(Pos + Up) == EBlockType::Air;
		const int32 Dropped = CountDrops(Pos + Up) - DropsBefore;
		Check(bGone && Dropped == 1,
			FString::Printf(TEXT("bez zemlje ispod: sadnica %s, plijena %d (1)"), bGone ? TEXT("otpala") : TEXT("OSTALA"), Dropped));

		for (int32 Index = 0; Index <= 8; Index += 2)
		{
			DestroyBlockAt(Pos + East * Index + Up, false);
			DestroyBlockAt(Pos + East * Index, false);
		}
	}

	// 7. Azaleja je grm s kolizijom (gornja ploca i stabljika), sadnica je prolazna
	{
		const FBlockDefinition* Azalea = Registry->GetBlockDefinition(EBlockType::Azalea);
		const FBlockDefinition* Sapling = Registry->GetBlockDefinition(EBlockType::OakSapling);
		const int32 AzaleaBoxes = Azalea && Azalea->StateCollision.Num() > 0 ? Azalea->StateCollision[0].Num() : 0;
		Check(AzaleaBoxes == 5 && Sapling && !Sapling->bHasCollision,
			FString::Printf(TEXT("kolizija: azaleja kutija %d (5), sadnica %s (nema)"), AzaleaBoxes,
				Sapling && !Sapling->bHasCollision ? TEXT("nema") : TEXT("IMA")));
	}

	for (int32 Index = 0; Index <= 8; Index++)
	{
		DestroyBlockAt(Base + East * Index, false);
	}
	for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
	{
		if (FVector::Dist(It->GetActorLocation(), GridToWorld(Base.X, Base.Y, Base.Z)) < BlockSize * 20.f)
		{
			It->Destroy();
		}
	}
	RandomTickSpeed = SavedRandomTickSpeed;

	UE_LOG(LogTemp, Warning, TEXT("[LEAF] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.5f;
}
