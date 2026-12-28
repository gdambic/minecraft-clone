// Biljke (Docs/PLAN_AllBlocks.md, korak 6). Dio 6a: lisce svih drva s udaljenoscu do debla i
// trulenjem, prepisano iz bytecodea LeavesBlock, te sadnice i azaleje kao blokovi (VegetationBlock,
// MangrovePropaguleBlock); i voxel.leaftest. Dio 6b: trava, cvijece i dvostruke biljke (nasumicni pomak
// modela, OffsetType), oko-cvijet po dobu dana (EyeblossomBlock) i voxel.planttest. Pravila opstanka su u
// CanBlockSurvive, postavljanje u PlaceItemAt, a tickovi u VoxelWorldTicks.cpp. Dio AVoxelWorld-a izdvojen
// u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockMiningComponent.h"
#include "BlockRegistry.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** LeavesBlock.DECAY_DISTANCE: lisce na toj udaljenosti nema debla u dosegu */
	constexpr int32 GLeafDecayDistance = 7;

	/** timeline/day.json, gameplay/eyeblossom_open: true od ticka 12600, false od 23401 (dan ima 24000) */
	constexpr int64 GEyeblossomOpenFrom = 12600;
	constexpr int64 GEyeblossomOpenUntil = 23401;

	/** Mth.getSeed: (long)(x * 3129871) ^ (long)z * 116129781L ^ (long)y, pa l * l * 42317861L + l * 11L, >> 16 */
	int64 McSeed(int32 X, int32 Y, int32 Z)
	{
		const int64 Start = (int64)(int32)((uint32)X * 3129871u) ^ ((int64)Z * 116129781LL) ^ (int64)Y;
		const uint64 U = (uint64)Start;
		return (int64)(U * U * 42317861ull + U * 11ull) >> 16;
	}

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

/**
 * voxel.planttest - provjeri travu, cvijece, dvostruke biljke i skare ([PLANT] u logu). Headless run se nakon
 * testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelPlantTestCmd(
	TEXT("voxel.planttest"),
	TEXT("Provjeri dio 6b: trava, cvijece, dvostruke biljke, oko-cvijet i skare."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunPlantTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

/**
 * voxel.time [ticks] - ispisi ili postavi doba dana u tickovima (kao Minecraftov /time set; 0 jutro, 13000 noc)
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelTimeCmd(
	TEXT("voxel.time"),
	TEXT("Doba dana u tickovima (24000 po danu): bez argumenta ispise, s brojem postavi. Oko-cvijet je otvoren od 12600 do 23401."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				if (Args.Num() > 0)
				{
					It->DayTime = FCString::Atoi64(*Args[0]);
				}
				UE_LOG(LogVoxelBlocks, Log, TEXT("[PLANT] doba dana %lld (u danu %lld)"), It->DayTime, It->DayTime % 24000);
				break;
			}
		}));

FVector AVoxelWorld::GetBlockOffset(const FBlockDefinition& Def, const FIntVector& Pos) const
{
	if (Def.OffsetType == 0)
	{
		return FVector::ZeroVector;
	}
	// BlockBehaviour.Properties.offsetType (provjereno u bytecodeu): seed iz Minecraftovih x i z (nasi X i Y),
	// visina 0; dijeljenje s 15 u floatu, ostalo u doubleu
	const int64 Seed = McSeed(Pos.X, 0, Pos.Y);
	const double MaxHorizontal = Def.MaxHorizontalOffset;
	const auto Horizontal = [MaxHorizontal](int64 Bits)
	{
		return FMath::Clamp(((double)((float)(Bits & 15) / 15.f) - 0.5) * 0.5, -MaxHorizontal, MaxHorizontal);
	};
	const double X = Horizontal(Seed);
	const double Z = Horizontal(Seed >> 8);
	const double Y = Def.OffsetType == 2 ? ((double)((float)((Seed >> 4) & 15) / 15.f) - 1.0) * (double)Def.MaxVerticalOffset : 0.0;
	// Minecraftovi x, y (gore), z su nasi X, Z, Y
	return FVector(X, Z, Y) * BlockSize;
}

bool AVoxelWorld::IsEyeblossomOpenTime() const
{
	const int64 Time = ((DayTime % 24000) + 24000) % 24000;
	return Time >= GEyeblossomOpenFrom && Time < GEyeblossomOpenUntil;
}

void AVoxelWorld::TickEyeblossom(const FIntVector& Pos, EBlockType Type, bool bLongSound)
{
	// EyeblossomBlock.tryChangingState: cvijet koji vec odgovara dobu dana ne radi nista
	const bool bOpen = Type == EBlockType::OpenEyeblossom;
	if (IsEyeblossomOpenTime() == bOpen)
	{
		return;
	}
	SetBlockType(Pos.X, Pos.Y, Pos.Z, bOpen ? EBlockType::ClosedEyeblossom : EBlockType::OpenEyeblossom);

	// Type.transform(): zvuk nove vrste - dugi iz nasumicnog ticka, kratki iz odgodenog
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const TCHAR* Event = bOpen ? (bLongSound ? TEXT("block.eyeblossom.close_long") : TEXT("block.eyeblossom.close"))
		: (bLongSound ? TEXT("block.eyeblossom.open_long") : TEXT("block.eyeblossom.open"));
	float Volume = 1.f;
	float Pitch = 1.f;
	if (USoundBase* Sound = Registry ? Registry->GetEventSound(Event, Volume, Pitch) : nullptr)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GridToWorld(Pos.X, Pos.Y, Pos.Z), Volume, Pitch);
	}

	// Val: isti cvjetovi (stara vrsta) u kvadru +-3, +-2 (visina), +-3 dobiju odgodeni tick nakon
	// nextIntBetweenInclusive(d * 5, d * 10) tickova, d = udaljenost
	for (int32 DZ = -2; DZ <= 2; DZ++)
	{
		for (int32 DY = -3; DY <= 3; DY++)
		{
			for (int32 DX = -3; DX <= 3; DX++)
			{
				const FIntVector Other = Pos + FIntVector(DX, DY, DZ);
				if (GetBlockTypeAt(Other) == Type)
				{
					const double Distance = FMath::Sqrt((double)(DX * DX + DY * DY + DZ * DZ));
					ScheduleBlockTick(Other, FMath::RandRange((int32)(Distance * 5.0), (int32)(Distance * 10.0)));
				}
			}
		}
	}
}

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
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[LEAF] test: nema igraca ili registryja"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[LEAF] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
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
			else if (Def.Behavior == EBlockBehavior::MangrovePropagule || (Def.Behavior == EBlockBehavior::Vegetation
				&& (BlockName(Def.BlockType).EndsWith(TEXT("Sapling")) || Def.BlockType == EBlockType::Azalea || Def.BlockType == EBlockType::FloweringAzalea)))
			{
				// Biljke dijela 6a (sadnice i azaleje); trava i cvijece dijela 6b provjerava voxel.planttest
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

	UE_LOG(LogVoxelBlocks, Warning, TEXT("[LEAF] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.5f;
}

// === voxel.planttest ===

float AVoxelWorld::RunPlantTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	const UBlockMiningComponent* Mining = Player ? Player->FindComponentByClass<UBlockMiningComponent>() : nullptr;
	if (!Player || !Registry || !Recipes || !Mining)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[PLANT] test: nema igraca, registryja, recepata ili kopanja"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[PLANT] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	const auto BlockName = [BlockEnum](EBlockType Type) { return BlockEnum->GetNameStringByValue((int64)Type); };
	const auto Half = [this, Registry](const FIntVector& Pos)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(GetBlockTypeAt(Pos));
		return Def ? Def->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("half")) : FString(TEXT("-"));
	};
	TSet<AItemDrop*> Seen;
	for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
	{
		Seen.Add(*It);
	}
	const auto NewDrops = [this, &Seen]()
	{
		TMap<EItemType, int32> Result;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			if (!Seen.Contains(*It))
			{
				Result.FindOrAdd(It->ItemType)++;
				It->Destroy();
			}
		}
		return Result;
	};
	const int32 SavedRandomTickSpeed = RandomTickSpeed;
	RandomTickSpeed = 0;
	const int64 SavedDayTime = DayTime;
	const auto Ticks = [this](int32 Count)
	{
		for (int32 Tick = 0; Tick < Count; Tick++)
		{
			StepBlockTick();
		}
	};

	// 1. Podaci: 29 biljaka dijela 6b, svaka s modelom za svako stanje i bez kolizije; zamjenjive su
	//    trava, paprat, grm, suhe trave i mrtvi grm (canBeReplaced); boja trave na plohama s tintindex
	{
		const TArray<EBlockType> Plants = {
			EBlockType::ShortGrass, EBlockType::Fern, EBlockType::Bush, EBlockType::DeadBush, EBlockType::ShortDryGrass,
			EBlockType::TallDryGrass, EBlockType::FireflyBush, EBlockType::Dandelion, EBlockType::Torchflower, EBlockType::Poppy,
			EBlockType::BlueOrchid, EBlockType::Allium, EBlockType::AzureBluet, EBlockType::RedTulip, EBlockType::OrangeTulip,
			EBlockType::WhiteTulip, EBlockType::PinkTulip, EBlockType::OxeyeDaisy, EBlockType::Cornflower, EBlockType::LilyOfTheValley,
			EBlockType::OpenEyeblossom, EBlockType::ClosedEyeblossom, EBlockType::TallGrass, EBlockType::LargeFern, EBlockType::Sunflower,
			EBlockType::Lilac, EBlockType::RoseBush, EBlockType::Peony, EBlockType::PitcherPlant };
		TArray<FString> Bad;
		TArray<FString> Replaceable;
		TArray<FString> Tinted;
		for (EBlockType Type : Plants)
		{
			const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
			bool bOk = Def && !Def->bHasCollision;
			for (int32 State = 0; Def && State < Def->GetNumStates(); State++)
			{
				bOk &= GetModelMesh(Type, GetVisualKey(Type, (uint16)State).Model) != nullptr;
			}
			if (!bOk)
			{
				Bad.Add(BlockName(Type));
				continue;
			}
			if (Def->bReplaceable)
			{
				Replaceable.Add(BlockName(Type));
			}
			// Ploha s tintindex u modelu i boja bioma u definiciji
			bool bTintFace = false;
			for (const TSharedPtr<const FBlockModel>& Model : Def->Models)
			{
				for (const FBlockModelElement& Element : Model->Elements)
				{
					for (const FBlockModelFace& Face : Element.Faces)
					{
						bTintFace |= Face.bTint;
					}
				}
			}
			if (bTintFace && Def->BiomeTint == EBiomeTintType::Grass)
			{
				Tinted.Add(BlockName(Type));
			}
		}
		const FString ReplaceableText = FString::Join(Replaceable, TEXT(" "));
		const FString TintedText = FString::Join(Tinted, TEXT(" "));
		Check(Bad.Num() == 0 && ReplaceableText == TEXT("ShortGrass Fern Bush DeadBush ShortDryGrass TallDryGrass TallGrass LargeFern")
			&& TintedText == TEXT("ShortGrass Fern Bush TallGrass LargeFern"),
			FString::Printf(TEXT("podaci: neispravnih %d%s%s; zamjenjive: %s; boja trave: %s"), Bad.Num(),
				Bad.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Bad, TEXT(", ")), *ReplaceableText, *TintedText));
	}

	// 2. Nasumicni pomak (OffsetType) prema Minecraftu: getOffset iz dumpa na cetiri polozaja (x, z) u pikselima;
	//    niska trava XYZ, mak XZ s obrisom koji prati pomak, visoka trava jednak pomak obje polovice, grm bez pomaka
	{
		struct FSample { int32 X, Z; float Dx, Dy, Dz; };
		const FSample Samples[4] = {
			{ 5, 11, 1.333333f, -1.28f, -3.466667f }, { -7, 3, -1.333333f, -3.2f, -2.933333f },
			{ 123, -456, -3.466667f, -0.64f, -2.933333f }, { -1000, -1, 3.466667f, -1.28f, -1.333333f } };
		const FBlockDefinition* Grass = Registry->GetBlockDefinition(EBlockType::ShortGrass);
		const FBlockDefinition* Poppy = Registry->GetBlockDefinition(EBlockType::Poppy);
		int32 Wrong = 0;
		FString First;
		for (const FSample& Sample : Samples)
		{
			const FIntVector Pos(Sample.X, Sample.Z, 64);
			const FVector GrassOffset = GetBlockOffset(*Grass, Pos) / BlockSize * 16.0;
			const FVector PoppyOffset = GetBlockOffset(*Poppy, Pos) / BlockSize * 16.0;
			const bool bOk = FMath::IsNearlyEqual(GrassOffset.X, (double)Sample.Dx, 1e-3) && FMath::IsNearlyEqual(GrassOffset.Y, (double)Sample.Dz, 1e-3)
				&& FMath::IsNearlyEqual(GrassOffset.Z, (double)Sample.Dy, 1e-3) && FMath::IsNearlyEqual(PoppyOffset.X, (double)Sample.Dx, 1e-3)
				&& FMath::IsNearlyEqual(PoppyOffset.Y, (double)Sample.Dz, 1e-3) && PoppyOffset.Z == 0.0;
			if (!bOk && Wrong++ == 0)
			{
				First = FString::Printf(TEXT(", prvi (%d, %d): trava %.4f %.4f %.4f, ocekivano %.4f %.4f %.4f"), Sample.X, Sample.Z,
					GrassOffset.X, GrassOffset.Z, GrassOffset.Y, Sample.Dx, Sample.Dy, Sample.Dz);
			}
		}
		const FBlockDefinition* Tall = Registry->GetBlockDefinition(EBlockType::TallGrass);
		const bool bSameHalves = GetBlockOffset(*Tall, FIntVector(9, -4, 10)) == GetBlockOffset(*Tall, FIntVector(9, -4, 11));
		const bool bBushStill = GetBlockOffset(*Registry->GetBlockDefinition(EBlockType::Bush), FIntVector(5, 11, 64)).IsZero();
		Check(Wrong == 0 && Poppy->bShapeOffset && !Grass->bShapeOffset && bSameHalves && bBushStill,
			FString::Printf(TEXT("pomak prema dumpu: krivih %d od 4%s; obris maka prati pomak %s, trave %s; polovice visoke trave %s; grm %s"),
				Wrong, *First, Poppy->bShapeOffset ? TEXT("da") : TEXT("NE"), Grass->bShapeOffset ? TEXT("DA") : TEXT("ne"),
				bSameHalves ? TEXT("isto") : TEXT("RAZLICITO"), bBushStill ? TEXT("bez pomaka") : TEXT("POMAKNUT")));
	}

	// 3. Model: krizni model s rescale ide od kuta do kuta celije (BlockElementRotation.computeRescale),
	//    grm s krijesnicama ima svijetle elemente (light_emission 15) i svjetlo 2
	{
		const UStaticMesh* Mesh = GetModelMesh(EBlockType::ShortGrass, 0);
		const float HalfWidth = Mesh ? Mesh->GetBoundingBox().GetExtent().X : 0.f;
		const FBlockDefinition* Firefly = Registry->GetBlockDefinition(EBlockType::FireflyBush);
		int32 Emissive = 0;
		for (const FBlockModelElement& Element : Firefly->Models[0]->Elements)
		{
			Emissive += Element.LightEmission == 15 ? 1 : 0;
		}
		Check(FMath::IsNearlyEqual(HalfWidth, 45.f, 0.5f) && Emissive == 2 && Firefly->LightLevel == 2,
			FString::Printf(TEXT("model: pola sirine kriza %.2f UU (45 = 7.2 px), svijetlih elemenata krijesnica %d (2), svjetlo %d (2)"),
				HalfWidth, Emissive, Firefly->LightLevel));
	}

	// Poligon visoko iznad igraca
	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 12));
	const FIntVector Up(0, 0, 1), East(1, 0, 0), North(0, 1, 0);
	const FVector LookDown(0.3, 0.1, -0.95);
	const auto Ground = [this](const FIntVector& Pos, EBlockType Type)
	{
		SetBlockType(Pos.X, Pos.Y, Pos.Z, Type);
	};
	const auto Clear = [this](const FIntVector& From, int32 CountX, int32 Height)
	{
		for (int32 Z = Height - 1; Z >= 0; Z--)
		{
			for (int32 X = 0; X < CountX; X++)
			{
				SetBlockType(From.X + X, From.Y, From.Z + Z, EBlockType::Air);
			}
		}
	};

	// 4. Podloga: cvijece i trava na travnatom bloku i zemlji, ne na kamenu; mrtvi grm na pijesku
	//    (dry_vegetation_may_place_on), ne na kamenu; bez podloge otpadne s plijenom
	{
		const FIntVector Pos = Base;
		Ground(Pos, EBlockType::Grass);
		Ground(Pos + East * 2, EBlockType::Stone);
		Ground(Pos + East * 4, EBlockType::Sand);
		Ground(Pos + East * 6, EBlockType::Stone);
		const bool bPoppy = PlaceItemAt(Pos + Up, EItemType::Poppy, Up, LookDown);
		const bool bOnStone = PlaceItemAt(Pos + East * 2 + Up, EItemType::Dandelion, Up, LookDown);
		const bool bDeadOnSand = PlaceItemAt(Pos + East * 4 + Up, EItemType::DeadBush, Up, LookDown);
		const bool bDeadOnStone = PlaceItemAt(Pos + East * 6 + Up, EItemType::DeadBush, Up, LookDown);
		NewDrops();
		DestroyBlockAt(Pos, false);
		const bool bGone = GetBlockTypeAt(Pos + Up) == EBlockType::Air;
		const int32 Poppies = NewDrops().FindRef(EItemType::Poppy);
		Check(bPoppy && !bOnStone && bDeadOnSand && !bDeadOnStone && bGone && Poppies == 1,
			FString::Printf(TEXT("podloga: mak na travi %s (da), maslacak na kamenu %s (ne), mrtvi grm na pijesku %s (da), na kamenu %s (ne); bez trave mak %s, ispalo %d (1)"),
				bPoppy ? TEXT("da") : TEXT("ne"), bOnStone ? TEXT("da") : TEXT("ne"), bDeadOnSand ? TEXT("da") : TEXT("ne"),
				bDeadOnStone ? TEXT("da") : TEXT("ne"), bGone ? TEXT("otpao") : TEXT("OSTAO"), Poppies));
		Clear(Pos, 7, 2);
		NewDrops();
	}

	// 5. Zamjena (BlockPlaceContext, canBeReplaced): kamen kliknut na travu zauzme njeno mjesto bez plijena;
	//    kamen kliknut na bok bloka do trave prepise travu; trava na travi ne zamjenjuje (isti predmet)
	{
		const FIntVector Pos = Base + North * 3;
		Ground(Pos, EBlockType::Grass);
		Ground(Pos + East, EBlockType::Grass);
		Ground(Pos + East * 2 + Up, EBlockType::Stone);
		PlaceItemAt(Pos + Up, EItemType::ShortGrass, Up, LookDown);
		PlaceItemAt(Pos + East + Up, EItemType::ShortGrass, Up, LookDown);
		const bool bClickedReplaced = PlaceItemAt(Pos + Up * 2, EItemType::Stone, Up, LookDown)
			&& GetBlockTypeAt(Pos + Up) == EBlockType::Stone && GetBlockTypeAt(Pos + Up * 2) == EBlockType::Air;
		const FIntVector Place = GetPlacePosition(Pos + Up, Up, EItemType::Cobblestone);
		const bool bSideReplaced = PlaceItemAt(Pos + East + Up, EItemType::Stone, East * -1, FVector(-1, 0, 0))
			&& GetBlockTypeAt(Pos + East + Up) == EBlockType::Stone;
		Ground(Pos + East * 3, EBlockType::Grass);
		PlaceItemAt(Pos + East * 3 + Up, EItemType::ShortGrass, Up, LookDown);
		const bool bSameKept = !PlaceItemAt(Pos + East * 3 + Up * 2, EItemType::ShortGrass, Up, LookDown)
			&& GetBlockTypeAt(Pos + East * 3 + Up) == EBlockType::ShortGrass;
		const int32 Dropped = NewDrops().Num();
		Check(bClickedReplaced && Place == Pos + Up * 2 && bSideReplaced && bSameKept && Dropped == 0,
			FString::Printf(TEXT("zamjena: kliknuta trava %s, mjesto za kaldrmu na kamenu %s, trava kraj kliknutog bloka %s, trava na travi %s; plijena %d (0)"),
				bClickedReplaced ? TEXT("zamijenjena") : TEXT("NE"), Place == Pos + Up * 2 ? TEXT("iznad") : TEXT("KRIVO"),
				bSideReplaced ? TEXT("zamijenjena") : TEXT("NE"), bSameKept ? TEXT("ostaje") : TEXT("ZAMIJENJENA"), Dropped));
		Clear(Pos, 4, 3);
		NewDrops();
	}

	// 6. Dvostruke biljke (DoublePlantBlock, DoubleHighBlockItem): predmet postavi obje polovice, ne ispod
	//    bloka; lom donje ili gornje polovice ukloni obje; suncokret ispusti jedan, visoka trava rukom nista,
	//    skarama donja polovica dvije niske trave
	{
		const FIntVector Pos = Base + North * 6;
		for (int32 Index = 0; Index <= 6; Index += 2)
		{
			Ground(Pos + East * Index, EBlockType::Grass);
		}
		const bool bSunflower = PlaceItemAt(Pos + Up, EItemType::Sunflower, Up, LookDown);
		const FString Halves = Half(Pos + Up) + TEXT("/") + Half(Pos + Up * 2);
		DestroyBlockAt(Pos + Up * 2, true, EItemType::None);
		const bool bBothGone = GetBlockTypeAt(Pos + Up) == EBlockType::Air && GetBlockTypeAt(Pos + Up * 2) == EBlockType::Air;
		const int32 Sunflowers = NewDrops().FindRef(EItemType::Sunflower);

		Ground(Pos + East * 2 + Up * 2, EBlockType::Stone);
		const bool bUnderBlock = PlaceItemAt(Pos + East * 2 + Up, EItemType::Lilac, Up, LookDown);
		Ground(Pos + East * 2 + Up * 2, EBlockType::Air);

		PlaceItemAt(Pos + East * 4 + Up, EItemType::TallGrass, Up, LookDown);
		DestroyBlockAt(Pos + East * 4 + Up, true, EItemType::None);
		const TMap<EItemType, int32> ByHand = NewDrops();
		PlaceItemAt(Pos + East * 6 + Up, EItemType::TallGrass, Up, LookDown);
		DestroyBlockAt(Pos + East * 6 + Up, true, EItemType::Shears);
		const TMap<EItemType, int32> Sheared = NewDrops();
		const bool bTallGone = GetBlockTypeAt(Pos + East * 6 + Up * 2) == EBlockType::Air;
		Check(bSunflower && Halves == TEXT("lower/upper") && bBothGone && Sunflowers == 1 && !bUnderBlock
			&& ByHand.Num() == 0 && Sheared.FindRef(EItemType::ShortGrass) == 2 && Sheared.Num() == 1 && bTallGone,
			FString::Printf(TEXT("dvostruke: suncokret %s, polovice %s (lower/upper), lom gornje: obje %s, ispalo %d (1); jorgovan pod kamenom %s (ne); visoka trava rukom plijena %d (0), skarama niske trave %d (2), gornja %s"),
				bSunflower ? TEXT("postavljen") : TEXT("NE"), *Halves, bBothGone ? TEXT("nestale") : TEXT("OSTALE"), Sunflowers,
				bUnderBlock ? TEXT("da") : TEXT("ne"), ByHand.Num(), Sheared.FindRef(EItemType::ShortGrass), bTallGone ? TEXT("nestala") : TEXT("OSTALA")));
		Clear(Pos, 7, 3);
		NewDrops();
	}

	// 7. Plijen (match_tool skare): niska trava i grm skarama sebe, rukom nista (sjemenke cekaju oranicu);
	//    mrtvi grm rukom 0-2 stapa, skarama sebe
	{
		FRandomStream Random(6202);
		const auto Total = [&](EBlockType Type, EItemType Tool, EItemType Item, int32 Runs)
		{
			int32 Count = 0;
			for (int32 Run = 0; Run < Runs; Run++)
			{
				TArray<FLootDrop> Drops;
				GetBlockDrops(Type, 0, Tool, Drops, &Random);
				for (const FLootDrop& Drop : Drops)
				{
					Count += Drop.Item == Item ? Drop.Count : 0;
				}
			}
			return Count;
		};
		const int32 GrassShears = Total(EBlockType::ShortGrass, EItemType::Shears, EItemType::ShortGrass, 100);
		const int32 GrassHand = Total(EBlockType::ShortGrass, EItemType::None, EItemType::ShortGrass, 100);
		const int32 BushShears = Total(EBlockType::Bush, EItemType::Shears, EItemType::Bush, 100);
		const int32 BushHand = Total(EBlockType::Bush, EItemType::None, EItemType::Bush, 100);
		const int32 Sticks = Total(EBlockType::DeadBush, EItemType::None, EItemType::Stick, 2000);
		const int32 DeadShears = Total(EBlockType::DeadBush, EItemType::Shears, EItemType::DeadBush, 100);
		Check(GrassShears == 100 && GrassHand == 0 && BushShears == 100 && BushHand == 0 && FMath::Abs(Sticks / 2000.f - 1.f) < 0.08f && DeadShears == 100,
			FString::Printf(TEXT("plijen: niska trava skarama %d/100, rukom %d; grm skarama %d/100, rukom %d; mrtvi grm rukom %.2f stapa (1, uniform 0-2), skarama %d/100"),
				GrassShears, GrassHand, BushShears, BushHand, Sticks / 2000.f, DeadShears));
	}

	// 8. Skare: recept (dva zeljezna ingota ukoso), lisce 15 puta brze (jedan tick), vuna 5, kamen kao ruka
	{
		const EItemType I = EItemType::IronIngot, N = EItemType::None;
		const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe({ N, I, I, N }, 2);
		const FString Made = Recipe ? FString::Printf(TEXT("%s x%d"), *StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count)
			: FString(TEXT("nista"));
		const FIntVector Pos = Base + North * 9;
		Ground(Pos, EBlockType::OakLeaves);
		Ground(Pos + East, EBlockType::GreenWool);
		Ground(Pos + East * 2, EBlockType::Stone);
		const float LeavesHand = Mining->GetBreakTime(Pos, EItemType::None);
		const float LeavesShears = Mining->GetBreakTime(Pos, EItemType::Shears);
		const float WoolHand = Mining->GetBreakTime(Pos + East, EItemType::None);
		const float WoolShears = Mining->GetBreakTime(Pos + East, EItemType::Shears);
		const float StoneShears = Mining->GetBreakTime(Pos + East * 2, EItemType::Shears);
		const float StoneHand = Mining->GetBreakTime(Pos + East * 2, EItemType::None);
		const FItemDefinition* ShearsDef = Registry->GetItemDefinition(EItemType::Shears);
		const int32 Stack = ShearsDef ? ShearsDef->MaxStackSize : 0;
		Check(Made == TEXT("Shears x1") && FMath::IsNearlyEqual(LeavesShears, 0.05f) && FMath::IsNearlyEqual(LeavesHand, 0.3f)
			&& FMath::IsNearlyEqual(WoolShears, 0.25f) && FMath::IsNearlyEqual(WoolHand, 1.2f) && FMath::IsNearlyEqual(StoneShears, StoneHand) && Stack == 1,
			FString::Printf(TEXT("skare: recept %s (Shears x1), lisce %.2f s (rukom %.2f), vuna %.2f s (rukom %.2f), kamen %.2f s (rukom %.2f), hrpa %d (1)"),
				*Made, LeavesShears, LeavesHand, WoolShears, WoolHand, StoneShears, StoneHand, Stack));
		Clear(Pos, 3, 1);
	}

	// 9. Oko-cvijet (EyeblossomBlock): nocu (12600-23401) se zatvoren otvori u nasumicnom ticku, a isti
	//    cvjetovi u blizini za njim u odgodenom ticku (5-10 tickova po bloku udaljenosti); danju se zatvori
	{
		const FIntVector Pos = Base + North * 12;
		for (int32 Index = 0; Index <= 2; Index += 2)
		{
			Ground(Pos + East * Index, EBlockType::Grass);
			Ground(Pos + East * Index + Up, EBlockType::ClosedEyeblossom);
		}
		DayTime = 13000;
		RunRandomBlockTick(Pos + Up, EBlockType::ClosedEyeblossom, 0);
		const bool bOpened = GetBlockTypeAt(Pos + Up) == EBlockType::OpenEyeblossom;
		const bool bNeighborWaits = GetBlockTypeAt(Pos + East * 2 + Up) == EBlockType::ClosedEyeblossom;
		Ticks(21);
		const bool bNeighborOpened = GetBlockTypeAt(Pos + East * 2 + Up) == EBlockType::OpenEyeblossom;
		DayTime = 1000;
		RunRandomBlockTick(Pos + Up, EBlockType::OpenEyeblossom, 0);
		const bool bClosed = GetBlockTypeAt(Pos + Up) == EBlockType::ClosedEyeblossom;
		DayTime = 23401;
		const bool bMorning = !IsEyeblossomOpenTime();
		DayTime = 12600;
		const bool bEvening = IsEyeblossomOpenTime();
		Check(bOpened && bNeighborWaits && bNeighborOpened && bClosed && bMorning && bEvening,
			FString::Printf(TEXT("oko-cvijet: nocu %s, susjed na 2 bloka odmah %s, nakon 21 ticka %s; danju %s; tick 23401 %s, 12600 %s"),
				bOpened ? TEXT("otvoren") : TEXT("ZATVOREN"), bNeighborWaits ? TEXT("ceka") : TEXT("NE CEKA"),
				bNeighborOpened ? TEXT("otvoren") : TEXT("ZATVOREN"), bClosed ? TEXT("zatvoren") : TEXT("OTVOREN"),
				bMorning ? TEXT("zatvara") : TEXT("OTVARA"), bEvening ? TEXT("otvara") : TEXT("ZATVARA")));
		Clear(Pos, 3, 2);
	}

	NewDrops();
	DayTime = SavedDayTime;
	RandomTickSpeed = SavedRandomTickSpeed;

	UE_LOG(LogVoxelBlocks, Warning, TEXT("[PLANT] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.5f;
}
