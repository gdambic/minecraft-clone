// voxel.composttest: kompostiste i tegle (Docs/PLAN_AllBlocks.md, korak 7, dio 7d) - sanse kompostiranja, punjenje,
// prijelaz 7 -> 8, vadjenje brasna, biljke u tegli, recepti i oko-cvijet u tegli ([COMPOST] u logu). Headless run se nakon
// testa sam ugasi.

#include "VoxelTest.h"
#include "BlockTickScheduler.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "BlockBehavior.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "InventoryComponent.h"
#include "ItemDrop.h"
#include "LootTable.h"
#include "MinecraftClone.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"
#include "BlockParticleComponent.h"
#include "ContainerBlock.h"
#include "GameClockSubsystem.h"

using namespace VoxelGrid;
namespace BSP = BlockStateProperties;

class FCompostTest : public FVoxelTest
{
public:
	FCompostTest() : FVoxelTest(TEXT("[COMPOST]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FCompostTest> GCompostTestCommand(
	TEXT("voxel.composttest"),
	TEXT("Provjeri dio 7d: kompostiste (razine, sanse, kostano brasno) i tegle (biljke, vracanje, oko-cvijet)."));

float FCompostTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(World);
	UInventoryComponent* Inventory = Player.IsValid() ? Player->FindComponentByClass<UInventoryComponent>() : nullptr;
	const FBlockDefinition* Composter = Registry.IsValid() ? Registry->GetBlockDefinition(EBlockType::Composter) : nullptr;
	const FBlockDefinition* Pot = Registry.IsValid() ? Registry->GetBlockDefinition(EBlockType::FlowerPot) : nullptr;
	if (!Player.IsValid() || !Registry.IsValid() || !Recipes || !Inventory || !Composter || !Pot)
	{
		Warn(TEXT("test: nema igraca, registryja, recepata, inventara ili definicija"));
		return 0.f;
	}

	const auto ItemName = [](EItemType Item) { return StaticEnum<EItemType>()->GetNameStringByValue((int64)Item); };
	const auto BlockName = [World](const FIntVector& Pos) { return StaticEnum<EBlockType>()->GetNameStringByValue((int64)World->GetBlockTypeAt(Pos)); };
	const auto Level = [World, Composter](const FIntVector& Pos)
	{
		return World->GetBlockTypeAt(Pos) == EBlockType::Composter ? Composter->GetValue(World->GetBlockStateAt(Pos), BSP::Level) : -1;
	};
	const auto LevelState = [Composter](int32 Value) { return Composter->SetValue(0, BSP::Level, Value); };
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
	for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
	{
		Seen.Add(*It);
	}
	const auto NewDrops = [World, &Seen]()
	{
		TArray<AItemDrop*> Result;
		for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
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
		const FBox Outline = World->GetBlockOutlineBox(EBlockType::FlowerPot, 0);
		const float PotPixels = Outline.GetSize().Z / VoxelConstants::BlockSize * 16.f;
		Check(Composter->Behavior == EBlockBehavior::Composter && Composter->GetNumStates() == 9 && FMath::IsNearlyEqual(Composter->TimeToDestroy, 0.9f)
			&& Registry->HasBlockTag(Composter->BlockType, TEXT("mineable/axe")) && !Composter->bFullCube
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
			const EItemType Item = Registry->GetItemTypeForBlock(D->PottedPlant);
			if (Item == EItemType::None || Registry->GetPottedBlock(Registry->GetBlockTypeForItem(Item)) != (EBlockType)Value)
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
		World->GetBlockDrops(EBlockType::Clay, 0, EItemType::None, Clay);
		Check(Clay.Num() == 1 && Clay[0].Item == EItemType::ClayBall && Clay[0].Count == 4,
			FString::Printf(TEXT("glina ispusti %s (ClayBall x4)"), *DropsText(Clay)));
	}

	const FIntVector PlayerGrid = World->WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 2, PlayerGrid.Y + 2, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 8));
	const FIntVector East(1, 0, 0);
	World->ComposterRandom.Initialize(7);

	// 2. Punjenje: prazno kompostiste uvijek naraste, puno (7) postane spremno za 20 tickova, spremno daje brasno
	{
		const FIntVector Pos = Base;
		World->PlaceItemAt(Pos, EItemType::Composter, FIntVector(0, 0, 1), FVector(0., -1., 0.));
		const bool bBottom = World->IsCollisionFaceFull(Pos, FIntVector(0, 0, -1));
		const bool bTop = World->IsCollisionTopFaceFull(Pos);
		Check(Level(Pos) == 0 && bBottom && !bTop, FString::Printf(TEXT("postavljeno: razina %d (0), kolizija dno %s, vrh %s (da, ne)"),
			Level(Pos), bBottom ? TEXT("da") : TEXT("ne"), bTop ? TEXT("da") : TEXT("ne")));

		int32 Consumed = 0;
		EItemType Returned = EItemType::None;
		const int32 SoundsBefore = World->EventSoundsPlayed;
		const int32 ParticlesBefore = World->Particles->GetParticles(2).Num();
		const bool bFirst = World->UseBlockWithItem(Pos, EItemType::OakLeaves, Consumed, Returned);
		int32 MinLife = 100, MaxLife = 0;
		double MinUp = 10.0;
		for (int32 Index = ParticlesBefore; Index < World->Particles->GetParticles(2).Num(); Index++)
		{
			MinLife = FMath::Min(MinLife, World->Particles->GetParticles(2)[Index].Lifetime);
			MaxLife = FMath::Max(MaxLife, World->Particles->GetParticles(2)[Index].Lifetime);
			MinUp = FMath::Min(MinUp, World->Particles->GetParticles(2)[Index].Position.Z - (Pos.Z - 0.5));
		}
		Check(bFirst && Consumed == 1 && Level(Pos) == 1 && World->EventSoundsPlayed == SoundsBefore + 1 && World->Particles->GetParticles(2).Num() - ParticlesBefore == 10
			&& MinLife >= 3 && MaxLife <= 7 && MinUp >= 3.0 / 16.0 + 0.03125 - 1e-6,
			FString::Printf(TEXT("prazno + lisce (0.3): razina %d (1), potroseno %d, zvukova %d, iskri %d (10), trajanje %d-%d (3-7), najniza %.3f iznad dna (>= 0.219)"),
				Level(Pos), Consumed, World->EventSoundsPlayed - SoundsBefore, World->Particles->GetParticles(2).Num() - ParticlesBefore, MinLife, MaxLife, MinUp));

		// Ne kompostira se: zemlja i prazna ruka idu dalje (postavljanje), razina ostaje
		const bool bDirt = World->UseBlockWithItem(Pos, EItemType::Dirt, Consumed, Returned);
		const bool bHand = World->UseBlockWithItem(Pos, EItemType::None, Consumed, Returned);
		Check(!bDirt && !bHand && Level(Pos) == 1, FString::Printf(TEXT("zemlja i prazna ruka: klik %s/%s (ne/ne), razina %d (1)"),
			bDirt ? TEXT("da") : TEXT("ne"), bHand ? TEXT("da") : TEXT("ne"), Level(Pos)));

		// Do razine 7 blokom gljive (0.85): svaki pokusaj trosi jedan predmet, i neuspjeli
		int32 Tries = 0;
		int32 Used = 0;
		while (Level(Pos) < 7 && Tries < 200)
		{
			World->UseBlockWithItem(Pos, EItemType::RedMushroomBlock, Consumed, Returned);
			Used += Consumed;
			Tries++;
		}
		const bool bFullClick = World->UseBlockWithItem(Pos, EItemType::RedMushroomBlock, Consumed, Returned);
		const int32 FullConsumed = Consumed;
		const int32 ReadySounds = World->EventSoundsPlayed;
		for (int32 Tick = 0; Tick < ComposterReadyTicks - 1; Tick++)
		{
			World->GetClock()->StepServerTick();
		}
		const int32 BeforeReady = Level(Pos);
		World->GetClock()->StepServerTick();
		Check(Used == Tries && bFullClick && FullConsumed == 0 && BeforeReady == 7 && Level(Pos) == 8 && World->EventSoundsPlayed == ReadySounds + 1,
			FString::Printf(TEXT("do razine 7: %d pokusaja, potroseno %d; puno + gljiva: klik %s, potroseno %d (0); nakon 19 tickova %d (7), nakon 20 %d (8), zvuk spremnog %d"),
				Tries, Used, bFullClick ? TEXT("da") : TEXT("ne"), FullConsumed, BeforeReady, Level(Pos), World->EventSoundsPlayed - ReadySounds));

		TArray<FLootDrop> Ready, Partial;
		World->GetBlockDrops(EBlockType::Composter, LevelState(8), EItemType::None, Ready);
		World->GetBlockDrops(EBlockType::Composter, LevelState(5), EItemType::None, Partial);
		Check(DropsText(Ready) == TEXT("Composter x1, BoneMeal x1") && DropsText(Partial) == TEXT("Composter x1"),
			FString::Printf(TEXT("plijen spremnog: %s; razine 5: %s"), *DropsText(Ready), *DropsText(Partial)));

		// Spremno + predmet iz COMPOSTABLES: useItemOn ne prima (razina 8), pa useWithoutItem izvadi brasno
		const bool bExtract = World->UseBlockWithItem(Pos, EItemType::OakLeaves, Consumed, Returned);
		const TArray<AItemDrop*> Meal = NewDrops();
		const FVector Top = World->GridToWorld(Pos.X, Pos.Y, Pos.Z) + FVector(0., 0., 0.51 * VoxelConstants::BlockSize);
		const bool bPlace = Meal.Num() == 1 && Meal[0]->ItemType == EItemType::BoneMeal
			&& FMath::Abs(Meal[0]->GetActorLocation().X - Top.X) <= 0.35 * VoxelConstants::BlockSize + 1. && FMath::Abs(Meal[0]->GetActorLocation().Y - Top.Y) <= 0.35 * VoxelConstants::BlockSize + 1.;
		Check(bExtract && Consumed == 0 && Level(Pos) == 0 && bPlace,
			FString::Printf(TEXT("spremno + lisce: klik %s, potroseno %d (0), razina %d (0), drop %s iznad sredine"),
				bExtract ? TEXT("da") : TEXT("ne"), Consumed, Level(Pos), Meal.Num() == 1 ? *ItemName(Meal[0]->ItemType) : TEXT("nije jedan")));
		for (AItemDrop* Drop : Meal)
		{
			Drop->Destroy();
		}

		// Postavljeno puno kompostiste (onPlace) postaje spremno za 20 tickova
		const FIntVector Placed = Pos + East * 2;
		World->PlaceBlockAt(Placed, EBlockType::Composter, LevelState(7));
		for (int32 Tick = 0; Tick < ComposterReadyTicks; Tick++)
		{
			World->GetClock()->StepServerTick();
		}
		Check(Level(Placed) == 8, FString::Printf(TEXT("postavljeno puno kompostiste nakon 20 tickova: razina %d (8)"), Level(Placed)));
	}

	// 3. Sansa: od razine 1 hrastovo lisce (0.3) i blok gljive (0.85), 20000 pokusaja po predmetu,
	//    unutar cetiri standardne devijacije
	{
		const FIntVector Pos = Base + East * 4;
		World->PlaceBlockAt(Pos, EBlockType::Composter, LevelState(1));
		for (const TPair<EItemType, float>& Case : { TPair<EItemType, float>(EItemType::OakLeaves, 0.3f), TPair<EItemType, float>(EItemType::RedMushroomBlock, 0.85f) })
		{
			constexpr int32 Trials = 20000;
			int32 Rises = 0;
			for (int32 Trial = 0; Trial < Trials; Trial++)
			{
				World->SetBlockStateAt(Pos, LevelState(1));
				Rises += FComposterBlock::AddItem(*World, Pos, *Composter, LevelState(1), Registry->GetCompostChance(Case.Key)) && Level(Pos) == 2 ? 1 : 0;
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
		World->PlaceItemAt(Pos, EItemType::FlowerPot, FIntVector(0, 0, 1), FVector(0., -1., 0.));
		int32 Consumed = 0;
		EItemType Returned = EItemType::None;
		const bool bDirtEmpty = World->UseBlockWithItem(Pos, EItemType::Dirt, Consumed, Returned);
		const bool bHandEmpty = World->UseBlockWithItem(Pos, EItemType::None, Consumed, Returned);
		Check(World->GetBlockTypeAt(Pos) == EBlockType::FlowerPot && bDirtEmpty && bHandEmpty && Consumed == 0 && Returned == EItemType::None,
			FString::Printf(TEXT("prazna tegla + zemlja / prazna ruka: klik %s/%s (potrosen, nista se ne postavlja), blok %s"),
				bDirtEmpty ? TEXT("da") : TEXT("ne"), bHandEmpty ? TEXT("da") : TEXT("ne"), *BlockName(Pos)));

		const bool bPoppy = World->UseBlockWithItem(Pos, EItemType::Poppy, Consumed, Returned);
		const int32 PoppyConsumed = Consumed;
		const bool bSecond = World->UseBlockWithItem(Pos, EItemType::Dandelion, Consumed, Returned);
		const int32 SecondConsumed = Consumed;
		Check(bPoppy && PoppyConsumed == 1 && bSecond && SecondConsumed == 0 && World->GetBlockTypeAt(Pos) == EBlockType::PottedPoppy,
			FString::Printf(TEXT("mak u teglu: %s, potroseno %d (1); maslacak u punu: potroseno %d (0), blok %s (PottedPoppy)"),
				bPoppy ? TEXT("da") : TEXT("ne"), PoppyConsumed, SecondConsumed, *BlockName(Pos)));

		TArray<FLootDrop> Drops;
		World->GetBlockDrops(EBlockType::PottedPoppy, 0, EItemType::None, Drops);
		Check(DropsText(Drops) == TEXT("FlowerPot x1, Poppy x1") && World->IsCollisionFaceFull(Pos, FIntVector(0, 0, -1)) == false,
			FString::Printf(TEXT("plijen tegle s makom: %s (FlowerPot x1, Poppy x1)"), *DropsText(Drops)));

		const bool bTake = World->UseBlockWithItem(Pos, EItemType::Dirt, Consumed, Returned);
		Check(bTake && Consumed == 0 && Returned == EItemType::Poppy && World->GetBlockTypeAt(Pos) == EBlockType::FlowerPot,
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
			const EItemType Item = Registry->GetItemTypeForBlock(D->PottedPlant);
			World->UseBlockWithItem(Pos, Item, Consumed, Returned);
			const bool bIn = World->GetBlockTypeAt(Pos) == (EBlockType)Value && Consumed == 1;
			World->UseBlockWithItem(Pos, EItemType::None, Consumed, Returned);
			if (!bIn || Returned != Item || World->GetBlockTypeAt(Pos) != EBlockType::FlowerPot)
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
		// Desni klik lika na blok: hrpa iz odabranog polja, a sto blok vrati ide igracu (GiveItemToPlayer)
		const auto UseWithHand = [&]()
		{
			FInventorySlot Held = Inventory->GetSlot(Hand);
			FBlockUseContext Context;
			Context.Player = Player.Get();
			const bool bUsed = World->UseBlock(Pos, Held, Context);
			Inventory->SetSlot(Hand, Held.ItemType, Held.Quantity);
			return bUsed;
		};
		const bool bPlayerIn = UseWithHand();
		const FInventorySlot AfterIn = Inventory->GetSlot(Hand);
		Inventory->SetSlot(Hand, EItemType::Stone, 5);
		const bool bPlayerOut = UseWithHand();
		const int32 Saplings = Inventory->GetItemCount(EItemType::OakSapling);
		const int32 Stones = Inventory->GetItemCount(EItemType::Stone);
		Check(bPlayerIn && AfterIn.ItemType == EItemType::OakSapling && AfterIn.Quantity == 2 && bPlayerOut && Saplings == 1 && Stones == 5
			&& World->GetBlockTypeAt(Pos) == EBlockType::FlowerPot,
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
		const int64 SavedTime = World->GetClock()->GetDayTime();
		World->PlaceBlockAt(Pos, EBlockType::PottedClosedEyeblossom);
		World->PlaceBlockAt(Pos + East, EBlockType::PottedClosedEyeblossom);
		World->GetClock()->SetDayTime(13000);
		const int32 SoundsBefore = World->EventSoundsPlayed;
		World->RunRandomBlockTick(Pos, EBlockType::PottedClosedEyeblossom, 0);
		const bool bOpened = World->GetBlockTypeAt(Pos) == EBlockType::PottedOpenEyeblossom;
		const bool bNeighborWaits = World->GetBlockTypeAt(Pos + East) == EBlockType::PottedClosedEyeblossom
			&& !World->BlockTicks->IsScheduled(Pos + East, EBlockType::PottedClosedEyeblossom);
		World->GetClock()->SetDayTime(1000);
		World->RunRandomBlockTick(Pos, EBlockType::PottedOpenEyeblossom, 0);
		const bool bClosed = World->GetBlockTypeAt(Pos) == EBlockType::PottedClosedEyeblossom;
		World->GetClock()->SetDayTime(SavedTime);
		Check(bOpened && bNeighborWaits && bClosed && World->EventSoundsPlayed == SoundsBefore + 2,
			FString::Printf(TEXT("nocu %s, susjed ceka %s, danju %s, zvukova %d (2)"), bOpened ? TEXT("otvoren") : TEXT("NIJE otvoren"),
				bNeighborWaits ? TEXT("da") : TEXT("NE"), bClosed ? TEXT("zatvoren") : TEXT("NIJE zatvoren"), World->EventSoundsPlayed - SoundsBefore));
	}

	for (int32 Offset = 0; Offset <= 9; Offset++)
	{
		const FIntVector Pos = Base + East * Offset;
		if (World->GetBlockTypeAt(Pos) != EBlockType::Air)
		{
			World->SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
		}
	}

	Finish();
	return 0.f;
}

#endif
