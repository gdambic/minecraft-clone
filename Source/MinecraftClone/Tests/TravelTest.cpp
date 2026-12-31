// voxel.traveltest: putovanje u drugi svijet i natrag ([TRAVEL] u logu, Docs/PLAN_Stargate.md). U glavnom svijetu
// iskopa blok, postavi skrinju s predmetom i oznaci inventar, pa otvori svijet World2 (mapa /Game/Worlds/Lvl_World2):
// provjeri mapu, prenesen inventar, nasumicno pojavljivanje na kopnu unutar granica i da se izvan granica nista ne
// ucitava. Zatim se vrati u glavnu mapu i provjeri da su iskopani blok i skrinja sa sadrzajem ostali. Test prezivi
// promjenu mape (svijet ga ne drzi), a headless proces gasi sam.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockEntity.h"
#include "Containers/Ticker.h"
#include "FirstPersonCharacter.h"
#include "InventoryComponent.h"
#include "ItemStack.h"
#include "Kismet/GameplayStatics.h"
#include "MinecraftClone.h"
#include "VoxelChunkMap.h"
#include "VoxelWorld.h"
#include "WorldTravelSubsystem.h"

using namespace VoxelGrid;

class FTravelTest : public FVoxelTest
{
public:
	FTravelTest() : FVoxelTest(TEXT("[TRAVEL]"), LogVoxelWorld) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;

private:
	/** Glavni svijet: izmjene, oznaka inventara i polazak u World2 */
	void Depart();

	/** Drugi svijet: mapa, inventar, pojavljivanje, granice; zatim povratak */
	void CheckSecondWorld();

	/** Glavni svijet nakon povratka: izmjene su ostale */
	void CheckReturn();

	/** Novi svijet je gotov s bootstrapom: test prijede na njega i nastavi Next nakon par sekundi (streaming) */
	void OnWorldEntered(AVoxelWorld* NewWorld, void (FTravelTest::*Next)());

	/** Zavrsna linija i gasenje headless procesa (timer starog svijeta nestao je s mapom) */
	void FinishAndQuit();

	FString MapName() const;

	FString HomeMap;
	FIntVector DugPos = FIntVector::ZeroValue;
	FIntVector ChestPos = FIntVector::ZeroValue;
	TArray<FInventorySlot> SentSlots;
	int32 SentSelected = 0;
	FDelegateHandle EnteredHandle;

	static constexpr EItemType MarkerItem = EItemType::Diamond;
	static constexpr int32 MarkerCount = 7;
	static constexpr int32 MarkerSlot = 3;
	static constexpr int32 ChestItemCount = 5;

	/** Sekundi od ulaska u svijet do provjera: streaming oko igraca */
	static constexpr float SettleSeconds = 5.0f;
};

static TVoxelTestCommand<FTravelTest> GTravelTestCommand(
	TEXT("voxel.traveltest"),
	TEXT("Provjeri putovanje u svijet World2 i natrag: inventar, izmjene svijeta, nasumicno pojavljivanje."));

float FTravelTest::Run(const TArray<FString>& Args)
{
	Schedule(4.0f, [this]() { Depart(); });
	// Timer gasenja iz RunCommand zivi u ovoj mapi i nestaje s njom; ostaje samo ako putovanje ne krene
	return 120.0f;
}

FString FTravelTest::MapName() const
{
	return VoxelWorld.IsValid() ? UWorld::RemovePIEPrefix(VoxelWorld->GetWorld()->GetOutermost()->GetName()) : FString();
}

void FTravelTest::Depart()
{
	AVoxelWorld* World = VoxelWorld.Get();
	AFirstPersonCharacter* P = Player.Get();
	UWorldTravelSubsystem* Travel = UWorldTravelSubsystem::Get(World);
	UInventoryComponent* Inventory = P ? P->GetInventoryComponent() : nullptr;
	if (!World || !P || !Travel || !Inventory)
	{
		Check(false, TEXT("test: nema svijeta, igraca ili putnog subsystema"));
		FinishAndQuit();
		return;
	}
	HomeMap = MapName();
	Log(FString::Printf(TEXT("polazak iz %s (kljuc %s)"), *HomeMap, *World->GetTravelKey()));

	// Izmjene: iskopan blok tla i skrinja s predmetom, tri bloka od igraca
	const FIntVector Grid = World->WorldToGridPublic(P->GetActorLocation());
	DugPos = FIntVector(Grid.X + 3, Grid.Y, World->GetGroundHeightAt(Grid.X + 3, Grid.Y));
	World->DestroyBlockAt(DugPos, false);
	ChestPos = FIntVector(Grid.X - 3, Grid.Y, World->GetGroundHeightAt(Grid.X - 3, Grid.Y) + 1);
	const bool bChest = World->PlaceBlockAt(ChestPos, EBlockType::Chest);
	FContainerBlockEntity* Chest = CastBlockEntity<FContainerBlockEntity>(World->GetBlockEntity(ChestPos));
	if (Chest && Chest->Slots.Num() > 0)
	{
		Chest->Slots[0].ItemType = EItemType::Coal;
		Chest->Slots[0].Quantity = ChestItemCount;
	}
	Check(World->GetBlockTypeAt(DugPos) == EBlockType::Air && bChest && Chest,
		FString::Printf(TEXT("izmjene prije polaska: iskopan (%d,%d,%d), skrinja u (%d,%d,%d) %s"),
			DugPos.X, DugPos.Y, DugPos.Z, ChestPos.X, ChestPos.Y, ChestPos.Z, Chest ? TEXT("s 5 ugljena") : TEXT("NEMA")));

	// Oznaka inventara i odabrano polje
	Inventory->SetSlot(MarkerSlot, MarkerItem, MarkerCount);
	P->SelectedItemIndex = 2;
	SentSlots = Inventory->GetAllSlots();
	SentSelected = P->SelectedItemIndex;

	EnteredHandle = Travel->OnWorldEntered.AddLambda([Self = StaticCastSharedRef<FTravelTest>(AsShared())](AVoxelWorld* NewWorld)
	{
		Self->OnWorldEntered(NewWorld, &FTravelTest::CheckSecondWorld);
	});
	Check(Travel->Travel(World, TEXT("World2")), TEXT("putovanje u World2 krenulo"));
	Check(!Travel->Travel(World, TEXT("World2")), TEXT("drugo putovanje dok prvo traje se odbija"));
}

void FTravelTest::OnWorldEntered(AVoxelWorld* NewWorld, void (FTravelTest::*Next)())
{
	// Test drzi lambda u delegatu; nakon Remove ga drzi samo ova referenca, pa Schedule
	const TSharedRef<FVoxelTest> Keep = AsShared();
	if (UWorldTravelSubsystem* Travel = UWorldTravelSubsystem::Get(NewWorld))
	{
		Travel->OnWorldEntered.Remove(EnteredHandle);
	}
	VoxelWorld = NewWorld;
	Log(FString::Printf(TEXT("usao u svijet %s"), *MapName()));
	Schedule(SettleSeconds, [this, Next]()
	{
		Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(VoxelWorld.Get(), 0));
		(this->*Next)();
	});
}

void FTravelTest::CheckSecondWorld()
{
	AVoxelWorld* World = VoxelWorld.Get();
	AFirstPersonCharacter* P = Player.Get();
	UWorldTravelSubsystem* Travel = UWorldTravelSubsystem::Get(World);
	UInventoryComponent* Inventory = P ? P->GetInventoryComponent() : nullptr;
	if (!World || !P || !Travel || !Inventory)
	{
		Check(false, TEXT("drugi svijet: nema svijeta, igraca ili putnog subsystema"));
		FinishAndQuit();
		return;
	}

	// 1. Mapa i JSON svijeta
	const FWorldBounds& Bounds = World->GetWorldBounds();
	Check(MapName() == TEXT("/Game/Worlds/Lvl_World2") && World->LoadedWorldName == TEXT("World2") && World->HasRandomSpawn()
		&& Bounds.bLimitX && Bounds.MaxX == 99 && Bounds.bLimitY && Bounds.MaxY == 9999,
		FString::Printf(TEXT("mapa %s, svijet %s, nasumicno pojavljivanje %s, X %d..%d, Y %d..%d"), *MapName(), *World->LoadedWorldName,
			World->HasRandomSpawn() ? TEXT("da") : TEXT("NE"), Bounds.MinX, Bounds.MaxX, Bounds.MinY, Bounds.MaxY));

	// 2. Inventar prenesen polje po polje, i odabrano polje
	int32 Different = 0;
	const TArray<FInventorySlot>& Slots = Inventory->GetAllSlots();
	for (int32 Index = 0; Index < SentSlots.Num(); Index++)
	{
		const bool bSame = Slots.IsValidIndex(Index) && Slots[Index].ItemType == SentSlots[Index].ItemType
			&& Slots[Index].Quantity == SentSlots[Index].Quantity;
		Different += bSame ? 0 : 1;
	}
	Check(Different == 0 && Slots.Num() == SentSlots.Num() && P->SelectedItemIndex == SentSelected
		&& Inventory->GetSlot(MarkerSlot).ItemType == MarkerItem,
		FString::Printf(TEXT("inventar: razlicitih polja %d od %d, odabrano polje %d (poslano %d), oznaka %d dijamanata"),
			Different, SentSlots.Num(), P->SelectedItemIndex, SentSelected, Inventory->GetSlot(MarkerSlot).Quantity));

	// 3. Igrac je na kopnu unutar granica, najmanje 8 blokova od ruba, na tlu
	const FIntVector Grid = World->WorldToGridPublic(P->GetActorLocation());
	const FIntPoint Spawn = World->GetSpawnColumn();
	const int32 Ground = World->GetGroundHeightAt(Grid.X, Grid.Y);
	const bool bMargin = Spawn.X >= Bounds.MinX + 8 && Spawn.X <= Bounds.MaxX - 8 && Spawn.Y >= Bounds.MinY + 8 && Spawn.Y <= Bounds.MaxY - 8;
	Check(World->IsInWorldBounds(Grid.X, Grid.Y) && bMargin && World->IsOpenGroundColumn(Spawn.X, Spawn.Y)
		&& FMath::Abs(Grid.X - Spawn.X) <= 1 && FMath::Abs(Grid.Y - Spawn.Y) <= 1 && Grid.Z >= Ground && Grid.Z <= Ground + 3,
		FString::Printf(TEXT("pojavljivanje: stupac (%d,%d), igrac u (%d,%d,%d), tlo Z=%d, kopno %s"), Spawn.X, Spawn.Y,
			Grid.X, Grid.Y, Grid.Z, Ground, World->IsLandColumn(Spawn.X, Spawn.Y) ? TEXT("da") : TEXT("NE")));

	// 4. Nasumicno mjesto ne ovisi o seedu: 20 izbora, svaki valjan, ne svi isti
	TSet<FIntPoint> Picks;
	int32 Invalid = 0;
	for (int32 Index = 0; Index < 20; Index++)
	{
		FIntPoint Column;
		const bool bFound = World->FindRandomSpawnColumn(Column);
		Invalid += bFound && World->IsOpenGroundColumn(Column.X, Column.Y) && Column.X >= Bounds.MinX + 8
			&& Column.X <= Bounds.MaxX - 8 && Column.Y >= Bounds.MinY + 8 && Column.Y <= Bounds.MaxY - 8 ? 0 : 1;
		Picks.Add(Column);
	}
	Check(Invalid == 0 && Picks.Num() > 1,
		FString::Printf(TEXT("20 nasumicnih izbora: neispravnih %d, razlicitih %d"), Invalid, Picks.Num()));

	// 5. Izvan granica nista ucitano; izmjene glavnog svijeta cekaju u subsystemu
	int32 Loaded = 0;
	int32 Outside = 0;
	for (const TPair<FIntPoint, TUniquePtr<FVoxelChunk>>& Pair : *World->ChunkMap)
	{
		Loaded++;
		Outside += Bounds.IntersectsChunk(Pair.Key) ? 0 : 1;
	}
	Check(Loaded > 0 && Outside == 0 && Travel->NumSavedWorlds() == 1,
		FString::Printf(TEXT("ucitano %d chunkova, izvan granica %d, sacuvanih svjetova %d"), Loaded, Outside, Travel->NumSavedWorlds()));

	// Natrag u glavnu mapu
	EnteredHandle = Travel->OnWorldEntered.AddLambda([Self = StaticCastSharedRef<FTravelTest>(AsShared())](AVoxelWorld* NewWorld)
	{
		Self->OnWorldEntered(NewWorld, &FTravelTest::CheckReturn);
	});
	Check(Travel->Travel(World, HomeMap), FString::Printf(TEXT("povratak u %s krenuo"), *HomeMap));
}

void FTravelTest::CheckReturn()
{
	AVoxelWorld* World = VoxelWorld.Get();
	AFirstPersonCharacter* P = Player.Get();
	UWorldTravelSubsystem* Travel = UWorldTravelSubsystem::Get(World);
	UInventoryComponent* Inventory = P ? P->GetInventoryComponent() : nullptr;
	if (!World || !P || !Travel || !Inventory)
	{
		Check(false, TEXT("povratak: nema svijeta, igraca ili putnog subsystema"));
		FinishAndQuit();
		return;
	}

	const FContainerBlockEntity* Chest = CastBlockEntity<FContainerBlockEntity>(World->GetBlockEntity(ChestPos, false));
	const int32 Coal = Chest && Chest->Slots.Num() > 0 && Chest->Slots[0].ItemType == EItemType::Coal ? Chest->Slots[0].Quantity : 0;
	Check(MapName() == HomeMap && World->GetBlockTypeAt(DugPos) == EBlockType::Air
		&& World->GetBlockTypeAt(ChestPos) == EBlockType::Chest && Coal == ChestItemCount,
		FString::Printf(TEXT("povratak u %s: iskopani blok je %s, skrinja %s, u njoj %d ugljena"), *MapName(),
			World->GetBlockTypeAt(DugPos) == EBlockType::Air ? TEXT("Air") : TEXT("REGENERIRAN"),
			World->GetBlockTypeAt(ChestPos) == EBlockType::Chest ? TEXT("stoji") : TEXT("NEMA"), Coal));
	Check(Inventory->GetSlot(MarkerSlot).ItemType == MarkerItem && Inventory->GetSlot(MarkerSlot).Quantity == MarkerCount
		&& Travel->NumSavedWorlds() == 1,
		FString::Printf(TEXT("inventar i dalje nosi %d dijamanata, sacuvanih svjetova %d (World2)"),
			Inventory->GetSlot(MarkerSlot).Quantity, Travel->NumSavedWorlds()));
	FinishAndQuit();
}

void FTravelTest::FinishAndQuit()
{
	Finish();
	if (!GIsEditor)
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
		{
			FPlatformMisc::RequestExit(false);
			return false;
		}), 2.0f);
	}
}

#endif
