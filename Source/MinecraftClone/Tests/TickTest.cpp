// voxel.ticktest: tickovi blokova (Docs/PLAN_AllBlocks.md, korak 2, [TICK] u logu) - odgodeni tick, pad sljunka po
// Minecraftovoj formuli, stupac bez oslonca, pad na baklju, chunk izvan memorije i nasumicni tick. Headless run se nakon
// testa sam ugasi.

#include "VoxelTest.h"
#include "BlockTickScheduler.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "EngineUtils.h"
#include "FallingBlock.h"
#include "FirstPersonCharacter.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"
#include "VoxelWorld.h"
#include "GameClockSubsystem.h"

using namespace VoxelGrid;

class FTickTest : public FVoxelTest
{
public:
	FTickTest() : FVoxelTest(TEXT("[TICK]"), LogVoxelWorld) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FTickTest> GTickTestCommand(
	TEXT("voxel.ticktest"),
	TEXT("Provjeri odgodene i nasumicne tickove blokova i pad sljunka."));

float FTickTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	AFirstPersonCharacter* Character = Player.Get();
	UBlockRegistry* BlockRegistry = Registry.Get();
	if (!Character || !BlockRegistry)
	{
		Warn(TEXT("test: nema igraca ili registryja"));
		return 0.f;
	}

	const auto CountDrops = [World](EItemType Item)
	{
		int32 Count = 0;
		for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
		{
			Count += It->ItemType == Item ? 1 : 0;
		}
		return Count;
	};
	// Koliko tickova pada blok cije je srediste Height blokova iznad sredista celije u koju sjeda,
	// po Minecraftovoj formuli (FallingBlockEntity.tick): v -= 0.04; y += v; v *= 0.98
	const auto ExpectedFallTicks = [](int32 Height)
	{
		double Y = Height;
		double V = 0.0;
		int32 Ticks = 0;
		while (true)
		{
			Ticks++;
			V -= AFallingBlock::Gravity;
			// Dno bloka (Y - 0.5) prelazi u celiju ispod odredisne, koja je cvrsta
			if (FMath::RoundToInt32(Y + V - 0.5) <= -1)
			{
				return Ticks;
			}
			Y += V;
			V *= AFallingBlock::Drag;
		}
	};

	const FIntVector PlayerGrid = World->WorldToGrid(Character->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 20));
	const FBlockDefinition* GravelDef = BlockRegistry->GetBlockDefinition(EBlockType::Gravel);
	Check(GravelDef && GravelDef->Behavior == EBlockBehavior::Falling, TEXT("sljunak ima ponasanje Falling"));

	// 1. Sljunak postavljen u zrak: nakon 2 ticka krene padati, sjedne na pod nakon vremena po formuli
	{
		const FIntVector Floor = Base;
		const int32 Height = 5;
		World->PlaceBlockAt(Floor, EBlockType::Stone);
		const FIntVector Start = Floor + FIntVector(0, 0, 1 + Height);
		const FIntVector Landing = Floor + FIntVector(0, 0, 1);
		const int64 RunBefore = World->BlockTicks->GetRunCount();
		World->PlaceBlockAt(Start, EBlockType::Gravel);
		const int32 Pending = World->BlockTicks->Num();

		World->GetClock()->StepServerTick();
		const bool bStillThere = World->GetBlockTypeAt(Start) == EBlockType::Gravel && World->FallingBlocks.Num() == 0;
		World->GetClock()->StepServerTick();
		const bool bFalling = World->GetBlockTypeAt(Start) == EBlockType::Air && World->FallingBlocks.Num() == 1;
		// Entitet dobije prvi korak u ticku u kojem je nastao
		int32 FallTicks = 1;
		while (World->GetBlockTypeAt(Landing) != EBlockType::Gravel && FallTicks < 400)
		{
			World->GetClock()->StepServerTick();
			FallTicks++;
		}
		const int32 Expected = ExpectedFallTicks(Height);
		Check(Pending >= 1 && bStillThere && bFalling && World->BlockTicks->GetRunCount() - RunBefore >= 1,
			FString::Printf(TEXT("odgodeni tick: zatrazenih %d, nakon 1. ticka blok %s, nakon 2. ticka %s"),
				Pending, bStillThere ? TEXT("stoji") : TEXT("NE stoji"), bFalling ? TEXT("pada") : TEXT("NE pada")));
		Check(World->GetBlockTypeAt(Landing) == EBlockType::Gravel && FallTicks == Expected && World->FallingBlocks.Num() == 0,
			FString::Printf(TEXT("pad s visine %d blokova: sjeo nakon %d tickova (po formuli %d), entiteta u padu %d (0)"),
				Height, FallTicks, Expected, World->FallingBlocks.Num()));
		World->DestroyBlockAt(Landing, false);
		World->DestroyBlockAt(Floor, false);
	}

	// 2. Stupac sljunka kojem nestane oslonac: sva tri bloka sjednu tri celije nize
	{
		const FIntVector Floor = Base + FIntVector(3, 0, 0);
		World->PlaceBlockAt(Floor, EBlockType::Stone);
		const FIntVector Support = Floor + FIntVector(0, 0, 4);
		World->PlaceBlockAt(Support, EBlockType::Stone);
		for (int32 i = 1; i <= 3; i++)
		{
			World->PlaceBlockAt(Support + FIntVector(0, 0, i), EBlockType::Gravel);
		}
		for (int32 i = 0; i < 5; i++)
		{
			World->GetClock()->StepServerTick();
		}
		const bool bRests = World->GetBlockTypeAt(Support + FIntVector(0, 0, 3)) == EBlockType::Gravel && World->FallingBlocks.Num() == 0;

		World->SetBlockType(Support.X, Support.Y, Support.Z, EBlockType::Air);
		for (int32 i = 0; i < 200 && (World->FallingBlocks.Num() > 0 || World->BlockTicks->Num() > 0 || i < 5); i++)
		{
			World->GetClock()->StepServerTick();
		}
		int32 Low = 0;
		int32 High = 0;
		for (int32 i = 1; i <= 7; i++)
		{
			const bool bGravel = World->GetBlockTypeAt(Floor + FIntVector(0, 0, i)) == EBlockType::Gravel;
			Low += bGravel && i <= 3 ? 1 : 0;
			High += bGravel && i > 3 ? 1 : 0;
		}
		Check(bRests && Low == 3 && High == 0,
			FString::Printf(TEXT("stupac: na osloncu %s; nakon uklanjanja oslonca sljunka pri dnu %d (3), gore ostalo %d (0)"),
				bRests ? TEXT("miruje") : TEXT("NE miruje"), Low, High));
		for (int32 i = 0; i <= 3; i++)
		{
			World->DestroyBlockAt(Floor + FIntVector(0, 0, i), false);
		}
	}

	// 3. Pad na baklju: mjesto je zauzeto, pa sljunak ispadne kao predmet, a baklja ostane
	{
		const FIntVector Floor = Base + FIntVector(6, 0, 0);
		World->PlaceBlockAt(Floor, EBlockType::Stone);
		const FIntVector TorchPos = Floor + FIntVector(0, 0, 1);
		World->PlaceBlockAt(TorchPos, EBlockType::Torch);
		const int32 DropsBefore = CountDrops(EItemType::Gravel);
		World->PlaceBlockAt(Floor + FIntVector(0, 0, 5), EBlockType::Gravel);
		for (int32 i = 0; i < 200 && (World->FallingBlocks.Num() > 0 || i < 5); i++)
		{
			World->GetClock()->StepServerTick();
		}
		const int32 Drops = CountDrops(EItemType::Gravel) - DropsBefore;
		Check(World->GetBlockTypeAt(TorchPos) == EBlockType::Torch && Drops == 1 && World->FallingBlocks.Num() == 0,
			FString::Printf(TEXT("pad na baklju: baklja %s, ispalo predmeta %d (1)"),
				World->GetBlockTypeAt(TorchPos) == EBlockType::Torch ? TEXT("ostala") : TEXT("NESTALA"), Drops));
		World->DestroyBlockAt(TorchPos, false);
		World->DestroyBlockAt(Floor, false);
	}

	// 4. Isti blok ceka najvise jedan tick; tick za blok koji je u meduvremenu zamijenjen se ne izvrsava
	{
		const FIntVector Floor = Base + FIntVector(9, 0, 0);
		World->PlaceBlockAt(Floor, EBlockType::Stone);
		const FIntVector Pos = Floor + FIntVector(0, 0, 1);
		World->PlaceBlockAt(Pos, EBlockType::Gravel);
		for (int32 i = 0; i < 4; i++)
		{
			World->GetClock()->StepServerTick();
		}
		const int32 PendingBefore = World->BlockTicks->Num();
		World->ScheduleBlockTick(Pos, 5);
		World->ScheduleBlockTick(Pos, 5);
		World->ScheduleBlockTick(Pos, 9);
		const int32 Added = World->BlockTicks->Num() - PendingBefore;

		const int64 SkippedBefore = World->BlockTicks->GetSkippedCount();
		const int64 RunBefore = World->BlockTicks->GetRunCount();
		World->SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Stone);
		for (int32 i = 0; i < 6; i++)
		{
			World->GetClock()->StepServerTick();
		}
		Check(Added == 1 && World->BlockTicks->GetSkippedCount() - SkippedBefore == 1 && World->BlockTicks->GetRunCount() == RunBefore && World->GetBlockTypeAt(Pos) == EBlockType::Stone,
			FString::Printf(TEXT("tri zahtjeva za isti blok: u redu %d (1); blok zamijenjen prije roka: preskocenih %d (1), izvrsenih %d (0)"),
				Added, (int32)(World->BlockTicks->GetSkippedCount() - SkippedBefore), (int32)(World->BlockTicks->GetRunCount() - RunBefore)));
		World->DestroyBlockAt(Pos, false);
		World->DestroyBlockAt(Floor, false);
	}

	// 5. Chunk izade iz memorije prije roka: tick ceka i izvrsi se kad se chunk vrati
	{
		const FIntVector Floor = Base + FIntVector(0, 3, 0);
		World->PlaceBlockAt(Floor, EBlockType::Stone);
		const FIntVector Start = Floor + FIntVector(0, 0, 4);
		const FIntVector Landing = Floor + FIntVector(0, 0, 1);
		World->PlaceBlockAt(Start, EBlockType::Gravel);
		const FIntPoint Coord = GridToChunk(Start);
		World->UnloadChunk(Coord);
		const bool bStashed = World->BlockTicks->HasStashed(Coord);
		for (int32 i = 0; i < 10; i++)
		{
			World->GetClock()->StepServerTick();
		}
		const bool bWaited = World->FallingBlocks.Num() == 0 && World->BlockTicks->HasStashed(Coord);
		World->ApplyChunkVisuals(World->LoadChunkData(Coord));
		const bool bBack = World->GetBlockTypeAt(Start) == EBlockType::Gravel;
		for (int32 i = 0; i < 200 && World->GetBlockTypeAt(Landing) != EBlockType::Gravel; i++)
		{
			World->GetClock()->StepServerTick();
		}
		Check(bStashed && bWaited && bBack && World->GetBlockTypeAt(Landing) == EBlockType::Gravel && !World->BlockTicks->HasStashed(Coord),
			FString::Printf(TEXT("chunk izvan memorije: tick %s, dok ga nema %s, nakon povratka blok %s i %s"),
				bStashed ? TEXT("spremljen") : TEXT("NIJE spremljen"), bWaited ? TEXT("ceka") : TEXT("NE ceka"),
				bBack ? TEXT("na mjestu") : TEXT("NESTAO"), World->GetBlockTypeAt(Landing) == EBlockType::Gravel ? TEXT("pao") : TEXT("NIJE pao")));
		World->DestroyBlockAt(Landing, false);
		World->DestroyBlockAt(Floor, false);
	}

	// 6. Nasumicni tick: kamen privremeno reagira, a ostale vrste (lisce, sadnice) ne; broj tickova u
	// chunku mora odgovarati udjelu kamena (3 celije po odsjecku po ticku), a tick smije dobiti samo kamen
	{
		const FIntPoint Coord = GridToChunk(Base);
		FVoxelChunk* Chunk = World->FindChunk(Coord);
		// Kopija tablica registryja u kojoj nasumicni tick ima samo kamen
		const FBlockStateCache* SavedCache = World->StateCache;
		const TUniquePtr<FBlockStateCache> StoneOnly = MakeUnique<FBlockStateCache>(*SavedCache);
		FMemory::Memzero(StoneOnly->bRandomTicks, MaxBlockTypes * sizeof(bool));
		StoneOnly->bRandomTicks[(uint16)EBlockType::Stone] = true;
		World->BindStateCache(*StoneOnly);

		double ExpectedPerTick = 0.0;
		int32 SectionsWithStone = 0;
		if (Chunk)
		{
			for (int32 Section = 0; Section < SectionsPerChunk; Section++)
			{
				int32 Stone = 0;
				const int32 MinZ = WorldMinZ + (Section << SectionSizeLog2);
				for (int32 Z = MinZ; Z < MinZ + (1 << SectionSizeLog2); Z++)
				{
					for (int32 LocalY = 0; LocalY < ChunkSize; LocalY++)
					{
						for (int32 LocalX = 0; LocalX < ChunkSize; LocalX++)
						{
							Stone += Chunk->Blocks[LocalIndex(FIntVector(LocalX, LocalY, Z))] == EBlockType::Stone ? 1 : 0;
						}
					}
				}
				SectionsWithStone += Stone > 0 ? 1 : 0;
				ExpectedPerTick += World->RandomTickSpeed * Stone / 4096.0;
			}
		}

		TMap<FIntVector, int32> Probe;
		World->RandomTickProbe = &Probe;
		const int32 Ticks = 4000;
		int64 Delivered = 0;
		int32 MaskBits = 0;
		if (Chunk)
		{
			Chunk->bRandomTickMaskValid = false;
			for (int32 i = 0; i < Ticks; i++)
			{
				Delivered += World->RunRandomTicksInChunk(*Chunk);
			}
			MaskBits = FMath::CountBits(Chunk->RandomTickMask);
		}
		World->RandomTickProbe = nullptr;
		World->BindStateCache(*SavedCache);
		if (Chunk)
		{
			Chunk->bRandomTickMaskValid = false;
		}

		int32 NotStone = 0;
		int64 ProbeTotal = 0;
		for (const TPair<FIntVector, int32>& Pair : Probe)
		{
			NotStone += World->GetBlockTypeAt(Pair.Key) == EBlockType::Stone ? 0 : 1;
			ProbeTotal += Pair.Value;
		}
		const double Expected = ExpectedPerTick * Ticks;
		const double Deviation = Expected > 0.0 ? FMath::Abs(Delivered - Expected) / Expected : 1.0;
		Check(Chunk && Expected > 1000.0 && Deviation < 0.03 && NotStone == 0 && ProbeTotal == Delivered && MaskBits == SectionsWithStone,
			FString::Printf(TEXT("nasumicni tick, %d tickova chunka (%d,%d): dobiveno %lld, ocekivano %.0f (odstupanje %.1f%%, dopusteno 3%%), tickova izvan kamena %d (0), odsjecaka u maski %d (%d)"),
				Ticks, Coord.X, Coord.Y, Delivered, Expected, Deviation * 100.0, NotStone, MaskBits, SectionsWithStone));

		// Bez ijedne vrste koja reagira nasumicni tick ne radi nista
		const int32 Idle = Chunk ? World->RunRandomTicksInChunk(*Chunk) : -1;
		Check(Idle == 0 && World->RandomTickSpeed == 3,
			FString::Printf(TEXT("nasumicni tick bez vrsta koje reagiraju: %d (0); brzina %d (3, Minecraftov randomTickSpeed)"), Idle, World->RandomTickSpeed));
	}

	Finish();
	return 1.0f;
}

#endif
