// voxel.stargatetest: vrata Stargatea ([STARGATE] u logu, Docs/PLAN_Stargate.md). U glavnom svijetu provjeri 64
// Stargateuma u hotbaru, slozi prsten u obje osi (15. blok ne aktivira nista, 16. aktivira), slomljen prsten i blok u
// otvoru gase vrata, prsten od kamena i polegnut prsten ne vrijede. Faze prikaza: chevroni redom svakih pola sekunde,
// kawoosh prema igracu, ustaljen horizont; prolazak dok se vrata biraju i pokraj prstena ne vodi nikamo, a slomljen
// prsten otvorenih vrata uvlaci horizont i brise prikaz. Zatim
// provede igraca kroz otvor i u svijetu World2 provjeri preneseni inventar, dolazna vrata s praznim otvorom i
// prostorom ispred i iza, igraca ispred njih okrenutog od vrata, granice, da prolazak kroz dolazna vrata ne radi nista
// i da razbijen blok prstena gasi vrata i ispusta Stargateum. Test prezivi promjenu mape, a headless proces gasi sam.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "Containers/Ticker.h"
#include "FirstPersonCharacter.h"
#include "InventoryComponent.h"
#include "ItemStack.h"
#include "Kismet/GameplayStatics.h"
#include "BlockRegistry.h"
#include "ItemComponents.h"
#include "LootTable.h"
#include "MinecraftClone.h"
#include "StargateComponent.h"
#include "StargateEffectActor.h"
#include "VoxelChunkMap.h"
#include "VoxelWorld.h"
#include "WorldTravelSubsystem.h"

using namespace VoxelGrid;

class FStargateTest : public FVoxelTest
{
public:
	FStargateTest() : FVoxelTest(TEXT("[STARGATE]"), LogVoxelWorld) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;

private:
	/** Glavni svijet: inventar, prepoznavanje prstena, gasenje, prsteni koji ne vrijede */
	void CheckRings();

	/** Prolazak dok se vrata biraju ne vodi nikamo; zatim faze prikaza po vremenu do ustaljenog horizonta */
	void CheckActivation();

	/** Uzorak faze prikaza svakih SampleSeconds dok horizont nije ustaljen */
	void SampleActivation();

	/** Slomljen prsten otvorenih vrata: horizont se uvlaci, prikaz nestaje */
	void CheckClosing();

	/** Prolazak pokraj prstena ne vodi nikamo; zatim igrac prolazi kroz otvor */
	void CheckCrossing();

	/** Drugi svijet: inventar, dolazna vrata, igrac, granice, prolazak i lom */
	void CheckArrival();

	/** Slozi prsten blok po blok (PlaceBlockAt, kao igrac); Skip = koliko zadnjih blokova izostaviti */
	int32 PlaceRing(const FIntVector& Center, const FIntVector& Normal, EBlockType Type, int32 Skip = 0);

	/** Celija oboda: Side i Up od -2 do 2 u ravnini okomitoj na Normal */
	static FIntVector RimCell(const FIntVector& Center, const FIntVector& Normal, int32 Side, int32 Up);

	/** Isprazni kocku 5x5x5 oko Center (stablo ili teren ne smiju smetati prstenu) */
	void ClearAround(const FIntVector& Center);

	/** Igrac se teleportira na Start, a nakon jednog kratkog razmaka na End (odsjecak kroz ravninu vrata) */
	void MovePlayer(const FVector& Start, const FVector& End, TFunction<void()> Then);

	void FinishAndQuit();

	FString MapName() const;

	FIntVector GateX = FIntVector::ZeroValue;
	FIntVector GateY = FIntVector::ZeroValue;

	/** Uzorci aktivacije: vidjeni brojevi chevrona, kawoosh, vrijeme od aktivacije */
	TSet<int32> SeenChevrons;
	bool bChevronsMonotonic = true;
	int32 LastLit = 0;
	bool bSawKawoosh = false;
	bool bKawooshVisible = true;
	float MaxKawooshDepth = 0.f;
	double ActivationStart = 0.0;
	int32 Samples = 0;
	TArray<FInventorySlot> SentSlots;
	FDelegateHandle EnteredHandle;

	static constexpr int32 StartingCount = 64;
	static constexpr float SettleSeconds = 5.0f;
	static constexpr float SampleSeconds = 0.2f;
};

static TVoxelTestCommand<FStargateTest> GStargateTestCommand(
	TEXT("voxel.stargatetest"),
	TEXT("Provjeri vrata Stargatea: prsten, aktivaciju, gasenje, prolazak u World2 i dolazna vrata."));

float FStargateTest::Run(const TArray<FString>& Args)
{
	Schedule(4.0f, [this]() { CheckRings(); });
	// Timer gasenja iz RunCommand zivi u ovoj mapi i nestaje s njom; ostaje samo ako putovanje ne krene
	return 120.0f;
}

FString FStargateTest::MapName() const
{
	return VoxelWorld.IsValid() ? UWorld::RemovePIEPrefix(VoxelWorld->GetWorld()->GetOutermost()->GetName()) : FString();
}

FIntVector FStargateTest::RimCell(const FIntVector& Center, const FIntVector& Normal, int32 Side, int32 Up)
{
	return Center + FIntVector(Normal.Y, Normal.X, 0) * Side + FIntVector(0, 0, Up);
}

int32 FStargateTest::PlaceRing(const FIntVector& Center, const FIntVector& Normal, EBlockType Type, int32 Skip)
{
	TArray<FIntVector> Rim;
	for (int32 Up = -2; Up <= 2; Up++)
	{
		for (int32 Side = -2; Side <= 2; Side++)
		{
			if (FMath::Max(FMath::Abs(Side), FMath::Abs(Up)) == 2)
			{
				Rim.Add(RimCell(Center, Normal, Side, Up));
			}
		}
	}
	int32 Placed = 0;
	for (int32 Index = 0; Index < Rim.Num() - Skip; Index++)
	{
		Placed += VoxelWorld->PlaceBlockAt(Rim[Index], Type) ? 1 : 0;
	}
	return Placed;
}

void FStargateTest::ClearAround(const FIntVector& Center)
{
	AVoxelWorld* World = VoxelWorld.Get();
	for (int32 DZ = -2; DZ <= 2; DZ++)
	{
		for (int32 DY = -2; DY <= 2; DY++)
		{
			for (int32 DX = -2; DX <= 2; DX++)
			{
				const FIntVector Cell = Center + FIntVector(DX, DY, DZ);
				if (World->GetBlockTypeAt(Cell) != EBlockType::Air)
				{
					World->SetBlockType(Cell.X, Cell.Y, Cell.Z, EBlockType::Air);
				}
			}
		}
	}
}

void FStargateTest::MovePlayer(const FVector& Start, const FVector& End, TFunction<void()> Then)
{
	Player->SetActorLocation(Start, false, nullptr, ETeleportType::TeleportPhysics);
	Schedule(0.1f, [this, End, Then]()
	{
		if (Player.IsValid())
		{
			Player->SetActorLocation(End, false, nullptr, ETeleportType::TeleportPhysics);
		}
		Schedule(0.2f, Then);
	});
}

void FStargateTest::CheckRings()
{
	AVoxelWorld* World = VoxelWorld.Get();
	AFirstPersonCharacter* P = Player.Get();
	UInventoryComponent* Inventory = P ? P->GetInventoryComponent() : nullptr;
	UStargateComponent* Gates = World ? World->GetStargates() : nullptr;
	if (!World || !P || !Inventory || !Gates)
	{
		Check(false, TEXT("test: nema svijeta, igraca, inventara ili komponente vrata"));
		FinishAndQuit();
		return;
	}

	// 1. Pocetni inventar: 64 Stargateuma u prvom slobodnom polju hotbara (hotbar 0-2, 4 i 5 su zauzeti)
	const int32 FirstFree = UInventoryComponent::HotbarStartIndex + 3;
	Check(Inventory->GetItemCount(EItemType::Stargateum) == StartingCount
		&& Inventory->GetSlot(FirstFree).ItemType == EItemType::Stargateum && Inventory->GetSlot(FirstFree).Quantity == StartingCount,
		FString::Printf(TEXT("pocetni inventar: %d Stargateuma, polje %d (hotbar %d) drzi %d"), Inventory->GetItemCount(EItemType::Stargateum),
			FirstFree, FirstFree - UInventoryComponent::HotbarStartIndex, Inventory->GetSlot(FirstFree).Quantity));

	// 2. Prsten u obje osi, sest blokova iznad igraca: 15. blok ne aktivira, 16. aktivira
	const FIntVector Grid = World->WorldToGridPublic(P->GetActorLocation());
	const FIntVector Axes[] = { FIntVector(1, 0, 0), FIntVector(0, 1, 0) };
	const FIntVector Centers[] = { Grid + FIntVector(7, 0, 6), Grid + FIntVector(-7, 0, 6) };
	for (int32 Index = 0; Index < 2; Index++)
	{
		const FIntVector& Center = Centers[Index];
		const FIntVector& Normal = Axes[Index];
		ClearAround(Center);
		const int32 Placed = PlaceRing(Center, Normal, EBlockType::Stargateum, 1);
		const bool bBefore = Gates->FindGate(Center) != nullptr;
		const bool bLast = World->PlaceBlockAt(RimCell(Center, Normal, 2, 2), EBlockType::Stargateum);
		const FStargate* Gate = Gates->FindGate(Center);
		Check(Placed == 15 && !bBefore && bLast && Gate && Gate->Normal == Normal && !Gate->bArrival,
			FString::Printf(TEXT("prsten os %s u (%d,%d,%d): 15 blokova -> vrata %s, 16. blok -> vrata %s"), Normal.X ? TEXT("X") : TEXT("Y"),
				Center.X, Center.Y, Center.Z, bBefore ? TEXT("AKTIVNA") : TEXT("nema"), Gate ? TEXT("aktivna") : TEXT("NEMA")));
	}
	GateX = Centers[0];
	GateY = Centers[1];

	// Prikaz upravo aktiviranih vrata: biranje bez zakljucanog chevrona, kawoosh prema igracu (igrac je na -X strani)
	const FStargate* NewGate = Gates->FindGate(GateX);
	const AStargateEffectActor* NewEffects = NewGate ? NewGate->Effects.Get() : nullptr;
	Check(NewEffects && NewEffects->GetPhase() == EStargatePhase::Dialing && NewEffects->GetLitChevrons() == 0
		&& NewEffects->GetFrontSign() == -1 && !NewGate->IsOpen() && NewEffects->HasVisuals(),
		FString::Printf(TEXT("prikaz novih vrata: %s, faza %d, chevrona %d, kawoosh prema %d (ocekivano -1), asseti %s"),
			NewEffects ? TEXT("postoji") : TEXT("NEMA"), NewEffects ? (int32)NewEffects->GetPhase() : -1, NewEffects ? NewEffects->GetLitChevrons() : -1,
			NewEffects ? NewEffects->GetFrontSign() : 0, NewEffects && NewEffects->HasVisuals() ? TEXT("da") : TEXT("NE")));

	// Raspored faza po vremenu (cista funkcija koju koristi i actor)
	int32 LitAt1 = 0, LitAt3 = 0, LitAt4 = 0, LitAt6 = 0;
	const EStargatePhase At1 = AStargateEffectActor::GetDialPhaseAt(1.25f, LitAt1);
	const EStargatePhase At3 = AStargateEffectActor::GetDialPhaseAt(3.75f, LitAt3);
	const EStargatePhase At4 = AStargateEffectActor::GetDialPhaseAt(4.6f, LitAt4);
	const EStargatePhase At6 = AStargateEffectActor::GetDialPhaseAt(6.0f, LitAt6);
	const float Peak = AStargateEffectActor::GetKawooshDepthAt(AStargateEffectActor::KawooshDuration * AStargateEffectActor::KawooshOutFraction);
	Check(At1 == EStargatePhase::Dialing && LitAt1 == 2 && At3 == EStargatePhase::Dialing && LitAt3 == 7 && At4 == EStargatePhase::Kawoosh
		&& At6 == EStargatePhase::Established && LitAt6 == 7 && FMath::IsNearlyEqual(Peak, AStargateEffectActor::KawooshMaxDepth)
		&& AStargateEffectActor::GetKawooshDepthAt(AStargateEffectActor::KawooshDuration) == 0.f
		&& AStargateEffectActor::GetChevronOffset(AStargateEffectActor::ChevronCount - 1) == FIntPoint(0, 2),
		FString::Printf(TEXT("raspored: 1.25 s -> %d chevrona, 3.75 s -> %d, 4.6 s faza %d, 6.0 s faza %d; kawoosh najdublje %.0f UU, zadnji chevron gornji srednji"),
			LitAt1, LitAt3, (int32)At4, (int32)At6, Peak));

	// 3. Slomljen prsten gasi vrata, ponovo postavljen blok ih pali
	const FIntVector Side = RimCell(GateX, Axes[0], 2, 0);
	World->DestroyBlockAt(Side, false);
	const bool bAfterBreak = Gates->FindGate(GateX) != nullptr;
	World->PlaceBlockAt(Side, EBlockType::Stargateum);
	const bool bAfterReplace = Gates->FindGate(GateX) != nullptr;
	Check(!bAfterBreak && bAfterReplace, FString::Printf(TEXT("blok oboda uklonjen -> vrata %s, vracen -> vrata %s"),
		bAfterBreak ? TEXT("AKTIVNA") : TEXT("ugasena"), bAfterReplace ? TEXT("aktivna") : TEXT("NEMA")));

	// 4. Blok u otvoru gasi vrata; uklonjen ih ne pali sam (prsten treba zatvoriti iznova)
	World->PlaceBlockAt(GateX + FIntVector(0, 1, -1), EBlockType::Dirt);
	const bool bWithDirt = Gates->FindGate(GateX) != nullptr;
	World->DestroyBlockAt(GateX + FIntVector(0, 1, -1), false);
	const bool bDirtRemoved = Gates->FindGate(GateX) != nullptr;
	World->DestroyBlockAt(Side, false);
	World->PlaceBlockAt(Side, EBlockType::Stargateum);
	const bool bRelit = Gates->FindGate(GateX) != nullptr;
	Check(!bWithDirt && !bDirtRemoved && bRelit, FString::Printf(TEXT("zemlja u otvoru -> vrata %s, uklonjena -> %s, prsten zatvoren iznova -> %s"),
		bWithDirt ? TEXT("AKTIVNA") : TEXT("ugasena"), bDirtRemoved ? TEXT("AKTIVNA") : TEXT("ugasena"), bRelit ? TEXT("aktivna") : TEXT("NEMA")));

	// 5. Prsten od kamena i polegnut prsten od Stargateuma ne vrijede
	const FIntVector StoneCenter = Grid + FIntVector(0, 7, 6);
	ClearAround(StoneCenter);
	const int32 StonePlaced = PlaceRing(StoneCenter, Axes[0], EBlockType::Stone);
	const FIntVector FlatCenter = Grid + FIntVector(0, -7, 6);
	ClearAround(FlatCenter);
	int32 FlatPlaced = 0;
	for (int32 DY = -2; DY <= 2; DY++)
	{
		for (int32 DX = -2; DX <= 2; DX++)
		{
			if (FMath::Max(FMath::Abs(DX), FMath::Abs(DY)) == 2)
			{
				FlatPlaced += World->PlaceBlockAt(FlatCenter + FIntVector(DX, DY, 0), EBlockType::Stargateum) ? 1 : 0;
			}
		}
	}
	Check(StonePlaced == 16 && FlatPlaced == 16 && !Gates->FindGate(StoneCenter) && !Gates->FindGate(FlatCenter) && Gates->GetGates().Num() == 2,
		FString::Printf(TEXT("prsten od kamena (%d blokova) i polegnut prsten (%d blokova) ne vrijede; aktivnih vrata %d (ocekivano 2)"),
			StonePlaced, FlatPlaced, Gates->GetGates().Num()));

	CheckActivation();
}

void FStargateTest::CheckActivation()
{
	AVoxelWorld* World = VoxelWorld.Get();
	const FStargate* Gate = World ? World->GetStargates()->FindGate(GateX) : nullptr;
	const AStargateEffectActor* Effects = Gate ? Gate->Effects.Get() : nullptr;
	if (!Effects || !Player.IsValid())
	{
		Check(false, TEXT("aktivacija: vrata nemaju prikaz"));
		FinishAndQuit();
		return;
	}
	// Vrata su upravo iznova zatvorena (korak 4): mjeri se od njihove aktivacije
	ActivationStart = FPlatformTime::Seconds() - Effects->GetElapsed();

	// 6. Kroz otvor dok se vrata biraju: horizont jos ne postoji, putovanja nema
	const FVector Center = World->GridToWorld(GateX.X, GateX.Y, GateX.Z);
	const FVector Normal(1.0, 0.0, 0.0);
	MovePlayer(Center - Normal * 150.0, Center + Normal * 150.0, [this]()
	{
		UWorldTravelSubsystem* Travel = UWorldTravelSubsystem::Get(VoxelWorld.Get());
		const FStargate* Gate = VoxelWorld.IsValid() ? VoxelWorld->GetStargates()->FindGate(GateX) : nullptr;
		Check(Travel && !Travel->IsTraveling() && Gate && !Gate->IsOpen(),
			FString::Printf(TEXT("prolazak dok se vrata biraju ne vodi nikamo (%.2f s od aktivacije)"), FPlatformTime::Seconds() - ActivationStart));
		SampleActivation();
	});
}

void FStargateTest::SampleActivation()
{
	const FStargate* Gate = VoxelWorld.IsValid() ? VoxelWorld->GetStargates()->FindGate(GateX) : nullptr;
	const AStargateEffectActor* Effects = Gate ? Gate->Effects.Get() : nullptr;
	const double Since = FPlatformTime::Seconds() - ActivationStart;
	if (!Effects)
	{
		Check(false, TEXT("aktivacija: prikaz vrata nestao"));
		FinishAndQuit();
		return;
	}
	Samples++;
	const int32 Lit = Effects->GetLitChevrons();
	bChevronsMonotonic &= Lit >= LastLit && Lit - LastLit <= 1;
	LastLit = Lit;
	SeenChevrons.Add(Lit);
	if (Effects->GetPhase() == EStargatePhase::Kawoosh)
	{
		bSawKawoosh = true;
		bKawooshVisible &= Effects->GetHorizonScale() == 1.f && Lit == AStargateEffectActor::ChevronCount;
		MaxKawooshDepth = FMath::Max(MaxKawooshDepth, Effects->GetKawooshDepth());
	}

	if (!Effects->IsOpen() && Since < 10.0)
	{
		Schedule(SampleSeconds, [this]() { SampleActivation(); });
		return;
	}

	// 7. Chevroni redom (svaki broj vidjen, bez preskakanja), kawoosh s horizontom, ustaljen horizont na vrijeme
	const bool bAllChevrons = SeenChevrons.Num() == AStargateEffectActor::ChevronCount + 1;
	const double Expected = AStargateEffectActor::EstablishedStart;
	Check(Effects->IsOpen() && bAllChevrons && bChevronsMonotonic && bSawKawoosh && bKawooshVisible && MaxKawooshDepth > 100.f
		&& Effects->GetKawooshDepth() == 0.f && Effects->GetHorizonScale() == 1.f && Since >= Expected - 0.3 && Since <= Expected + 1.0,
		FString::Printf(TEXT("aktivacija: vidjenih brojeva chevrona %d od %d, redom %s, kawoosh %s (najdublje %.0f UU), horizont ustaljen nakon %.2f s (ocekivano %.2f), %d uzoraka"),
			SeenChevrons.Num(), AStargateEffectActor::ChevronCount + 1, bChevronsMonotonic ? TEXT("da") : TEXT("NE"),
			bSawKawoosh ? (bKawooshVisible ? TEXT("s horizontom") : TEXT("BEZ HORIZONTA")) : TEXT("NIJE VIDJEN"), MaxKawooshDepth, Since, Expected, Samples));
	CheckClosing();
}

void FStargateTest::CheckClosing()
{
	// 8. Vrata po Y su otvorena od pocetka testa; slomljen prsten uvlaci horizont, zatim prikaz nestaje
	AVoxelWorld* World = VoxelWorld.Get();
	const FStargate* Gate = World ? World->GetStargates()->FindGate(GateY) : nullptr;
	const TWeakObjectPtr<AStargateEffectActor> Effects = Gate ? Gate->Effects : TWeakObjectPtr<AStargateEffectActor>();
	const bool bWasOpen = Gate && Gate->IsOpen();
	if (World)
	{
		World->DestroyBlockAt(RimCell(GateY, FIntVector(0, 1, 0), -2, 0), false);
	}
	const bool bClosing = Effects.IsValid() && Effects->GetPhase() == EStargatePhase::Closing && Effects->GetLitChevrons() == 0;
	Schedule(AStargateEffectActor::ClosingDuration * 0.5f, [this, Effects, bWasOpen, bClosing]()
	{
		const float MidScale = Effects.IsValid() ? Effects->GetHorizonScale() : -1.f;
		Schedule(AStargateEffectActor::ClosingDuration, [this, Effects, bWasOpen, bClosing, MidScale]()
		{
			Check(bWasOpen && bClosing && MidScale > 0.f && MidScale < 1.f && !Effects.IsValid()
				&& VoxelWorld.IsValid() && !VoxelWorld->GetStargates()->FindGate(GateY),
				FString::Printf(TEXT("slomljen prsten otvorenih vrata: bila otvorena %s, gasenje %s, horizont na pola gasenja %.2f, prikaz %s"),
					bWasOpen ? TEXT("da") : TEXT("NE"), bClosing ? TEXT("da") : TEXT("NE"), MidScale, Effects.IsValid() ? TEXT("JOS POSTOJI") : TEXT("obrisan")));
			CheckCrossing();
		});
	});
}

void FStargateTest::CheckCrossing()
{
	AVoxelWorld* World = VoxelWorld.Get();
	UWorldTravelSubsystem* Travel = UWorldTravelSubsystem::Get(World);
	if (!World || !Player.IsValid() || !Travel)
	{
		Check(false, TEXT("prolazak: nema svijeta, igraca ili putnog subsystema"));
		FinishAndQuit();
		return;
	}

	// 9. Pokraj prstena (izvan otvora i oboda) prolazak ne vodi nikamo
	const FVector Center = World->GridToWorld(GateX.X, GateX.Y, GateX.Z);
	const FVector Normal(1.0, 0.0, 0.0);
	const FVector Lateral(0.0, 1.0, 0.0);
	MovePlayer(Center - Normal * 150.0 + Lateral * 320.0, Center + Normal * 150.0 + Lateral * 320.0, [this, Center, Normal]()
	{
		UWorldTravelSubsystem* Travel = UWorldTravelSubsystem::Get(VoxelWorld.Get());
		Check(Travel && !Travel->IsTraveling(), TEXT("prolazak pokraj prstena ne vodi nikamo"));
		if (!Travel || !Player.IsValid())
		{
			FinishAndQuit();
			return;
		}

		// 10. Kroz otvor: putovanje u World2 s inventarom
		SentSlots = Player->GetInventoryComponent()->GetAllSlots();
		EnteredHandle = Travel->OnWorldEntered.AddLambda([Self = StaticCastSharedRef<FStargateTest>(AsShared())](AVoxelWorld* NewWorld)
		{
			const TSharedRef<FVoxelTest> Keep = Self;
			if (UWorldTravelSubsystem* NewTravel = UWorldTravelSubsystem::Get(NewWorld))
			{
				NewTravel->OnWorldEntered.Remove(Self->EnteredHandle);
			}
			Self->VoxelWorld = NewWorld;
			Self->Log(FString::Printf(TEXT("usao u svijet %s"), *Self->MapName()));
			Self->Schedule(SettleSeconds, [Self]()
			{
				Self->Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(Self->VoxelWorld.Get(), 0));
				Self->CheckArrival();
			});
		});
		Player->SetActorLocation(Center - Normal * 150.0, false, nullptr, ETeleportType::TeleportPhysics);
		Schedule(0.1f, [this, Center, Normal]()
		{
			if (Player.IsValid())
			{
				Player->SetActorLocation(Center + Normal * 150.0, false, nullptr, ETeleportType::TeleportPhysics);
			}
			Schedule(0.1f, [this]()
			{
				UWorldTravelSubsystem* Travel = UWorldTravelSubsystem::Get(VoxelWorld.Get());
				Check(Travel && Travel->IsTraveling(), TEXT("prolazak kroz otvor pokrenuo putovanje u World2"));
			});
		});
	});
}

void FStargateTest::CheckArrival()
{
	AVoxelWorld* World = VoxelWorld.Get();
	AFirstPersonCharacter* P = Player.Get();
	UInventoryComponent* Inventory = P ? P->GetInventoryComponent() : nullptr;
	UStargateComponent* Gates = World ? World->GetStargates() : nullptr;
	if (!World || !P || !Inventory || !Gates)
	{
		Check(false, TEXT("drugi svijet: nema svijeta, igraca, inventara ili komponente vrata"));
		FinishAndQuit();
		return;
	}

	// 11. Mapa i inventar
	int32 Different = 0;
	const TArray<FInventorySlot>& Slots = Inventory->GetAllSlots();
	for (int32 Index = 0; Index < SentSlots.Num(); Index++)
	{
		Different += Slots.IsValidIndex(Index) && Slots[Index].ItemType == SentSlots[Index].ItemType
			&& Slots[Index].Quantity == SentSlots[Index].Quantity ? 0 : 1;
	}
	Check(MapName() == TEXT("/Game/Worlds/Lvl_World2") && World->LoadedWorldName == TEXT("World2") && Different == 0
		&& Inventory->GetItemCount(EItemType::Stargateum) == StartingCount && World->StargateDestination.IsEmpty(),
		FString::Printf(TEXT("mapa %s, svijet %s, razlicitih polja inventara %d, Stargateuma %d, odrediste vrata '%s'"), *MapName(),
			*World->LoadedWorldName, Different, Inventory->GetItemCount(EItemType::Stargateum), *World->StargateDestination));

	// 12. Dolazna vrata na mjestu pojavljivanja, otvor i dva bloka ispred i iza prazni
	const FStargate* Gate = Gates->GetGates().Num() == 1 ? &Gates->GetGates()[0] : nullptr;
	if (!Gate)
	{
		Check(false, FString::Printf(TEXT("dolazna vrata: aktivnih vrata %d (ocekivano 1)"), Gates->GetGates().Num()));
		FinishAndQuit();
		return;
	}
	const FStargate Arrival = *Gate;
	const FIntPoint Spawn = World->GetSpawnColumn();
	const FIntVector Lateral = Arrival.GetLateral();
	int32 Blocked = 0;
	for (int32 Along = -2; Along <= 2; Along++)
	{
		for (int32 Side = -1; Side <= 1; Side++)
		{
			for (int32 Up = -1; Up <= 1; Up++)
			{
				Blocked += World->GetBlockTypeAt(Arrival.Center + Arrival.Normal * Along + Lateral * Side + FIntVector(0, 0, Up)) == EBlockType::Air ? 0 : 1;
			}
		}
	}
	Check(Arrival.bArrival && Gates->IsRing(Arrival.Center, Arrival.Normal) && Arrival.Center.X == Spawn.X && Arrival.Center.Y == Spawn.Y
		&& Blocked == 0,
		FString::Printf(TEXT("dolazna vrata u (%d,%d,%d), os %s, stupac pojavljivanja (%d,%d), zauzetih celija u otvoru i ispred i iza %d"),
			Arrival.Center.X, Arrival.Center.Y, Arrival.Center.Z, Arrival.Normal.X ? TEXT("X") : TEXT("Y"), Spawn.X, Spawn.Y, Blocked));

	// Dolazna vrata: odmah ustaljen horizont, bez chevrona i kawoosha
	const AStargateEffectActor* ArrivalEffects = Gate->Effects.Get();
	Check(ArrivalEffects && ArrivalEffects->IsOpen() && ArrivalEffects->GetLitChevrons() == 0 && ArrivalEffects->GetKawooshDepth() == 0.f
		&& ArrivalEffects->GetHorizonScale() == 1.f && ArrivalEffects->HasVisuals(),
		FString::Printf(TEXT("prikaz dolaznih vrata: %s, chevrona %d, kawoosh %.0f UU, horizont %.2f"),
			ArrivalEffects ? (ArrivalEffects->IsOpen() ? TEXT("ustaljen") : TEXT("NIJE USTALJEN")) : TEXT("NEMA"),
			ArrivalEffects ? ArrivalEffects->GetLitChevrons() : -1, ArrivalEffects ? ArrivalEffects->GetKawooshDepth() : -1.f,
			ArrivalEffects ? ArrivalEffects->GetHorizonScale() : -1.f));

	// 13. Igrac stoji dva bloka ispred vrata, okrenut od njih, unutar granica na kopnu
	const FIntVector Grid = World->WorldToGridPublic(P->GetActorLocation());
	const FIntVector Front = Arrival.Center + Arrival.Normal * 2;
	const FVector Look = P->GetControlRotation().Vector();
	const double Facing = FVector(Look.X, Look.Y, 0.0).GetSafeNormal() | FVector(Arrival.Normal);
	const FWorldBounds& Bounds = World->GetWorldBounds();
	Check(Grid.X == Front.X && Grid.Y == Front.Y && Grid.Z >= Arrival.Center.Z - 2 && Grid.Z <= Arrival.Center.Z + 1 && Facing > 0.99
		&& World->IsInWorldBounds(Grid.X, Grid.Y) && World->IsLandColumn(Spawn.X, Spawn.Y),
		FString::Printf(TEXT("igrac u (%d,%d,%d), ispred vrata (%d,%d), pogled od vrata %.2f, kopno %s"), Grid.X, Grid.Y, Grid.Z,
			Front.X, Front.Y, Facing, World->IsLandColumn(Spawn.X, Spawn.Y) ? TEXT("da") : TEXT("NE")));

	// 14. Izvan granica nista ucitano i nista se ne postavlja
	int32 Outside = 0;
	for (const TPair<FIntPoint, TUniquePtr<FVoxelChunk>>& Pair : *World->ChunkMap)
	{
		Outside += Bounds.IntersectsChunk(Pair.Key) ? 0 : 1;
	}
	const FIntVector Beyond(Bounds.MinX - 1, Spawn.Y, Arrival.Center.Z);
	Check(Outside == 0 && !World->PlaceBlockAt(Beyond, EBlockType::Dirt),
		FString::Printf(TEXT("izvan granica: ucitanih chunkova %d, postavljanje u (%d,%d,%d) odbijeno"), Outside, Beyond.X, Beyond.Y, Beyond.Z));

	// 15. Prolazak kroz dolazna vrata ne radi nista
	const FVector Center = World->GridToWorld(Arrival.Center.X, Arrival.Center.Y, Arrival.Center.Z);
	const FVector Normal(Arrival.Normal);
	MovePlayer(Center + Normal * 150.0, Center - Normal * 150.0, [this, Arrival]()
	{
		AVoxelWorld* World = VoxelWorld.Get();
		UWorldTravelSubsystem* Travel = UWorldTravelSubsystem::Get(World);
		UStargateComponent* Gates = World ? World->GetStargates() : nullptr;
		Check(Travel && !Travel->IsTraveling() && Gates && Gates->FindGate(Arrival.Center),
			TEXT("prolazak kroz dolazna vrata ne vodi nikamo, vrata ostaju aktivna"));
		if (!World || !Gates)
		{
			FinishAndQuit();
			return;
		}

		// 16. Dolazna vrata su obicni blokovi: krampa ih razbije, vrata se gase, blok ispusta Stargateum. Pravo na plijen
		// (hasCorrectToolForDrops) ima samo krampa; ruka ga razbije bez plijena
		World->DestroyBlockAt(RimCell(Arrival.Center, Arrival.Normal, 0, 2), true, EItemType::WoodenPickaxe);
		TArray<FLootDrop> Drops;
		World->GetBlockDrops(EBlockType::Stargateum, 0, EItemType::WoodenPickaxe, Drops);
		const bool bDrop = Drops.Num() == 1 && Drops[0].Item == EItemType::Stargateum && Drops[0].Count == 1;
		const FBlockDefinition* Def = Registry.IsValid() ? Registry->GetBlockDefinition(EBlockType::Stargateum) : nullptr;
		const FItemDefinition* Pickaxe = Registry.IsValid() ? Registry->GetItemDefinition(EItemType::WoodenPickaxe) : nullptr;
		const bool bPickaxeHarvests = Pickaxe && Pickaxe->Tool && Pickaxe->Tool->IsCorrectForDrops(EBlockType::Stargateum);
		Check(!Gates->FindGate(Arrival.Center) && bDrop && Def && Def->bRequiresTool && bPickaxeHarvests,
			FString::Printf(TEXT("razbijen gornji blok prstena: vrata %s, plijen %s, trazi alat %s, drvena krampa ga zanje %s"),
				Gates->FindGate(Arrival.Center) ? TEXT("AKTIVNA") : TEXT("ugasena"), bDrop ? TEXT("1 Stargateum") : TEXT("KRIVO"),
				Def && Def->bRequiresTool ? TEXT("da") : TEXT("NE"), bPickaxeHarvests ? TEXT("da") : TEXT("NE")));
		FinishAndQuit();
	});
}

void FStargateTest::FinishAndQuit()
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
