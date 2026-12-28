// Puni blokovi biljaka (Docs/PLAN_AllBlocks.md, korak 6, dio 6d): bundeva i izrezbarena bundeva (skare),
// lubenica, blokovi velikih gljiva (HugeMushroomBlock), mahovina s kostanim brasnom (VegetationPatchFeature)
// i korijenje mangrove. Pravila su u UseItemOnBlock, GetConnectedState i PlaceVegetationPatch; ovdje je
// voxel.plantblocktest. Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "CraftingRecipeRegistry.h"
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
 * voxel.plantblocktest - provjeri dio 6d ([PLANTBLOCK] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelPlantBlockTestCmd(
	TEXT("voxel.plantblocktest"),
	TEXT("Provjeri dio 6d: bundevu i skare, lubenicu, blokove gljiva, mahovinu s brasnom i korijenje mangrove."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunPlantBlockTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunPlantBlockTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	if (!Player || !Registry || !Recipes)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[PLANTBLOCK] test: nema igraca, registryja ili recepata"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[PLANTBLOCK] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	const auto BlockName = [BlockEnum](EBlockType Type) { return BlockEnum->GetNameStringByValue((int64)Type); };
	const auto Property = [this, Registry](const FIntVector& Pos, const TCHAR* Name)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(GetBlockTypeAt(Pos));
		return Def ? Def->GetStatePropertyValue(GetBlockStateAt(Pos), Name) : FString(TEXT("-"));
	};
	// Stranice bloka redom north, east, south, west, up, down kao "1" (true) i "0"
	const auto Sides = [&Property](const FIntVector& Pos)
	{
		FString Out;
		for (const TCHAR* Name : { TEXT("north"), TEXT("east"), TEXT("south"), TEXT("west"), TEXT("up"), TEXT("down") })
		{
			Out += Property(Pos, Name) == TEXT("true") ? TEXT("1") : TEXT("0");
		}
		return Out;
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
	BoneMealRandom.Initialize(6404);

	// 1. Podaci: deset blokova i kriska lubenice; ponasanja po klasi, 64 stanja gljive i korijenja,
	//    pravilo brasna mahovine iz configured_feature, zvuk rezbarenja
	{
		TArray<FString> Wrong;
		const auto Expect = [&](bool bOk, const TCHAR* What) { if (!bOk) { Wrong.Add(What); } };
		const FBlockDefinition* Pumpkin = Registry->GetBlockDefinition(EBlockType::Pumpkin);
		const FBlockDefinition* Carved = Registry->GetBlockDefinition(EBlockType::CarvedPumpkin);
		const FBlockDefinition* Melon = Registry->GetBlockDefinition(EBlockType::Melon);
		const FBlockDefinition* Brown = Registry->GetBlockDefinition(EBlockType::BrownMushroomBlock);
		const FBlockDefinition* Red = Registry->GetBlockDefinition(EBlockType::RedMushroomBlock);
		const FBlockDefinition* Stem = Registry->GetBlockDefinition(EBlockType::MushroomStem);
		const FBlockDefinition* Moss = Registry->GetBlockDefinition(EBlockType::MossBlock);
		const FBlockDefinition* PaleMoss = Registry->GetBlockDefinition(EBlockType::PaleMossBlock);
		const FBlockDefinition* Roots = Registry->GetBlockDefinition(EBlockType::MangroveRoots);
		const FBlockDefinition* Muddy = Registry->GetBlockDefinition(EBlockType::MuddyMangroveRoots);
		Expect(Pumpkin && Pumpkin->ShearsCarveBlock == EBlockType::CarvedPumpkin && Pumpkin->Behavior == EBlockBehavior::None, TEXT("Pumpkin"));
		Expect(Carved && Carved->Behavior == EBlockBehavior::Facing && Carved->GetNumStates() == 4 && Carved->ShearsCarveBlock == EBlockType::Air, TEXT("CarvedPumpkin"));
		Expect(Melon && Melon->DropItemType == EItemType::Melon && Registry->GetItemDefinition(EItemType::MelonSlice), TEXT("Melon/MelonSlice"));
		for (const FBlockDefinition* Def : { Brown, Red, Stem })
		{
			Expect(Def && Def->Behavior == EBlockBehavior::HugeMushroom && Def->GetNumStates() == 64 && Def->bFullCube && Def->bBlocksLight
				&& Def->Models.Num() > 0, TEXT("HugeMushroom"));
		}
		Expect(Roots && Roots->Behavior == EBlockBehavior::MangroveRoots && Roots->GetNumStates() == 64 && !Roots->bFullCube
			&& !Roots->bBlocksLight && Roots->bHasCollision && Roots->bSturdy, TEXT("MangroveRoots"));
		Expect(Muddy && Muddy->Behavior == EBlockBehavior::Pillar, TEXT("MuddyMangroveRoots"));
		int32 MossWeight = 0;
		FString MossPlants;
		if (Moss && Moss->BoneMeal.Type == EBoneMealType::Feature)
		{
			const FBoneMealFeature& F = Moss->BoneMeal.Feature;
			for (const FBoneMealVegetation& Plant : F.Vegetation)
			{
				MossWeight += Plant.Weight;
				MossPlants += FString::Printf(TEXT("%s%s %d"), MossPlants.IsEmpty() ? TEXT("") : TEXT(", "), *BlockName(Plant.Block), Plant.Weight);
			}
			Expect(F.Ground == EBlockType::MossBlock && F.ReplaceableTag == TEXT("moss_replaceable") && F.XZRadius == FIntPoint(1, 2)
				&& F.Depth == FIntPoint(1, 1) && F.VerticalRange == 5 && FMath::IsNearlyEqual(F.ExtraEdgeColumnChance, 0.75f)
				&& FMath::IsNearlyEqual(F.VegetationChance, 0.6f) && MossWeight == 96 && F.Vegetation.Num() == 5, TEXT("MossBlock bonemeal"));
		}
		else
		{
			Expect(false, TEXT("MossBlock bez pravila"));
		}
		// Blijedi mahovinasti tepih je iz dijela 6e
		Expect(PaleMoss && PaleMoss->BoneMeal.Type == EBoneMealType::Feature && PaleMoss->BoneMeal.Feature.Ground == EBlockType::PaleMossBlock
			&& PaleMoss->BoneMeal.Feature.Vegetation.Num() == 3 && PaleMoss->BoneMeal.Feature.Vegetation[0].Block == EBlockType::PaleMossCarpet, TEXT("PaleMossBlock bonemeal"));
		Expect(Registry->HasBlockTag(EBlockType::Stone, TEXT("moss_replaceable")) && Registry->HasBlockTag(EBlockType::Dirt, TEXT("moss_replaceable"))
			&& !Registry->HasBlockTag(EBlockType::OakPlanks, TEXT("moss_replaceable")), TEXT("oznaka moss_replaceable"));
		float Volume = 0.f;
		float Pitch = 0.f;
		Expect(Registry->GetEventSound(TEXT("block.pumpkin.carve"), Volume, Pitch) != nullptr, TEXT("zvuk block.pumpkin.carve"));
		Check(Wrong.Num() == 0, FString::Printf(TEXT("podaci: 10 blokova, kriska lubenice, gljive i korijenje po 64 stanja, brasno mahovine (%s); krivih %d%s%s"),
			*MossPlants, Wrong.Num(), Wrong.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Wrong, TEXT(", "))));
	}

	// 2. Recepti koje je mahovina otvorila i lubenica iz kriski
	{
		const EItemType N = EItemType::None, S = EItemType::MelonSlice;
		const auto Made = [Recipes](const TArray<EItemType>& Grid, int32 Size)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count)
				: FString(TEXT("nista"));
		};
		const FString Melon = Made({ S, S, S, S, S, S, S, S, S }, 3);
		const FString Carpet = Made({ EItemType::MossBlock, EItemType::MossBlock, N, N }, 2);
		const FString Cobble = Made({ EItemType::Cobblestone, N, N, EItemType::MossBlock }, 2);
		const FString Bricks = Made({ N, EItemType::MossBlock, EItemType::StoneBricks, N }, 2);
		const FString Muddy = Made({ EItemType::Mud, EItemType::MangroveRoots, N, N }, 2);
		Check(Melon == TEXT("Melon x1") && Carpet == TEXT("MossCarpet x3") && Cobble == TEXT("MossyCobblestone x1")
			&& Bricks == TEXT("MossyStoneBricks x1") && Muddy == TEXT("MuddyMangroveRoots x1"),
			FString::Printf(TEXT("recepti: 9 kriski %s (Melon x1), 2 mahovine %s (MossCarpet x3), kaldrma i mahovina %s (MossyCobblestone x1), cigle i mahovina %s (MossyStoneBricks x1), blato i korijenje %s (MuddyMangroveRoots x1)"),
				*Melon, *Carpet, *Cobble, *Bricks, *Muddy));
	}

	// 3. Plijen: lubenica 3-7 kriski (set_count uniform), gljiva bez gljive (smedu i crvenu gljivu igra nema),
	//    stabljika nista bez Silk Toucha, ostali sebe
	{
		FRandomStream Random(77);
		constexpr int32 Rolls = 20000;
		int32 Slices = 0, MinSlices = MAX_int32, MaxSlices = 0, Other = 0;
		TArray<FLootDrop> Drops;
		for (int32 Roll = 0; Roll < Rolls; Roll++)
		{
			Drops.Reset();
			GetBlockDrops(EBlockType::Melon, 0, EItemType::None, Drops, &Random);
			int32 Count = 0;
			for (const FLootDrop& Drop : Drops)
			{
				Count += Drop.Item == EItemType::MelonSlice ? Drop.Count : 0;
				Other += Drop.Item == EItemType::MelonSlice ? 0 : 1;
			}
			Slices += Count;
			MinSlices = FMath::Min(MinSlices, Count);
			MaxSlices = FMath::Max(MaxSlices, Count);
		}
		const auto DropText = [this, &Random](EBlockType Type, EItemType Tool)
		{
			TArray<FLootDrop> Out;
			FString Text;
			for (int32 Roll = 0; Roll < 50; Roll++)
			{
				Out.Reset();
				GetBlockDrops(Type, 0, Tool, Out, &Random);
				for (const FLootDrop& Drop : Out)
				{
					const FString Name = StaticEnum<EItemType>()->GetNameStringByValue((int64)Drop.Item);
					if (!Text.Contains(Name))
					{
						Text += (Text.IsEmpty() ? TEXT("") : TEXT(",")) + Name;
					}
				}
			}
			return Text.IsEmpty() ? FString(TEXT("nista")) : Text;
		};
		const FString Brown = DropText(EBlockType::BrownMushroomBlock, EItemType::None);
		const FString Stem = DropText(EBlockType::MushroomStem, EItemType::WoodenAxe);
		const FString Roots = DropText(EBlockType::MangroveRoots, EItemType::None);
		const FString Carved = DropText(EBlockType::CarvedPumpkin, EItemType::None);
		const FString Moss = DropText(EBlockType::MossBlock, EItemType::None);
		const float Average = (float)Slices / Rolls;
		Check(FMath::Abs(Average - 5.f) < 0.05f && MinSlices == 3 && MaxSlices == 7 && Other == 0 && Brown == TEXT("nista") && Stem == TEXT("nista")
			&& Roots == TEXT("MangroveRoots") && Carved == TEXT("CarvedPumpkin") && Moss == TEXT("MossBlock"),
			FString::Printf(TEXT("plijen: lubenica prosjek %.3f kriske (5.000), raspon %d-%d (3-7), drugo %d; gljiva %s, stabljika %s (nista); korijenje %s, izrezbarena bundeva %s, mahovina %s"),
				Average, MinSlices, MaxSlices, Other, *Brown, *Stem, *Roots, *Carved, *Moss));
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
			for (int32 DZ = 0; DZ <= 2; DZ++)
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

	// 4. Skare na bundevi: izrezbarena gleda na kliknutu stranicu; klik odozgo prema igracu (pogled +X -> zapad);
	//    drugi predmet i izrezbarena bundeva nisu meta; postavljena izrezbarena gleda prema igracu
	{
		const FIntVector Pos = Base;
		Set(Pos, EBlockType::Pumpkin);
		const bool bSide = UseItemOnBlock(Pos, EItemType::Shears, East, FVector(-1.f, 0.f, 0.f));
		const FString SideFacing = BlockName(GetBlockTypeAt(Pos)) + TEXT(" ") + Property(Pos, TEXT("facing"));
		const bool bAgain = UseItemOnBlock(Pos, EItemType::Shears, East, FVector(-1.f, 0.f, 0.f));
		Set(Pos + East * 2, EBlockType::Pumpkin);
		const bool bTop = UseItemOnBlock(Pos + East * 2, EItemType::Shears, Up, FVector(0.9f, 0.2f, -0.4f));
		const FString TopFacing = Property(Pos + East * 2, TEXT("facing"));
		Set(Pos + East * 4, EBlockType::Pumpkin);
		const bool bStone = UseItemOnBlock(Pos + East * 4, EItemType::Stone, East, FVector(-1.f, 0.f, 0.f));
		const bool bAxe = UseItemOnBlock(Pos + East * 4, EItemType::WoodenAxe, East, FVector(-1.f, 0.f, 0.f));
		const bool bStill = GetBlockTypeAt(Pos + East * 4) == EBlockType::Pumpkin;
		Set(Pos + North * 3, EBlockType::Stone);
		const bool bPlaced = PlaceItemAt(Pos + North * 3 + Up, EItemType::CarvedPumpkin, Up, FVector(0.f, -1.f, -0.3f));
		Built.Add(Pos + North * 3 + Up);
		const FString PlacedFacing = Property(Pos + North * 3 + Up, TEXT("facing"));
		const TMap<EItemType, int32> Drops = NewDrops();
		Check(bSide && SideFacing == TEXT("CarvedPumpkin east") && !bAgain && bTop && TopFacing == TEXT("west") && !bStone && !bAxe && bStill
			&& bPlaced && PlacedFacing == TEXT("south") && Drops.Num() == 0,
			FString::Printf(TEXT("skare: bocno %s (CarvedPumpkin east), ponovno %s; odozgo uz pogled +X %s (west); kamen %s, sjekira %s; postavljena uz pogled -Y gleda %s (south); dropova %d (0, sjemenki nema)"),
				*SideFacing, bAgain ? TEXT("PONOVNO") : TEXT("nije meta"), *TopFacing, bStone ? TEXT("POTROSEN") : TEXT("nista"),
				bAxe ? TEXT("POTROSENA") : TEXT("nista"), *PlacedFacing, Drops.Num()));
		ClearAll();
	}

	// 5. Gljive: postavljeni blok zatvori stranice prema istom bloku, susjed takoder; stranica ostaje zatvorena
	//    kad susjed ode; prema drugoj vrsti gljive ostaje otvorena; model se mijenja sa stanjem
	{
		const FIntVector Pos = Base + North * 6;
		Set(Pos, EBlockType::Stone);
		const FIntVector A = Pos + Up;
		const FVector Look(0.f, 1.f, -0.3f);
		const bool bA = PlaceItemAt(A, EItemType::BrownMushroomBlock, Up, Look);
		Built.Add(A);
		const FString Alone = Sides(A);
		const uint16 ModelAlone = GetVisualKey(EBlockType::BrownMushroomBlock, GetBlockStateAt(A)).Model;
		const bool bB = PlaceItemAt(A + East, EItemType::BrownMushroomBlock, East, Look);
		Built.Add(A + East);
		const bool bC = PlaceItemAt(A + Up, EItemType::BrownMushroomBlock, Up, Look);
		Built.Add(A + Up);
		const bool bStem = PlaceItemAt(A - East, EItemType::MushroomStem, East * -1, Look);
		Built.Add(A - East);
		const FString Joined = Sides(A);
		const FString Neighbor = Sides(A + East);
		const FString Top = Sides(A + Up);
		const FString StemSides = Sides(A - East);
		const uint16 ModelJoined = GetVisualKey(EBlockType::BrownMushroomBlock, GetBlockStateAt(A)).Model;
		DestroyBlockAt(A + East, /*bDropItems=*/false);
		const FString AfterRemove = Sides(A);
		// Zastavice: north east south west up down
		Check(bA && bB && bC && bStem && Alone == TEXT("111111") && Joined == TEXT("101101") && Neighbor == TEXT("111011")
			&& Top == TEXT("111110") && StemSides == TEXT("111111") && AfterRemove == TEXT("101101") && ModelAlone != ModelJoined,
			FString::Printf(TEXT("gljive (n e s w u d): sama %s (111111); uz gljivu istok i iznad, stabljiku zapad %s (101101), istocna %s (111011), gornja %s (111110), stabljika %s (111111); istocna razbijena -> %s (101101, ostaje); model %s"),
				*Alone, *Joined, *Neighbor, *Top, *StemSides, *AfterRemove, ModelAlone != ModelJoined ? TEXT("prati stanje") : TEXT("ISTI")));
		NewDrops();
		ClearAll();
	}

	// 6. Korijenje mangrove: rubna ploha nestane uz isto korijenje i uz punu neprozirnu kocku, ostaje uz staklo i
	//    lisce; vrati se kad kocka ode. Svjetlo prolazi, oslonac je cvrst
	{
		const FIntVector Pos = Base + North * 9;
		Set(Pos, EBlockType::Stone);
		const FIntVector A = Pos + Up;
		const FVector Look(0.f, 1.f, -0.3f);
		const bool bA = PlaceItemAt(A, EItemType::MangroveRoots, Up, Look);
		Built.Add(A);
		const FString Alone = Sides(A);
		const bool bB = PlaceItemAt(A + East, EItemType::MangroveRoots, East, Look);
		Built.Add(A + East);
		Set(A - East, EBlockType::Glass);
		Set(A + North, EBlockType::OakLeaves, Registry->GetBlockDefinition(EBlockType::OakLeaves)->WithStatePropertyValue(0, TEXT("persistent"), TEXT("true")));
		Set(A + Up, EBlockType::Stone);
		const FString Joined = Sides(A);
		const FString Neighbor = Sides(A + East);
		DestroyBlockAt(A + Up, /*bDropItems=*/false);
		const FString Uncovered = Sides(A);
		const bool bSturdy = IsFaceSturdy(A, Up);
		Check(bA && bB && Alone == TEXT("111110") && Joined == TEXT("101100") && Neighbor == TEXT("111011") && Uncovered == TEXT("101110") && bSturdy,
			FString::Printf(TEXT("korijenje (n e s w u d): samo na kamenu %s (111110); uz korijenje istok, staklo zapad, lisce sjever, kamen iznad %s (101100); istocno %s (111011); kamen iznad razbijen %s (101110); gornja stranica cvrsta %s"),
				*Alone, *Joined, *Neighbor, *Uncovered, bSturdy ? TEXT("da") : TEXT("NE")));
		NewDrops();
		ClearAll();
	}

	// 7. Brasno na mahovini: VegetationPatchFeature na ravnom kamenu. Stupaca u prosjeku 28 (radijus 2 ili 3 po osi,
	//    bez kutova, rubni s 0.75), vegetacija na 0.6 stupaca po tezinama 4/7/25/50/10; nikad u kutu ni dalje od 3.
	//    Daske nisu u oznaci moss_replaceable; mahovina pod blokom nije meta
	{
		const FIntVector Center = Base + North * 14;
		const auto Floor = [&](EBlockType Ground)
		{
			for (int32 X = -4; X <= 4; X++)
			{
				for (int32 Y = -4; Y <= 4; Y++)
				{
					Set(Center + FIntVector(X, Y, 0), Ground);
				}
			}
		};
		const auto RunTrials = [&](EBlockType MossType, EBlockType Ground, int32 Trials, TMap<EBlockType, int32>& Plants, int32& Columns, int32& Outside, int32& Particles)
		{
			Columns = Outside = Particles = 0;
			EnsureParticleComponents();
			for (int32 Trial = 0; Trial < Trials; Trial++)
			{
				Floor(Ground);
				Set(Center, MossType);
				for (TArray<FBlockParticle>& List : BlockParticles)
				{
					List.Reset();
				}
				ApplyBoneMeal(Center);
				Particles += BlockParticles[2].Num();
				for (int32 X = -4; X <= 4; X++)
				{
					for (int32 Y = -4; Y <= 4; Y++)
					{
						const FIntVector Pos = Center + FIntVector(X, Y, 0);
						const bool bMoss = GetBlockTypeAt(Pos) == MossType;
						const bool bInside = FMath::Abs(X) <= 3 && FMath::Abs(Y) <= 3 && !(FMath::Abs(X) == 3 && FMath::Abs(Y) == 3);
						Columns += bMoss ? 1 : 0;
						Outside += bMoss && !bInside ? 1 : 0;
						const EBlockType Above = GetBlockTypeAt(Pos + Up);
						if (Above != EBlockType::Air)
						{
							Plants.FindOrAdd(Above)++;
							Outside += bMoss ? 0 : 1;
						}
					}
				}
				ClearAll();
			}
		};

		constexpr int32 Trials = 150;
		TMap<EBlockType, int32> Plants;
		int32 Columns = 0, Outside = 0, Particles = 0;
		RunTrials(EBlockType::MossBlock, EBlockType::Stone, Trials, Plants, Columns, Outside, Particles);
		int32 Vegetation = 0;
		for (const TPair<EBlockType, int32>& Pair : Plants)
		{
			Vegetation += Pair.Value;
		}
		const float AverageColumns = (float)Columns / Trials;
		const float Share = (float)Vegetation / FMath::Max(Columns, 1);
		const auto PlantShare = [&](EBlockType Type) { return (float)Plants.FindRef(Type) / FMath::Max(Vegetation, 1); };
		const bool bWeights = FMath::Abs(PlantShare(EBlockType::ShortGrass) - 50.f / 96.f) < 0.04f
			&& FMath::Abs(PlantShare(EBlockType::MossCarpet) - 25.f / 96.f) < 0.04f
			&& FMath::Abs(PlantShare(EBlockType::TallGrass) - 10.f / 96.f) < 0.03f
			&& FMath::Abs(PlantShare(EBlockType::Azalea) - 7.f / 96.f) < 0.025f
			&& FMath::Abs(PlantShare(EBlockType::FloweringAzalea) - 4.f / 96.f) < 0.02f && Plants.Num() == 5;
		Check(FMath::Abs(AverageColumns - 28.f) < 1.5f && FMath::Abs(Share - 0.6f) < 0.03f && bWeights && Outside == 0 && Particles == Trials * 45,
			FString::Printf(TEXT("mahovina x%d: stupaca %.2f (28.00), vegetacija %.3f (0.600): niska trava %.3f (0.521), tepih %.3f (0.260), visoka trava %.3f (0.104), azaleja %.3f (0.073), cvjetna %.3f (0.042); izvan kvadra ili bez podloge %d (0); iskri %d (%d)"),
				Trials, AverageColumns, Share, PlantShare(EBlockType::ShortGrass), PlantShare(EBlockType::MossCarpet), PlantShare(EBlockType::TallGrass),
				PlantShare(EBlockType::Azalea), PlantShare(EBlockType::FloweringAzalea), Outside, Particles, Trials * 45));

		// Blijeda mahovina: blijedi tepih (dio 6e, tezina 25 od 60), niska i visoka trava na 0.6 stupaca
		TMap<EBlockType, int32> PalePlants;
		int32 PaleColumns = 0, PaleOutside = 0, PaleParticles = 0;
		RunTrials(EBlockType::PaleMossBlock, EBlockType::Stone, 80, PalePlants, PaleColumns, PaleOutside, PaleParticles);
		int32 PaleVegetation = 0;
		for (const TPair<EBlockType, int32>& Pair : PalePlants)
		{
			PaleVegetation += Pair.Value;
		}
		const float PaleShare = (float)PaleVegetation / FMath::Max(PaleColumns, 1);
		const bool bPaleKinds = PalePlants.Num() == 3 && PalePlants.Contains(EBlockType::ShortGrass) && PalePlants.Contains(EBlockType::TallGrass)
			&& PalePlants.Contains(EBlockType::PaleMossCarpet);
		const float PaleCarpet = (float)PalePlants.FindRef(EBlockType::PaleMossCarpet) / FMath::Max(PaleVegetation, 1);
		Check(FMath::Abs(PaleShare - 0.6f) < 0.04f && FMath::Abs(PaleCarpet - 25.f / 60.f) < 0.05f && bPaleKinds && PaleOutside == 0,
			FString::Printf(TEXT("blijeda mahovina x80: stupaca %.2f, vegetacija %.3f (0.600), od toga blijedi tepih %.3f (0.417), vrsta %d (3: tepih, niska i visoka trava), izvan %d (0)"),
				(float)PaleColumns / 80, PaleShare, PaleCarpet, PalePlants.Num(), PaleOutside));

		// Daske se ne zamijene; mahovina pokrivena blokom nije meta; stepenica: stupac se spusti do 5 blokova
		TMap<EBlockType, int32> PlankPlants;
		int32 PlankColumns = 0, PlankOutside = 0, PlankParticles = 0;
		RunTrials(EBlockType::MossBlock, EBlockType::OakPlanks, 20, PlankPlants, PlankColumns, PlankOutside, PlankParticles);
		Set(Center, EBlockType::MossBlock);
		Set(Center + Up, EBlockType::Stone);
		const bool bCovered = ApplyBoneMeal(Center);
		ClearAll();
		Set(Center, EBlockType::MossBlock);
		Set(Center + East * 2 - Up * 3, EBlockType::Stone);
		BoneMealRandom.Initialize(1);
		bool bLowMoss = false;
		for (int32 Attempt = 0; Attempt < 40 && !bLowMoss; Attempt++)
		{
			// Biljka na mahovini bi je zatvorila (meta je samo mahovina sa zrakom iznad)
			for (const FIntVector& Cell : { Center + Up * 2, Center + Up })
			{
				SetBlockType(Cell.X, Cell.Y, Cell.Z, EBlockType::Air);
			}
			ApplyBoneMeal(Center);
			bLowMoss = GetBlockTypeAt(Center + East * 2 - Up * 3) == EBlockType::MossBlock;
		}
		ClearAll();
		Check(PlankColumns == 20 && !bCovered && bLowMoss,
			FString::Printf(TEXT("daske: mahovine %d u 20 pokusaja (20, samo srediste); pokrivena mahovina %s; kamen 3 bloka nize postao mahovina %s"),
				PlankColumns, bCovered ? TEXT("POTROSILA") : TEXT("nije meta"), bLowMoss ? TEXT("da") : TEXT("NE")));
	}

	NewDrops();
	UE_LOG(LogVoxelBlocks, Warning, TEXT("[PLANTBLOCK] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.5f;
}
