// Kompostiste i tegle (Docs/PLAN_AllBlocks.md, korak 7, dio 7d): ComposterBlock (razine 0-8, COMPOSTABLES iz
// Generated/Compostables.json, kostano brasno na vrhu) i FlowerPotBlock (prazna tegla prima biljku, puna je vraca,
// oko-cvijet u tegli se otvara po dobu dana). Prepisano iz bytecodea 1.21.11. Lijevak i komparator (WorldlyContainer,
// getAnalogOutputSignal) cekaju redstone. Dio AVoxelWorld-a izdvojen u zasebnu datoteku, uz voxel.composttest.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "InventoryComponent.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "LootTable.h"
#include "TimerManager.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** ComposterBlock.LEVEL: 0-7 puni se, 8 = spremno (READY) */
	constexpr int32 GComposterReadyLevel = 8;
	constexpr int32 GComposterFullLevel = 7;

	/** RandomSource.nextGaussian (Marsaglia, kao java.util.Random) */
	double ComposterGaussian(FRandomStream& Random)
	{
		double V1, V2, S;
		do
		{
			V1 = 2.0 * Random.FRand() - 1.0;
			V2 = 2.0 * Random.FRand() - 1.0;
			S = V1 * V1 + V2 * V2;
		}
		while (S >= 1.0 || S == 0.0);
		return V1 * FMath::Sqrt(-2.0 * FMath::Loge(S) / S);
	}

	int32 ComposterLevel(const FBlockDefinition& Def, uint16 State)
	{
		return FCString::Atoi(*Def.GetStatePropertyValue(State, TEXT("level")));
	}
}

bool AVoxelWorld::UseBlockWithItem(FIntVector Pos, EItemType Held, int32& OutConsumed, EItemType& OutReturned)
{
	OutConsumed = 0;
	OutReturned = EItemType::None;
	const EBlockType Type = GetBlockTypeAt(Pos);
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Type != EBlockType::Air && Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return false;
	}
	const uint16 State = GetBlockStateAt(Pos);

	if (Def->Behavior == EBlockBehavior::Composter)
	{
		// useItemOn: predmet iz COMPOSTABLES ide u kompostiste dok nije spremno; puno (7) klik potrosi bez predmeta
		const int32 Level = ComposterLevel(*Def, State);
		const float Chance = Held != EItemType::None ? Registry->GetCompostChance(Held) : -1.f;
		if (Level < GComposterReadyLevel && Chance >= 0.f)
		{
			if (Level < GComposterFullLevel)
			{
				PlayComposterFill(Pos, AddCompost(Pos, *Def, State, Chance));
				OutConsumed = 1;
			}
			return true;
		}
		// TRY_WITH_EMPTY_HAND -> useWithoutItem: spremno kompostiste daje kostano brasno, inace klik ide dalje
		if (Level == GComposterReadyLevel)
		{
			ExtractComposterProduce(Pos, *Def, State);
			return true;
		}
		return false;
	}

	if (Def->Behavior == EBlockBehavior::FlowerPot)
	{
		// useItemOn: blok predmeta koji ima teglu (POTTED_BY_CONTENT) ide u praznu teglu; puna tegla klik potrosi
		const EBlockType Plant = Held != EItemType::None ? UInventoryComponent::ItemTypeToBlockType(Held) : EBlockType::Air;
		const EBlockType Potted = Plant != EBlockType::Air ? Registry->GetPottedBlock(Plant) : EBlockType::Air;
		const bool bEmpty = Def->PottedPlant == EBlockType::Air;
		if (Potted != EBlockType::Air)
		{
			if (bEmpty)
			{
				SetBlockType(Pos.X, Pos.Y, Pos.Z, Potted);
				OutConsumed = 1;
			}
			return true;
		}
		// TRY_WITH_EMPTY_HAND -> useWithoutItem: biljka ide igracu, tegla ostane prazna; prazna tegla klik potrosi
		if (!bEmpty)
		{
			OutReturned = UInventoryComponent::BlockTypeToItemType(Def->PottedPlant);
			SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::FlowerPot);
		}
		return true;
	}
	return false;
}

bool AVoxelWorld::AddCompost(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State, float Chance)
{
	const int32 Level = ComposterLevel(Def, State);
	if (!((Level == 0 && Chance > 0.f) || ComposterRandom.FRand() < Chance))
	{
		return false;
	}
	const int32 NewLevel = Level + 1;
	SetBlockStateAt(Pos, Def.WithStatePropertyValue(State, TEXT("level"), FString::FromInt(NewLevel)));
	if (NewLevel == GComposterFullLevel)
	{
		ScheduleBlockTick(Pos, ComposterReadyTicks);
	}
	return true;
}

void AVoxelWorld::PlayComposterFill(const FIntVector& Pos, bool bSuccess)
{
	PlayEventSoundAt(Pos, bSuccess ? TEXT("block.composter.fill_success") : TEXT("block.composter.fill"));

	// Visina sadrzaja: SHAPES[razina] u sredini celije je dno do clamp(1 + razina * 2, 2, 16) piksela (spremno kao 7),
	// plus 1/32. Cestice COMPOSTER (HappyVillagerProvider s trajanjem 3 + nextInt(5)) od kuta celije + 0.1875 do
	// + 0.8125 vodoravno i od sadrzaja do vrha bloka; brzina nextGaussian * 0.02 po osi
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(GetBlockTypeAt(Pos)) : nullptr;
	const int32 Level = Def ? FMath::Min(ComposterLevel(*Def, GetBlockStateAt(Pos)), GComposterFullLevel) : 0;
	const double Height = FMath::Clamp(1 + Level * 2, 2, 16) / 16.0 + 0.03125;
	for (int32 Index = 0; Index < 10; Index++)
	{
		const double VX = ComposterGaussian(ParticleRandom) * 0.02;
		const double VUp = ComposterGaussian(ParticleRandom) * 0.02;
		const double VZ = ComposterGaussian(ParticleRandom) * 0.02;
		// Redom kao u Minecraftu: x, y (nas Z), z (nas Y); Minecraftov kut celije je nase srediste - 0.5
		const double X = Pos.X - 0.5 + 0.1875 + 0.625 * ParticleRandom.FRand();
		const double Z = Pos.Z - 0.5 + Height + ParticleRandom.FRand() * (1.0 - Height);
		const double Y = Pos.Y - 0.5 + 0.1875 + 0.625 * ParticleRandom.FRand();
		SpawnBlockParticle(2, FVector(X, Y, Z), FVector(VX, VZ, VUp));
		BlockParticles[2].Last().Lifetime = 3 + ParticleRandom.RandRange(0, 4);
	}
}

void AVoxelWorld::ExtractComposterProduce(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State)
{
	// ItemEntity na kutu celije + (0.5, 1.01, 0.5), pomaknut offsetRandomXZ(random, 0.7)
	const double OffsetX = (ComposterRandom.FRand() - 0.5) * 0.7;
	const double OffsetY = (ComposterRandom.FRand() - 0.5) * 0.7;
	AItemDrop::SpawnItemDrop(this, EItemType::BoneMeal, GridToWorld(Pos.X, Pos.Y, Pos.Z)
		+ FVector(OffsetX, OffsetY, 0.51) * BlockSize);
	SetBlockStateAt(Pos, Def.WithStatePropertyValue(State, TEXT("level"), TEXT("0")));
	PlayEventSoundAt(Pos, TEXT("block.composter.empty"));
}

void AVoxelWorld::TickComposter(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State)
{
	// ComposterBlock.tick: razina 7 prelazi u sljedecu (cycle), uz block.composter.ready
	if (ComposterLevel(Def, State) == GComposterFullLevel)
	{
		SetBlockStateAt(Pos, Def.WithStatePropertyValue(State, TEXT("level"), FString::FromInt(GComposterReadyLevel)));
		PlayEventSoundAt(Pos, TEXT("block.composter.ready"));
	}
}

void AVoxelWorld::TickPottedEyeblossom(const FIntVector& Pos, EBlockType Type)
{
	// FlowerPotBlock.randomTick: tegla s oko-cvijetom koja ne odgovara dobu dana postane suprotna (opposite) i svira
	// dugi zvuk nove vrste (Type.transform().longSwitchSound); vala prema susjedima nema
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def || (Def->PottedPlant != EBlockType::OpenEyeblossom && Def->PottedPlant != EBlockType::ClosedEyeblossom))
	{
		return;
	}
	const bool bOpen = Def->PottedPlant == EBlockType::OpenEyeblossom;
	if (IsEyeblossomOpenTime() == bOpen)
	{
		return;
	}
	const EBlockType Opposite = Registry->GetPottedBlock(bOpen ? EBlockType::ClosedEyeblossom : EBlockType::OpenEyeblossom);
	if (Opposite != EBlockType::Air)
	{
		SetBlockType(Pos.X, Pos.Y, Pos.Z, Opposite);
		PlayEventSoundAt(Pos, bOpen ? TEXT("block.eyeblossom.close_long") : TEXT("block.eyeblossom.open_long"));
	}
}

// === voxel.composttest ===

/**
 * voxel.composttest - provjeri dio 7d ([COMPOST] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelCompostTestCmd(
	TEXT("voxel.composttest"),
	TEXT("Provjeri dio 7d: kompostiste (razine, sanse, kostano brasno) i tegle (biljke, vracanje, oko-cvijet)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunCompostTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunCompostTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	UInventoryComponent* Inventory = Player ? Player->FindComponentByClass<UInventoryComponent>() : nullptr;
	const FBlockDefinition* Composter = Registry ? Registry->GetBlockDefinition(EBlockType::Composter) : nullptr;
	const FBlockDefinition* Pot = Registry ? Registry->GetBlockDefinition(EBlockType::FlowerPot) : nullptr;
	if (!Player || !Registry || !Recipes || !Inventory || !Composter || !Pot)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[COMPOST] test: nema igraca, registryja, recepata, inventara ili definicija"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[COMPOST] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const auto ItemName = [](EItemType Item) { return StaticEnum<EItemType>()->GetNameStringByValue((int64)Item); };
	const auto BlockName = [this](const FIntVector& Pos) { return StaticEnum<EBlockType>()->GetNameStringByValue((int64)GetBlockTypeAt(Pos)); };
	const auto Level = [this, Composter](const FIntVector& Pos)
	{
		return GetBlockTypeAt(Pos) == EBlockType::Composter ? ComposterLevel(*Composter, GetBlockStateAt(Pos)) : -1;
	};
	const auto LevelState = [Composter](int32 Value) { return Composter->WithStatePropertyValue(0, TEXT("level"), FString::FromInt(Value)); };
	const auto DropsText = [&ItemName](const TArray<FLootDrop>& Drops)
	{
		TArray<FString> Out;
		for (const FLootDrop& Drop : Drops)
		{
			Out.Add(FString::Printf(TEXT("%s x%d"), *ItemName(Drop.Item), Drop.Count));
		}
		return Out.Num() ? FString::Join(Out, TEXT(", ")) : FString(TEXT("nista"));
	};
	TSet<AItemDrop*> Seen;
	for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
	{
		Seen.Add(*It);
	}
	const auto NewDrops = [this, &Seen]()
	{
		TArray<AItemDrop*> Result;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			if (!Seen.Contains(*It))
			{
				Result.Add(*It);
			}
		}
		return Result;
	};

	// 1. Podaci iz jara: kompostiste (devet razina, cvrstoca 0.6, sjekira), tegla (obris 6 piksela, odmah puca),
	//    tegle s biljkom, sanse kompostiranja i recepti
	{
		const FBox Outline = GetBlockOutlineBox(EBlockType::FlowerPot, 0);
		const float PotPixels = Outline.GetSize().Z / BlockSize * 16.f;
		Check(Composter->Behavior == EBlockBehavior::Composter && Composter->GetNumStates() == 9 && FMath::IsNearlyEqual(Composter->TimeToDestroy, 0.9f)
			&& Composter->ToolClass == EToolClass::Axe && !Composter->bFullCube
			&& Pot->Behavior == EBlockBehavior::FlowerPot && Pot->PottedPlant == EBlockType::Air && Pot->TimeToDestroy == 0.f
			&& FMath::IsNearlyEqual(PotPixels, 6.f, 0.01f),
			FString::Printf(TEXT("kompostiste: razina %d (9), kopanje %.2f s (0.90); tegla: kopanje %.2f s (0), obris visok %.2f piksela (6)"),
				Composter->GetNumStates(), Composter->TimeToDestroy, Pot->TimeToDestroy, PotPixels));

		int32 PotCount = 0;
		TArray<FString> Wrong;
		for (int32 Value = 0; Value < StaticEnum<EBlockType>()->NumEnums() - 1; Value++)
		{
			const FBlockDefinition* D = Registry->GetBlockDefinition((EBlockType)Value);
			if (!D || D->Behavior != EBlockBehavior::FlowerPot || D->PottedPlant == EBlockType::Air)
			{
				continue;
			}
			PotCount++;
			// Biljka iz tegle je predmet koji je u nju stavljen, a predmet vodi natrag u istu teglu
			const EItemType Item = UInventoryComponent::BlockTypeToItemType(D->PottedPlant);
			if (Item == EItemType::None || Registry->GetPottedBlock(UInventoryComponent::ItemTypeToBlockType(Item)) != (EBlockType)Value)
			{
				Wrong.Add(StaticEnum<EBlockType>()->GetNameStringByValue(Value));
			}
		}
		const FBlockDefinition* Fern = Registry->GetBlockDefinition(EBlockType::PottedFern);
		const FBlockDefinition* Eye = Registry->GetBlockDefinition(EBlockType::PottedOpenEyeblossom);
		Check(PotCount == 29 && Wrong.Num() == 0 && Fern && Fern->BiomeTint == EBiomeTintType::Grass && Eye && Eye->bRandomTicks
			&& !Registry->GetBlockDefinition(EBlockType::PottedPoppy)->bRandomTicks,
			FString::Printf(TEXT("tegli s biljkom %d (29), predmet ne vodi natrag u teglu: %s; paprat u tegli s bojom trave %s, nasumicni tick samo oko-cvijet %s"),
				PotCount, Wrong.Num() ? *FString::Join(Wrong, TEXT(", ")) : TEXT("nijedna"),
				Fern && Fern->BiomeTint == EBiomeTintType::Grass ? TEXT("da") : TEXT("NE"), Eye && Eye->bRandomTicks ? TEXT("da") : TEXT("NE")));

		// ComposterBlock.bootStrap: lisce 0.3, kriska lubenice 0.5, cvijet 0.65, bundeva 0.65, blok gljive 0.85
		const float Leaves = Registry->GetCompostChance(EItemType::OakLeaves);
		const float Melon = Registry->GetCompostChance(EItemType::MelonSlice);
		const float Flower = Registry->GetCompostChance(EItemType::Dandelion);
		const float Mushroom = Registry->GetCompostChance(EItemType::RedMushroomBlock);
		const float Dirt = Registry->GetCompostChance(EItemType::Dirt);
		const float Meal = Registry->GetCompostChance(EItemType::BoneMeal);
		Check(FMath::IsNearlyEqual(Leaves, 0.3f) && FMath::IsNearlyEqual(Melon, 0.5f) && FMath::IsNearlyEqual(Flower, 0.65f)
			&& FMath::IsNearlyEqual(Mushroom, 0.85f) && Dirt < 0.f && Meal < 0.f,
			FString::Printf(TEXT("sanse: hrastovo lisce %.2f (0.30), kriska lubenice %.2f (0.50), maslacak %.2f (0.65), blok gljive %.2f (0.85), zemlja %.0f i brasno %.0f (-1)"),
				Leaves, Melon, Flower, Mushroom, Dirt, Meal));

		// Kompostiste od sedam drvenih ploca (smiju se mijesati), tegla od tri cigle, cigla iz grude gline
		const EItemType O = EItemType::OakSlab, B = EItemType::BirchSlab, N = EItemType::None, R = EItemType::Brick;
		const FCraftingRecipe* Bin = Recipes->FindMatchingRecipe({ O, N, B, O, N, O, B, O, O }, 3);
		const FCraftingRecipe* Made = Recipes->FindMatchingRecipe({ R, N, R, N, R, N, N, N, N }, 3);
		const FSmeltingRecipe* Brick = Recipes->FindSmeltingRecipe(EItemType::ClayBall);
		Check(Bin && Bin->Result.ItemType == EItemType::Composter && Made && Made->Result.ItemType == EItemType::FlowerPot
			&& Brick && Brick->Result.ItemType == EItemType::Brick,
			FString::Printf(TEXT("recepti: ploce -> %s, cigle -> %s, gruda gline u peci -> %s"), Bin ? *ItemName(Bin->Result.ItemType) : TEXT("nista"),
				Made ? *ItemName(Made->Result.ItemType) : TEXT("nista"), Brick ? *ItemName(Brick->Result.ItemType) : TEXT("nista")));

		TArray<FLootDrop> Clay;
		GetBlockDrops(EBlockType::Clay, 0, EItemType::None, Clay);
		Check(Clay.Num() == 1 && Clay[0].Item == EItemType::ClayBall && Clay[0].Count == 4,
			FString::Printf(TEXT("glina ispusti %s (ClayBall x4)"), *DropsText(Clay)));
	}

	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 2, PlayerGrid.Y + 2, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 8));
	const FIntVector East(1, 0, 0);
	ComposterRandom.Initialize(7);

	// 2. Punjenje: prazno kompostiste uvijek naraste, puno (7) postane spremno za 20 tickova, spremno daje brasno
	{
		const FIntVector Pos = Base;
		PlaceItemAt(Pos, EItemType::Composter, FIntVector(0, 0, 1), FVector(0., -1., 0.));
		const bool bBottom = IsCollisionFaceFull(Pos, FIntVector(0, 0, -1));
		const bool bTop = IsCollisionTopFaceFull(Pos);
		Check(Level(Pos) == 0 && bBottom && !bTop, FString::Printf(TEXT("postavljeno: razina %d (0), kolizija dno %s, vrh %s (da, ne)"),
			Level(Pos), bBottom ? TEXT("da") : TEXT("ne"), bTop ? TEXT("da") : TEXT("ne")));

		int32 Consumed = 0;
		EItemType Returned = EItemType::None;
		const int32 SoundsBefore = EventSoundsPlayed;
		const int32 ParticlesBefore = BlockParticles[2].Num();
		const bool bFirst = UseBlockWithItem(Pos, EItemType::OakLeaves, Consumed, Returned);
		int32 MinLife = 100, MaxLife = 0;
		double MinUp = 10.0;
		for (int32 Index = ParticlesBefore; Index < BlockParticles[2].Num(); Index++)
		{
			MinLife = FMath::Min(MinLife, BlockParticles[2][Index].Lifetime);
			MaxLife = FMath::Max(MaxLife, BlockParticles[2][Index].Lifetime);
			MinUp = FMath::Min(MinUp, BlockParticles[2][Index].Position.Z - (Pos.Z - 0.5));
		}
		Check(bFirst && Consumed == 1 && Level(Pos) == 1 && EventSoundsPlayed == SoundsBefore + 1 && BlockParticles[2].Num() - ParticlesBefore == 10
			&& MinLife >= 3 && MaxLife <= 7 && MinUp >= 3.0 / 16.0 + 0.03125 - 1e-6,
			FString::Printf(TEXT("prazno + lisce (0.3): razina %d (1), potroseno %d, zvukova %d, iskri %d (10), trajanje %d-%d (3-7), najniza %.3f iznad dna (>= 0.219)"),
				Level(Pos), Consumed, EventSoundsPlayed - SoundsBefore, BlockParticles[2].Num() - ParticlesBefore, MinLife, MaxLife, MinUp));

		// Ne kompostira se: zemlja i prazna ruka idu dalje (postavljanje), razina ostaje
		const bool bDirt = UseBlockWithItem(Pos, EItemType::Dirt, Consumed, Returned);
		const bool bHand = UseBlockWithItem(Pos, EItemType::None, Consumed, Returned);
		Check(!bDirt && !bHand && Level(Pos) == 1, FString::Printf(TEXT("zemlja i prazna ruka: klik %s/%s (ne/ne), razina %d (1)"),
			bDirt ? TEXT("da") : TEXT("ne"), bHand ? TEXT("da") : TEXT("ne"), Level(Pos)));

		// Do razine 7 blokom gljive (0.85): svaki pokusaj trosi jedan predmet, i neuspjeli
		int32 Tries = 0;
		int32 Used = 0;
		while (Level(Pos) < 7 && Tries < 200)
		{
			UseBlockWithItem(Pos, EItemType::RedMushroomBlock, Consumed, Returned);
			Used += Consumed;
			Tries++;
		}
		const bool bFullClick = UseBlockWithItem(Pos, EItemType::RedMushroomBlock, Consumed, Returned);
		const int32 FullConsumed = Consumed;
		const int32 ReadySounds = EventSoundsPlayed;
		for (int32 Tick = 0; Tick < ComposterReadyTicks - 1; Tick++)
		{
			StepBlockTick();
		}
		const int32 BeforeReady = Level(Pos);
		StepBlockTick();
		Check(Used == Tries && bFullClick && FullConsumed == 0 && BeforeReady == 7 && Level(Pos) == 8 && EventSoundsPlayed == ReadySounds + 1,
			FString::Printf(TEXT("do razine 7: %d pokusaja, potroseno %d; puno + gljiva: klik %s, potroseno %d (0); nakon 19 tickova %d (7), nakon 20 %d (8), zvuk spremnog %d"),
				Tries, Used, bFullClick ? TEXT("da") : TEXT("ne"), FullConsumed, BeforeReady, Level(Pos), EventSoundsPlayed - ReadySounds));

		TArray<FLootDrop> Ready, Partial;
		GetBlockDrops(EBlockType::Composter, LevelState(8), EItemType::None, Ready);
		GetBlockDrops(EBlockType::Composter, LevelState(5), EItemType::None, Partial);
		Check(DropsText(Ready) == TEXT("Composter x1, BoneMeal x1") && DropsText(Partial) == TEXT("Composter x1"),
			FString::Printf(TEXT("plijen spremnog: %s; razine 5: %s"), *DropsText(Ready), *DropsText(Partial)));

		// Spremno + predmet iz COMPOSTABLES: useItemOn ne prima (razina 8), pa useWithoutItem izvadi brasno
		const bool bExtract = UseBlockWithItem(Pos, EItemType::OakLeaves, Consumed, Returned);
		const TArray<AItemDrop*> Meal = NewDrops();
		const FVector Top = GridToWorld(Pos.X, Pos.Y, Pos.Z) + FVector(0., 0., 0.51 * BlockSize);
		const bool bPlace = Meal.Num() == 1 && Meal[0]->ItemType == EItemType::BoneMeal
			&& FMath::Abs(Meal[0]->GetActorLocation().X - Top.X) <= 0.35 * BlockSize + 1. && FMath::Abs(Meal[0]->GetActorLocation().Y - Top.Y) <= 0.35 * BlockSize + 1.;
		Check(bExtract && Consumed == 0 && Level(Pos) == 0 && bPlace,
			FString::Printf(TEXT("spremno + lisce: klik %s, potroseno %d (0), razina %d (0), drop %s iznad sredine"),
				bExtract ? TEXT("da") : TEXT("ne"), Consumed, Level(Pos), Meal.Num() == 1 ? *ItemName(Meal[0]->ItemType) : TEXT("nije jedan")));
		for (AItemDrop* Drop : Meal)
		{
			Drop->Destroy();
		}

		// Postavljeno puno kompostiste (onPlace) postaje spremno za 20 tickova
		const FIntVector Placed = Pos + East * 2;
		PlaceBlockAt(Placed, EBlockType::Composter, LevelState(7));
		for (int32 Tick = 0; Tick < ComposterReadyTicks; Tick++)
		{
			StepBlockTick();
		}
		Check(Level(Placed) == 8, FString::Printf(TEXT("postavljeno puno kompostiste nakon 20 tickova: razina %d (8)"), Level(Placed)));
	}

	// 3. Sansa: od razine 1 hrastovo lisce (0.3) i blok gljive (0.85), 20000 pokusaja po predmetu,
	//    unutar cetiri standardne devijacije
	{
		const FIntVector Pos = Base + East * 4;
		PlaceBlockAt(Pos, EBlockType::Composter, LevelState(1));
		for (const TPair<EItemType, float>& Case : { TPair<EItemType, float>(EItemType::OakLeaves, 0.3f), TPair<EItemType, float>(EItemType::RedMushroomBlock, 0.85f) })
		{
			constexpr int32 Trials = 20000;
			int32 Rises = 0;
			for (int32 Trial = 0; Trial < Trials; Trial++)
			{
				SetBlockStateAt(Pos, LevelState(1));
				Rises += AddCompost(Pos, *Composter, LevelState(1), Registry->GetCompostChance(Case.Key)) && Level(Pos) == 2 ? 1 : 0;
			}
			const double Share = (double)Rises / Trials;
			const double Sigma = FMath::Sqrt(Case.Value * (1.0 - Case.Value) / Trials);
			Check(FMath::Abs(Share - Case.Value) <= 4.0 * Sigma,
				FString::Printf(TEXT("%s od razine 1: udio %.4f prema %.2f"), *ItemName(Case.Key), Share, Case.Value));
		}
	}

	// 4. Tegla: biljka ulazi u praznu, puna je vraca predmetom koji ne ide u teglu ili praznom rukom
	{
		const FIntVector Pos = Base + East * 6;
		PlaceItemAt(Pos, EItemType::FlowerPot, FIntVector(0, 0, 1), FVector(0., -1., 0.));
		int32 Consumed = 0;
		EItemType Returned = EItemType::None;
		const bool bDirtEmpty = UseBlockWithItem(Pos, EItemType::Dirt, Consumed, Returned);
		const bool bHandEmpty = UseBlockWithItem(Pos, EItemType::None, Consumed, Returned);
		Check(GetBlockTypeAt(Pos) == EBlockType::FlowerPot && bDirtEmpty && bHandEmpty && Consumed == 0 && Returned == EItemType::None,
			FString::Printf(TEXT("prazna tegla + zemlja / prazna ruka: klik %s/%s (potrosen, nista se ne postavlja), blok %s"),
				bDirtEmpty ? TEXT("da") : TEXT("ne"), bHandEmpty ? TEXT("da") : TEXT("ne"), *BlockName(Pos)));

		const bool bPoppy = UseBlockWithItem(Pos, EItemType::Poppy, Consumed, Returned);
		const int32 PoppyConsumed = Consumed;
		const bool bSecond = UseBlockWithItem(Pos, EItemType::Dandelion, Consumed, Returned);
		const int32 SecondConsumed = Consumed;
		Check(bPoppy && PoppyConsumed == 1 && bSecond && SecondConsumed == 0 && GetBlockTypeAt(Pos) == EBlockType::PottedPoppy,
			FString::Printf(TEXT("mak u teglu: %s, potroseno %d (1); maslacak u punu: potroseno %d (0), blok %s (PottedPoppy)"),
				bPoppy ? TEXT("da") : TEXT("ne"), PoppyConsumed, SecondConsumed, *BlockName(Pos)));

		TArray<FLootDrop> Drops;
		GetBlockDrops(EBlockType::PottedPoppy, 0, EItemType::None, Drops);
		Check(DropsText(Drops) == TEXT("FlowerPot x1, Poppy x1") && IsCollisionFaceFull(Pos, FIntVector(0, 0, -1)) == false,
			FString::Printf(TEXT("plijen tegle s makom: %s (FlowerPot x1, Poppy x1)"), *DropsText(Drops)));

		const bool bTake = UseBlockWithItem(Pos, EItemType::Dirt, Consumed, Returned);
		Check(bTake && Consumed == 0 && Returned == EItemType::Poppy && GetBlockTypeAt(Pos) == EBlockType::FlowerPot,
			FString::Printf(TEXT("puna + zemlja: vraca %s (Poppy), blok %s (FlowerPot)"), *ItemName(Returned), *BlockName(Pos)));

		// Svaka biljka koja ima teglu: unutra i van, istim predmetom
		TArray<FString> Wrong;
		int32 Cycled = 0;
		for (int32 Value = 0; Value < StaticEnum<EBlockType>()->NumEnums() - 1; Value++)
		{
			const FBlockDefinition* D = Registry->GetBlockDefinition((EBlockType)Value);
			if (!D || D->Behavior != EBlockBehavior::FlowerPot || D->PottedPlant == EBlockType::Air)
			{
				continue;
			}
			const EItemType Item = UInventoryComponent::BlockTypeToItemType(D->PottedPlant);
			UseBlockWithItem(Pos, Item, Consumed, Returned);
			const bool bIn = GetBlockTypeAt(Pos) == (EBlockType)Value && Consumed == 1;
			UseBlockWithItem(Pos, EItemType::None, Consumed, Returned);
			if (!bIn || Returned != Item || GetBlockTypeAt(Pos) != EBlockType::FlowerPot)
			{
				Wrong.Add(ItemName(Item));
			}
			Cycled++;
		}
		Check(Cycled == 29 && Wrong.Num() == 0, FString::Printf(TEXT("biljaka unutra i van: %d (29), pogresnih: %s"),
			Cycled, Wrong.Num() ? *FString::Join(Wrong, TEXT(", ")) : TEXT("nijedna")));

		// Lik: drzani predmet ide u teglu iz odabranog polja, a biljka iz tegle u inventar
		TArray<FInventorySlot> Saved;
		for (int32 Index = 0; Index < UInventoryComponent::TotalSlots; Index++)
		{
			Saved.Add(Inventory->GetSlot(Index));
			Inventory->SetSlot(Index, EItemType::None, 0);
		}
		const int32 Hand = UInventoryComponent::HotbarStartIndex + Player->SelectedItemIndex;
		Inventory->SetSlot(Hand, EItemType::OakSapling, 3);
		const bool bPlayerIn = Player->UseBlockWithHeldItem(Pos);
		const FInventorySlot AfterIn = Inventory->GetSlot(Hand);
		Inventory->SetSlot(Hand, EItemType::Stone, 5);
		const bool bPlayerOut = Player->UseBlockWithHeldItem(Pos);
		const int32 Saplings = Inventory->GetItemCount(EItemType::OakSapling);
		const int32 Stones = Inventory->GetItemCount(EItemType::Stone);
		Check(bPlayerIn && AfterIn.ItemType == EItemType::OakSapling && AfterIn.Quantity == 2 && bPlayerOut && Saplings == 1 && Stones == 5
			&& GetBlockTypeAt(Pos) == EBlockType::FlowerPot,
			FString::Printf(TEXT("lik: sadnica u teglu (u ruci %d od 3), kamenom van: sadnica u inventaru %d (1), kamena %d (5), blok %s"),
				AfterIn.Quantity, Saplings, Stones, *BlockName(Pos)));
		for (int32 Index = 0; Index < UInventoryComponent::TotalSlots; Index++)
		{
			Inventory->SetSlot(Index, Saved[Index].ItemType, Saved[Index].Quantity);
		}
	}

	// 5. Oko-cvijet u tegli: nocu se zatvoreni otvori u nasumicnom ticku, danju otvoreni zatvori; bez vala prema susjedima
	{
		const FIntVector Pos = Base + East * 8;
		const int64 SavedTime = DayTime;
		PlaceBlockAt(Pos, EBlockType::PottedClosedEyeblossom);
		PlaceBlockAt(Pos + East, EBlockType::PottedClosedEyeblossom);
		DayTime = 13000;
		const int32 SoundsBefore = EventSoundsPlayed;
		RunRandomBlockTick(Pos, EBlockType::PottedClosedEyeblossom, 0);
		const bool bOpened = GetBlockTypeAt(Pos) == EBlockType::PottedOpenEyeblossom;
		const bool bNeighborWaits = GetBlockTypeAt(Pos + East) == EBlockType::PottedClosedEyeblossom
			&& !ScheduledTickKeys.Contains(FScheduledTickKey{ Pos + East, EBlockType::PottedClosedEyeblossom });
		DayTime = 1000;
		RunRandomBlockTick(Pos, EBlockType::PottedOpenEyeblossom, 0);
		const bool bClosed = GetBlockTypeAt(Pos) == EBlockType::PottedClosedEyeblossom;
		DayTime = SavedTime;
		Check(bOpened && bNeighborWaits && bClosed && EventSoundsPlayed == SoundsBefore + 2,
			FString::Printf(TEXT("nocu %s, susjed ceka %s, danju %s, zvukova %d (2)"), bOpened ? TEXT("otvoren") : TEXT("NIJE otvoren"),
				bNeighborWaits ? TEXT("da") : TEXT("NE"), bClosed ? TEXT("zatvoren") : TEXT("NIJE zatvoren"), EventSoundsPlayed - SoundsBefore));
	}

	for (int32 Offset = 0; Offset <= 9; Offset++)
	{
		const FIntVector Pos = Base + East * Offset;
		if (GetBlockTypeAt(Pos) != EBlockType::Air)
		{
			SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
		}
	}

	UE_LOG(LogVoxelBlocks, Log, TEXT("[COMPOST] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.f;
}
