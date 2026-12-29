// voxel.planttest: trava, cvijece i dvostruke biljke (Docs/PLAN_AllBlocks.md, korak 6, dio 6b) - nasumicni pomak
// modela, podloga, polovice dvostrukih biljaka, plijen, skare i oko-cvijet po dobu dana ([PLANT] u logu). Headless run
// se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockMiningComponent.h"
#include "BlockRegistry.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "ItemDrop.h"
#include "LootTable.h"
#include "MinecraftClone.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"
#include "GameClockSubsystem.h"

using namespace VoxelGrid;
namespace BSP = BlockStateProperties;

class FPlantTest : public FVoxelTest
{
public:
	FPlantTest() : FVoxelTest(TEXT("[PLANT]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FPlantTest> GPlantTestCommand(
	TEXT("voxel.planttest"),
	TEXT("Provjeri dio 6b: trava, cvijece, dvostruke biljke, oko-cvijet i skare."));

float FPlantTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(World);
	const UBlockMiningComponent* Mining = Player.IsValid() ? Player->FindComponentByClass<UBlockMiningComponent>() : nullptr;
	if (!Player.IsValid() || !Registry.IsValid() || !Recipes || !Mining)
	{
		Warn(TEXT("test: nema igraca, registryja, recepata ili kopanja"));
		return 0.f;
	}

	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	const auto BlockName = [BlockEnum](EBlockType Type) { return BlockEnum->GetNameStringByValue((int64)Type); };
	const auto Half = [World, this](const FIntVector& Pos)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(World->GetBlockTypeAt(Pos));
		return Def ? Def->GetValueName(World->GetBlockStateAt(Pos), BSP::DoubleBlockHalf) : FString(TEXT("-"));
	};
	TSet<AItemDrop*> Seen;
	for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
	{
		Seen.Add(*It);
	}
	const auto NewDrops = [World, &Seen]()
	{
		TMap<EItemType, int32> Result;
		for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
		{
			if (!Seen.Contains(*It))
			{
				Result.FindOrAdd(It->ItemType)++;
				It->Destroy();
			}
		}
		return Result;
	};
	const int32 SavedRandomTickSpeed = World->RandomTickSpeed;
	World->RandomTickSpeed = 0;
	const int64 SavedDayTime = World->GetClock()->GetDayTime();
	const auto Ticks = [World](int32 Count)
	{
		for (int32 Tick = 0; Tick < Count; Tick++)
		{
			World->GetClock()->StepServerTick();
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
				bOk &= World->GetModelMesh(Type, World->GetVisualKey(Type, (uint16)State).Model) != nullptr;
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
			const FVector GrassOffset = World->GetBlockOffset(*Grass, Pos) / VoxelConstants::BlockSize * 16.0;
			const FVector PoppyOffset = World->GetBlockOffset(*Poppy, Pos) / VoxelConstants::BlockSize * 16.0;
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
		const bool bSameHalves = World->GetBlockOffset(*Tall, FIntVector(9, -4, 10)) == World->GetBlockOffset(*Tall, FIntVector(9, -4, 11));
		const bool bBushStill = World->GetBlockOffset(*Registry->GetBlockDefinition(EBlockType::Bush), FIntVector(5, 11, 64)).IsZero();
		Check(Wrong == 0 && Poppy->bShapeOffset && !Grass->bShapeOffset && bSameHalves && bBushStill,
			FString::Printf(TEXT("pomak prema dumpu: krivih %d od 4%s; obris maka prati pomak %s, trave %s; polovice visoke trave %s; grm %s"),
				Wrong, *First, Poppy->bShapeOffset ? TEXT("da") : TEXT("NE"), Grass->bShapeOffset ? TEXT("DA") : TEXT("ne"),
				bSameHalves ? TEXT("isto") : TEXT("RAZLICITO"), bBushStill ? TEXT("bez pomaka") : TEXT("POMAKNUT")));
	}

	// 3. Model: krizni model s rescale ide od kuta do kuta celije (BlockElementRotation.computeRescale),
	//    grm s krijesnicama ima svijetle elemente (light_emission 15) i svjetlo 2
	{
		const UStaticMesh* Mesh = World->GetModelMesh(EBlockType::ShortGrass, 0);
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
	const FIntVector PlayerGrid = World->WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 12));
	const FIntVector Up(0, 0, 1), East(1, 0, 0), North(0, 1, 0);
	const FVector LookDown(0.3, 0.1, -0.95);
	const auto Ground = [World](const FIntVector& Pos, EBlockType Type)
	{
		World->SetBlockType(Pos.X, Pos.Y, Pos.Z, Type);
	};
	const auto Clear = [World](const FIntVector& From, int32 CountX, int32 Height)
	{
		for (int32 Z = Height - 1; Z >= 0; Z--)
		{
			for (int32 X = 0; X < CountX; X++)
			{
				World->SetBlockType(From.X + X, From.Y, From.Z + Z, EBlockType::Air);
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
		const bool bPoppy = World->PlaceItemAt(Pos + Up, EItemType::Poppy, Up, LookDown);
		const bool bOnStone = World->PlaceItemAt(Pos + East * 2 + Up, EItemType::Dandelion, Up, LookDown);
		const bool bDeadOnSand = World->PlaceItemAt(Pos + East * 4 + Up, EItemType::DeadBush, Up, LookDown);
		const bool bDeadOnStone = World->PlaceItemAt(Pos + East * 6 + Up, EItemType::DeadBush, Up, LookDown);
		NewDrops();
		World->DestroyBlockAt(Pos, false);
		const bool bGone = World->GetBlockTypeAt(Pos + Up) == EBlockType::Air;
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
		World->PlaceItemAt(Pos + Up, EItemType::ShortGrass, Up, LookDown);
		World->PlaceItemAt(Pos + East + Up, EItemType::ShortGrass, Up, LookDown);
		const bool bClickedReplaced = World->PlaceItemAt(Pos + Up * 2, EItemType::Stone, Up, LookDown)
			&& World->GetBlockTypeAt(Pos + Up) == EBlockType::Stone && World->GetBlockTypeAt(Pos + Up * 2) == EBlockType::Air;
		const FIntVector Place = World->GetPlacePosition(Pos + Up, Up, EItemType::Cobblestone);
		const bool bSideReplaced = World->PlaceItemAt(Pos + East + Up, EItemType::Stone, East * -1, FVector(-1, 0, 0))
			&& World->GetBlockTypeAt(Pos + East + Up) == EBlockType::Stone;
		Ground(Pos + East * 3, EBlockType::Grass);
		World->PlaceItemAt(Pos + East * 3 + Up, EItemType::ShortGrass, Up, LookDown);
		const bool bSameKept = !World->PlaceItemAt(Pos + East * 3 + Up * 2, EItemType::ShortGrass, Up, LookDown)
			&& World->GetBlockTypeAt(Pos + East * 3 + Up) == EBlockType::ShortGrass;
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
		const bool bSunflower = World->PlaceItemAt(Pos + Up, EItemType::Sunflower, Up, LookDown);
		const FString Halves = Half(Pos + Up) + TEXT("/") + Half(Pos + Up * 2);
		World->DestroyBlockAt(Pos + Up * 2, true, EItemType::None);
		const bool bBothGone = World->GetBlockTypeAt(Pos + Up) == EBlockType::Air && World->GetBlockTypeAt(Pos + Up * 2) == EBlockType::Air;
		const int32 Sunflowers = NewDrops().FindRef(EItemType::Sunflower);

		Ground(Pos + East * 2 + Up * 2, EBlockType::Stone);
		const bool bUnderBlock = World->PlaceItemAt(Pos + East * 2 + Up, EItemType::Lilac, Up, LookDown);
		Ground(Pos + East * 2 + Up * 2, EBlockType::Air);

		World->PlaceItemAt(Pos + East * 4 + Up, EItemType::TallGrass, Up, LookDown);
		World->DestroyBlockAt(Pos + East * 4 + Up, true, EItemType::None);
		const TMap<EItemType, int32> ByHand = NewDrops();
		World->PlaceItemAt(Pos + East * 6 + Up, EItemType::TallGrass, Up, LookDown);
		World->DestroyBlockAt(Pos + East * 6 + Up, true, EItemType::Shears);
		const TMap<EItemType, int32> Sheared = NewDrops();
		const bool bTallGone = World->GetBlockTypeAt(Pos + East * 6 + Up * 2) == EBlockType::Air;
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
			for (int32 Draw = 0; Draw < Runs; Draw++)
			{
				TArray<FLootDrop> Drops;
				World->GetBlockDrops(Type, 0, Tool, Drops, &Random);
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
		World->GetClock()->SetDayTime(13000);
		World->RunRandomBlockTick(Pos + Up, EBlockType::ClosedEyeblossom, 0);
		const bool bOpened = World->GetBlockTypeAt(Pos + Up) == EBlockType::OpenEyeblossom;
		const bool bNeighborWaits = World->GetBlockTypeAt(Pos + East * 2 + Up) == EBlockType::ClosedEyeblossom;
		Ticks(21);
		const bool bNeighborOpened = World->GetBlockTypeAt(Pos + East * 2 + Up) == EBlockType::OpenEyeblossom;
		World->GetClock()->SetDayTime(1000);
		World->RunRandomBlockTick(Pos + Up, EBlockType::OpenEyeblossom, 0);
		const bool bClosed = World->GetBlockTypeAt(Pos + Up) == EBlockType::ClosedEyeblossom;
		World->GetClock()->SetDayTime(23401);
		const bool bMorning = !World->IsEyeblossomOpenTime();
		World->GetClock()->SetDayTime(12600);
		const bool bEvening = World->IsEyeblossomOpenTime();
		Check(bOpened && bNeighborWaits && bNeighborOpened && bClosed && bMorning && bEvening,
			FString::Printf(TEXT("oko-cvijet: nocu %s, susjed na 2 bloka odmah %s, nakon 21 ticka %s; danju %s; tick 23401 %s, 12600 %s"),
				bOpened ? TEXT("otvoren") : TEXT("ZATVOREN"), bNeighborWaits ? TEXT("ceka") : TEXT("NE CEKA"),
				bNeighborOpened ? TEXT("otvoren") : TEXT("ZATVOREN"), bClosed ? TEXT("zatvoren") : TEXT("OTVOREN"),
				bMorning ? TEXT("zatvara") : TEXT("OTVARA"), bEvening ? TEXT("otvara") : TEXT("ZATVARA")));
		Clear(Pos, 3, 2);
	}

	NewDrops();
	World->GetClock()->SetDayTime(SavedDayTime);
	World->RandomTickSpeed = SavedRandomTickSpeed;

	UE_LOG(LogVoxelBlocks, Warning, TEXT("[PLANT] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.5f;
}

#endif
