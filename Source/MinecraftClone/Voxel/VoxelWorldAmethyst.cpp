// Ametist i ukrasni blokovi (Docs/PLAN_AllBlocks.md, korak 9, dio 9c). Pupajuci ametist u nasumicnom ticku stvara
// pupoljke na susjednim stranicama (BuddingAmethystBlock); pupoljak i grozd stoje na cvrstoj stranici bloka iza sebe
// (pravila su u CanBlockSurvive i PlaceItemInCell). Smola, kapljicnjak i teska jezgra nemaju vlastitih pravila: grumen
// smole je MultifaceBlock kao lisaj. Ovdje je voxel.amethysttest.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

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

namespace
{
	// Direction.values() redom (BuddingAmethystBlock.DIRECTIONS): down, up, north, south, west, east
	const FIntVector GAmethystDirections[6] = {
		FIntVector(0, 0, -1), FIntVector(0, 0, 1), FIntVector(0, -1, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0), FIntVector(1, 0, 0)
	};

	// BuddingAmethystBlock.GROWTH_CHANCE: tick uspije kad je nextInt(5) == 0
	constexpr int32 GAmethystGrowthChance = 5;
}

void AVoxelWorld::TickBuddingAmethyst(const FIntVector& Pos)
{
	// BuddingAmethystBlock.randomTick: s 1/5 odabere jedan od sest smjerova. U zrak (canClusterGrowAtState; vode u
	// celijama igra nema) dode mali pupoljak, a pupoljak koji gleda u taj smjer naraste za stupanj: mali -> srednji ->
	// veliki -> grozd. Novi blok gleda u odabrani smjer (setBlockAndUpdate)
	if (BlockTickRandom.RandHelper(GAmethystGrowthChance) != 0)
	{
		return;
	}
	const FIntVector Direction = GAmethystDirections[BlockTickRandom.RandHelper(6)];
	const FIntVector Target = Pos + Direction;
	if (!IsValidZ(Target.Z))
	{
		return;
	}
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Registry)
	{
		return;
	}
	const EBlockType Current = GetBlockTypeAt(Target);
	EBlockType Grown = EBlockType::Air;
	if (Current == EBlockType::Air)
	{
		Grown = EBlockType::SmallAmethystBud;
	}
	else if (Current == EBlockType::SmallAmethystBud || Current == EBlockType::MediumAmethystBud || Current == EBlockType::LargeAmethystBud)
	{
		const FBlockDefinition* CurrentDef = Registry->GetBlockDefinition(Current);
		if (CurrentDef && CurrentDef->GetFacing(GetBlockStateAt(Target)) == Direction)
		{
			Grown = Current == EBlockType::SmallAmethystBud ? EBlockType::MediumAmethystBud
				: Current == EBlockType::MediumAmethystBud ? EBlockType::LargeAmethystBud
				: EBlockType::AmethystCluster;
		}
	}
	const FBlockDefinition* GrownDef = Grown != EBlockType::Air ? Registry->GetBlockDefinition(Grown) : nullptr;
	if (GrownDef)
	{
		SetBlockType(Target.X, Target.Y, Target.Z, Grown,
			GrownDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Direction)));
	}
}

/**
 * voxel.amethysttest - provjeri dio 9c ([AMETHYST] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelAmethystTestCmd(
	TEXT("voxel.amethysttest"),
	TEXT("Provjeri dio 9c: ametist (pupoljci, rast iz pupajuceg ametista, oslonac, plijen), smolu, kapljicnjak i tesku jezgru."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunAmethystTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunAmethystTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	if (!Player || !Registry || !Recipes)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[AMETHYST] test: nema igraca, registryja ili recepata"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[AMETHYST] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	const auto Describe = [this, Registry, BlockEnum](const FIntVector& Pos)
	{
		const EBlockType Type = GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
		FString Text = BlockEnum->GetNameStringByValue((int64)Type);
		if (Def && Def->Behavior == EBlockBehavior::AmethystCluster)
		{
			Text += TEXT(" facing=") + Def->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("facing"));
		}
		return Text;
	};
	TSet<AItemDrop*> Seen;
	for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
	{
		Seen.Add(*It);
	}
	const auto NewDrops = [this, &Seen]()
	{
		TMap<EItemType, int32> Counts;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			if (!Seen.Contains(*It))
			{
				Counts.FindOrAdd(It->ItemType)++;
				It->Destroy();
			}
		}
		FString Text;
		for (const TPair<EItemType, int32>& Pair : Counts)
		{
			Text += FString::Printf(TEXT("%s%s x%d"), Text.IsEmpty() ? TEXT("") : TEXT(","),
				*StaticEnum<EItemType>()->GetNameStringByValue((int64)Pair.Key), Pair.Value);
		}
		return Text.IsEmpty() ? FString(TEXT("nista")) : Text;
	};
	const EBlockType Buds[4] = { EBlockType::SmallAmethystBud, EBlockType::MediumAmethystBud, EBlockType::LargeAmethystBud, EBlockType::AmethystCluster };
	const FBlockDefinition* Cluster = Registry->GetBlockDefinition(EBlockType::AmethystCluster);
	const FBlockDefinition* Small = Registry->GetBlockDefinition(EBlockType::SmallAmethystBud);
	const FBlockDefinition* Clump = Registry->GetBlockDefinition(EBlockType::ResinClump);
	const FBlockDefinition* Core = Registry->GetBlockDefinition(EBlockType::HeavyCore);
	const FBlockDefinition* Budding = Registry->GetBlockDefinition(EBlockType::BuddingAmethyst);
	if (!Cluster || !Small || !Clump || !Core || !Budding)
	{
		Check(false, TEXT("podaci: blok dijela 9c ne postoji"));
		UE_LOG(LogVoxelBlocks, Log, TEXT("[AMETHYST] test GOTOVO: neuspjelih provjera %d -> FAIL"), Failures);
		return 0.f;
	}
	const auto FacingState = [Registry](EBlockType Type, const FIntVector& Direction)
	{
		return Registry->GetBlockDefinition(Type)->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Direction));
	};

	// 1. Podaci iz dumpa: pupoljci i grozd sa svjetlom 1, 2, 4 i 5 (AmethystClusterBlock, Blocks), sest smjerova, ne
	//    zaustavljaju svjetlo, cvrstoca 1.5 (rukom 2.25 s) i krampa; pupajuci ametist s nasumicnim tickom i alatom;
	//    grumen smole bez kolizije i svjetla, puca odmah; teska jezgra cvrstoca 10; predmeti i zvukovi
	{
		TArray<FString> Wrong;
		const auto Expect = [&Wrong](bool bOk, const TCHAR* What) { if (!bOk) { Wrong.Add(What); } };
		const int32 Lights[4] = { 1, 2, 4, 5 };
		for (int32 Index = 0; Index < 4; Index++)
		{
			const FBlockDefinition* Def = Registry->GetBlockDefinition(Buds[Index]);
			Expect(Def && Def->Behavior == EBlockBehavior::AmethystCluster && Def->GetNumStates() == 6
				&& Def->GetStateLightLevel(0) == Lights[Index] && !Def->bBlocksLight && !Def->bFullCube && Def->bHasCollision
				&& FMath::IsNearlyEqual(Def->TimeToDestroy, 2.25f) && Def->ToolClass == EToolClass::Pickaxe && !Def->bRequiresTool,
				*FString::Printf(TEXT("%s ponasanje, svjetlo, kopanje"), *BlockEnum->GetNameStringByValue((int64)Buds[Index])));
		}
		Expect(Budding->bRandomTicks && Budding->bRequiresTool && Budding->bFullCube, TEXT("BuddingAmethyst"));
		const FBlockDefinition* AmethystBlock = Registry->GetBlockDefinition(EBlockType::AmethystBlock);
		Expect(AmethystBlock && !AmethystBlock->bRandomTicks && AmethystBlock->bRequiresTool, TEXT("AmethystBlock"));
		Expect(Clump->Behavior == EBlockBehavior::Multiface && !Clump->bHasCollision && !Clump->bBlocksLight && Clump->GetStateLightLevel(0) == 0
			&& Clump->TimeToDestroy == 0.f && Clump->GetNumStates() == 64, TEXT("ResinClump"));
		Expect(FMath::IsNearlyEqual(Core->TimeToDestroy, 15.f) && !Core->bFullCube && Core->bHasCollision, TEXT("HeavyCore"));
		for (const EBlockType Type : { EBlockType::ResinBlock, EBlockType::ResinBricks, EBlockType::ResinBrickSlab, EBlockType::ResinBrickStairs,
			EBlockType::ResinBrickWall, EBlockType::ChiseledResinBricks, EBlockType::DripstoneBlock })
		{
			Expect(Registry->GetBlockDefinition(Type) != nullptr, *BlockEnum->GetNameStringByValue((int64)Type));
		}
		Expect(Registry->GetItemDefinition(EItemType::AmethystShard) && Registry->GetItemDefinition(EItemType::ResinBrick), TEXT("AmethystShard, ResinBrick"));
		Expect(Registry->GetRandomBlockSound(EBlockType::AmethystCluster, EBlockSoundEvent::Break) != nullptr
			&& Registry->GetRandomBlockSound(EBlockType::ResinClump, EBlockSoundEvent::Place) != nullptr
			&& Registry->GetRandomBlockSound(EBlockType::HeavyCore, EBlockSoundEvent::Hit) != nullptr, TEXT("zvukovi grozda, smole i jezgre"));
		Check(Wrong.Num() == 0, FString::Printf(TEXT("podaci: 4 pupoljka i grozd, pupajuci ametist, smola, kapljicnjak, teska jezgra; krivih %d%s%s"),
			Wrong.Num(), Wrong.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Wrong, TEXT(", "))));
	}

	// 2. Obris po smjeru (AmethystClusterBlock: Block.boxZ(sirina, visina) zakrenut za facing): mali pupoljak gore 8 x 3
	//    piksela na dnu, prema sjeveru uz juznu stranicu; grozd gore 10 x 7; teska jezgra 8 x 8 na dnu
	{
		const float Px = BlockSize / 16.f;
		const FBox SmallUp = GetBlockOutlineBox(EBlockType::SmallAmethystBud, FacingState(EBlockType::SmallAmethystBud, FIntVector(0, 0, 1)));
		const FBox SmallNorth = GetBlockOutlineBox(EBlockType::SmallAmethystBud, FacingState(EBlockType::SmallAmethystBud, FIntVector(0, -1, 0)));
		const FBox ClusterUp = GetBlockOutlineBox(EBlockType::AmethystCluster, FacingState(EBlockType::AmethystCluster, FIntVector(0, 0, 1)));
		const FBox CoreBox = GetBlockOutlineBox(EBlockType::HeavyCore, 0);
		const bool bSmallUp = SmallUp.Min.Equals(FVector(-4.f * Px, -4.f * Px, -50.f), 0.01f) && SmallUp.Max.Equals(FVector(4.f * Px, 4.f * Px, -50.f + 3.f * Px), 0.01f);
		const bool bSmallNorth = SmallNorth.Min.Equals(FVector(-4.f * Px, 50.f - 3.f * Px, -4.f * Px), 0.01f) && SmallNorth.Max.Equals(FVector(4.f * Px, 50.f, 4.f * Px), 0.01f);
		const bool bClusterUp = ClusterUp.Min.Equals(FVector(-5.f * Px, -5.f * Px, -50.f), 0.01f) && ClusterUp.Max.Equals(FVector(5.f * Px, 5.f * Px, -50.f + 7.f * Px), 0.01f);
		const bool bCore = CoreBox.Min.Equals(FVector(-4.f * Px, -4.f * Px, -50.f), 0.01f) && CoreBox.Max.Equals(FVector(4.f * Px, 4.f * Px, 0.f), 0.01f);
		Check(bSmallUp && bSmallNorth && bClusterUp && bCore,
			FString::Printf(TEXT("obris: mali gore %s, mali sjever %s, grozd gore %s, jezgra %s"),
				*SmallUp.ToString(), *SmallNorth.ToString(), *ClusterUp.ToString(), *CoreBox.ToString()));
	}

	// 3. Recepti iz jara: ametistni blok od 4 krhotine, zatamnjeno staklo (4 krhotine oko stakla, 2 komada), blok smole
	//    od 9 grumena i natrag, cigle smole od 4 cigle, isklesane od dvije ploce, cigla smole taljenjem grumena
	{
		const EItemType N = EItemType::None, S = EItemType::AmethystShard, R = EItemType::ResinClump, B = EItemType::ResinBrick;
		const auto Made = [Recipes](const TArray<EItemType>& Grid, int32 Size)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count)
				: FString(TEXT("nista"));
		};
		const FString Block = Made({ S, S, S, S }, 2);
		const FString Tinted = Made({ N, S, N, S, EItemType::Glass, S, N, S, N }, 3);
		const FString ResinBlock = Made({ R, R, R, R, R, R, R, R, R }, 3);
		const FString Clumps = Made({ EItemType::ResinBlock, N, N, N }, 2);
		const FString Bricks = Made({ B, B, B, B }, 2);
		const FString Chiseled = Made({ EItemType::ResinBrickSlab, N, EItemType::ResinBrickSlab, N }, 2);
		const FSmeltingRecipe* Smelt = Recipes->FindSmeltingRecipe(R);
		const bool bSmelt = Smelt && Smelt->Result.ItemType == B;
		Check(Block == TEXT("AmethystBlock x1") && Tinted == TEXT("TintedGlass x2") && ResinBlock == TEXT("ResinBlock x1") && Clumps == TEXT("ResinClump x9")
			&& Bricks == TEXT("ResinBricks x1") && Chiseled == TEXT("ChiseledResinBricks x1") && bSmelt,
			FString::Printf(TEXT("recepti: ametistni blok %s (AmethystBlock x1), zatamnjeno staklo %s (TintedGlass x2), blok smole %s (ResinBlock x1), grumeni %s (ResinClump x9), cigle %s (ResinBricks x1), isklesane %s (ChiseledResinBricks x1), taljenje grumena %s"),
				*Block, *Tinted, *ResinBlock, *Clumps, *Bricks, *Chiseled, bSmelt ? TEXT("ResinBrick") : TEXT("NISTA")));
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
			for (const FIntVector& Direction : GAmethystDirections)
			{
				Cells.Add(Pos + Direction);
			}
			Cells.Add(Pos);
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
	const FVector LookDown(0.3f, 0.f, -0.9f), LookUp(0.3f, 0.f, 0.9f), LookWest(-0.95f, 0.f, -0.2f);

	// 4. Postavljanje (getStateForPlacement: facing = kliknuta stranica): na vrh kamena gore, na istocni bok istok, pod
	//    strop dolje; na ogradu (gornja stranica nije cijela) i na lisce se ne postavlja
	{
		const FIntVector Floor = Base;
		Set(Floor, EBlockType::Stone);
		const bool bTop = PlaceItemAt(Floor + Up, EItemType::AmethystCluster, Up, LookDown);
		Built.Add(Floor + Up);
		const FString OnTop = Describe(Floor + Up);
		const FIntVector Wall = Base + North * 3 + Up * 2;
		Set(Wall, EBlockType::Stone);
		const bool bSide = PlaceItemAt(Wall + East, EItemType::SmallAmethystBud, East, LookWest);
		Built.Add(Wall + East);
		const FString OnSide = Describe(Wall + East);
		const FIntVector Ceiling = Base + North * 6 + Up * 3;
		Set(Ceiling, EBlockType::Stone);
		const bool bUnder = PlaceItemAt(Ceiling - Up, EItemType::LargeAmethystBud, Up * -1, LookUp);
		Built.Add(Ceiling - Up);
		const FString Under = Describe(Ceiling - Up);
		const FIntVector Fence = Base + North * 9;
		Set(Fence, EBlockType::OakFence);
		const bool bFence = PlaceItemAt(Fence + Up, EItemType::MediumAmethystBud, Up, LookDown);
		const FString OnFence = Describe(Fence + Up);
		const FIntVector Leaves = Base + North * 12;
		Set(Leaves, EBlockType::OakLeaves, Registry->GetBlockDefinition(EBlockType::OakLeaves)->WithStatePropertyValue(0, TEXT("persistent"), TEXT("true")));
		const bool bLeaves = PlaceItemAt(Leaves + Up, EItemType::AmethystCluster, Up, LookDown);
		const FString OnLeaves = Describe(Leaves + Up);
		Check(bTop && OnTop == TEXT("AmethystCluster facing=up") && bSide && OnSide == TEXT("SmallAmethystBud facing=east")
			&& bUnder && Under == TEXT("LargeAmethystBud facing=down") && !bFence && OnFence == TEXT("Air") && !bLeaves && OnLeaves == TEXT("Air"),
			FString::Printf(TEXT("postavljanje: na vrh %s (facing=up), na bok %s (facing=east), pod strop %s (facing=down), na ogradu %s (Air), na lisce %s (Air)"),
				*OnTop, *OnSide, *Under, *OnFence, *OnLeaves));
		ClearAll();
		NewDrops();
	}

	// 5. Otpadanje (updateShape: bez oslonca u smjeru facing.getOpposite() postaje zrak i ispusti plijen bez alata):
	//    grozd ispusti 2 krhotine, pupoljak nista; susjed sa strane ih ne dira
	{
		const FIntVector Floor = Base + North * 15;
		Set(Floor, EBlockType::Stone);
		Set(Floor + Up + East, EBlockType::Stone);
		PlaceItemAt(Floor + Up, EItemType::AmethystCluster, Up, LookDown);
		Built.Add(Floor + Up);
		const FIntVector Wall = Floor + North * 3 + Up * 2;
		Set(Wall, EBlockType::Stone);
		PlaceItemAt(Wall + East, EItemType::MediumAmethystBud, East, LookWest);
		Built.Add(Wall + East);
		NewDrops();
		DestroyBlockAt(Floor + Up + East, /*bDropItems=*/false);
		const FString AfterSide = Describe(Floor + Up);
		DestroyBlockAt(Floor, /*bDropItems=*/false);
		const FString AfterFloor = Describe(Floor + Up);
		const FString ClusterDrops = NewDrops();
		DestroyBlockAt(Wall, /*bDropItems=*/false);
		const FString AfterWall = Describe(Wall + East);
		const FString BudDrops = NewDrops();
		Check(AfterSide == TEXT("AmethystCluster facing=up") && AfterFloor == TEXT("Air") && ClusterDrops == TEXT("AmethystShard x2")
			&& AfterWall == TEXT("Air") && BudDrops == TEXT("nista"),
			FString::Printf(TEXT("otpadanje: bez bocnog susjeda %s (ostaje), bez poda %s uz drop %s (AmethystShard x2), bez zida %s uz drop %s (nista)"),
				*AfterSide, *AfterFloor, *ClusterDrops, *AfterWall, *BudDrops));
		ClearAll();
		NewDrops();
	}

	// 6. Rast (BuddingAmethystBlock.randomTick): tick uspije s 1/5 i odabere jedan od sest smjerova, pa svaki smjer dobije
	//    pupoljak s 1/30; novi pupoljak gleda od pupajuceg ametista
	{
		const FIntVector Center = Base + North * 20 + Up * 3;
		Set(Center, EBlockType::BuddingAmethyst);
		BlockTickRandom.Initialize(909);
		constexpr int32 Trials = 30000;
		int32 Grown = 0;
		int32 PerSide[6] = { 0, 0, 0, 0, 0, 0 };
		bool bFacingOk = true;
		for (int32 Trial = 0; Trial < Trials; Trial++)
		{
			TickBuddingAmethyst(Center);
			for (int32 Side = 0; Side < 6; Side++)
			{
				const FIntVector Pos = Center + GAmethystDirections[Side];
				const EBlockType Type = GetBlockTypeAt(Pos);
				if (Type != EBlockType::Air)
				{
					Grown++;
					PerSide[Side]++;
					bFacingOk &= Type == EBlockType::SmallAmethystBud && Small->GetFacing(GetBlockStateAt(Pos)) == GAmethystDirections[Side];
					SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
				}
			}
		}
		const float Rate = (float)Grown / Trials;
		int32 MinSide = Trials;
		int32 MaxSide = 0;
		for (const int32 Count : PerSide)
		{
			MinSide = FMath::Min(MinSide, Count);
			MaxSide = FMath::Max(MaxSide, Count);
		}
		Check(FMath::Abs(Rate - 0.2f) < 0.01f && MinSide > Trials / 30 * 0.85f && MaxSide < Trials / 30 * 1.15f && bFacingOk,
			FString::Printf(TEXT("rast: %d tickova, pupoljak u %.4f (0.2000), po smjeru %d..%d (oko %d), smjer pupoljka %s"),
				Trials, Rate, MinSide, MaxSide, Trials / 30, bFacingOk ? TEXT("od pupajuceg ametista") : TEXT("KRIV")));
		ClearAll();
	}

	// 7. Stupnjevi: pupoljak koji gleda od pupajuceg ametista raste mali -> srednji -> veliki -> grozd, grozd ostaje;
	//    pupoljak okrenut drukcije, kamen i grozd ne mijenjaju se. Nakon 1000 tickova svih sest strana su grozdovi
	{
		const FIntVector Center = Base + North * 24 + Up * 3;
		Set(Center, EBlockType::BuddingAmethyst);
		const FIntVector WrongSide = Center + GAmethystDirections[5];
		const FIntVector StoneSide = Center + GAmethystDirections[4];
		Set(WrongSide - FIntVector(0, 0, 1), EBlockType::Stone);
		Set(WrongSide, EBlockType::SmallAmethystBud, FacingState(EBlockType::SmallAmethystBud, FIntVector(0, 0, 1)));
		Set(StoneSide, EBlockType::Stone);
		BlockTickRandom.Initialize(910);
		TArray<FString> Sequence;
		const FIntVector Watched = Center + GAmethystDirections[1];
		FString Last = Describe(Watched);
		Sequence.Add(Last);
		for (int32 Tick = 0; Tick < 1000; Tick++)
		{
			TickBuddingAmethyst(Center);
			const FString Now = Describe(Watched);
			if (Now != Last)
			{
				Sequence.Add(Now);
				Last = Now;
			}
		}
		int32 Clusters = 0;
		for (int32 Side = 0; Side < 4; Side++)
		{
			Clusters += Describe(Center + GAmethystDirections[Side]) == FString(TEXT("AmethystCluster facing=")) + BlockFacing::NameFromDirection(GAmethystDirections[Side]) ? 1 : 0;
		}
		const FString Wrong = Describe(WrongSide);
		const FString StoneText = Describe(StoneSide);
		const FString Expected = TEXT("Air > SmallAmethystBud facing=up > MediumAmethystBud facing=up > LargeAmethystBud facing=up > AmethystCluster facing=up");
		Check(FString::Join(Sequence, TEXT(" > ")) == Expected && Clusters == 4 && Wrong == TEXT("SmallAmethystBud facing=up") && StoneText == TEXT("Stone"),
			FString::Printf(TEXT("stupnjevi: iznad %s; grozdova na slobodnim stranama %d (4), krivo okrenut %s (ostaje), kamen %s"),
				*FString::Join(Sequence, TEXT(" > ")), Clusters, *Wrong, *StoneText));
		ClearAll();
	}

	// 8. Plijen (tablice iz jara): grozd krampom 4 krhotine (oznaka cluster_max_harvestables), rukom i sjekirom 2, pupoljci
	//    i pupajuci ametist nista (samo Silk Touch); ametistni blok krampom sebe; grumen smole po komad za svaku stranicu;
	//    teska jezgra i blok smole sebe
	{
		FRandomStream Random(9);
		const auto DropText = [this, &Random](EBlockType Type, uint16 State, EItemType Tool)
		{
			TArray<FLootDrop> Out;
			GetBlockDrops(Type, State, Tool, Out, &Random);
			FString Text;
			for (const FLootDrop& Drop : Out)
			{
				Text += FString::Printf(TEXT("%s%s x%d"), Text.IsEmpty() ? TEXT("") : TEXT(","),
					*StaticEnum<EItemType>()->GetNameStringByValue((int64)Drop.Item), Drop.Count);
			}
			return Text.IsEmpty() ? FString(TEXT("nista")) : Text;
		};
		const FString Pick = DropText(EBlockType::AmethystCluster, 0, EItemType::IronPickaxe);
		const FString Wooden = DropText(EBlockType::AmethystCluster, 0, EItemType::WoodenPickaxe);
		const FString Hand = DropText(EBlockType::AmethystCluster, 0, EItemType::None);
		const FString Axe = DropText(EBlockType::AmethystCluster, 0, EItemType::DiamondAxe);
		FString BudsText;
		for (int32 Index = 0; Index < 3; Index++)
		{
			BudsText += (Index ? TEXT(",") : TEXT("")) + DropText(Buds[Index], 0, EItemType::DiamondPickaxe);
		}
		const FString BuddingDrop = DropText(EBlockType::BuddingAmethyst, 0, EItemType::DiamondPickaxe);
		const FString BlockDrop = DropText(EBlockType::AmethystBlock, 0, EItemType::WoodenPickaxe);
		uint16 ThreeFaces = Clump->WithStatePropertyValue(0, TEXT("down"), TEXT("true"));
		ThreeFaces = Clump->WithStatePropertyValue(ThreeFaces, TEXT("north"), TEXT("true"));
		ThreeFaces = Clump->WithStatePropertyValue(ThreeFaces, TEXT("east"), TEXT("true"));
		const FString ClumpDrop = DropText(EBlockType::ResinClump, ThreeFaces, EItemType::None);
		const FString CoreDrop = DropText(EBlockType::HeavyCore, 0, EItemType::None);
		const FString ResinDrop = DropText(EBlockType::ResinBlock, 0, EItemType::None);
		Check(Pick == TEXT("AmethystShard x4") && Wooden == TEXT("AmethystShard x4") && Hand == TEXT("AmethystShard x2") && Axe == TEXT("AmethystShard x2")
			&& BudsText == TEXT("nista,nista,nista") && BuddingDrop == TEXT("nista") && BlockDrop == TEXT("AmethystBlock x1")
			&& ClumpDrop == TEXT("ResinClump x3") && CoreDrop == TEXT("HeavyCore x1") && ResinDrop == TEXT("ResinBlock x1"),
			FString::Printf(TEXT("plijen: grozd zeljeznom krampom %s, drvenom %s (x4), rukom %s, sjekirom %s (x2); pupoljci %s; pupajuci %s; blok %s; grumen s tri stranice %s (x3); jezgra %s; blok smole %s"),
				*Pick, *Wooden, *Hand, *Axe, *BudsText, *BuddingDrop, *BlockDrop, *ClumpDrop, *CoreDrop, *ResinDrop));
	}

	// 9. Svjetlo: grozd 5 u svojoj celiji, 4 do nje; grumen smole i pupoljak propustaju svjetlo baklje
	{
		const FIntVector Floor = Base + North * 28;
		Set(Floor, EBlockType::Stone);
		PlaceItemAt(Floor + Up, EItemType::AmethystCluster, Up, LookDown);
		Built.Add(Floor + Up);
		const int32 InCell = GetBlockLightAt(Floor + Up);
		const int32 Above = GetBlockLightAt(Floor + Up * 2);

		const FIntVector TorchFloor = Base + North * 32;
		Set(TorchFloor, EBlockType::Stone);
		Set(TorchFloor + East, EBlockType::Stone);
		Set(TorchFloor + East * 2, EBlockType::Stone);
		Set(TorchFloor + Up, EBlockType::Torch);
		PlaceItemAt(TorchFloor + East + Up, EItemType::ResinClump, Up, LookDown);
		Built.Add(TorchFloor + East + Up);
		const FString ClumpCell = Describe(TorchFloor + East + Up);
		const int32 PastClump = GetBlockLightAt(TorchFloor + East * 2 + Up);
		Check(InCell == 5 && Above == 4 && ClumpCell == TEXT("ResinClump") && PastClump == 12,
			FString::Printf(TEXT("svjetlo: grozd %d (5), iznad %d (4); baklja kroz %s dva bloka dalje %d (12)"), InCell, Above, *ClumpCell, PastClump));
		ClearAll();
		NewDrops();
	}

	// 10. Grumen smole (MultifaceBlock): na stranicu zida, drugi klik istim predmetom doda stranicu; brasno ga ne siri
	//     (MultifaceBlock nije BonemealableBlock); bez zida otpada i ispusti po komad za stranicu. Teska jezgra stoji
	//     na zraku (nema uvjeta opstanka) i ima koliziju 8 x 8 piksela (kutije kolizije su u blokovima)
	{
		const FIntVector Wall = Base + North * 36 + Up * 2;
		Set(Wall, EBlockType::Stone);
		Set(Wall + East - Up, EBlockType::Stone);
		const FIntVector Pos = Wall + East;
		const bool bFirst = PlaceItemAt(Pos, EItemType::ResinClump, East, LookWest);
		Built.Add(Pos);
		const bool bSecond = PlaceItemAt(Pos, EItemType::ResinClump, Up, LookDown);
		const uint16 Faces = GetBlockStateAt(Pos);
		const bool bWest = Clump->GetStatePropertyValue(Faces, TEXT("west")) == TEXT("true");
		const bool bDown = Clump->GetStatePropertyValue(Faces, TEXT("down")) == TEXT("true");
		const bool bBoneMeal = ApplyBoneMeal(Pos);
		const uint16 AfterMeal = GetBlockStateAt(Pos);
		NewDrops();
		DestroyBlockAt(Wall, /*bDropItems=*/false);
		const FString AfterWall = Describe(Pos);
		const bool bStillDown = GetBlockTypeAt(Pos) == EBlockType::ResinClump && Clump->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("west")) == TEXT("false");
		DestroyBlockAt(Wall + East - Up, /*bDropItems=*/false);
		const FString AfterFloor = Describe(Pos);
		const FString ClumpDrops = NewDrops();

		const FIntVector CorePos = Base + North * 40 + Up * 4;
		Set(CorePos, EBlockType::HeavyCore);
		TArray<FBox> Boxes;
		GetCellCollisionBoxes(CorePos, Boxes);
		const FBox CoreBox = Boxes.Num() == 1 ? Boxes[0] : FBox(ForceInit);
		const bool bCoreSurvives = CanBlockSurvive(EBlockType::HeavyCore, 0, CorePos);
		Check(bFirst && bSecond && bWest && bDown && !bBoneMeal && AfterMeal == Faces && AfterWall == TEXT("ResinClump") && bStillDown
			&& AfterFloor == TEXT("Air") && ClumpDrops == TEXT("ResinClump x1") && bCoreSurvives && FMath::IsNearlyEqual(CoreBox.GetSize().X, 0.5f, 0.001f)
			&& FMath::IsNearlyEqual(CoreBox.GetSize().Z, 0.5f, 0.001f),
			FString::Printf(TEXT("grumen smole: zid %s, pod %s (west=%s down=%s), brasno %s (ne), bez zida %s, bez poda %s uz drop %s (ResinClump x1); teska jezgra u zraku %s, kolizija %s"),
				bFirst ? TEXT("da") : TEXT("ne"), bSecond ? TEXT("da") : TEXT("ne"), bWest ? TEXT("true") : TEXT("false"), bDown ? TEXT("true") : TEXT("false"),
				bBoneMeal ? TEXT("da") : TEXT("ne"), *AfterWall, *AfterFloor, *ClumpDrops, bCoreSurvives ? TEXT("stoji") : TEXT("otpada"), *CoreBox.ToString()));
		ClearAll();
		NewDrops();
	}

	UE_LOG(LogVoxelBlocks, Log, TEXT("[AMETHYST] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.f;
}
