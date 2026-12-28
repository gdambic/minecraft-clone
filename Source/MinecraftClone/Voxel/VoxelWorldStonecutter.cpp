// Rezac kamena (Docs/PLAN_AllBlocks.md, dio 7c): voxel.stonecuttertest. Polja i pravila su u
// UInventoryComponent (StonecutterMenu), prozor je UStonecutterScreenWidget, a recepti
// "stonecutting" su u UCraftingRecipeRegistry.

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
#include "StonecutterScreenWidget.h"
#include "TimerManager.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

/**
 * voxel.stonecuttertest - provjeri rezac kamena ([STONECUTTER] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelStonecutterTestCmd(
	TEXT("voxel.stonecuttertest"),
	TEXT("Provjeri rezac kamena: podatke, recepte, polja, uzimanje rezultata, Shift+klik i prozor."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunStonecutterTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunStonecutterTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	UInventoryComponent* Inventory = Player ? Player->FindComponentByClass<UInventoryComponent>() : nullptr;
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(EBlockType::Stonecutter) : nullptr;
	if (!Player || !Registry || !Recipes || !Inventory || !Def)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[STONECUTTER] test: nema igraca, registryja, recepata, inventara ili definicije rezaca"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[STONECUTTER] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const auto Name = [](EItemType Item)
	{
		return StaticEnum<EItemType>()->GetNameStringByValue((int64)Item);
	};
	const auto Describe = [&Name](const FInventorySlot& Slot)
	{
		return Slot.IsEmpty() ? FString(TEXT("prazno")) : FString::Printf(TEXT("%s x%d"), *Name(Slot.ItemType), Slot.Quantity);
	};
	const auto RecipeNames = [Recipes, &Name](EItemType Input)
	{
		TArray<const FStonecutterRecipe*> List;
		Recipes->GetStonecutterRecipes(Input, List);
		TArray<FString> Out;
		for (const FStonecutterRecipe* Recipe : List)
		{
			Out.Add(FString::Printf(TEXT("%s x%d"), *Name(Recipe->Result.ItemType), Recipe->Result.Count));
		}
		return FString::Join(Out, TEXT(", "));
	};
	const int32 Input = UInventoryComponent::StonecutterInputIndex;
	const int32 Result = UInventoryComponent::StonecutterResultIndex;

	// 1. Podaci iz jara: StonecutterBlock (cvrstoca 3.5, krampa), cetiri smjera, obris 9 piksela, recept
	{
		const FBox Outline = GetBlockOutlineBox(EBlockType::Stonecutter, 0);
		const float Pixels = Outline.GetSize().Z / BlockSize * 16.f;
		Check(Def->Behavior == EBlockBehavior::Facing && Def->Interaction == EBlockInteraction::Stonecutter && Def->GetNumStates() == 4
			&& FMath::IsNearlyEqual(Def->TimeToDestroy, 5.25f) && Def->bRequiresTool && !Def->bFullCube && Def->ContainerSize == 0
			&& Def->BiomeTint == EBiomeTintType::None && FMath::IsNearlyEqual(Pixels, 9.f, 0.01f),
			FString::Printf(TEXT("rezac: stanja %d (4), kopanje %.2f s (5.25), trazi alat %s, polja %d (0), obris visok %.2f piksela (9), boja bioma %s"),
				Def->GetNumStates(), Def->TimeToDestroy, Def->bRequiresTool ? TEXT("da") : TEXT("ne"), Def->ContainerSize, Pixels,
				Def->BiomeTint == EBiomeTintType::None ? TEXT("nema") : TEXT("IMA")));

		const EItemType I = EItemType::IronIngot, S = EItemType::Stone, N = EItemType::None;
		const FCraftingRecipe* Made = Recipes->FindMatchingRecipe({ N, I, N, S, S, S, N, N, N }, 3);
		Check(Made && Made->Result.ItemType == EItemType::Stonecutter && Made->Result.Count == 1,
			FString::Printf(TEXT("recept: zeljezna poluga iznad tri kamena -> %s"), Made ? *Name(Made->Result.ItemType) : TEXT("nista")));

		TArray<FLootDrop> Drops;
		GetBlockDrops(EBlockType::Stonecutter, 0, EItemType::WoodenPickaxe, Drops);
		Check(Drops.Num() == 1 && Drops[0].Item == EItemType::Stonecutter && Drops[0].Count == 1,
			FString::Printf(TEXT("plijen drvenom krampom: %s"), Drops.Num() == 1 ? *Name(Drops[0].Item) : TEXT("nije jedan predmet")));
	}

	// 2. Recepti stonecutting iz jara: 199 od 254 ima predmete koje igra ima (131 u dijelu 7c, 64 bakrena u 9a, 4 smole u 9c); za ulaz poredani po id-u recepta
	{
		const FString Stone = RecipeNames(EItemType::Stone);
		const FString Expected = TEXT("ChiseledStoneBricks x1, StoneBrickSlab x2, StoneBrickStairs x1, StoneBrickWall x1, StoneBricks x1, StoneSlab x2, StoneStairs x1");
		Check(Recipes->GetAllStonecutterRecipes().Num() == 199 && Stone == Expected,
			FString::Printf(TEXT("recepata %d (199), za kamen: %s"), Recipes->GetAllStonecutterRecipes().Num(), *Stone));
		TArray<const FStonecutterRecipe*> Deepslate;
		Recipes->GetStonecutterRecipes(EItemType::CobbledDeepslate, Deepslate);
		Check(Deepslate.Num() == 16 && Deepslate[4]->Result.ItemType == EItemType::DeepslateBrickSlab && !Recipes->IsStonecutterInput(EItemType::Dirt),
			FString::Printf(TEXT("kaldrma dubokog skriljevca: %d recepata (16), peti %s (DeepslateBrickSlab); zemlja ulaz %s"),
				Deepslate.Num(), Deepslate.Num() > 4 ? *Name(Deepslate[4]->Result.ItemType) : TEXT("-"),
				Recipes->IsStonecutterInput(EItemType::Dirt) ? TEXT("DA") : TEXT("ne")));
	}

	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Pos(PlayerGrid.X + 2, PlayerGrid.Y + 2, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 8));

	// 3. Postavljanje: gleda prema igracu (getHorizontalDirection().getOpposite())
	{
		PlaceItemAt(Pos, EItemType::Stonecutter, FIntVector(0, 0, 1), FVector(0., -1., 0.));
		const FString Facing = GetBlockTypeAt(Pos) == EBlockType::Stonecutter ? Def->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("facing")) : TEXT("-");
		// Kolizija je obris (column 16, 0, 9): donja stranica puna, gornja nije
		const bool bBottom = IsCollisionFaceFull(Pos, FIntVector(0, 0, -1));
		const bool bTop = IsCollisionTopFaceFull(Pos);
		Check(Facing == TEXT("south") && bBottom && !bTop, FString::Printf(TEXT("pogled prema sjeveru: facing %s (south); kolizija pokriva dno %s, vrh %s (da, ne)"),
			*Facing, bBottom ? TEXT("da") : TEXT("ne"), bTop ? TEXT("da") : TEXT("ne")));
	}

	TArray<FInventorySlot> Saved;
	for (int32 Index = 0; Index < UInventoryComponent::TotalSlots; Index++)
	{
		Saved.Add(Inventory->GetSlot(Index));
		Inventory->SetSlot(Index, EItemType::None, 0);
	}
	const auto ClearInventory = [Inventory]()
	{
		for (int32 Index = 0; Index < UInventoryComponent::TotalSlots; Index++)
		{
			Inventory->SetSlot(Index, EItemType::None, 0);
		}
	};
	const auto Drop = [Inventory]()
	{
		if (Inventory->IsHoldingItem())
		{
			Inventory->ReturnHeldItem();
		}
	};

	// 4. Polja: odabir recepta, uzimanje rezultata trosi jedan predmet ulaza, zvuk jednom po ticku
	{
		Inventory->OpenStonecutter(this, Pos);
		Inventory->SetSlot(Input, EItemType::Stone, 10);
		const int32 SelectedBefore = Inventory->GetSelectedStonecutterRecipe();
		const bool bFirst = Inventory->SelectStonecutterRecipe(5);
		const bool bAgain = Inventory->SelectStonecutterRecipe(5);
		const FString Shown = Describe(Inventory->GetSlot(Result));
		Check(Inventory->GetOpenContainerSlotCount() == 2 && SelectedBefore == -1 && bFirst && !bAgain && Shown == TEXT("StoneSlab x2"),
			FString::Printf(TEXT("ulaz 10 kamena, odabir recepta 5: rezultat %s (StoneSlab x2), ponovni odabir %s"), *Shown,
				bAgain ? TEXT("DA") : TEXT("ne")));

		const int32 SoundsBefore = EventSoundsPlayed;
		Inventory->PickUpItem(Result);
		const FString Held1 = Describe(Inventory->GetHeldItem());
		const FString In1 = Describe(Inventory->GetSlot(Input));
		Inventory->PlaceItem(Result);
		const FString Held2 = Describe(Inventory->GetHeldItem());
		const int32 SameTickSounds = EventSoundsPlayed - SoundsBefore;
		StepBlockTick();
		Inventory->PlaceOne(Result);
		const FString Held3 = Describe(Inventory->GetHeldItem());
		Check(Held1 == TEXT("StoneSlab x2") && In1 == TEXT("Stone x9") && Held2 == TEXT("StoneSlab x4") && Held3 == TEXT("StoneSlab x6")
			&& Describe(Inventory->GetSlot(Input)) == TEXT("Stone x7") && Describe(Inventory->GetSlot(Result)) == TEXT("StoneSlab x2")
			&& SameTickSounds == 1 && EventSoundsPlayed - SoundsBefore == 2,
			FString::Printf(TEXT("uzimanje: ruka %s, %s, %s (2, 4, 6), ulaz %s (7), zvukova u istom ticku %d (1), nakon ticka %d (2)"),
				*Held1, *Held2, *Held3, *Describe(Inventory->GetSlot(Input)), SameTickSounds, EventSoundsPlayed - SoundsBefore));

		// Puna ruka druge vrste ne uzima; dvostruki klik ne skuplja iz rezultata
		Drop();
		Inventory->SetSlot(0, EItemType::Dirt, 1);
		Inventory->PickUpItem(0);
		const bool bOther = Inventory->PlaceItem(Result);
		Drop();
		Inventory->SetSlot(0, EItemType::None, 0);
		Inventory->SetSlot(1, EItemType::StoneSlab, 1);
		Inventory->PickUpItem(1);
		const int32 Collected = Inventory->CollectAll();
		Check(!bOther && Collected == 6 && Describe(Inventory->GetSlot(Result)) == TEXT("StoneSlab x2") && Describe(Inventory->GetSlot(Input)) == TEXT("Stone x7"),
			FString::Printf(TEXT("ruka sa zemljom uzela %s; dvostruki klik skupio %d (6 iz inventara, 0 iz rezultata), rezultat %s"),
				bOther ? TEXT("DA") : TEXT("ne"), Collected, *Describe(Inventory->GetSlot(Result))));
		Drop();
		ClearInventory();

		// Desni klik praznom rukom uzme polovicu, rezanje svejedno trosi jedan kamen, a rezultat se postavi iznova
		Inventory->PickUpHalf(Result);
		Check(Describe(Inventory->GetHeldItem()) == TEXT("StoneSlab x1") && Describe(Inventory->GetSlot(Input)) == TEXT("Stone x6")
			&& Describe(Inventory->GetSlot(Result)) == TEXT("StoneSlab x2"),
			FString::Printf(TEXT("desni klik: ruka %s (1), ulaz %s (6), rezultat %s (2)"), *Describe(Inventory->GetHeldItem()),
				*Describe(Inventory->GetSlot(Input)), *Describe(Inventory->GetSlot(Result))));
		Drop();
		ClearInventory();

		// Druga vrsta u ulazu brise odabir i rezultat; dodavanje iste vrste ih ne dira
		Inventory->SetSlot(Input, EItemType::Stone, 7);
		const int32 KeptSelection = Inventory->GetSelectedStonecutterRecipe();
		Inventory->SetSlot(Input, EItemType::Cobblestone, 7);
		Check(KeptSelection == 5 && Inventory->GetSelectedStonecutterRecipe() == -1 && Inventory->GetSlot(Result).IsEmpty(),
			FString::Printf(TEXT("ulaz 6 -> 7 kamena: odabir %d (5); kaldrma: odabir %d (-1), rezultat %s"),
				KeptSelection, Inventory->GetSelectedStonecutterRecipe(), *Describe(Inventory->GetSlot(Result))));
		Inventory->SetSlot(Input, EItemType::None, 0);
	}

	// 5. Shift+klik po StonecutterMenu.quickMoveStack
	{
		// Rezultat: reze cijeli ulaz u inventar od kraja (zadnje polje hotbara prvo)
		Inventory->SetSlot(Input, EItemType::Stone, 7);
		Inventory->SelectStonecutterRecipe(5);
		Inventory->QuickMove(Result);
		const FString Last = Describe(Inventory->GetSlot(UInventoryComponent::TotalSlots - 1));
		Check(Last == TEXT("StoneSlab x14") && Inventory->GetSlot(Input).IsEmpty() && Inventory->GetSlot(Result).IsEmpty()
			&& Inventory->GetSelectedStonecutterRecipe() == -1,
			FString::Printf(TEXT("Shift+klik na rezultat: zadnje polje hotbara %s (StoneSlab x14), ulaz %s, odabir %d (-1)"), *Last,
				*Describe(Inventory->GetSlot(Input)), Inventory->GetSelectedStonecutterRecipe()));
		ClearInventory();

		// Inventar: kamen ide u ulaz, zemlja iz glavnog dijela u hotbar; ulaz natrag u inventar od pocetka
		Inventory->SetSlot(3, EItemType::Stone, 5);
		Inventory->SetSlot(4, EItemType::Dirt, 5);
		Inventory->QuickMove(3);
		Inventory->QuickMove(4);
		const FString InputNow = Describe(Inventory->GetSlot(Input));
		const FString Hotbar = Describe(Inventory->GetSlot(UInventoryComponent::HotbarStartIndex));
		Inventory->QuickMove(Input);
		Check(InputNow == TEXT("Stone x5") && Hotbar == TEXT("Dirt x5") && Describe(Inventory->GetSlot(0)) == TEXT("Stone x5"),
			FString::Printf(TEXT("Shift+klik iz inventara: ulaz %s (Stone x5), zemlja u hotbar %s; iz ulaza u polje 0 %s"),
				*InputNow, *Hotbar, *Describe(Inventory->GetSlot(0))));
		ClearInventory();

		// Pun inventar: ostatak rezultata koji ne stane padne kraj igraca, pa rezanje staje
		for (int32 Index = 0; Index < UInventoryComponent::TotalSlots; Index++)
		{
			Inventory->SetSlot(Index, EItemType::Dirt, 64);
		}
		Inventory->SetSlot(UInventoryComponent::TotalSlots - 1, EItemType::StoneSlab, 63);
		Inventory->SetSlot(Input, EItemType::Stone, 3);
		Inventory->SelectStonecutterRecipe(5);
		TSet<AItemDrop*> Seen;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			Seen.Add(*It);
		}
		Inventory->QuickMove(Result);
		int32 Dropped = 0;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			if (!Seen.Contains(*It))
			{
				Dropped += It->ItemType == EItemType::StoneSlab ? 1 : 0;
				It->Destroy();
			}
		}
		Check(Describe(Inventory->GetSlot(UInventoryComponent::TotalSlots - 1)) == TEXT("StoneSlab x64") && Dropped == 1
			&& Describe(Inventory->GetSlot(Input)) == TEXT("Stone x2"),
			FString::Printf(TEXT("pun inventar: hrpa %s (64), palo %d (1), ulaz %s (Stone x2)"),
				*Describe(Inventory->GetSlot(UInventoryComponent::TotalSlots - 1)), Dropped, *Describe(Inventory->GetSlot(Input))));
		ClearInventory();

		// Zatvaranje: rezultat nestaje, ulaz se vraca u inventar
		Inventory->CloseContainer();
		Check(Inventory->GetItemCount(EItemType::Stone) == 2 && Inventory->GetItemCount(EItemType::StoneSlab) == 0
			&& !Inventory->IsValidSlotIndex(Input) && !Inventory->IsStonecutterOpen(),
			FString::Printf(TEXT("zatvaranje: kamena u inventaru %d (2), ploca %d (0), polja %s"), Inventory->GetItemCount(EItemType::Stone),
				Inventory->GetItemCount(EItemType::StoneSlab), Inventory->IsValidSlotIndex(Input) ? TEXT("JOS VRIJEDE") : TEXT("ne vrijede")));
		ClearInventory();
	}

	// 6. Prozor: klik na gumb recepta (StonecutterScreen.mouseClicked), kotacic i klizac
	{
		const bool bOpened = Player->OpenStonecutterAt(Pos);
		UStonecutterScreenWidget* Screen = Cast<UStonecutterScreenWidget>(Player->GetStonecutterScreen());
		Check(bOpened && Player->GetOpenScreen() == EOpenScreen::Stonecutter && Inventory->IsStonecutterOpen() && Screen != nullptr,
			FString::Printf(TEXT("desni klik: prozor %s, polja %s"), Player->GetOpenScreen() == EOpenScreen::Stonecutter ? TEXT("otvoren") : TEXT("NIJE otvoren"),
				Inventory->IsStonecutterOpen() ? TEXT("otvorena") : TEXT("NISU otvorena")));
		if (Screen)
		{
			Inventory->SetSlot(Input, EItemType::CobbledDeepslate, 64);
			const int32 Sounds = Screen->GetSelectSoundsPlayed();
			// Drugi gumb prvog reda: x 52 + 16, y 14 (pogodak od 14 + red * 18)
			const bool bHit = Screen->ClickAt(FVector2D(52. + 16. + 8., 14. + 1.));
			const int32 AfterFirst = Inventory->GetSelectedStonecutterRecipe();
			Screen->ClickAt(FVector2D(52. + 16. + 8., 14. + 1.));
			const int32 ClickSounds = Screen->GetSelectSoundsPlayed() - Sounds;
			Check(bHit && AfterFirst == 1 && ClickSounds == 1 && Describe(Inventory->GetSlot(Result)) == TEXT("CobbledDeepslateSlab x2"),
				FString::Printf(TEXT("klik na drugi gumb: recept %d (1), rezultat %s, klikova koji sviraju %d (1)"), AfterFirst,
					*Describe(Inventory->GetSlot(Result)), ClickSounds));

			// 16 recepata: jedan red izvan prozora; kotacic dolje pomakne na red 1, prvi gumb je tada recept 4
			Screen->Scroll(-1.f);
			const int32 Start = Screen->GetStartIndex();
			Screen->ClickAt(FVector2D(52. + 8., 14. + 8.));
			const int32 Picked = Inventory->GetSelectedStonecutterRecipe();
			Screen->Scroll(1.f);
			const int32 Back = Screen->GetStartIndex();
			// Vucenje klizaca: klik u stazu (119..131, 9..63) pa mis na dno
			const bool bTrack = Screen->ClickAt(FVector2D(124., 20.));
			Screen->DragTo(FVector2D(124., 80.));
			const int32 Dragged = Screen->GetStartIndex();
			const float Offset = Screen->GetScrollOffset();
			Check(Start == 4 && Picked == 4 && Back == 0 && bTrack && Dragged == 4 && FMath::IsNearlyEqual(Offset, 1.f),
				FString::Printf(TEXT("kotacic: prvi vidljivi %d (4), odabran %d (4), natrag %d (0); klizac na dnu %d (4), polozaj %.2f (1)"),
					Start, Picked, Back, Dragged, Offset));
		}
		Player->CloseCurrentScreen();
		Check(Player->GetOpenScreen() == EOpenScreen::None && Inventory->GetItemCount(EItemType::CobbledDeepslate) == 64,
			FString::Printf(TEXT("zatvaranje prozora: kaldrme u inventaru %d (64)"), Inventory->GetItemCount(EItemType::CobbledDeepslate)));
		ClearInventory();
	}

	for (int32 Index = 0; Index < UInventoryComponent::TotalSlots; Index++)
	{
		Inventory->SetSlot(Index, Saved[Index].ItemType, Saved[Index].Quantity);
	}
	SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);

	UE_LOG(LogVoxelBlocks, Log, TEXT("[STONECUTTER] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 1.f;
}
