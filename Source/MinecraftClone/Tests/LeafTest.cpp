// voxel.leaftest: lisce i sadnice (Docs/PLAN_AllBlocks.md, korak 6, dio 6a) - podaci lisca svih drva, boja,
// udaljenost do debla i trulenje, persistent, postavljanje sadnica i otpadanje ([LEAF] u logu). Headless run se nakon
// testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "LeavesBlock.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"
#include "GameClockSubsystem.h"

using namespace VoxelGrid;
namespace BSP = BlockStateProperties;

class FLeafTest : public FVoxelTest
{
public:
	FLeafTest() : FVoxelTest(TEXT("[LEAF]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FLeafTest> GLeafTestCommand(
	TEXT("voxel.leaftest"),
	TEXT("Provjeri dio 6a: lisce svih drva (udaljenost do debla, trulenje, boja) i sadnice kao blokove."));

float FLeafTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	if (!Player.IsValid() || !Registry.IsValid())
	{
		Warn(TEXT("test: nema igraca ili registryja"));
		return 0.f;
	}

	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	const auto BlockName = [BlockEnum](EBlockType Type) { return BlockEnum->GetNameStringByValue((int64)Type); };
	const auto CountDrops = [World](const FIntVector& Pos)
	{
		const FVector Center = World->GridToWorld(Pos.X, Pos.Y, Pos.Z);
		int32 Count = 0;
		for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
		{
			Count += FVector::Dist(It->GetActorLocation(), Center) < VoxelConstants::BlockSize * 2.f ? 1 : 0;
		}
		return Count;
	};

	// Nasumicni tick bi tijekom testa mogao istrunuti lisce u kojem se ceka udaljenost; test ga zove sam
	const int32 SavedRandomTickSpeed = World->RandomTickSpeed;
	World->RandomTickSpeed = 0;
	const auto Ticks = [World](int32 Count)
	{
		for (int32 Tick = 0; Tick < Count; Tick++)
		{
			World->GetClock()->StepServerTick();
		}
	};

	// 1. Podaci: lisce svih drva ima 14 stanja (distance 1-7, persistent) i reagira na nasumicni tick;
	//    sadnice, azaleje i sadnica mangrove imaju model za svako stanje, koliziju samo azaleje
	{
		int32 LeafTypes = 0;
		int32 Plants = 0;
		TArray<FString> Bad;
		for (const TPair<EBlockType, FBlockDefinition>& BlockEntry : Registry->GetBlocks().GetAll())
		{
			const FBlockDefinition& Def = BlockEntry.Value;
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
					bOk &= World->GetModelMesh(Def.BlockType, World->GetVisualKey(Def.BlockType, (uint16)State).Model) != nullptr;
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
		const FIntVector At = World->WorldToGrid(Player->GetActorLocation());
		const auto Hex = [](const FLinearColor& Color) { return Color.ToFColor(true).ToHex().Left(6); };
		const FString Spruce = Hex(World->GetBiomeTintAt(At, Registry->GetBlockDefinition(EBlockType::SpruceLeaves)->BiomeTint));
		const FString Birch = Hex(World->GetBiomeTintAt(At, Registry->GetBlockDefinition(EBlockType::BirchLeaves)->BiomeTint));
		const FString Oak = Hex(World->GetBiomeTintAt(At, Registry->GetBlockDefinition(EBlockType::OakLeaves)->BiomeTint));
		const FString Foliage = Hex(World->GetBiomeAt(At.X, At.Y).FoliageTint);
		const FString Cherry = Hex(World->GetBiomeTintAt(At, Registry->GetBlockDefinition(EBlockType::CherryLeaves)->BiomeTint));
		Check(Spruce == TEXT("619961") && Birch == TEXT("80A755") && Oak == Foliage && Cherry == TEXT("FFFFFF"),
			FString::Printf(TEXT("boja: smreka %s (619961), breza %s (80A755), hrast %s (boja bioma %s), tresnja %s (FFFFFF)"),
				*Spruce, *Birch, *Oak, *Foliage, *Cherry));
	}

	// 3. Stabla iz generatora: svako lisce stabla (ne izlozba, koja ima persistent) u krugu 32 stupca
	//    od igraca ima udaljenost koju bi mu izracunao LeavesBlock.updateDistance, i nijedno nije na 7
	{
		const FIntVector Center = World->WorldToGrid(Player->GetActorLocation());
		int32 Leaves = 0;
		int32 Wrong = 0;
		int32 Decaying = 0;
		FString FirstWrong;
		for (int32 Y = Center.Y - 32; Y <= Center.Y + 32; Y++)
		{
			for (int32 X = Center.X - 32; X <= Center.X + 32; X++)
			{
				const int32 Top = World->GetTerrainHeightAt(X, Y);
				for (int32 Z = Top + 1; Z <= FMath::Min(Top + 12, WorldMaxZ); Z++)
				{
					const FIntVector Pos(X, Y, Z);
					const EBlockType Type = World->GetBlockTypeAt(Pos);
					const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
					if ((Type != EBlockType::OakLeaves && Type != EBlockType::BirchLeaves)
						|| Def->GetValue(World->GetBlockStateAt(Pos), BSP::Persistent))
					{
						continue;
					}
					Leaves++;
					const int32 Stored = Def->GetValue(World->GetBlockStateAt(Pos), BSP::Distance);
					Decaying += static_cast<const FLeavesBlock&>(Def->GetBehavior()).IsDecaying(World->GetBlockStateAt(Pos)) ? 1 : 0;
					if (Stored != FLeavesBlock::ComputeDistance(*World, Pos))
					{
						if (Wrong++ == 0)
						{
							FirstWrong = FString::Printf(TEXT(", prvo %s: %d umjesto %d"), *Pos.ToString(), Stored, FLeavesBlock::ComputeDistance(*World, Pos));
						}
					}
				}
			}
		}
		Check(Leaves > 0 && Wrong == 0 && Decaying == 0,
			FString::Printf(TEXT("stabla iz generatora: lisca %d, krive udaljenosti %d%s, na 7 %d (0)"), Leaves, Wrong, *FirstWrong, Decaying));
	}

	// Poligon visoko iznad igraca
	const FIntVector PlayerGrid = World->WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 12));
	const FIntVector Up(0, 0, 1), East(1, 0, 0), North(0, 1, 0);
	const FVector LookDown(0.3, 0.1, -0.95);
	const FBlockDefinition* OakLeaves = Registry->GetBlockDefinition(EBlockType::OakLeaves);
	const auto DistanceAt = [World, OakLeaves](const FIntVector& Pos)
	{
		return World->GetBlockTypeAt(Pos) == EBlockType::OakLeaves
			? BSP::GetValueName(BSP::Distance, OakLeaves->GetValue(World->GetBlockStateAt(Pos), BSP::Distance)) : FString(TEXT("-"));
	};

	// 4. Niz od osam listova kao iz /setblock (distance 7): deblo na pocetku niza preko updateShape i
	//    tickova da redom 1..6, a osmi ostaje na 7. Nasumicni tick istruni samo lisce na 7, s plijenom
	{
		for (int32 Index = 1; Index <= 8; Index++)
		{
			World->SetBlockType(Base.X + Index, Base.Y, Base.Z, EBlockType::OakLeaves, 0);
		}
		World->PlaceBlockAt(Base, EBlockType::OakLog);
		Ticks(10);
		TArray<FString> Row;
		for (int32 Index = 1; Index <= 8; Index++)
		{
			Row.Add(DistanceAt(Base + East * Index));
		}
		const FString Distances = FString::Join(Row, TEXT(" "));
		const FIntVector Sixth = Base + East * 6;
		World->RunRandomBlockTick(Sixth, EBlockType::OakLeaves, World->GetBlockStateAt(Sixth));
		for (int32 Index = 7; Index <= 8; Index++)
		{
			World->RunRandomBlockTick(Base + East * Index, EBlockType::OakLeaves, World->GetBlockStateAt(Base + East * Index));
		}
		const bool bSixthKept = World->GetBlockTypeAt(Sixth) == EBlockType::OakLeaves;
		const bool bRestGone = World->GetBlockTypeAt(Base + East * 7) == EBlockType::Air && World->GetBlockTypeAt(Base + East * 8) == EBlockType::Air;
		Check(Distances == TEXT("1 2 3 4 5 6 7 7") && bSixthKept && bRestGone,
			FString::Printf(TEXT("udaljenost uz deblo: %s (1 2 3 4 5 6 7 7); nasumicni tick: lisce na 6 %s (ostaje), na 7 %s (istrune)"),
				*Distances, bSixthKept ? TEXT("ostaje") : TEXT("NESTALO"), bRestGone ? TEXT("istrunulo") : TEXT("OSTALO")));

		// 5. Bez debla udaljenost naraste do 7 tick po tick i cijeli niz istrune s plijenom; lisce koje
		//    je postavio igrac (persistent) ostaje
		const FIntVector Placed = Base + North;
		World->PlaceItemAt(Placed, EItemType::OakLeaves, North, LookDown);
		const FString PlacedState = BSP::GetValueName(BSP::Persistent, OakLeaves->GetValue(World->GetBlockStateAt(Placed), BSP::Persistent))
			+ TEXT("/") + DistanceAt(Placed);
		World->DestroyBlockAt(Base, false);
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
			World->RunRandomBlockTick(Pos, EBlockType::OakLeaves, World->GetBlockStateAt(Pos));
		}
		World->RunRandomBlockTick(Placed, EBlockType::OakLeaves, World->GetBlockStateAt(Placed));
		int32 Left = 0;
		for (int32 Index = 1; Index <= 6; Index++)
		{
			Left += World->GetBlockTypeAt(Base + East * Index) == EBlockType::OakLeaves ? 1 : 0;
		}
		const bool bPlacedKept = World->GetBlockTypeAt(Placed) == EBlockType::OakLeaves;
		Check(PlacedState == TEXT("true/1") && After == TEXT("7 7 7 7 7 7 7") && Left == 0 && bPlacedKept,
			FString::Printf(TEXT("bez debla: postavljeno lisce persistent/distance %s (true/1), udaljenosti niza i postavljenog %s (sve 7), ostalo lisca %d (0), postavljeno %s (ostaje); plijena oko niza %d"),
				*PlacedState, *After, Left, bPlacedKept ? TEXT("ostaje") : TEXT("NESTALO"), CountDrops(Base + East * 4) - DropsBefore));
		World->DestroyBlockAt(Placed, false);
	}

	// 6. Sadnice: na travi i zemlji da, na kamenu ne; otpadne (s plijenom) kad nestane zemlje ispod.
	//    Azaleja i sadnica mangrove jos i na glini; postavljena sadnica mangrove ima age 4 i ne visi
	{
		const FIntVector Pos = Base + North * 4;
		const auto PlaceOn = [&](EBlockType Ground, EItemType Item, const FIntVector& At)
		{
			World->PlaceBlockAt(At, Ground);
			const bool bPlaced = World->PlaceItemAt(At + Up, Item, Up, LookDown);
			return bPlaced;
		};
		const bool bGrass = PlaceOn(EBlockType::Grass, EItemType::OakSapling, Pos);
		const bool bStone = PlaceOn(EBlockType::Stone, EItemType::SpruceSapling, Pos + East * 2);
		const bool bAzaleaClay = PlaceOn(EBlockType::Clay, EItemType::Azalea, Pos + East * 4);
		const bool bSaplingClay = PlaceOn(EBlockType::Clay, EItemType::BirchSapling, Pos + East * 6);
		const bool bPropagule = PlaceOn(EBlockType::Dirt, EItemType::MangrovePropagule, Pos + East * 8);
		const FBlockDefinition* Propagule = Registry->GetBlockDefinition(EBlockType::MangrovePropagule);
		const FIntVector PropaguleAt = Pos + East * 8 + Up;
		const FString PropaguleState = World->GetBlockTypeAt(PropaguleAt) == EBlockType::MangrovePropagule
			? BSP::GetValueName(BSP::Age, Propagule->GetValue(World->GetBlockStateAt(PropaguleAt), BSP::Age)) + TEXT("/")
				+ BSP::GetValueName(BSP::Hanging, Propagule->GetValue(World->GetBlockStateAt(PropaguleAt), BSP::Hanging))
			: FString(TEXT("nema"));
		Check(bGrass && !bStone && bAzaleaClay && !bSaplingClay && bPropagule && PropaguleState == TEXT("4/false"),
			FString::Printf(TEXT("postavljanje: hrastova sadnica na travu %s (da), smrekova na kamen %s (ne), azaleja na glinu %s (da), brezova na glinu %s (ne), sadnica mangrove %s, age/hanging %s (4/false)"),
				bGrass ? TEXT("da") : TEXT("ne"), bStone ? TEXT("da") : TEXT("ne"), bAzaleaClay ? TEXT("da") : TEXT("ne"),
				bSaplingClay ? TEXT("da") : TEXT("ne"), bPropagule ? TEXT("da") : TEXT("ne"), *PropaguleState));

		// Visecoj sadnici mangrove treba lisce mangrove iznad (MangrovePropaguleBlock.canSurvive)
		const uint16 Hanging = Propagule->SetValue(0, BSP::Hanging, true);
		const FIntVector HangAt = Pos + East * 10;
		World->PlaceBlockAt(HangAt + Up, EBlockType::MangroveLeaves);
		const bool bHangUnderLeaves = World->CanBlockSurvive(EBlockType::MangrovePropagule, Hanging, HangAt);
		const bool bHangUnderOak = World->CanBlockSurvive(EBlockType::MangrovePropagule, Hanging, HangAt + East * 2);
		Check(bHangUnderLeaves && !bHangUnderOak,
			FString::Printf(TEXT("viseca sadnica mangrove: pod liscem mangrove %s (da), pod niceg %s (ne)"),
				bHangUnderLeaves ? TEXT("da") : TEXT("ne"), bHangUnderOak ? TEXT("da") : TEXT("ne")));
		World->DestroyBlockAt(HangAt + Up, false);

		const int32 DropsBefore = CountDrops(Pos + Up);
		World->DestroyBlockAt(Pos, false);
		const bool bGone = World->GetBlockTypeAt(Pos + Up) == EBlockType::Air;
		const int32 Dropped = CountDrops(Pos + Up) - DropsBefore;
		Check(bGone && Dropped == 1,
			FString::Printf(TEXT("bez zemlje ispod: sadnica %s, plijena %d (1)"), bGone ? TEXT("otpala") : TEXT("OSTALA"), Dropped));

		for (int32 Index = 0; Index <= 8; Index += 2)
		{
			World->DestroyBlockAt(Pos + East * Index + Up, false);
			World->DestroyBlockAt(Pos + East * Index, false);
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
		World->DestroyBlockAt(Base + East * Index, false);
	}
	for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
	{
		if (FVector::Dist(It->GetActorLocation(), World->GridToWorld(Base.X, Base.Y, Base.Z)) < VoxelConstants::BlockSize * 20.f)
		{
			It->Destroy();
		}
	}
	World->RandomTickSpeed = SavedRandomTickSpeed;

	UE_LOG(LogVoxelBlocks, Warning, TEXT("[LEAF] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.5f;
}

#endif
