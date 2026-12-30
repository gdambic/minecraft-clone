// voxel.bonemealtest: kostano brasno (Docs/PLAN_AllBlocks.md, korak 6, dio 6c) - pravilo po bloku, recepti i zvuk,
// rast trave i paprati, sirenje grmova, dvostruko cvijece, mangrova, travnati blok, cvijece po biomu i iskre
// ([BONEMEAL] u logu). Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "CaveGenerator.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "ItemDrop.h"
#include "Materials/MaterialInterface.h"
#include "MinecraftClone.h"
#include "Sound/SoundBase.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"
#include "BlockParticleComponent.h"

using namespace VoxelGrid;
namespace BSP = BlockStateProperties;

class FBoneMealTest : public FVoxelTest
{
public:
	FBoneMealTest() : FVoxelTest(TEXT("[BONEMEAL]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;

private:
	/**
	 * Sum cvijeca ravnice kao u Minecraftu (configured_feature/flower_plain.json: noise_threshold_provider, seed 2345,
	 * firstOctave 0, amplitude [1.0], scale 0.005), istim algoritmom (FVoxelNormalNoise) kao igra
	 */
	static double PlainsFlowerNoise(const FIntVector& Pos);
};

static TVoxelTestCommand<FBoneMealTest> GBoneMealTestCommand(
	TEXT("voxel.bonemealtest"),
	TEXT("Provjeri dio 6c: kostano brasno na travi, biljkama i mangrovi, cvijece po biomu, iskre i recepte."));

double FBoneMealTest::PlainsFlowerNoise(const FIntVector& Pos)
{
	static FVoxelNormalNoise Noise;
	static bool bReady = false;
	if (!bReady)
	{
		const double Amplitudes[] = { 1.0 };
		Noise.Init(2345, 0, Amplitudes);
		bReady = true;
	}
	// NoiseBasedStateProvider.getNoiseValue: (x, y, z) * scale; Minecraftov y je nas Z
	constexpr double Scale = 0.005;
	return Noise.Sample(Pos.X * Scale, Pos.Z * Scale, Pos.Y * Scale);
}

float FBoneMealTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(World);
	if (!Player.IsValid() || !Registry.IsValid() || !Recipes)
	{
		Warn(TEXT("test: nema igraca, registryja ili recepata"));
		return 0.f;
	}

	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	const auto BlockName = [BlockEnum](EBlockType Type) { return BlockEnum->GetNameStringByValue((int64)Type); };
	const auto Property = [World, this](const FIntVector& Pos, const TCHAR* Name)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(World->GetBlockTypeAt(Pos));
		return Def ? Def->GetValueName(World->GetBlockStateAt(Pos), Name) : FString(TEXT("-"));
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
	World->Particles->EnsureComponents();
	const auto ResetParticles = [World]()
	{
		World->Particles->Reset();
	};
	World->BoneMealRandom.Initialize(6203);

	// 1. Podaci: pravilo brasna po klasi bloka; dvostruke trave, cvijece, sadnice i azaleja ga nemaju; korijen
	//    (RootedDirt) pusti viseci korijen (dio 6e)
	{
		struct FExpected { EBlockType Type; EBoneMealType Rule; EBlockType Block; };
		const FExpected Expected[] = {
			{ EBlockType::Grass, EBoneMealType::Grass, EBlockType::Air },
			{ EBlockType::ShortGrass, EBoneMealType::Grow, EBlockType::TallGrass },
			{ EBlockType::Fern, EBoneMealType::Grow, EBlockType::LargeFern },
			{ EBlockType::ShortDryGrass, EBoneMealType::Grow, EBlockType::TallDryGrass },
			{ EBlockType::Bush, EBoneMealType::Spread, EBlockType::Bush },
			{ EBlockType::FireflyBush, EBoneMealType::Spread, EBlockType::FireflyBush },
			{ EBlockType::TallDryGrass, EBoneMealType::Spread, EBlockType::ShortDryGrass },
			{ EBlockType::Sunflower, EBoneMealType::Drop, EBlockType::Air },
			{ EBlockType::Lilac, EBoneMealType::Drop, EBlockType::Air },
			{ EBlockType::RoseBush, EBoneMealType::Drop, EBlockType::Air },
			{ EBlockType::Peony, EBoneMealType::Drop, EBlockType::Air },
			{ EBlockType::MangroveLeaves, EBoneMealType::Below, EBlockType::MangrovePropagule },
			{ EBlockType::MangrovePropagule, EBoneMealType::Age, EBlockType::Air },
			{ EBlockType::TallGrass, EBoneMealType::None, EBlockType::Air },
			{ EBlockType::LargeFern, EBoneMealType::None, EBlockType::Air },
			{ EBlockType::PitcherPlant, EBoneMealType::None, EBlockType::Air },
			{ EBlockType::Poppy, EBoneMealType::None, EBlockType::Air },
			{ EBlockType::DeadBush, EBoneMealType::None, EBlockType::Air },
			{ EBlockType::OakSapling, EBoneMealType::None, EBlockType::Air },
			{ EBlockType::Azalea, EBoneMealType::None, EBlockType::Air },
			{ EBlockType::RootedDirt, EBoneMealType::Below, EBlockType::HangingRoots },
			{ EBlockType::Dirt, EBoneMealType::None, EBlockType::Air },
		};
		TArray<FString> Wrong;
		int32 WithRule = 0;
		for (const FExpected& Case : Expected)
		{
			const FBlockDefinition* Def = Registry->GetBlockDefinition(Case.Type);
			if (!Def || Def->BoneMeal.Type != Case.Rule || (Case.Block != EBlockType::Air && Def->BoneMeal.Block != Case.Block))
			{
				Wrong.Add(BlockName(Case.Type));
			}
			WithRule += Case.Rule != EBoneMealType::None ? 1 : 0;
		}
		Check(Wrong.Num() == 0, FString::Printf(TEXT("podaci: pravilo brasna za %d blokova, bez pravila %d, krivih %d%s%s"),
			WithRule, (int32)UE_ARRAY_COUNT(Expected) - WithRule, Wrong.Num(), Wrong.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Wrong, TEXT(", "))));
	}

	// 2. Predmeti, recepti i zvuk: kost daje 3 brasna, blok kosti 9, devet brasna blok kosti, brasno bijelu boju
	{
		const EItemType N = EItemType::None, M = EItemType::BoneMeal;
		const auto Made = [Recipes](const TArray<EItemType>& Grid, int32 Size)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count)
				: FString(TEXT("nista"));
		};
		const FString FromBone = Made({ EItemType::Bone, N, N, N }, 2);
		const FString FromBlock = Made({ N, EItemType::BoneBlock, N, N }, 2);
		const FString ToBlock = Made({ M, M, M, M, M, M, M, M, M }, 3);
		const FString ToDye = Made({ N, N, M, N }, 2);
		float Volume = 0.f;
		float Pitch = 0.f;
		const bool bSound = Registry->GetEventSound(TEXT("item.bone_meal.use"), Volume, Pitch) != nullptr;
		const bool bItems = Registry->GetItemDefinition(EItemType::BoneMeal) && Registry->GetItemDefinition(EItemType::Bone);
		Check(bItems && FromBone == TEXT("BoneMeal x3") && FromBlock == TEXT("BoneMeal x9") && ToBlock == TEXT("BoneBlock x1")
			&& ToDye == TEXT("WhiteDye x1") && bSound,
			FString::Printf(TEXT("predmeti %s; recepti: kost %s (BoneMeal x3), blok kosti %s (BoneMeal x9), 9 brasna %s (BoneBlock x1), brasno %s (WhiteDye x1); zvuk item.bone_meal.use %s"),
				bItems ? TEXT("postoje") : TEXT("NEMA"), *FromBone, *FromBlock, *ToBlock, *ToDye, bSound ? TEXT("ima") : TEXT("NEMA")));
	}

	// Poligon visoko iznad igraca
	const FIntVector PlayerGrid = World->WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 12));
	const FIntVector Up(0, 0, 1), East(1, 0, 0), North(0, 1, 0);
	TArray<FIntVector> Built;
	const auto Set = [World, &Built](const FIntVector& Pos, EBlockType Type, uint16 State = 0)
	{
		World->SetBlockType(Pos.X, Pos.Y, Pos.Z, Type, State);
		Built.Add(Pos);
	};
	const auto ClearAll = [World, &Built]()
	{
		// Odozgo prema dolje i sve sto je izraslo iznad sagradenog (visoka trava, sadnica ispod lisca)
		TSet<FIntVector> Cells;
		for (const FIntVector& Pos : Built)
		{
			for (int32 DZ = -1; DZ <= 2; DZ++)
			{
				Cells.Add(Pos + FIntVector(0, 0, DZ));
			}
		}
		TArray<FIntVector> Sorted = Cells.Array();
		Sorted.Sort([](const FIntVector& A, const FIntVector& B) { return A.Z > B.Z; });
		for (const FIntVector& Pos : Sorted)
		{
			if (World->GetBlockTypeAt(Pos) != EBlockType::Air)
			{
				World->SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
			}
		}
		Built.Reset();
	};
	const auto Plant = [&](const FIntVector& Pos, EBlockType Ground, EBlockType Type, uint16 State = 0)
	{
		Set(Pos, Ground);
		Set(Pos + Up, Type, State);
	};

	// 3. Niska trava i paprat narastu u visoku travu i veliku paprat (obje polovice); 15 iskri u celiji do vrha
	//    obrisa niske trave (13 px); visoka trava nije meta; niska trava pod blokom nije meta i brasno ostaje
	{
		const FIntVector Pos = Base;
		Plant(Pos, EBlockType::Grass, EBlockType::ShortGrass);
		Plant(Pos + East * 2, EBlockType::Grass, EBlockType::Fern);
		Plant(Pos + East * 4, EBlockType::Grass, EBlockType::ShortGrass);
		Set(Pos + East * 4 + Up * 2, EBlockType::Stone);
		ResetParticles();
		const bool bGrass = World->ApplyBoneMeal(Pos + Up);
		int32 Outside = 0;
		for (const FBlockParticle& Particle : World->Particles->GetParticles(2))
		{
			const FVector Local = Particle.Position - FVector(Pos + Up);
			// Obris niske trave iz dumpa: [2, 0, 2, 14, 13, 14]
			Outside += FMath::Abs(Local.X) > 0.5 || FMath::Abs(Local.Y) > 0.5 || Local.Z < -0.5 || Local.Z > -0.5 + 13.0 / 16.0 + 1e-6 ? 1 : 0;
		}
		const int32 GrowerParticles = World->Particles->GetParticles(2).Num();
		const FString Grass = BlockName(World->GetBlockTypeAt(Pos + Up)) + TEXT(" ") + Property(Pos + Up, TEXT("half")) + TEXT("/")
			+ BlockName(World->GetBlockTypeAt(Pos + Up * 2)) + TEXT(" ") + Property(Pos + Up * 2, TEXT("half"));
		const bool bFern = World->ApplyBoneMeal(Pos + East * 2 + Up);
		const bool bFernGrown = World->GetBlockTypeAt(Pos + East * 2 + Up) == EBlockType::LargeFern && World->GetBlockTypeAt(Pos + East * 2 + Up * 2) == EBlockType::LargeFern;
		const bool bTallAgain = World->ApplyBoneMeal(Pos + Up);
		const bool bCovered = World->ApplyBoneMeal(Pos + East * 4 + Up);
		const bool bCoveredStays = World->GetBlockTypeAt(Pos + East * 4 + Up) == EBlockType::ShortGrass;
		Check(bGrass && Grass == TEXT("TallGrass lower/TallGrass upper") && GrowerParticles == 15 && Outside == 0 && bFern && bFernGrown
			&& !bTallAgain && !bCovered && bCoveredStays,
			FString::Printf(TEXT("niska trava: %s, postala %s; iskri %d (15), izvan celije i obrisa %d (0); paprat %s; visoka trava %s; pod kamenom %s, ostala %s"),
				bGrass ? TEXT("brasno potroseno") : TEXT("NIJE POTROSENO"), *Grass, GrowerParticles, Outside,
				bFernGrown ? TEXT("velika paprat") : TEXT("NIJE NARASLA"), bTallAgain ? TEXT("POTROSILA") : TEXT("nije meta"),
				bCovered ? TEXT("POTROSILA") : TEXT("nije meta"), bCoveredStays ? TEXT("niska trava") : TEXT("NESTALA")));
		ClearAll();
	}

	// 4. Grm i grm s krijesnicama se sire na slobodnog susjeda gdje opstaju (zemlja ispod); bez takvog nisu meta.
	//    Niska suha trava naraste u visoku (bez uvjeta), visoka suha trava siri nisku na pijesak
	{
		const FIntVector Pos = Base + North * 3;
		Plant(Pos, EBlockType::Grass, EBlockType::Bush);
		Set(Pos + East, EBlockType::Grass);
		const bool bSpread = World->ApplyBoneMeal(Pos + Up);
		const bool bNewBush = World->GetBlockTypeAt(Pos + East + Up) == EBlockType::Bush;
		const bool bSecond = World->ApplyBoneMeal(Pos + Up);
		const bool bFull = World->ApplyBoneMeal(Pos + East + Up);

		const FIntVector Firefly = Pos + East * 4;
		Plant(Firefly, EBlockType::Dirt, EBlockType::FireflyBush);
		Set(Firefly - North, EBlockType::Dirt);
		const bool bFirefly = World->ApplyBoneMeal(Firefly + Up) && World->GetBlockTypeAt(Firefly - North + Up) == EBlockType::FireflyBush;

		const FIntVector Dry = Pos + East * 8;
		Plant(Dry, EBlockType::Sand, EBlockType::ShortDryGrass);
		const bool bShortDry = World->ApplyBoneMeal(Dry + Up) && World->GetBlockTypeAt(Dry + Up) == EBlockType::TallDryGrass;
		Set(Dry + East, EBlockType::Sand);
		const bool bTallDry = World->ApplyBoneMeal(Dry + Up) && World->GetBlockTypeAt(Dry + East + Up) == EBlockType::ShortDryGrass
			&& World->GetBlockTypeAt(Dry + Up) == EBlockType::TallDryGrass;
		Check(bSpread && bNewBush && !bSecond && !bFull && bFirefly && bShortDry && bTallDry,
			FString::Printf(TEXT("sirenje: grm %s, novi grm %s; drugi put %s, novi grm %s; krijesnice %s; niska suha trava %s; visoka suha trava %s"),
				bSpread ? TEXT("potrosio") : TEXT("NIJE POTROSIO"), bNewBush ? TEXT("na susjedu sa zemljom") : TEXT("NEMA"),
				bSecond ? TEXT("POTROSIO") : TEXT("nije meta (nema susjeda sa zemljom)"), bFull ? TEXT("POTROSIO") : TEXT("nije meta"),
				bFirefly ? TEXT("rasirene") : TEXT("NISU"), bShortDry ? TEXT("postala visoka") : TEXT("NIJE"),
				bTallDry ? TEXT("rasirila nisku") : TEXT("NIJE")));
		ClearAll();
	}

	// 5. Dvostruko cvijece ispusti svoj predmet, za klik na bilo koju polovicu, i ostane
	{
		const FIntVector Pos = Base + North * 6;
		Set(Pos, EBlockType::Grass);
		const FVector LookDown(0.3, 0.1, -0.95);
		const bool bPlaced = World->PlaceItemAt(Pos + Up, EItemType::Sunflower, Up, LookDown);
		Built.Add(Pos + Up);
		NewDrops();
		const bool bLower = World->ApplyBoneMeal(Pos + Up);
		const bool bUpper = World->ApplyBoneMeal(Pos + Up * 2);
		const TMap<EItemType, int32> Drops = NewDrops();
		const bool bStays = World->GetBlockTypeAt(Pos + Up) == EBlockType::Sunflower && World->GetBlockTypeAt(Pos + Up * 2) == EBlockType::Sunflower;
		Check(bPlaced && bLower && bUpper && Drops.FindRef(EItemType::Sunflower) == 2 && Drops.Num() == 1 && bStays,
			FString::Printf(TEXT("suncokret: donja %s, gornja %s, ispalo suncokreta %d (2), drugog %d (0), suncokret %s"),
				bLower ? TEXT("potrosila") : TEXT("NE"), bUpper ? TEXT("potrosila") : TEXT("NE"), Drops.FindRef(EItemType::Sunflower),
				Drops.Num() - (Drops.Contains(EItemType::Sunflower) ? 1 : 0), bStays ? TEXT("ostao") : TEXT("NESTAO")));
		ClearAll();
	}

	// 6. Mangrova: lisce nad zrakom pusti visecu sadnicu (age 0), koja brasnom odraste do 4; iskre su ispod
	//    lisca. Stojeca sadnica mangrove, hrastova sadnica i azaleja nisu mete (stablo); korijen pusti viseci korijen
	{
		const FIntVector Leaves = Base + North * 9 + Up * 4;
		Set(Leaves, EBlockType::MangroveLeaves);
		ResetParticles();
		const bool bHung = World->ApplyBoneMeal(Leaves);
		const FIntVector Hanging = Leaves - Up;
		int32 Outside = 0;
		for (const FBlockParticle& Particle : World->Particles->GetParticles(2))
		{
			const FVector Local = Particle.Position - FVector(Hanging);
			Outside += FMath::Abs(Local.X) > 0.5 || FMath::Abs(Local.Y) > 0.5 || FMath::Abs(Local.Z) > 0.5 ? 1 : 0;
		}
		const int32 LeafParticles = World->Particles->GetParticles(2).Num();
		const FString Start = BlockName(World->GetBlockTypeAt(Hanging)) + TEXT(" hanging=") + Property(Hanging, TEXT("hanging")) + TEXT(" age=") + Property(Hanging, TEXT("age"));
		int32 Grown = 0;
		while (Grown < 6 && World->ApplyBoneMeal(Hanging))
		{
			Grown++;
		}
		const FString Age = Property(Hanging, TEXT("age"));
		const bool bLeavesAgain = World->ApplyBoneMeal(Leaves);

		const FIntVector Ground = Base + North * 9;
		const FBlockDefinition* Propagule = Registry->GetBlockDefinition(EBlockType::MangrovePropagule);
		Plant(Ground, EBlockType::Grass, EBlockType::MangrovePropagule, Propagule ? Propagule->SetValue(0, BSP::Age, 4) : 0);
		Plant(Ground + East * 2, EBlockType::Grass, EBlockType::OakSapling);
		Plant(Ground + East * 4, EBlockType::Grass, EBlockType::Azalea);
		Set(Ground + East * 6 + Up * 2, EBlockType::RootedDirt);
		const bool bTrees = World->ApplyBoneMeal(Ground + Up) || World->ApplyBoneMeal(Ground + East * 2 + Up) || World->ApplyBoneMeal(Ground + East * 4 + Up);
		const bool bRoots = World->ApplyBoneMeal(Ground + East * 6 + Up * 2) && World->GetBlockTypeAt(Ground + East * 6 + Up) == EBlockType::HangingRoots
			&& !World->ApplyBoneMeal(Ground + East * 6 + Up * 2);
		Check(bHung && Start == TEXT("MangrovePropagule hanging=true age=0") && LeafParticles == 15 && Outside == 0 && Grown == 4 && Age == TEXT("4")
			&& !bLeavesAgain && !bTrees && bRoots,
			FString::Printf(TEXT("mangrova: lisce %s, ispod %s; iskri %d (15) u celiji ispod, izvan %d (0); odrasla %d puta (4), age %s (4); lisce iznad sadnice %s; stojeca, hrastova sadnica i azaleja %s; korijen pustio viseci korijen, pa nije meta %s"),
				bHung ? TEXT("potrosilo") : TEXT("NE"), *Start, LeafParticles, Outside, Grown, *Age,
				bLeavesAgain ? TEXT("POTROSILO") : TEXT("nije meta"), bTrees ? TEXT("NEKA POTROSILA") : TEXT("nisu mete"), bRoots ? TEXT("da") : TEXT("NE")));
		ClearAll();
	}

	// 7. Travnati blok: polje 15 x 15; brasno u sredini stvara nisku travu i cvijece bioma samo na travnatom bloku
	//    do 7 blokova od sredine; 45 iskri iznad, u kvadru 6 x 1 x 6; ponovljeno brasno pretvara dio niske trave
	//    u visoku. Travnati blok s blokom iznad nije meta.
	{
		const FIntVector Center = Base + North * 22;
		for (int32 DX = -7; DX <= 7; DX++)
		{
			for (int32 DY = -7; DY <= 7; DY++)
			{
				Set(Center + FIntVector(DX, DY, 0), EBlockType::Grass);
			}
		}
		const FName Biome = World->GetBiomeAt(Center.X, Center.Y).Name;
		const TSet<EBlockType> Allowed = Biome == TEXT("Plains")
			? TSet<EBlockType>{ EBlockType::Dandelion, EBlockType::Poppy, EBlockType::AzureBluet, EBlockType::OxeyeDaisy, EBlockType::Cornflower,
				EBlockType::OrangeTulip, EBlockType::RedTulip, EBlockType::PinkTulip, EBlockType::WhiteTulip }
			: Biome == TEXT("StonyPeaks") ? TSet<EBlockType>{} : TSet<EBlockType>{ EBlockType::Poppy, EBlockType::Dandelion };

		ResetParticles();
		const bool bUsed = World->ApplyBoneMeal(Center);
		int32 Outside = 0;
		for (const FBlockParticle& Particle : World->Particles->GetParticles(2))
		{
			const FVector Local = Particle.Position - FVector(Center + Up);
			Outside += FMath::Abs(Local.X) > 3.0 || FMath::Abs(Local.Y) > 3.0 || Local.Z < -0.5 || Local.Z > 0.5 ? 1 : 0;
		}
		const int32 SpreaderParticles = World->Particles->GetParticles(2).Num();
		int32 MinLife = MAX_int32, MaxLife = 0;
		for (const FBlockParticle& Particle : World->Particles->GetParticles(2))
		{
			MinLife = FMath::Min(MinLife, Particle.Lifetime);
			MaxLife = FMath::Max(MaxLife, Particle.Lifetime);
		}

		const auto Count = [&](int32& Short, int32& Flowers, int32& Tall, TArray<FString>& Bad)
		{
			Short = Flowers = Tall = 0;
			for (int32 DX = -8; DX <= 8; DX++)
			{
				for (int32 DY = -8; DY <= 8; DY++)
				{
					for (int32 DZ = 1; DZ <= 3; DZ++)
					{
						const FIntVector Pos = Center + FIntVector(DX, DY, DZ);
						const EBlockType Type = World->GetBlockTypeAt(Pos);
						if (Type == EBlockType::Air)
						{
							continue;
						}
						const bool bOnField = FMath::Abs(DX) <= 7 && FMath::Abs(DY) <= 7;
						if (Type == EBlockType::ShortGrass && DZ == 1 && bOnField)
						{
							Short++;
						}
						else if (Allowed.Contains(Type) && DZ == 1 && bOnField)
						{
							Flowers++;
						}
						else if (Type == EBlockType::TallGrass && bOnField && (DZ == 1 || DZ == 2))
						{
							Tall += DZ == 1 ? 1 : 0;
						}
						else
						{
							Bad.Add(FString::Printf(TEXT("%s (%d,%d,%d)"), *BlockName(Type), DX, DY, DZ));
						}
					}
				}
			}
		};
		int32 Short = 0, Flowers = 0, Tall = 0;
		TArray<FString> Bad;
		Count(Short, Flowers, Tall, Bad);
		for (int32 Round = 0; Round < 4; Round++)
		{
			World->ApplyBoneMeal(Center + FIntVector(Round * 2 - 3, 2 - Round, 0));
		}
		int32 Short2 = 0, Flowers2 = 0, Tall2 = 0;
		Count(Short2, Flowers2, Tall2, Bad);
		Set(Center + FIntVector(7, 7, 1), EBlockType::Stone);
		const bool bCovered = World->ApplyBoneMeal(Center + FIntVector(7, 7, 0));
		Check(bUsed && SpreaderParticles == 45 && Outside == 0 && MinLife >= 20 && MaxLife <= 100 && Short > 0 && Bad.Num() == 0
			&& (Allowed.Num() == 0 ? Flowers2 == 0 : Flowers2 > 0) && Tall2 > 0 && !bCovered,
			FString::Printf(TEXT("travnati blok (biom %s): prvo brasno niske trave %d, cvijeca %d; nakon jos 4 niske %d, cvijeca %d, visoke trave %d; drugdje %d%s; iskri %d (45), izvan kvadra %d (0), trajanje %d..%d tickova (20..100); pod kamenom %s"),
				*Biome.ToString(), Short, Flowers, Short2, Flowers2, Tall2, Bad.Num(), Bad.Num() ? *(TEXT(": ") + FString::Join(Bad, TEXT(", "))) : TEXT(""),
				SpreaderParticles, Outside, MinLife, MaxLife, bCovered ? TEXT("POTROSIO") : TEXT("nije meta")));
		ResetParticles();

		// Prosjek 50 brasna na cistom polju prema simulaciji istog algoritma (20000 ponavljanja): niske trave
		// 17.7 (sd 3.1), cvijeca 2.87 (sd 1.63) u biomu s cvijecem, inace 0; dopusteno odstupanje oko 3.4 sd prosjeka
		World->SetBlockType(Center.X + 7, Center.Y + 7, Center.Z + 1, EBlockType::Air);
		constexpr int32 Runs = 50;
		int32 ShortSum = 0, FlowerSum = 0;
		for (int32 Draw = 0; Draw < Runs; Draw++)
		{
			for (int32 DX = -7; DX <= 7; DX++)
			{
				for (int32 DY = -7; DY <= 7; DY++)
				{
					for (int32 DZ = 2; DZ >= 1; DZ--)
					{
						const FIntVector Pos = Center + FIntVector(DX, DY, DZ);
						if (World->GetBlockTypeAt(Pos) != EBlockType::Air)
						{
							World->SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
						}
					}
				}
			}
			World->ApplyBoneMeal(Center);
			TArray<FString> Ignored;
			Count(Short, Flowers, Tall, Ignored);
			ShortSum += Short;
			FlowerSum += Flowers;
		}
		ResetParticles();
		const double ShortMean = (double)ShortSum / Runs;
		const double FlowerMean = (double)FlowerSum / Runs;
		const double FlowerExpected = Allowed.Num() > 0 ? 2.87 : 0.0;
		Check(FMath::Abs(ShortMean - 17.7) < 1.5 && FMath::Abs(FlowerMean - FlowerExpected) < 0.8,
			FString::Printf(TEXT("travnati blok, prosjek %d brasna: niske trave %.2f (17.7 +- 1.5), cvijeca %.2f (%.2f +- 0.8)"),
				Runs, ShortMean, FlowerMean, FlowerExpected));
		ClearAll();
		for (int32 DX = -8; DX <= 8; DX++)
		{
			for (int32 DY = -8; DY <= 8; DY++)
			{
				for (int32 DZ = 3; DZ >= 1; DZ--)
				{
					const FIntVector Pos = Center + FIntVector(DX, DY, DZ);
					if (World->GetBlockTypeAt(Pos) != EBlockType::Air)
					{
						World->SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
					}
				}
			}
		}
		for (int32 DX = -7; DX <= 7; DX++)
		{
			for (int32 DY = -7; DY <= 7; DY++)
			{
				World->SetBlockType(Center.X + DX, Center.Y + DY, Center.Z, EBlockType::Air);
			}
		}
	}

	// 8. Cvijece po biomu: pustinja i ocean mak i maslacak 2 : 1; kameni vrhovi nista; ravnica po sumu - ispod
	//    -0.8 tulipani, inace 1/3 jedan od cetiri "high" cvijeta, ostalo maslacak
	{
		int32 Poppies = 0, Dandelions = 0, Other = 0;
		for (int32 Draw = 0; Draw < 30000; Draw++)
		{
			const EBlockType Flower = World->PickBoneMealFlower(Draw % 2 ? TEXT("Desert") : TEXT("Ocean"), FIntVector(Draw, 0, 64));
			Poppies += Flower == EBlockType::Poppy ? 1 : 0;
			Dandelions += Flower == EBlockType::Dandelion ? 1 : 0;
			Other += Flower != EBlockType::Poppy && Flower != EBlockType::Dandelion ? 1 : 0;
		}
		const bool bPeaks = World->PickBoneMealFlower(TEXT("StonyPeaks"), FIntVector(0, 0, 64)) == EBlockType::Air;

		const TSet<EBlockType> Low = { EBlockType::OrangeTulip, EBlockType::RedTulip, EBlockType::PinkTulip, EBlockType::WhiteTulip };
		const TSet<EBlockType> High = { EBlockType::Poppy, EBlockType::AzureBluet, EBlockType::OxeyeDaisy, EBlockType::Cornflower };
		int32 LowCount = 0, HighCount = 0, Default = 0, Wrong = 0;
		TMap<EBlockType, int32> HighKinds;
		for (int32 X = -3000; X < 3000; X += 15)
		{
			for (int32 Y = -3000; Y < 3000; Y += 15)
			{
				const FIntVector Pos(X, Y, 64);
				const EBlockType Flower = World->PickBoneMealFlower(TEXT("Plains"), Pos);
				if (PlainsFlowerNoise(Pos) < -0.8)
				{
					LowCount += Low.Contains(Flower) ? 1 : 0;
					Wrong += Low.Contains(Flower) ? 0 : 1;
				}
				else if (High.Contains(Flower))
				{
					HighCount++;
					HighKinds.FindOrAdd(Flower)++;
				}
				else
				{
					Default += Flower == EBlockType::Dandelion ? 1 : 0;
					Wrong += Flower == EBlockType::Dandelion ? 0 : 1;
				}
			}
		}
		const float PoppyShare = Poppies / 30000.f;
		const float HighShare = (float)HighCount / FMath::Max(HighCount + Default, 1);
		Check(FMath::Abs(PoppyShare - 2.f / 3.f) < 0.015f && Other == 0 && bPeaks && Wrong == 0 && LowCount > 0
			&& FMath::Abs(HighShare - 1.f / 3.f) < 0.015f && HighKinds.Num() == 4,
			FString::Printf(TEXT("cvijece: pustinja i ocean mak %.3f (0.667), maslacak %d, drugo %d (0); kameni vrhovi %s; ravnica: tulipana %d (sum ispod -0.8), od ostalih 'high' %.3f (0.333) u %d vrste (4), maslacak %d, krivih %d (0)"),
				PoppyShare, Dandelions, Other, bPeaks ? TEXT("nista") : TEXT("CVIJET"), LowCount, HighShare, HighKinds.Num(), Default, Wrong));
	}

	// 9. Iskre: materijal MI_ParticleGlint, instance prate broj iskri, brzina se smanjuje 0.99 po ticku
	{
		ResetParticles();
		World->AddParticle(2, FVector(Base), FVector::ZeroVector);
		const FVector Before = World->Particles->GetParticles(2)[0].Velocity;
		World->StepBlockParticles();
		const FVector After = World->Particles->GetParticles(2)[0].Velocity;
		World->Particles->UpdateVisuals(0.f);
		UInstancedStaticMeshComponent* ISM = World->Particles->GetInstances(2);
		const int32 Instances = ISM ? ISM->GetInstanceCount() : -1;
		const FString Material = ISM && ISM->GetMaterial(0) ? ISM->GetMaterial(0)->GetName() : FString(TEXT("NEMA"));
		ResetParticles();
		World->Particles->UpdateVisuals(0.f);
		const int32 InstancesAfter = ISM ? ISM->GetInstanceCount() : -1;
		Check(Instances == 1 && InstancesAfter == 0 && Material == TEXT("MI_ParticleGlint") && After.Equals(Before * 0.99, 1e-9)
			&& Before.Size() < 0.01,
			FString::Printf(TEXT("iskre: instanci %d (1), nakon brisanja %d (0), materijal %s, brzina %.5f -> %.5f (x0.99)"),
				Instances, InstancesAfter, *Material, Before.Size(), After.Size()));
	}

	NewDrops();
	UE_LOG(LogVoxelBlocks, Warning, TEXT("[BONEMEAL] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.5f;
}

#endif
