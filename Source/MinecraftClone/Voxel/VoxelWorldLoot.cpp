// Tablice plijena i sadrzaj bloka (Docs/PLAN_AllBlocks.md, korak 2): voxel.loottest.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

/**
 * voxel.loottest - provjeri tablice plijena i sadrzaj bloka ([LOOT] u logu).
 * Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelLootTestCmd(
	TEXT("voxel.loottest"),
	TEXT("Provjeri tablice plijena blokova (prema jaru) i sadrzaj bloka."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunLootTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunLootTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Player || !Registry)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[LOOT] test: nema igraca ili registryja"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[LOOT] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const UEnum* ItemEnum = StaticEnum<EItemType>();
	const UEnum* BlockEnum = StaticEnum<EBlockType>();

	// Lom ponovljen N puta s istim sjemenom: koliko je puta ispao koji predmet i s koliko komada
	constexpr int32 Trials = 20000;
	struct FStats
	{
		TMap<EItemType, int32> Times;                 // u koliko lomova je predmet ispao
		TMap<EItemType, int32> Total;                 // ukupno komada
		TMap<EItemType, TMap<int32, int32>> Counts;   // broj komada -> koliko puta
		int32 MaxDropsPerBreak = 0;
		FString Text(const UEnum* Enum, int32 N) const
		{
			TArray<FString> Parts;
			for (const TPair<EItemType, int32>& Pair : Times)
			{
				Parts.Add(FString::Printf(TEXT("%s %.4f x%.3f"), *Enum->GetNameStringByValue((int64)Pair.Key),
					(double)Pair.Value / N, (double)Total[Pair.Key] / Pair.Value));
			}
			Parts.Sort();
			return Parts.Num() ? FString::Join(Parts, TEXT(", ")) : FString(TEXT("nista"));
		}
	};
	const auto Roll = [this](EBlockType Type, uint16 State, EItemType Tool, int32 N)
	{
		FStats Stats;
		FRandomStream Random(1234);
		for (int32 i = 0; i < N; i++)
		{
			TArray<FLootDrop> Drops;
			GetBlockDrops(Type, State, Tool, Drops, &Random);
			Stats.MaxDropsPerBreak = FMath::Max(Stats.MaxDropsPerBreak, Drops.Num());
			for (const FLootDrop& Drop : Drops)
			{
				Stats.Times.FindOrAdd(Drop.Item)++;
				Stats.Total.FindOrAdd(Drop.Item) += Drop.Count;
				Stats.Counts.FindOrAdd(Drop.Item).FindOrAdd(Drop.Count)++;
			}
		}
		return Stats;
	};
	// Udio unutar cetiri standardne devijacije od ocekivanog
	const auto Near = [Trials](int32 Hits, double Expected)
	{
		const double Sigma = FMath::Sqrt(Expected * (1.0 - Expected) / Trials);
		return FMath::Abs((double)Hits / Trials - Expected) <= 4.0 * Sigma + 1e-9;
	};
	const auto StateOf = [Registry](EBlockType Type, const TCHAR* Property, const TCHAR* Value)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
		return Def ? Def->WithStatePropertyValue(0, Property, Value) : (uint16)0;
	};
	// Blok uvijek ispusti tocno jedan komad jednog predmeta
	const auto Always = [&](EBlockType Type, EItemType Item, EItemType Tool = EItemType::None, uint16 State = 0)
	{
		const FStats Stats = Roll(Type, State, Tool, 2000);
		return Stats.Times.Num() == 1 && Stats.Times.FindRef(Item) == 2000 && Stats.Total.FindRef(Item) == 2000;
	};

	// 1. Ucitavanje: svaka datoteka iz Content/Data/LootTables je tablica jednog bloka
	{
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(FPaths::ProjectContentDir() / TEXT("Data/LootTables/*.json")), true, false);
		int32 Loaded = 0;
		for (const FString& File : Files)
		{
			Loaded += Registry->GetLootTable(FLootTable::BlockFromId(FPaths::GetBaseFilename(File))) ? 1 : 0;
		}
		Check(Files.Num() > 0 && Loaded == Files.Num() && !Registry->GetLootTable(EBlockType::Bedrock) && !Registry->GetLootTable(EBlockType::Limestone),
			FString::Printf(TEXT("ucitano tablica %d od %d datoteka; Bedrock i Limestone bez tablice"), Loaded, Files.Num()));
	}

	// 2. Kamen daje kaldrmu (alternatives: Silk Touch ne postoji), trava zemlju, i rukom i alatom
	Check(Always(EBlockType::Stone, EItemType::Cobblestone) && Always(EBlockType::Stone, EItemType::Cobblestone, EItemType::DiamondPickaxe)
		&& Always(EBlockType::Grass, EItemType::Dirt) && Always(EBlockType::Deepslate, EItemType::CobbledDeepslate),
		TEXT("kamen -> Cobblestone (rukom i dijamantnom krampom), trava -> Dirt, Deepslate -> CobbledDeepslate"));

	// 3. Rude bez Fortunea: jedan komad, a bakar, lapis i redstone po set_count
	{
		const bool bSingle = Always(EBlockType::CoalOre, EItemType::Coal) && Always(EBlockType::DeepslateIronOre, EItemType::RawIron)
			&& Always(EBlockType::GoldOre, EItemType::RawGold) && Always(EBlockType::DiamondOre, EItemType::Diamond)
			&& Always(EBlockType::DeepslateEmeraldOre, EItemType::Emerald);
		Check(bSingle, TEXT("ugljen, zeljezo, zlato, dijamant, smaragd: jedan komad"));

		struct FRange { EBlockType Block; EItemType Item; int32 Min; int32 Max; };
		for (const FRange& Range : { FRange{ EBlockType::CopperOre, EItemType::RawCopper, 2, 5 },
			FRange{ EBlockType::DeepslateLapisOre, EItemType::LapisLazuli, 4, 9 }, FRange{ EBlockType::RedstoneOre, EItemType::Redstone, 4, 5 } })
		{
			const FStats Stats = Roll(Range.Block, 0, EItemType::None, Trials);
			const TMap<int32, int32> Counts = Stats.Counts.FindRef(Range.Item);
			bool bUniform = Stats.Times.Num() == 1 && Stats.Times.FindRef(Range.Item) == Trials && Counts.Num() == Range.Max - Range.Min + 1;
			FString Spread;
			for (int32 Count = Range.Min; Count <= Range.Max; Count++)
			{
				bUniform &= Near(Counts.FindRef(Count), 1.0 / (Range.Max - Range.Min + 1));
				Spread += FString::Printf(TEXT(" %d:%.3f"), Count, (double)Counts.FindRef(Count) / Trials);
			}
			Check(bUniform, FString::Printf(TEXT("%s -> %s %d..%d jednoliko (%.3f svaki):%s"),
				*BlockEnum->GetNameStringByValue((int64)Range.Block), *ItemEnum->GetNameStringByValue((int64)Range.Item),
				Range.Min, Range.Max, 1.0 / (Range.Max - Range.Min + 1), *Spread));
		}
	}

	// 4. Sljunak: kremen 10 % umjesto sljunka (table_bonus, Fortune 0), uvijek tocno jedan predmet
	{
		const FStats Stats = Roll(EBlockType::Gravel, 0, EItemType::None, Trials);
		Check(Stats.MaxDropsPerBreak == 1 && Stats.Times.FindRef(EItemType::Flint) + Stats.Times.FindRef(EItemType::Gravel) == Trials
			&& Near(Stats.Times.FindRef(EItemType::Flint), 0.1),
			FString::Printf(TEXT("sljunak: %s (Flint 0.1000, inace Gravel)"), *Stats.Text(ItemEnum, Trials)));
	}

	// 5. Lisce rukom: sadnica 5 %, stap 2 % po 1-2 komada, jabuka 0.5 % (igra je nema, pa nista).
	//    Skare u igri jos ne postoje, pa lisce nikad ne ispusti samo sebe.
	for (const EBlockType Leaves : { EBlockType::OakLeaves, EBlockType::BirchLeaves })
	{
		const EItemType Sapling = Leaves == EBlockType::OakLeaves ? EItemType::OakSapling : EItemType::BirchSapling;
		const FStats Stats = Roll(Leaves, 0, EItemType::None, Trials);
		const TMap<int32, int32> Sticks = Stats.Counts.FindRef(EItemType::Stick);
		const int32 StickTimes = Stats.Times.FindRef(EItemType::Stick);
		Check(Stats.Times.Num() <= 2 && Near(Stats.Times.FindRef(Sapling), 0.05) && Near(StickTimes, 0.02)
			&& Sticks.Num() == 2 && FMath::Abs((double)Sticks.FindRef(1) / FMath::Max(StickTimes, 1) - 0.5) < 0.1,
			FString::Printf(TEXT("%s rukom: %s (sadnica 0.0500, Stick 0.0200 x1.5)"),
				*BlockEnum->GetNameStringByValue((int64)Leaves), *Stats.Text(ItemEnum, Trials)));
	}

	// 6. Ploca: jedan komad, dvostruka dva (set_count uz block_state_property)
	{
		const EBlockType Slab = EBlockType::SmoothStoneSlab;
		const FStats Bottom = Roll(Slab, StateOf(Slab, TEXT("type"), TEXT("bottom")), EItemType::None, 1000);
		const FStats Top = Roll(Slab, StateOf(Slab, TEXT("type"), TEXT("top")), EItemType::None, 1000);
		const FStats Double = Roll(Slab, StateOf(Slab, TEXT("type"), TEXT("double")), EItemType::None, 1000);
		const EItemType Item = EItemType::SmoothStoneSlab;
		Check(Bottom.Total.FindRef(Item) == 1000 && Top.Total.FindRef(Item) == 1000 && Double.Total.FindRef(Item) == 2000
			&& Double.Times.FindRef(Item) == 1000,
			FString::Printf(TEXT("ploca: donja %s, gornja %s, dvostruka %s (x1, x1, x2)"),
				*Bottom.Text(ItemEnum, 1000), *Top.Text(ItemEnum, 1000), *Double.Text(ItemEnum, 1000)));
	}

	// 7. Zidne inacice imaju tablicu stojece (dropsLike); ostali blokovi ispuste sebe
	Check(Always(EBlockType::WallTorch, EItemType::Torch) && Always(EBlockType::OakWallSign, EItemType::OakSign)
		&& Always(EBlockType::RedstoneWallTorch, EItemType::RedstoneTorch) && Always(EBlockType::Furnace, EItemType::Furnace)
		&& Always(EBlockType::OakFence, EItemType::OakFence) && Always(EBlockType::Lever, EItemType::Lever)
		&& Always(EBlockType::OakLog, EItemType::OakLog, EItemType::WoodenAxe),
		TEXT("zidna baklja -> Torch, zidni znak -> OakSign, zidna redstone baklja -> RedstoneTorch; pec, ograda, poluga, deblo sebe"));

	// 8. Bez tablice: Bedrock nista, Limestone (nema ga u Minecraftu) sebe
	{
		const FStats Bedrock = Roll(EBlockType::Bedrock, 0, EItemType::None, 100);
		Check(Bedrock.Times.Num() == 0 && Always(EBlockType::Limestone, EItemType::Limestone),
			FString::Printf(TEXT("Bedrock: %s (nista); Limestone -> Limestone"), *Bedrock.Text(ItemEnum, 100)));
	}

	// 9. Svaki blok igre: plijen su samo predmeti koje igra ima
	{
		int32 Checked = 0;
		int32 Bad = 0;
		for (const FBlockDefinition& Def : Registry->GetAllBlockDefinitions())
		{
			const FStats Stats = Roll(Def.BlockType, 0, EItemType::None, 200);
			Checked++;
			for (const TPair<EItemType, int32>& Pair : Stats.Times)
			{
				Bad += Pair.Key == EItemType::None || !Registry->GetItemDefinition(Pair.Key) ? 1 : 0;
			}
		}
		Check(Checked > 0 && Bad == 0, FString::Printf(TEXT("plijen %d blokova: nepoznatih predmeta %d (0)"), Checked, Bad));
	}

	// Ispadi u svijetu (novi AItemDrop-ovi nakon zadnjeg pregleda); maknu se da ne padnu igracu u inventar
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

	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Pos(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 4));

	// 10. U svijetu: dvostruka ploca ispusti dvije ploce, kopanje bez pravog alata nista
	{
		const EBlockType Slab = EBlockType::SmoothStoneSlab;
		const bool bPlaced = PlaceBlockAt(Pos, Slab, StateOf(Slab, TEXT("type"), TEXT("double")));
		DestroyBlockAt(Pos, /*bDropItems=*/true);
		const TMap<EItemType, int32> Double = NewDrops();
		PlaceBlockAt(Pos, EBlockType::IronOre);
		DestroyBlockAt(Pos, /*bDropItems=*/false, EItemType::WoodenPickaxe);
		const TMap<EItemType, int32> Unharvested = NewDrops();
		Check(bPlaced && Double.Num() == 1 && Double.FindRef(EItemType::SmoothStoneSlab) == 2
			&& Unharvested.Num() == 0 && GetBlockTypeAt(Pos) == EBlockType::Air,
			FString::Printf(TEXT("u svijetu: dvostruka ploca ispustila %d ploca (2), zeljezna ruda drvenom krampom %d predmeta (0)"),
				Double.FindRef(EItemType::SmoothStoneSlab), Unharvested.Num()));
	}

	// 11. Sadrzaj bloka: samo vrsta s "containerSize", broj polja iz definicije, ne nasljeduje se
	{
		PlaceBlockAt(Pos, EBlockType::Stone);
		const bool bStoneHasNone = GetBlockEntity(Pos) == nullptr && !BlockEntities.Contains(Pos);
		SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);

		const bool bPlaced = PlaceBlockAt(Pos, EBlockType::Furnace);
		const FBlockDefinition* FurnaceDef = Registry->GetBlockDefinition(EBlockType::Furnace);
		FBlockEntity* Entity = GetBlockEntity(Pos);
		const int32 Slots = Entity ? Entity->Slots.Num() : -1;
		if (Entity)
		{
			Entity->Slots[FFurnaceData::SlotFuel].ItemType = EItemType::Coal;
			Entity->Slots[FFurnaceData::SlotFuel].Quantity = 3;
		}
		const bool bSame = Entity && GetBlockEntity(Pos, false) == Entity && GetFurnaceData(Pos) == Entity;

		// Druga vrsta bloka na istom mjestu: sadrzaj vise ne pripada nicemu i brise se u ticku
		SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Stone);
		const bool bEntityGone = GetBlockEntity(Pos) == nullptr;
		StepLoadedFurnaces();
		const bool bRemoved = !BlockEntities.Contains(Pos);
		SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
		PlaceBlockAt(Pos, EBlockType::Furnace);
		const FBlockEntity* Fresh = GetBlockEntity(Pos);
		const bool bFreshEmpty = Fresh && Fresh->Slots.Num() == 3 && Fresh->Slots[FFurnaceData::SlotFuel].IsEmpty();
		DestroyBlockAt(Pos, /*bDropItems=*/false);
		NewDrops();

		Check(bStoneHasNone && bPlaced && FurnaceDef && FurnaceDef->ContainerSize == 3 && Slots == 3 && bSame && bEntityGone && bRemoved && bFreshEmpty,
			FString::Printf(TEXT("sadrzaj bloka: kamen %s, pec polja %d (3), isti sadrzaj pri ponovnom pristupu %s; "
				"kamen na mjestu peci: sadrzaj %s, u ticku %s; nova pec %s"),
				bStoneHasNone ? TEXT("bez sadrzaja") : TEXT("IMA sadrzaj"), Slots, bSame ? TEXT("da") : TEXT("NE"),
				bEntityGone ? TEXT("nedostupan") : TEXT("DOSTUPAN"), bRemoved ? TEXT("obrisan") : TEXT("OSTAO"),
				bFreshEmpty ? TEXT("prazna") : TEXT("NASLIJEDILA ugljen")));
	}

	// 12. Razbijena pec: sadrzaj ispadne i kad lom ne daje plijen (Containers.dropContents)
	{
		PlaceBlockAt(Pos, EBlockType::Furnace);
		if (FBlockEntity* Entity = GetBlockEntity(Pos))
		{
			Entity->Slots[FFurnaceData::SlotInput].ItemType = EItemType::RawIron;
			Entity->Slots[FFurnaceData::SlotInput].Quantity = 2;
		}
		DestroyBlockAt(Pos, /*bDropItems=*/false);
		const TMap<EItemType, int32> Dropped = NewDrops();
		Check(Dropped.Num() == 1 && Dropped.FindRef(EItemType::RawIron) == 2 && !BlockEntities.Contains(Pos),
			FString::Printf(TEXT("pec razbijena bez plijena: sirovog zeljeza %d (2), peci %d (0), sadrzaj %s"),
				Dropped.FindRef(EItemType::RawIron), Dropped.FindRef(EItemType::Furnace), BlockEntities.Contains(Pos) ? TEXT("OSTAO") : TEXT("obrisan")));
	}

	UE_LOG(LogVoxelBlocks, Log, TEXT("[LOOT] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 1.0f;
}
