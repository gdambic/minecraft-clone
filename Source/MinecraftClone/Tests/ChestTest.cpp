// voxel.chesttest: skrinja i bacva (Docs/PLAN_AllBlocks.md, korak 7, dio 7a) - podaci, recepti, postavljanje, dvostruka
// skrinja, blokiranje, poklopac, polja i lik ([CHEST] u logu). Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockPartActor.h"
#include "BlockRegistry.h"
#include "Components/StaticMeshComponent.h"
#include "CraftingRecipe.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "ChestMenu.h"
#include "FirstPersonPlayerController.h"
#include "InventoryComponent.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"
#include "BlockEntityRenderers.h"
#include "GameClockSubsystem.h"

using namespace VoxelGrid;

class FChestTest : public FVoxelTest
{
public:
	FChestTest() : FVoxelTest(TEXT("[CHEST]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FChestTest> GChestTestCommand(
	TEXT("voxel.chesttest"),
	TEXT("Provjeri skrinju i bacvu: podatke, postavljanje, dvostruku skrinju, otvaranje, poklopac i polja."));

float FChestTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(World);
	UInventoryComponent* Inventory = Player.IsValid() ? Player->FindComponentByClass<UInventoryComponent>() : nullptr;
	if (!Player.IsValid() || !Registry.IsValid() || !Recipes || !Inventory)
	{
		Warn(TEXT("test: nema igraca, registryja, recepata ili inventara"));
		return 0.f;
	}

	const auto Property = [World, this](const FIntVector& Pos, const TCHAR* Name)
	{
		const FBlockDefinition* D = Registry->GetBlockDefinition(World->GetBlockTypeAt(Pos));
		return D ? D->GetValueName(World->GetBlockStateAt(Pos), Name) : FString(TEXT("-"));
	};
	const auto Describe = [&Property](const FIntVector& Pos)
	{
		return FString::Printf(TEXT("%s %s %s"), *Property(Pos, TEXT("facing")), *Property(Pos, TEXT("type")), *Property(Pos, TEXT("lid")));
	};
	const auto Ticks = [World](int32 Count)
	{
		for (int32 Index = 0; Index < Count; Index++)
		{
			World->GetClock()->StepServerTick();
		}
		World->UpdateBlockEntityDisplays();
		World->BlockEntityRenderers->GetChests().Animate(0.f);
	};

	const FBlockDefinition* ChestDef = Registry->GetBlockDefinition(EBlockType::Chest);
	const FBlockDefinition* BarrelDef = Registry->GetBlockDefinition(EBlockType::Barrel);
	if (!ChestDef || !BarrelDef)
	{
		Warn(TEXT("test: nema definicije skrinje ili bacve"));
		return 0.f;
	}

	// 1. Podaci iz jara: 24 stanja skrinje (smjer, vrsta, poklopac), 27 polja, sjekira, cvrstoca 2.5
	{
		Check(ChestDef->Behavior == EBlockBehavior::Chest && ChestDef->GetNumStates() == 24 && ChestDef->ContainerSize == 27
			&& FMath::IsNearlyEqual(ChestDef->TimeToDestroy, 3.75f)
			&& !ChestDef->bBlocksLight && ChestDef->ModelIndexByName.Contains(TEXT("left_lid")),
			FString::Printf(TEXT("skrinja: stanja %d (24), polja %d (27), kopanje %.2f s (3.75), propusta svjetlo %s"),
				ChestDef->GetNumStates(), ChestDef->ContainerSize, ChestDef->TimeToDestroy, ChestDef->bBlocksLight ? TEXT("ne") : TEXT("da")));
		Check(BarrelDef->Behavior == EBlockBehavior::Barrel && BarrelDef->GetNumStates() == 12 && BarrelDef->ContainerSize == 27
			&& BarrelDef->bFullCube && BarrelDef->bBlocksLight,
			FString::Printf(TEXT("bacva: stanja %d (12), polja %d (27), puna kocka %s"), BarrelDef->GetNumStates(), BarrelDef->ContainerSize,
				BarrelDef->bFullCube ? TEXT("da") : TEXT("ne")));
		Check(FMath::IsNearlyEqual(ChestDef->ChestLidPivot.Y, 9.f) && FMath::IsNearlyEqual(ChestDef->ChestLidPivot.Z, 1.f),
			FString::Printf(TEXT("sarka poklopca (%.0f, %.0f, %.0f) (0, 9, 1)"), ChestDef->ChestLidPivot.X, ChestDef->ChestLidPivot.Y, ChestDef->ChestLidPivot.Z));

		const auto Made = [Recipes](const TArray<EItemType>& Grid)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, 3);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count)
				: FString(TEXT("nista"));
		};
		const EItemType P = EItemType::OakPlanks, B = EItemType::BirchPlanks, S = EItemType::OakSlab, N = EItemType::None;
		const FString Chest = Made({ P, P, P, P, N, B, B, B, B });
		const FString Barrel = Made({ P, S, P, P, N, P, P, S, P });
		Check(Chest == TEXT("Chest x1") && Barrel == TEXT("Barrel x1"),
			FString::Printf(TEXT("recepti: osam dasaka (hrast i breza) %s (Chest x1), daske i ploce %s (Barrel x1)"), *Chest, *Barrel));
	}

	const FIntVector PlayerGrid = World->WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 2, PlayerGrid.Y + 2, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 8));
	const FIntVector North(0, -1, 0), East(1, 0, 0), South(0, 1, 0), West(-1, 0, 0), Up(0, 0, 1);
	const FVector LookNorth(0., -1., 0.), LookWest(-1., 0., 0.);
	TArray<FIntVector> Built;
	const auto Place = [World, &Built](const FIntVector& Pos, EItemType Item, const FIntVector& Face, const FVector& Look, bool bShift = false)
	{
		const bool bPlaced = World->PlaceItemAt(Pos, Item, Face, Look, nullptr, bShift);
		Built.AddUnique(Pos);
		return bPlaced;
	};
	const auto Clear = [World, &Built, &Ticks]()
	{
		for (const FIntVector& Pos : Built)
		{
			World->SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
		}
		Built.Reset();
		Ticks(12);
	};

	// 2. Postavljanje: skrinja gleda prema igracu; druga do nje istog smjera ih spoji u dvostruku
	//    (getChestType: nova je lijeva ako je par u smjeru kazaljke, stara postaje desna)
	{
		const FIntVector A = Base;
		const FIntVector B = Base + East;
		const FIntVector C = Base + East * 2;
		Place(A, EItemType::Chest, Up, LookNorth);
		Check(Describe(A) == TEXT("south single closed"), FString::Printf(TEXT("pogled prema sjeveru: %s (south single closed)"), *Describe(A)));
		Place(B, EItemType::Chest, Up, LookNorth);
		Check(Describe(A) == TEXT("south right closed") && Describe(B) == TEXT("south left closed"),
			FString::Printf(TEXT("druga skrinja istocno: prva %s (south right), druga %s (south left)"), *Describe(A), *Describe(B)));
		Place(C, EItemType::Chest, Up, LookNorth);
		Check(Describe(C) == TEXT("south single closed"), FString::Printf(TEXT("treca uz par ostaje sama: %s (south single)"), *Describe(C)));

		TArray<FIntVector> Positions;
		const bool bFromLeft = World->GetContainerPositions(B, Positions);
		Check(bFromLeft && Positions.Num() == 2 && Positions[0] == A && Positions[1] == B,
			FString::Printf(TEXT("polja dvostruke: %d blokova, prva desna polovica %s"), Positions.Num(),
				Positions.Num() == 2 && Positions[0] == A ? TEXT("da") : TEXT("ne")));

		// Lom polovice: druga postaje jednostruka (updateShape)
		World->DestroyBlockAt(B, /*bDropItems=*/false);
		Check(Describe(A) == TEXT("south single closed"), FString::Printf(TEXT("lom lijeve polovice: desna postaje %s (south single)"), *Describe(A)));
		Clear();
	}

	// 3. Shift: skrinja se spoji samo klikom na bocnu stranicu jednostruke skrinje i preuzme njen smjer;
	//    bez Shifta gleda prema igracu, a uz Shift i klik odozgo ostaje sama
	{
		const FIntVector A = Base;
		Place(A, EItemType::Chest, Up, LookNorth);
		Place(A + East, EItemType::Chest, East, LookWest, /*bShift=*/true);
		Check(Describe(A + East) == TEXT("south left closed") && Describe(A) == TEXT("south right closed"),
			FString::Printf(TEXT("Shift i klik na istocnu stranicu: nova %s (south left), stara %s (south right)"), *Describe(A + East), *Describe(A)));
		World->DestroyBlockAt(A + East, false);
		Place(A + East, EItemType::Chest, East, LookWest);
		Check(Describe(A + East) == TEXT("east single closed"), FString::Printf(TEXT("isto bez Shifta: %s (east single)"), *Describe(A + East)));
		World->DestroyBlockAt(A + East, false);
		Place(A + East, EItemType::Chest, Up, LookNorth, /*bShift=*/true);
		Check(Describe(A + East) == TEXT("south single closed") && Describe(A) == TEXT("south single closed"),
			FString::Printf(TEXT("Shift i klik odozgo: %s i %s (obje single)"), *Describe(A + East), *Describe(A)));
		Clear();
	}

	// 4. Blokirana skrinja: kamen iznad (vodic redstonea) je ne da otvoriti, staklo da
	{
		const FIntVector A = Base;
		Place(A, EItemType::Chest, Up, LookNorth);
		TArray<FIntVector> Positions;
		const bool bFree = World->GetContainerPositions(A, Positions);
		World->PlaceBlockAt(A + Up, EBlockType::Stone);
		Built.AddUnique(A + Up);
		const bool bStone = World->GetContainerPositions(A, Positions);
		World->SetBlockType(A.X, A.Y, A.Z + 1, EBlockType::Air);
		World->PlaceBlockAt(A + Up, EBlockType::Glass);
		const bool bGlass = World->GetContainerPositions(A, Positions);
		Check(bFree && !bStone && bGlass, FString::Printf(TEXT("otvara se: bez bloka %s, pod kamenom %s, pod staklom %s (da, ne, da)"),
			bFree ? TEXT("da") : TEXT("ne"), bStone ? TEXT("da") : TEXT("ne"), bGlass ? TEXT("da") : TEXT("ne")));
		Clear();
	}

	// 5. Poklopac (ChestLidController): 0.1 po ticku, stanje lid i actor dok je podignut; dvostruka svira jednom
	{
		const FIntVector A = Base;
		const FIntVector B = Base + East;
		Place(A, EItemType::Chest, Up, LookNorth);
		Place(B, EItemType::Chest, Up, LookNorth);
		TArray<FIntVector> Positions;
		World->GetContainerPositions(A, Positions);
		const int32 SoundsBefore = World->UseSoundsPlayed;
		World->StartOpenContainer(Positions);
		const int32 OpenSounds = World->UseSoundsPlayed - SoundsBefore;
		const FVector SoundAt = World->LastUseSoundLocation;
		Ticks(1);
		const float AfterOne = World->GetChestLidOpenness(A);
		const FString StateOne = Describe(A);
		ABlockPartActor* LidActor = World->BlockEntityRenderers->GetChests().GetActor(A);
		Ticks(9);
		const float AfterTen = World->GetChestLidOpenness(A);
		// Prednji gornji brid poklopca je kod otvorenog poklopca iznad sarke za skoro cijelu duzinu poklopca (14 piksela)
		LidActor = World->BlockEntityRenderers->GetChests().GetActor(A);
		const FBox LidBox = LidActor && LidActor->GetPartComponent() ? LidActor->GetPartComponent()->Bounds.GetBox() : FBox(ForceInit);
		const float HingeZ = World->GridToWorld(A.X, A.Y, A.Z).Z + (ChestDef->ChestLidPivot.Y - 8.f) / 16.f * VoxelConstants::BlockSize;
		const float RaisedPixels = (LidBox.Max.Z - HingeZ) / VoxelConstants::BlockSize * 16.f;
		const FVector Middle = (World->GridToWorld(A.X, A.Y, A.Z) + World->GridToWorld(B.X, B.Y, B.Z)) * 0.5;
		Check(FMath::IsNearlyEqual(AfterOne, 0.1f) && FMath::IsNearlyEqual(AfterTen, 1.f) && StateOne == TEXT("south right open")
			&& World->BlockEntityRenderers->GetChests().GetActor(B) != nullptr,
			FString::Printf(TEXT("otvaranje: nakon 1 ticka %.2f (0.10) i stanje %s, nakon 10 %.2f (1.00), actor lijeve polovice %s"),
				AfterOne, *StateOne, AfterTen, World->BlockEntityRenderers->GetChests().GetActor(B) ? TEXT("da") : TEXT("ne")));
		Check(RaisedPixels > 13.f && RaisedPixels < 16.f, FString::Printf(TEXT("otvoren poklopac seze %.1f piksela iznad sarke (~15)"), RaisedPixels));
		Check(OpenSounds == 1 && FVector::Dist(SoundAt, Middle) < 1., FString::Printf(TEXT("zvuk otvaranja dvostruke: %d (1), %.0f od sredine (0)"),
			OpenSounds, FVector::Dist(SoundAt, Middle)));

		const int32 CloseBefore = World->UseSoundsPlayed;
		World->StopOpenContainer(Positions);
		const int32 CloseSounds = World->UseSoundsPlayed - CloseBefore;
		Ticks(5);
		const float Half = World->GetChestLidOpenness(A);
		Ticks(6);
		Check(FMath::IsNearlyEqual(Half, 0.5f, 1e-4f) && Describe(A) == TEXT("south right closed") && !World->BlockEntityRenderers->GetChests().GetActor(A) && !World->BlockEntityRenderers->GetChests().GetActor(B)
			&& CloseSounds == 1,
			FString::Printf(TEXT("zatvaranje: nakon 5 tickova %.2f (0.50), nakon 11 %s bez actora %s, zvukova %d (1)"), Half, *Describe(A),
				!World->BlockEntityRenderers->GetChests().GetActor(A) ? TEXT("da") : TEXT("ne"), CloseSounds));
		Clear();
	}

	// 6. Polja: dvostruka ima 54 polja (prvo desna polovica), Shift+klik po ChestMenu.quickMoveStack, sadrzaj ispadne
	{
		const FIntVector A = Base;
		const FIntVector B = Base + East;
		Place(A, EItemType::Chest, Up, LookNorth);
		Place(B, EItemType::Chest, Up, LookNorth);
		TArray<FIntVector> Positions;
		World->GetContainerPositions(B, Positions);

		TArray<FInventorySlot> Saved;
		for (int32 Index = 0; Index < UInventoryComponent::TotalSlots; Index++)
		{
			Saved.Add(Inventory->GetSlot(Index));
			Inventory->SetSlot(Index, EItemType::None, 0);
		}
		const TSharedRef<FChestMenu> Menu = MakeShared<FChestMenu>(*Inventory, Positions);
		const int32 Count = Menu->GetContainerSlotCount();
		Menu->SetSlot(FContainerMenu::ContainerSlotStartIndex + 27, EItemType::Dirt, 5);
		const FContainerBlockEntity* LeftEntity = CastBlockEntity<FContainerBlockEntity>(World->GetBlockEntity(B, false));
		const bool bSecondHalf = LeftEntity && LeftEntity->Slots[0].ItemType == EItemType::Dirt && LeftEntity->Slots[0].Quantity == 5;

		// Iz inventara u skrinju: dopuna hrpe iste vrste, ostatak u prvo prazno polje
		Menu->SetSlot(0, EItemType::Dirt, 64);
		Menu->QuickMove(0);
		const FInventorySlot First = Menu->GetSlot(FContainerMenu::ContainerSlotStartIndex);
		const FInventorySlot Merged = Menu->GetSlot(FContainerMenu::ContainerSlotStartIndex + 27);
		Check(Count == 54 && bSecondHalf && Merged.Quantity == 64 && First.ItemType == EItemType::Dirt && First.Quantity == 5
			&& Menu->GetSlot(0).IsEmpty(),
			FString::Printf(TEXT("dvostruka: polja %d (54), polje 27 u lijevoj polovici %s, Shift+klik 64 zemlje: polje 27 %d (64), polje 0 %d (5)"),
				Count, bSecondHalf ? TEXT("da") : TEXT("ne"), Merged.Quantity, First.Quantity));

		// Iz skrinje u inventar od kraja: zadnje polje hotbara prvo
		Menu->QuickMove(FContainerMenu::ContainerSlotStartIndex);
		const FInventorySlot LastHotbar = Menu->GetSlot(UInventoryComponent::TotalSlots - 1);
		Check(LastHotbar.ItemType == EItemType::Dirt && LastHotbar.Quantity == 5 && Menu->GetSlot(FContainerMenu::ContainerSlotStartIndex).IsEmpty(),
			FString::Printf(TEXT("Shift+klik iz skrinje: zadnje polje hotbara %d zemlje (5)"), LastHotbar.Quantity));
		Menu->Removed();
		const bool bClosedInvalid = !Inventory->IsValidSlotIndex(FContainerMenu::ContainerSlotStartIndex);
		for (int32 Index = 0; Index < UInventoryComponent::TotalSlots; Index++)
		{
			Inventory->SetSlot(Index, Saved[Index].ItemType, Saved[Index].Quantity);
		}

		TSet<AItemDrop*> Seen;
		for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
		{
			Seen.Add(*It);
		}
		World->DestroyBlockAt(B, /*bDropItems=*/true);
		int32 DroppedDirt = 0;
		int32 DroppedChests = 0;
		for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
		{
			if (!Seen.Contains(*It))
			{
				DroppedDirt += It->ItemType == EItemType::Dirt ? 1 : 0;
				DroppedChests += It->ItemType == EItemType::Chest ? 1 : 0;
				It->Destroy();
			}
		}
		Check(bClosedInvalid && DroppedChests == 1 && DroppedDirt > 0 && !World->GetBlockEntity(B, false),
			FString::Printf(TEXT("lom lijeve polovice: skrinja %d (1), ispala zemlja %s, polja nakon zatvaranja %s"),
				DroppedChests, DroppedDirt > 0 ? TEXT("da") : TEXT("ne"), bClosedInvalid ? TEXT("ne vrijede") : TEXT("JOS VRIJEDE")));
		Clear();
	}

	// 7. Bacva: gleda suprotno od pogleda u svih sest smjerova, open dok je otvorena, zvuk na prednjoj stranici
	{
		const FIntVector A = Base;
		Place(A, EItemType::Barrel, Up, FVector(0.2, 0.1, -1.));
		const FString Down = Property(A, TEXT("facing"));
		World->DestroyBlockAt(A, false);
		Place(A, EItemType::Barrel, Up, LookNorth);
		const FString Level = Property(A, TEXT("facing"));
		TArray<FIntVector> Positions;
		const bool bOpens = World->GetContainerPositions(A, Positions);
		const int32 SoundsBefore = World->UseSoundsPlayed;
		World->StartOpenContainer(Positions);
		const FString Open = Property(A, TEXT("open"));
		const float SoundOffset = FVector::Dist(World->LastUseSoundLocation, World->GridToWorld(A.X, A.Y, A.Z) + FVector(0., VoxelConstants::BlockSize * 0.5, 0.));
		World->StopOpenContainer(Positions);
		const FString Closed = Property(A, TEXT("open"));
		Check(Down == TEXT("up") && Level == TEXT("south") && bOpens && Open == TEXT("true") && Closed == TEXT("false")
			&& World->UseSoundsPlayed - SoundsBefore == 2 && SoundOffset < 1.f,
			FString::Printf(TEXT("bacva: pogled dolje %s (up), prema sjeveru %s (south), otvorena %s, zatvorena %s, zvukova %d (2) na prednjoj stranici %s"),
				*Down, *Level, *Open, *Closed, World->UseSoundsPlayed - SoundsBefore, SoundOffset < 1.f ? TEXT("da") : TEXT("ne")));
		Clear();
	}

	// 8. Lik: desni klik otvara prozor spremnika i dize poklopac; zatvaranje ga spusta
	{
		const FIntVector A = Base;
		Place(A, EItemType::Chest, Up, LookNorth);
		AFirstPersonPlayerController* Controller = GetPlayerController();
		const bool bOpened = PlayerUseBlock(A);
		const FContainerMenu* Menu = Controller ? Controller->GetMenu() : nullptr;
		const bool bScreen = Menu && Menu->GetType() == EMenuType::Chest && Menu->GetContainerSlotCount() == 27;
		Ticks(10);
		const float Raised = World->GetChestLidOpenness(A);
		if (Controller)
		{
			Controller->CloseMenu();
		}
		Ticks(11);
		Check(bOpened && bScreen && FMath::IsNearlyEqual(Raised, 1.f) && World->GetChestLidOpenness(A) == 0.f && Property(A, TEXT("lid")) == TEXT("closed"),
			FString::Printf(TEXT("lik: prozor %s s 27 polja, poklopac %.2f (1.00), nakon zatvaranja %s"),
				bScreen ? TEXT("otvoren") : TEXT("NIJE otvoren"), Raised, *Property(A, TEXT("lid"))));
		Clear();
	}

	Finish();
	return 1.f;
}

#endif
