// Svjetla (Docs/PLAN_AllBlocks.md, korak 8): fenjer (LanternBlock) i svjetiljka od bundeve. Fenjer stoji na
// sredini gornje stranice bloka ispod ili visi sa sredine donje stranice bloka iznad; pravila su u
// CanBlockSurvive i PlaceItemInCell, a svjetlo nosi postojece svjetlo blokova. Ovdje je voxel.lanterntest.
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

/**
 * voxel.lanterntest - provjeri korak 8 ([LANTERN] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelLanternTestCmd(
	TEXT("voxel.lanterntest"),
	TEXT("Provjeri korak 8: fenjer (stojeci i viseci, oslonac, otpadanje), svjetiljku od bundeve, svjetlo i recepte."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunLanternTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunLanternTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	if (!Player || !Registry || !Recipes)
	{
		UE_LOG(LogVoxelWorld, Warning, TEXT("[LANTERN] test: nema igraca, registryja ili recepata"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelWorld, Log, TEXT("[LANTERN] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	const auto Describe = [this, Registry, BlockEnum](const FIntVector& Pos)
	{
		const EBlockType Type = GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
		FString Text = BlockEnum->GetNameStringByValue((int64)Type);
		if (Def && Def->Behavior == EBlockBehavior::Lantern)
		{
			Text += TEXT(" hanging=") + Def->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("hanging"));
		}
		else if (Def && Def->Behavior == EBlockBehavior::Facing)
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
		FString Text;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			if (!Seen.Contains(*It))
			{
				Text += (Text.IsEmpty() ? TEXT("") : TEXT(",")) + StaticEnum<EItemType>()->GetNameStringByValue((int64)It->ItemType);
				It->Destroy();
			}
		}
		return Text.IsEmpty() ? FString(TEXT("nista")) : Text;
	};
	const FBlockDefinition* Lantern = Registry->GetBlockDefinition(EBlockType::Lantern);
	const FBlockDefinition* Jack = Registry->GetBlockDefinition(EBlockType::JackOLantern);
	if (!Lantern || !Jack)
	{
		Check(false, TEXT("podaci: Lantern ili JackOLantern ne postoji"));
		UE_LOG(LogVoxelWorld, Log, TEXT("[LANTERN] test GOTOVO: neuspjelih provjera %d -> FAIL"), Failures);
		return 0.f;
	}
	const uint16 Standing = Lantern->WithStatePropertyValue(0, TEXT("hanging"), TEXT("false"));
	const uint16 Hanging = Lantern->WithStatePropertyValue(0, TEXT("hanging"), TEXT("true"));

	// 1. Podaci iz dumpa: fenjer svjetlo 15 u oba stanja, nije puna kocka i ne zaustavlja svjetlo, cvrstoca 3.5
	//    (rukom 5.25 s), krampa; svjetiljka od bundeve svjetlo 15, puna kocka, smjer kao izrezbarena bundeva;
	//    zvucna grupa fenjera, grumen zeljeza
	{
		TArray<FString> Wrong;
		const auto Expect = [&Wrong](bool bOk, const TCHAR* What) { if (!bOk) { Wrong.Add(What); } };
		Expect(Lantern->Behavior == EBlockBehavior::Lantern && Lantern->GetNumStates() == 2, TEXT("Lantern ponasanje i stanja"));
		Expect(Lantern->GetStateLightLevel(Standing) == 15 && Lantern->GetStateLightLevel(Hanging) == 15, TEXT("Lantern svjetlo"));
		Expect(!Lantern->bFullCube && !Lantern->bBlocksLight && Lantern->bHasCollision && !Lantern->bSturdy, TEXT("Lantern oblik"));
		Expect(FMath::IsNearlyEqual(Lantern->TimeToDestroy, 5.25f) && Lantern->ToolClass == EToolClass::Pickaxe && !Lantern->bRequiresTool,
			TEXT("Lantern kopanje"));
		Expect(Lantern->ModelIndexByName.Contains(TEXT("lantern_hanging")), TEXT("Lantern model lantern_hanging"));
		Expect(Jack->Behavior == EBlockBehavior::Facing && Jack->GetNumStates() == 4 && Jack->GetStateLightLevel(0) == 15 && Jack->bFullCube
			&& Jack->bBlocksLight && FMath::IsNearlyEqual(Jack->TimeToDestroy, 1.5f), TEXT("JackOLantern"));
		Expect(Registry->GetItemDefinition(EItemType::IronNugget) != nullptr, TEXT("IronNugget"));
		Expect(Registry->GetRandomBlockSound(EBlockType::Lantern, EBlockSoundEvent::Place) != nullptr, TEXT("zvuk postavljanja fenjera"));
		Check(Wrong.Num() == 0, FString::Printf(TEXT("podaci: fenjer i svjetiljka od bundeve, grumen zeljeza, zvuk; krivih %d%s%s"),
			Wrong.Num(), Wrong.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Wrong, TEXT(", "))));
	}

	// 2. Obris i kolizija po stanju (LanternBlock.SHAPE_STANDING = column(6, 0, 7) + column(4, 7, 9), viseci pomaknut
	//    za piksel gore)
	{
		const FBox StandingOutline = GetBlockOutlineBox(EBlockType::Lantern, Standing);
		const FBox HangingOutline = GetBlockOutlineBox(EBlockType::Lantern, Hanging);
		const float Px = BlockSize / 16.f;
		const bool bStanding = StandingOutline.Min.Equals(FVector(-3.f * Px, -3.f * Px, -50.f), 0.01f)
			&& StandingOutline.Max.Equals(FVector(3.f * Px, 3.f * Px, -50.f + 9.f * Px), 0.01f);
		const bool bHanging = HangingOutline.Min.Equals(FVector(-3.f * Px, -3.f * Px, -50.f + Px), 0.01f)
			&& HangingOutline.Max.Equals(FVector(3.f * Px, 3.f * Px, -50.f + 10.f * Px), 0.01f);
		Check(bStanding && bHanging, FString::Printf(TEXT("obris: stojeci Z %.2f..%.2f (-50..6.25), viseci Z %.2f..%.2f (-43.75..12.5), sirina %.2f (37.5)"),
			StandingOutline.Min.Z, StandingOutline.Max.Z, HangingOutline.Min.Z, HangingOutline.Max.Z, StandingOutline.GetSize().X));
	}

	// 3. Recepti: fenjer od osam grumena oko baklje, svjetiljka od izrezbarene bundeve iznad baklje, grumen iz poluge i
	//    natrag, lanac (prvi put ima recept), taljenje zeljeznog alata u grumen
	{
		const EItemType N = EItemType::None, G = EItemType::IronNugget;
		const auto Made = [Recipes](const TArray<EItemType>& Grid, int32 Size)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count)
				: FString(TEXT("nista"));
		};
		const FString LanternRecipe = Made({ G, G, G, G, EItemType::Torch, G, G, G, G }, 3);
		const FString JackRecipe = Made({ EItemType::CarvedPumpkin, N, EItemType::Torch, N }, 2);
		const FString Nugget = Made({ EItemType::IronIngot, N, N, N }, 2);
		const FString Ingot = Made({ G, G, G, G, G, G, G, G, G }, 3);
		const FString Chain = Made({ N, G, N, N, EItemType::IronIngot, N, N, G, N }, 3);
		const FSmeltingRecipe* Smelt = Recipes->FindSmeltingRecipe(EItemType::IronPickaxe);
		const FSmeltingRecipe* Blast = Recipes->FindSmeltingRecipe(EItemType::IronSword, ECookingRecipeType::Blasting);
		const bool bSmelt = Smelt && Smelt->Result.ItemType == G && Blast && Blast->Result.ItemType == G;
		Check(LanternRecipe == TEXT("Lantern x1") && JackRecipe == TEXT("JackOLantern x1") && Nugget == TEXT("IronNugget x9")
			&& Ingot == TEXT("IronIngot x1") && Chain == TEXT("IronChain x1") && bSmelt,
			FString::Printf(TEXT("recepti: fenjer %s (Lantern x1), svjetiljka %s (JackOLantern x1), poluga %s (IronNugget x9), 9 grumena %s (IronIngot x1), lanac %s (IronChain x1), krampa i mac u peci %s"),
				*LanternRecipe, *JackRecipe, *Nugget, *Ingot, *Chain, bSmelt ? TEXT("grumen") : TEXT("NISTA")));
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
			for (int32 DZ = -2; DZ <= 2; DZ++)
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
	const FVector LookDown(0.3f, 0.f, -0.9f), LookUp(0.3f, 0.f, 0.9f), LookFlat(0.95f, 0.f, -0.2f);

	// 4. Postavljanje (LanternBlock.getStateForPlacement): klik na vrh kamena stoji, klik na dno stropa visi; klik na bok
	//    bloka uz pogled malo dolje proba prvo stojeci (nema poda), pa viseci; u zraku bez oslonca se ne postavlja
	{
		const FIntVector Floor = Base;
		Set(Floor, EBlockType::Stone);
		const bool bFloor = PlaceItemAt(Floor + Up, EItemType::Lantern, Up, LookDown);
		Built.Add(Floor + Up);
		const FString OnFloor = Describe(Floor + Up);

		const FIntVector Ceiling = Base + North * 3 + Up * 3;
		Set(Ceiling, EBlockType::Stone);
		const bool bCeiling = PlaceItemAt(Ceiling - Up, EItemType::Lantern, Up * -1, LookUp);
		Built.Add(Ceiling - Up);
		const FString UnderCeiling = Describe(Ceiling - Up);

		// Bok bloka: cilj je istocno od njega, iznad cilja strop, ispod zrak
		const FIntVector Side = Base + North * 6 + Up * 2;
		Set(Side, EBlockType::Stone);
		Set(Side + East + Up, EBlockType::Stone);
		const bool bSide = PlaceItemAt(Side + East, EItemType::Lantern, East, LookFlat * FVector(-1.f, 1.f, 1.f));
		Built.Add(Side + East);
		const FString BySide = Describe(Side + East);

		// Pod ispod cilja, a igrac gleda gore: stojeci kao drugi izbor
		const FIntVector LookUpFloor = Base + North * 9;
		Set(LookUpFloor, EBlockType::Stone);
		Set(LookUpFloor + Up - East, EBlockType::Stone);
		const bool bUpFallback = PlaceItemAt(LookUpFloor + Up, EItemType::Lantern, East, FVector(0.3f, 0.f, 0.9f));
		Built.Add(LookUpFloor + Up);
		const FString UpFallback = Describe(LookUpFloor + Up);

		// Bez oslonca gore i dolje
		const FIntVector Lone = Base + North * 12 + Up * 2;
		Set(Lone, EBlockType::Stone);
		const bool bLone = PlaceItemAt(Lone + East, EItemType::Lantern, East, LookFlat * FVector(-1.f, 1.f, 1.f));
		const FString LoneCell = Describe(Lone + East);
		Check(bFloor && OnFloor == TEXT("Lantern hanging=false") && bCeiling && UnderCeiling == TEXT("Lantern hanging=true")
			&& bSide && BySide == TEXT("Lantern hanging=true") && bUpFallback && UpFallback == TEXT("Lantern hanging=false")
			&& !bLone && LoneCell == TEXT("Air"),
			FString::Printf(TEXT("postavljanje: na pod %s (hanging=false), pod strop %s (hanging=true), bok bloka sa stropom %s (hanging=true), pogled gore s podom %s (hanging=false), bez oslonca %s (Air)"),
				*OnFloor, *UnderCeiling, *BySide, *UpFallback, *LoneCell));
		ClearAll();
		NewDrops();
	}

	// 5. Sredina stranice kao oslonac (Block.canSupportCenter): stoji na ogradi, visi o lancu i o ogradi; ne stoji na
	//    staklenoj ploci odozgo ni na fenjeru, ne visi ispod fenjera
	{
		const FIntVector A = Base + North * 15;
		Set(A, EBlockType::OakFence);
		const bool bOnFence = PlaceItemAt(A + Up, EItemType::Lantern, Up, LookDown);
		Built.Add(A + Up);
		const FString OnFence = Describe(A + Up);
		const FIntVector Chain = A + East * 3 + Up * 3;
		Set(Chain, EBlockType::IronChain);
		const bool bUnderChain = PlaceItemAt(Chain - Up, EItemType::Lantern, Up * -1, LookUp);
		Built.Add(Chain - Up);
		const FString UnderChain = Describe(Chain - Up);
		const bool bUnderLantern = PlaceItemAt(Chain - Up * 2, EItemType::Lantern, Up * -1, LookUp);
		Built.Add(Chain - Up * 2);
		const FString UnderLantern = Describe(Chain - Up * 2);
		const bool bOnLantern = PlaceItemAt(A + Up * 2, EItemType::Lantern, Up, LookDown);
		Built.Add(A + Up * 2);
		const FString OnLantern = Describe(A + Up * 2);
		Check(bOnFence && OnFence == TEXT("Lantern hanging=false") && bUnderChain && UnderChain == TEXT("Lantern hanging=true")
			&& !bUnderLantern && UnderLantern == TEXT("Air") && !bOnLantern && OnLantern == TEXT("Air"),
			FString::Printf(TEXT("sredina stranice: na ogradi %s (hanging=false), pod lancem %s (hanging=true), pod fenjerom %s (Air), na fenjeru %s (Air)"),
				*OnFence, *UnderChain, *UnderLantern, *OnLantern));
		ClearAll();
		NewDrops();

		// Oslonac po stanju iz dumpa: vodoravni lanac ne drzi, ploca drzi samo stranom koju pokriva
		const FBlockDefinition* ChainDef = Registry->GetBlockDefinition(EBlockType::IronChain);
		const FBlockDefinition* Slab = Registry->GetBlockDefinition(EBlockType::OakSlab);
		Set(A, EBlockType::IronChain, ChainDef->WithStatePropertyValue(0, TEXT("axis"), TEXT("x")));
		const bool bUnderFlatChain = CanBlockSurvive(EBlockType::Lantern, Hanging, A - Up);
		Set(A, EBlockType::OakSlab, Slab->WithStatePropertyValue(0, TEXT("type"), TEXT("bottom")));
		const bool bOnBottomSlab = CanBlockSurvive(EBlockType::Lantern, Standing, A + Up);
		const bool bUnderBottomSlab = CanBlockSurvive(EBlockType::Lantern, Hanging, A - Up);
		Set(A, EBlockType::OakSlab, Slab->WithStatePropertyValue(0, TEXT("type"), TEXT("top")));
		const bool bOnTopSlab = CanBlockSurvive(EBlockType::Lantern, Standing, A + Up);
		const bool bTorchOnTopSlab = CanBlockSurvive(EBlockType::Torch, 0, A + Up);
		// Ploca (dump "center"): donja drzi samo odozdo, gornja samo odozgo - stranica usred celije nije oslonac
		Check(!bUnderFlatChain && !bOnBottomSlab && bUnderBottomSlab && bOnTopSlab && bTorchOnTopSlab,
			FString::Printf(TEXT("oslonac po stanju: pod lancem axis=x %s (ne), na donjoj ploci %s (ne), pod donjom plocom %s (da), na gornjoj ploci %s (da), baklja na gornjoj ploci %s (da)"),
				bUnderFlatChain ? TEXT("da") : TEXT("ne"), bOnBottomSlab ? TEXT("da") : TEXT("ne"), bUnderBottomSlab ? TEXT("da") : TEXT("ne"),
				bOnTopSlab ? TEXT("da") : TEXT("ne"), bTorchOnTopSlab ? TEXT("da") : TEXT("ne")));
		ClearAll();
	}

	// 6. Otpadanje: bez oslonca fenjer ispadne kao predmet; susjed sa strane ga ne dira
	{
		const FIntVector Floor = Base + North * 18;
		Set(Floor, EBlockType::Stone);
		Set(Floor + Up + East, EBlockType::Stone);
		PlaceItemAt(Floor + Up, EItemType::Lantern, Up, LookDown);
		Built.Add(Floor + Up);
		const FIntVector Ceiling = Floor + East * 3 + Up * 3;
		Set(Ceiling, EBlockType::Stone);
		PlaceItemAt(Ceiling - Up, EItemType::Lantern, Up * -1, LookUp);
		Built.Add(Ceiling - Up);
		NewDrops();
		DestroyBlockAt(Floor + Up + East, /*bDropItems=*/false);
		const FString AfterSide = Describe(Floor + Up);
		DestroyBlockAt(Floor, /*bDropItems=*/false);
		const FString AfterFloor = Describe(Floor + Up);
		const FString FloorDrops = NewDrops();
		DestroyBlockAt(Ceiling, /*bDropItems=*/false);
		const FString AfterCeiling = Describe(Ceiling - Up);
		const FString CeilingDrops = NewDrops();
		Check(AfterSide == TEXT("Lantern hanging=false") && AfterFloor == TEXT("Air") && FloorDrops == TEXT("Lantern")
			&& AfterCeiling == TEXT("Air") && CeilingDrops == TEXT("Lantern"),
			FString::Printf(TEXT("otpadanje: bez bocnog susjeda %s (ostaje), bez poda %s uz drop %s, bez stropa %s uz drop %s (Lantern)"),
				*AfterSide, *AfterFloor, *FloorDrops, *AfterCeiling, *CeilingDrops));
		ClearAll();
		NewDrops();
	}

	// 7. Svjetlo: fenjer 15 u svojoj celiji, 14 do nje, kroz fenjer prolazi; svjetiljka od bundeve 15 i susjed 14
	//    (sama zaustavlja svjetlo); izrezbarena bundeva ne svijetli
	{
		const FIntVector Floor = Base + North * 21;
		Set(Floor, EBlockType::Stone);
		PlaceItemAt(Floor + Up, EItemType::Lantern, Up, LookDown);
		Built.Add(Floor + Up);
		const int32 InCell = GetBlockLightAt(Floor + Up);
		const int32 Above = GetBlockLightAt(Floor + Up * 2);
		const int32 Far = GetBlockLightAt(Floor + Up + East * 3);
		const FIntVector JackPos = Floor + East * 8 + Up;
		Set(JackPos - Up, EBlockType::Stone);
		const bool bJack = PlaceItemAt(JackPos, EItemType::JackOLantern, Up, FVector(0.f, -1.f, -0.3f));
		Built.Add(JackPos);
		const FString JackFacing = Describe(JackPos);
		const int32 JackCell = GetBlockLightAt(JackPos);
		const int32 JackSide = GetBlockLightAt(JackPos + East);
		const FIntVector CarvedPos = JackPos + East * 20;
		Set(CarvedPos, EBlockType::CarvedPumpkin);
		const int32 CarvedSide = GetBlockLightAt(CarvedPos + East);
		Check(InCell == 15 && Above == 14 && Far == 12 && bJack && JackFacing == TEXT("JackOLantern facing=south") && JackCell == 15 && JackSide == 14
			&& CarvedSide == 0,
			FString::Printf(TEXT("svjetlo: fenjer %d (15), iznad %d (14), 3 bloka dalje %d (12); svjetiljka %s (facing=south) %d (15), susjed %d (14); izrezbarena bundeva susjed %d (0)"),
				InCell, Above, Far, *JackFacing, JackCell, JackSide, CarvedSide));
		ClearAll();
		NewDrops();
	}

	// 8. Plijen: oba bloka ispustaju sebe (blocks/lantern i blocks/jack_o_lantern), fenjer i bez krampe
	{
		FRandomStream Random(8);
		const auto DropText = [this, &Random](EBlockType Type, EItemType Tool)
		{
			TArray<FLootDrop> Out;
			GetBlockDrops(Type, 0, Tool, Out, &Random);
			FString Text;
			for (const FLootDrop& Drop : Out)
			{
				Text += FString::Printf(TEXT("%s%s x%d"), Text.IsEmpty() ? TEXT("") : TEXT(","),
					*StaticEnum<EItemType>()->GetNameStringByValue((int64)Drop.Item), Drop.Count);
			}
			return Text.IsEmpty() ? FString(TEXT("nista")) : Text;
		};
		const FString Hand = DropText(EBlockType::Lantern, EItemType::None);
		const FString Pick = DropText(EBlockType::Lantern, EItemType::WoodenPickaxe);
		const FString JackDrop = DropText(EBlockType::JackOLantern, EItemType::None);
		Check(Hand == TEXT("Lantern x1") && Pick == TEXT("Lantern x1") && JackDrop == TEXT("JackOLantern x1"),
			FString::Printf(TEXT("plijen: fenjer rukom %s, krampom %s (Lantern x1), svjetiljka %s (JackOLantern x1)"), *Hand, *Pick, *JackDrop));
	}

	UE_LOG(LogVoxelWorld, Log, TEXT("[LANTERN] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.f;
}
