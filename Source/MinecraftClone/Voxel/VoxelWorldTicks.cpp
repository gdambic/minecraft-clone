// Tickovi blokova po Minecraftu (Docs/PLAN_AllBlocks.md, korak 2): odgodeni
// tick (LevelTicks), nasumicni tick (ServerLevel.tickChunk) i blokovi koji
// padaju (FallingBlock), te voxel.ticktest. Dio AVoxelWorld-a izdvojen u
// zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "EngineUtils.h"
#include "FallingBlock.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "VoxelConstants.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** Najvise tickova nadoknade u jednom frameu, da zastoj ne izazove lavinu */
	constexpr int32 GMaxBlockTicksPerFrame = 10;

	/** FallingBlock.getDelayAfterPlace */
	constexpr int32 GFallingDelayTicks = 2;
}

/**
 * voxel.ticktest - provjeri tickove blokova ([TICK] u logu): odgodeni tick,
 * pad sljunka i nasumicni tick. Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelTickTestCmd(
	TEXT("voxel.ticktest"),
	TEXT("Provjeri odgodene i nasumicne tickove blokova i pad sljunka."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunTickTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

void AVoxelWorld::TickBlocks(float DeltaSeconds)
{
	BlockTickAccumulator = FMath::Min(BlockTickAccumulator + DeltaSeconds, GMaxBlockTicksPerFrame * VoxelConstants::TickSeconds);
	while (BlockTickAccumulator >= VoxelConstants::TickSeconds)
	{
		BlockTickAccumulator -= VoxelConstants::TickSeconds;
		StepBlockTick();
	}

	const float Partial = BlockTickAccumulator / VoxelConstants::TickSeconds;
	LastTickPartial = Partial;
	UpdateChestLidVisuals(Partial);
	UpdateBellVisuals(Partial);
	UpdatePotWobbles(Partial);
	for (AFallingBlock* Falling : FallingBlocks)
	{
		if (Falling)
		{
			Falling->UpdateVisual(Partial);
		}
	}
}

void AVoxelWorld::StepBlockTick()
{
	BlockTickCount++;
	// ServerLevel.tickTime: doba dana raste za jedan po ticku
	DayTime++;
	RestoreStashedBlockTicks();
	RunDueScheduledTicks();
	RunRandomTicks();
	TickDripleafEntities();
	TickChestLids();
	TickBells();
	// Gui.tick: natpis "Now Playing" traje 60 tickova
	if (NowPlayingTicks > 0)
	{
		NowPlayingTicks--;
	}

	// Entiteti koji padaju; popis se smije mijenjati dok traje (pad pokrene novi pad)
	for (int32 Index = FallingBlocks.Num() - 1; Index >= 0; Index--)
	{
		AFallingBlock* Falling = FallingBlocks[Index];
		if (!Falling || !Falling->StepTick(*this))
		{
			if (Falling)
			{
				Falling->Destroy();
			}
			FallingBlocks.RemoveAtSwap(Index);
		}
	}
}

// === ODGODENI TICK ===

void AVoxelWorld::ScheduleBlockTick(const FIntVector& Pos, int32 DelayTicks)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	if (Type == EBlockType::Air)
	{
		return;
	}

	// LevelTicks: isti blok na istom mjestu ceka najvise jedan tick
	const FScheduledTickKey Key{ Pos, Type };
	if (ScheduledTickKeys.Contains(Key))
	{
		return;
	}
	ScheduledTickKeys.Add(Key);

	FScheduledBlockTick Tick;
	Tick.Pos = Pos;
	Tick.Type = Type;
	Tick.DueTick = BlockTickCount + FMath::Max(DelayTicks, 1);
	Tick.Order = NextScheduledTickOrder++;
	ScheduledTicks.HeapPush(Tick);
}

void AVoxelWorld::RunDueScheduledTicks()
{
	// Tickovi dospjeli u ovom ticku izvrsavaju se redom kojim su zatrazeni. Tick
	// zatrazen tijekom izvrsavanja dospijeva najranije u sljedecem ticku.
	while (ScheduledTicks.Num() > 0 && ScheduledTicks.HeapTop().DueTick <= BlockTickCount)
	{
		FScheduledBlockTick Tick;
		ScheduledTicks.HeapPop(Tick, EAllowShrinking::No);
		ScheduledTickKeys.Remove(FScheduledTickKey{ Tick.Pos, Tick.Type });

		// ServerLevel.tickBlock: tick vrijedi samo ako je na mjestu jos uvijek ista vrsta bloka
		if (GetBlockTypeAt(Tick.Pos) != Tick.Type)
		{
			ScheduledTicksSkipped++;
			continue;
		}
		ScheduledTicksRun++;
		RunScheduledBlockTick(Tick.Pos, Tick.Type, GetBlockStateAt(Tick.Pos));
	}
}

void AVoxelWorld::RunScheduledBlockTick(const FIntVector& Pos, EBlockType Type, uint16 State)
{
	switch (BehaviorByType[(uint16)Type])
	{
	case EBlockBehavior::Falling:
		// FallingBlock.tick: pada ako je celija ispod slobodna i blok nije na dnu svijeta
		if (Pos.Z > WorldMinZ && IsFreeForFalling(Pos + FIntVector(0, 0, -1)))
		{
			StartFalling(Pos);
		}
		break;

	case EBlockBehavior::Scaffolding:
		TickScaffolding(Pos, State);
		break;

	case EBlockBehavior::Leaves:
		TickLeaves(Pos, State);
		break;

	case EBlockBehavior::Eyeblossom:
		TickEyeblossom(Pos, Type, /*bLongSound=*/false);
		break;

	case EBlockBehavior::HangingMoss:
	case EBlockBehavior::CaveVines:
	case EBlockBehavior::CaveVinesPlant:
	case EBlockBehavior::Bamboo:
	case EBlockBehavior::BigDripleafStem:
		// HangingMossBlock, GrowingPlantBlock, BambooStalkBlock i BigDripleafStemBlock.tick: bez oslonca
		// level.destroyBlock(pos, true)
		if (!CanBlockSurvive(Type, State, Pos))
		{
			DestroyBlockAt(Pos, /*bDropItems=*/true);
		}
		break;

	case EBlockBehavior::BigDripleaf:
		TickBigDripleaf(Pos, State);
		break;

	case EBlockBehavior::Composter:
		if (const UBlockRegistry* Registry = UBlockRegistry::Get(this))
		{
			if (const FBlockDefinition* Def = Registry->GetBlockDefinition(Type))
			{
				TickComposter(Pos, *Def, State);
			}
		}
		break;

	case EBlockBehavior::DirtPath:
		// DirtPathBlock.tick -> FarmBlock.turnToDirt: postane zemlja (bez guranja entiteta prema gore)
		if (!DirtPathCanSurvive(Pos))
		{
			SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Dirt);
		}
		break;

	case EBlockBehavior::Button:
		if (const UBlockRegistry* Registry = UBlockRegistry::Get(this))
		{
			if (const FBlockDefinition* Def = Registry->GetBlockDefinition(Type))
			{
				ReleaseButton(Pos, *Def, State);
			}
		}
		break;

	default:
		break;
	}
}

void AVoxelWorld::StashBlockTicksOfChunk(const FIntPoint& Coord)
{
	// Tickovi chunka koji izlazi iz memorije cekaju s preostalim vremenom, kao sto
	// ih Minecraft sprema uz chunk
	TArray<FScheduledBlockTick> Kept;
	TArray<FScheduledBlockTick>* Stash = nullptr;
	for (const FScheduledBlockTick& Tick : ScheduledTicks)
	{
		if (GridToChunk(Tick.Pos) != Coord)
		{
			Kept.Add(Tick);
			continue;
		}
		if (!Stash)
		{
			Stash = &StashedBlockTicks.FindOrAdd(Coord);
		}
		FScheduledBlockTick Waiting = Tick;
		Waiting.DueTick = FMath::Max<int64>(Tick.DueTick - BlockTickCount, 1);   // preostalo tickova
		Stash->Add(Waiting);
		ScheduledTickKeys.Remove(FScheduledTickKey{ Tick.Pos, Tick.Type });
	}
	if (Stash)
	{
		ScheduledTicks = MoveTemp(Kept);
		ScheduledTicks.Heapify();
	}
}

void AVoxelWorld::RestoreStashedBlockTicks()
{
	if (StashedBlockTicks.Num() == 0)
	{
		return;
	}
	for (auto It = StashedBlockTicks.CreateIterator(); It; ++It)
	{
		const FVoxelChunk* Chunk = FindChunk(It.Key());
		if (!Chunk || Chunk->State != EChunkState::Applied)
		{
			continue;
		}
		for (const FScheduledBlockTick& Waiting : It.Value())
		{
			// Vrsta bloka se provjerava pri izvrsenju; chunk koji se vratio iz formule nema sto ticka
			if (GetBlockTypeAt(Waiting.Pos) == Waiting.Type)
			{
				ScheduleBlockTick(Waiting.Pos, (int32)Waiting.DueTick);
			}
		}
		It.RemoveCurrent();
	}
}

// === BLOKOVI KOJI PADAJU ===

bool AVoxelWorld::IsFreeForFalling(const FIntVector& Pos) const
{
	// FallingBlock.isFree: zrak, vatra, tekucina ili blok koji se smije zamijeniti.
	// More nije blok nego ploha, pa je celija mora u podacima zrak.
	return GetBlockTypeAt(Pos) == EBlockType::Air;
}

void AVoxelWorld::StartFalling(const FIntVector& Pos)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	if (Type == EBlockType::Air)
	{
		return;
	}
	const uint16 State = GetBlockStateAt(Pos);

	BuildBlockAssetCache();
	const FBlockAssets* Assets = BlockAssetCache.Find(Type);
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Location = GridToWorld(Pos.X, Pos.Y, Pos.Z);
	AFallingBlock* Falling = GetWorld()->SpawnActor<AFallingBlock>(AFallingBlock::StaticClass(), Location, FRotator::ZeroRotator, SpawnParams);
	if (!Falling)
	{
		return;
	}
	Falling->Init(Pos, Type, State, GetModelMesh(Type, GetVisualKey(Type, State).Model), Assets ? Assets->Material : nullptr, Location);
	FallingBlocks.Add(Falling);

	// FallingBlockEntity.fall: blok nestaje iz svijeta, a susjedi saznaju za promjenu
	// (sljunak iznad dobije svoj tick i krene za njim)
	SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
}

void AVoxelWorld::OnBlockPlacedForTicks(const FIntVector& Pos, EBlockType Type)
{
	// FallingBlock.onPlace
	if (BehaviorByType[(uint16)Type] == EBlockBehavior::Falling)
	{
		ScheduleBlockTick(Pos, GFallingDelayTicks);
	}
	// ScaffoldingBlock.onPlace: tick za jedan tick
	if (BehaviorByType[(uint16)Type] == EBlockBehavior::Scaffolding)
	{
		ScheduleBlockTick(Pos, 1);
	}
	// SpawnerBlock je BaseEntityBlock: sadrzaj (i s njim kasnjenje) nastaje kad se blok postavi, pa tece od tada
	if (BehaviorByType[(uint16)Type] == EBlockBehavior::Spawner)
	{
		GetBlockEntity(Pos);
	}
	// ComposterBlock.onPlace: postavljeno puno kompostiste (razina 7) postaje spremno za 20 tickova
	if (BehaviorByType[(uint16)Type] == EBlockBehavior::Composter)
	{
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		if (Def && Def->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("level")) == TEXT("7"))
		{
			ScheduleBlockTick(Pos, ComposterReadyTicks);
		}
	}
}

void AVoxelWorld::OnNeighborChangedForTicks(const FIntVector& Pos, EBlockType Type, const FIntVector& From)
{
	// FallingBlock.updateShape: promjena bilo kojeg susjeda
	if (BehaviorByType[(uint16)Type] == EBlockBehavior::Falling)
	{
		ScheduleBlockTick(Pos, GFallingDelayTicks);
	}
	// ScaffoldingBlock.updateShape: tick za jedan tick
	if (BehaviorByType[(uint16)Type] == EBlockBehavior::Scaffolding)
	{
		ScheduleBlockTick(Pos, 1);
	}
	// LeavesBlock.updateShape: tick za jedan tick ako susjed nije deblo ili udaljenost ne odgovara
	if (BehaviorByType[(uint16)Type] == EBlockBehavior::Leaves)
	{
		const int32 Distance = GetLeafDistanceSource(From) + 1;
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		if (Distance != 1 || (Def && FCString::Atoi(*Def->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("distance"))) != Distance))
		{
			ScheduleBlockTick(Pos, 1);
		}
	}
	// HangingMossBlock, GrowingPlantBlock, BambooStalkBlock i BigDripleafStemBlock.updateShape: bez oslonca tick za
	// jedan tick, koji ih razbije
	if (BreaksOnScheduledTick(BehaviorByType[(uint16)Type]) && !CanBlockSurvive(Type, GetBlockStateAt(Pos), Pos))
	{
		ScheduleBlockTick(Pos, 1);
	}
	// DirtPathBlock.updateShape: blok iznad je postao cvrst - za jedan tick postane zemlja
	if (BehaviorByType[(uint16)Type] == EBlockBehavior::DirtPath && !DirtPathCanSurvive(Pos))
	{
		ScheduleBlockTick(Pos, 1);
	}
}

// === NASUMICNI TICK ===

void AVoxelWorld::UpdateRandomTickMask(FVoxelChunk& Chunk) const
{
	// LevelChunkSection.isRandomlyTicking: odsjecak bez ijednog bloka koji reagira se preskace
	Chunk.RandomTickMask = 0;
	Chunk.bRandomTickMaskValid = true;
	for (int32 Section = 0; Section < SectionsPerChunk; Section++)
	{
		const int32 MinZ = WorldMinZ + (Section << SectionSizeLog2);
		bool bFound = false;
		for (int32 Z = MinZ; Z < MinZ + (1 << SectionSizeLog2) && !bFound; Z++)
		{
			for (int32 LocalY = 0; LocalY < ChunkSize && !bFound; LocalY++)
			{
				for (int32 LocalX = 0; LocalX < ChunkSize; LocalX++)
				{
					if (bRandomTicksByType[(uint16)Chunk.Blocks[LocalIndex(FIntVector(LocalX, LocalY, Z))]])
					{
						bFound = true;
						break;
					}
				}
			}
		}
		Chunk.RandomTickMask |= bFound ? (1u << Section) : 0u;
	}
}

int32 AVoxelWorld::RunRandomTicksInChunk(FVoxelChunk& Chunk)
{
	if (!Chunk.bRandomTickMaskValid)
	{
		UpdateRandomTickMask(Chunk);
	}
	if (Chunk.RandomTickMask == 0)
	{
		return 0;
	}

	// ServerLevel.tickChunk: u svakom odsjecku RandomTickSpeed nasumicnih celija;
	// celija dobije tick samo ako je njezin blok vrste koja reagira
	int32 Delivered = 0;
	const FIntVector Origin = ChunkOrigin(Chunk.Coord);
	for (int32 Section = 0; Section < SectionsPerChunk; Section++)
	{
		if (!(Chunk.RandomTickMask & (1u << Section)))
		{
			continue;
		}
		const int32 MinZ = WorldMinZ + (Section << SectionSizeLog2);
		for (int32 Pick = 0; Pick < RandomTickSpeed; Pick++)
		{
			const uint32 Random = BlockTickRandom.GetUnsignedInt();
			const FIntVector Local(Random & ChunkSizeMask, (Random >> 8) & ChunkSizeMask, MinZ + ((Random >> 16) & ((1 << SectionSizeLog2) - 1)));
			const EBlockType Type = Chunk.Blocks[LocalIndex(Local)];
			if (bRandomTicksByType[(uint16)Type])
			{
				Delivered++;
				RunRandomBlockTick(Origin + Local, Type, Chunk.GetState(Local));
			}
		}
	}
	return Delivered;
}

void AVoxelWorld::RunRandomTicks()
{
	// Dok nijedna vrsta bloka ne reagira na nasumicni tick, nema se sto birati
	if (!bAnyRandomTickTypes || RandomTickSpeed <= 0)
	{
		return;
	}
	for (const TPair<FIntPoint, TUniquePtr<FVoxelChunk>>& Pair : Chunks)
	{
		if (Pair.Value && Pair.Value->State == EChunkState::Applied)
		{
			RunRandomTicksInChunk(*Pair.Value);
		}
	}
}

void AVoxelWorld::RunRandomBlockTick(const FIntVector& Pos, EBlockType Type, uint16 State)
{
	if (RandomTickProbe)
	{
		RandomTickProbe->FindOrAdd(Pos)++;
	}

	// SnowLayerBlock.randomTick: uz svjetlo blokova iznad 11 snijeg se otopi (dropResources bez alata,
	// pa removeBlock). Ostale vrste dolaze s kasnijim koracima plana (bakar, ametist)
	if (BehaviorByType[(uint16)Type] == EBlockBehavior::SnowLayer && GetBlockLightAt(Pos) > 11)
	{
		DestroyBlockAt(Pos, /*bDropItems=*/true);
	}
	// LeavesBlock.randomTick: lisce koje trune ispusti plijen (dropResources bez alata) i nestane
	else if (BehaviorByType[(uint16)Type] == EBlockBehavior::Leaves && IsLeafDecaying(Type, State))
	{
		DestroyBlockAt(Pos, /*bDropItems=*/true);
	}
	// EyeblossomBlock.randomTick: otvori se ili zatvori po dobu dana
	else if (BehaviorByType[(uint16)Type] == EBlockBehavior::Eyeblossom)
	{
		TickEyeblossom(Pos, Type, /*bLongSound=*/true);
	}
	// VineBlock.randomTick: povijusa raste
	else if (BehaviorByType[(uint16)Type] == EBlockBehavior::Vine)
	{
		TickVine(Pos, State);
	}
	// CocoaBlock.randomTick: kakao dozrijeva; GrowingPlantHeadBlock.randomTick: vrh vrijeze raste prema dolje.
	// Bambus, mladica i sadnice trebaju svjetlo neba, kojeg igra nema (odluka 5), pa sami ne rastu
	else if (BehaviorByType[(uint16)Type] == EBlockBehavior::Cocoa)
	{
		TickCocoa(Pos, State);
	}
	else if (BehaviorByType[(uint16)Type] == EBlockBehavior::CaveVines)
	{
		TickCaveVines(Pos, State);
	}
	// BuddingAmethystBlock.randomTick: na susjednoj stranici nastane ili naraste pupoljak ametista
	else if (Type == EBlockType::BuddingAmethyst)
	{
		TickBuddingAmethyst(Pos);
	}
	// FlowerPotBlock.randomTick: oko-cvijet u tegli (ostale tegle nemaju nasumicni tick)
	else if (BehaviorByType[(uint16)Type] == EBlockBehavior::FlowerPot)
	{
		TickPottedEyeblossom(Pos, Type);
	}
	// WeatheringCopper*.randomTick: bakar oksidira (ChangeOverTimeBlock.changeOverTime). Vrata samo donjom polovicom
	// (WeatheringCopperDoorBlock), skrinja samo lijevom ili jednostrukom polovicom i dok nije otvorena
	// (WeatheringCopperChestBlock); druga polovica zatim postane isti blok
	else if (const FBlockDefinition* Def = UBlockRegistry::Get(this) ? UBlockRegistry::Get(this)->GetBlockDefinition(Type) : nullptr;
		Def && Def->WeatheringNext != EBlockType::Air)
	{
		const bool bDoorUpper = Def->Behavior == EBlockBehavior::Door && Def->GetStatePropertyValue(State, TEXT("half")) != TEXT("lower");
		const bool bChestSkipped = Def->Behavior == EBlockBehavior::Chest
			&& (Def->GetStatePropertyValue(State, TEXT("type")) == TEXT("right") || ContainerOpeners.Contains(Pos));
		if (!bDoorUpper && !bChestSkipped)
		{
			TickWeathering(Pos, *Def);
		}
	}
}

// === voxel.ticktest ===

float AVoxelWorld::RunTickTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Player || !Registry)
	{
		UE_LOG(LogVoxelWorld, Warning, TEXT("[TICK] test: nema igraca ili registryja"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelWorld, Log, TEXT("[TICK] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const auto CountDrops = [this](EItemType Item)
	{
		int32 Count = 0;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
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

	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 20));
	const FBlockDefinition* GravelDef = Registry->GetBlockDefinition(EBlockType::Gravel);
	Check(GravelDef && GravelDef->Behavior == EBlockBehavior::Falling, TEXT("sljunak ima ponasanje Falling"));

	// 1. Sljunak postavljen u zrak: nakon 2 ticka krene padati, sjedne na pod nakon vremena po formuli
	{
		const FIntVector Floor = Base;
		const int32 Height = 5;
		PlaceBlockAt(Floor, EBlockType::Stone);
		const FIntVector Start = Floor + FIntVector(0, 0, 1 + Height);
		const FIntVector Landing = Floor + FIntVector(0, 0, 1);
		const int64 RunBefore = ScheduledTicksRun;
		PlaceBlockAt(Start, EBlockType::Gravel);
		const int32 Pending = ScheduledTicks.Num();

		StepBlockTick();
		const bool bStillThere = GetBlockTypeAt(Start) == EBlockType::Gravel && FallingBlocks.Num() == 0;
		StepBlockTick();
		const bool bFalling = GetBlockTypeAt(Start) == EBlockType::Air && FallingBlocks.Num() == 1;
		// Entitet dobije prvi korak u ticku u kojem je nastao
		int32 FallTicks = 1;
		while (GetBlockTypeAt(Landing) != EBlockType::Gravel && FallTicks < 400)
		{
			StepBlockTick();
			FallTicks++;
		}
		const int32 Expected = ExpectedFallTicks(Height);
		Check(Pending >= 1 && bStillThere && bFalling && ScheduledTicksRun - RunBefore >= 1,
			FString::Printf(TEXT("odgodeni tick: zatrazenih %d, nakon 1. ticka blok %s, nakon 2. ticka %s"),
				Pending, bStillThere ? TEXT("stoji") : TEXT("NE stoji"), bFalling ? TEXT("pada") : TEXT("NE pada")));
		Check(GetBlockTypeAt(Landing) == EBlockType::Gravel && FallTicks == Expected && FallingBlocks.Num() == 0,
			FString::Printf(TEXT("pad s visine %d blokova: sjeo nakon %d tickova (po formuli %d), entiteta u padu %d (0)"),
				Height, FallTicks, Expected, FallingBlocks.Num()));
		DestroyBlockAt(Landing, false);
		DestroyBlockAt(Floor, false);
	}

	// 2. Stupac sljunka kojem nestane oslonac: sva tri bloka sjednu tri celije nize
	{
		const FIntVector Floor = Base + FIntVector(3, 0, 0);
		PlaceBlockAt(Floor, EBlockType::Stone);
		const FIntVector Support = Floor + FIntVector(0, 0, 4);
		PlaceBlockAt(Support, EBlockType::Stone);
		for (int32 i = 1; i <= 3; i++)
		{
			PlaceBlockAt(Support + FIntVector(0, 0, i), EBlockType::Gravel);
		}
		for (int32 i = 0; i < 5; i++)
		{
			StepBlockTick();
		}
		const bool bRests = GetBlockTypeAt(Support + FIntVector(0, 0, 3)) == EBlockType::Gravel && FallingBlocks.Num() == 0;

		SetBlockType(Support.X, Support.Y, Support.Z, EBlockType::Air);
		for (int32 i = 0; i < 200 && (FallingBlocks.Num() > 0 || ScheduledTicks.Num() > 0 || i < 5); i++)
		{
			StepBlockTick();
		}
		int32 Low = 0;
		int32 High = 0;
		for (int32 i = 1; i <= 7; i++)
		{
			const bool bGravel = GetBlockTypeAt(Floor + FIntVector(0, 0, i)) == EBlockType::Gravel;
			Low += bGravel && i <= 3 ? 1 : 0;
			High += bGravel && i > 3 ? 1 : 0;
		}
		Check(bRests && Low == 3 && High == 0,
			FString::Printf(TEXT("stupac: na osloncu %s; nakon uklanjanja oslonca sljunka pri dnu %d (3), gore ostalo %d (0)"),
				bRests ? TEXT("miruje") : TEXT("NE miruje"), Low, High));
		for (int32 i = 0; i <= 3; i++)
		{
			DestroyBlockAt(Floor + FIntVector(0, 0, i), false);
		}
	}

	// 3. Pad na baklju: mjesto je zauzeto, pa sljunak ispadne kao predmet, a baklja ostane
	{
		const FIntVector Floor = Base + FIntVector(6, 0, 0);
		PlaceBlockAt(Floor, EBlockType::Stone);
		const FIntVector TorchPos = Floor + FIntVector(0, 0, 1);
		PlaceBlockAt(TorchPos, EBlockType::Torch);
		const int32 DropsBefore = CountDrops(EItemType::Gravel);
		PlaceBlockAt(Floor + FIntVector(0, 0, 5), EBlockType::Gravel);
		for (int32 i = 0; i < 200 && (FallingBlocks.Num() > 0 || i < 5); i++)
		{
			StepBlockTick();
		}
		const int32 Drops = CountDrops(EItemType::Gravel) - DropsBefore;
		Check(GetBlockTypeAt(TorchPos) == EBlockType::Torch && Drops == 1 && FallingBlocks.Num() == 0,
			FString::Printf(TEXT("pad na baklju: baklja %s, ispalo predmeta %d (1)"),
				GetBlockTypeAt(TorchPos) == EBlockType::Torch ? TEXT("ostala") : TEXT("NESTALA"), Drops));
		DestroyBlockAt(TorchPos, false);
		DestroyBlockAt(Floor, false);
	}

	// 4. Isti blok ceka najvise jedan tick; tick za blok koji je u meduvremenu zamijenjen se ne izvrsava
	{
		const FIntVector Floor = Base + FIntVector(9, 0, 0);
		PlaceBlockAt(Floor, EBlockType::Stone);
		const FIntVector Pos = Floor + FIntVector(0, 0, 1);
		PlaceBlockAt(Pos, EBlockType::Gravel);
		for (int32 i = 0; i < 4; i++)
		{
			StepBlockTick();
		}
		const int32 PendingBefore = ScheduledTicks.Num();
		ScheduleBlockTick(Pos, 5);
		ScheduleBlockTick(Pos, 5);
		ScheduleBlockTick(Pos, 9);
		const int32 Added = ScheduledTicks.Num() - PendingBefore;

		const int64 SkippedBefore = ScheduledTicksSkipped;
		const int64 RunBefore = ScheduledTicksRun;
		SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Stone);
		for (int32 i = 0; i < 6; i++)
		{
			StepBlockTick();
		}
		Check(Added == 1 && ScheduledTicksSkipped - SkippedBefore == 1 && ScheduledTicksRun == RunBefore && GetBlockTypeAt(Pos) == EBlockType::Stone,
			FString::Printf(TEXT("tri zahtjeva za isti blok: u redu %d (1); blok zamijenjen prije roka: preskocenih %d (1), izvrsenih %d (0)"),
				Added, (int32)(ScheduledTicksSkipped - SkippedBefore), (int32)(ScheduledTicksRun - RunBefore)));
		DestroyBlockAt(Pos, false);
		DestroyBlockAt(Floor, false);
	}

	// 5. Chunk izade iz memorije prije roka: tick ceka i izvrsi se kad se chunk vrati
	{
		const FIntVector Floor = Base + FIntVector(0, 3, 0);
		PlaceBlockAt(Floor, EBlockType::Stone);
		const FIntVector Start = Floor + FIntVector(0, 0, 4);
		const FIntVector Landing = Floor + FIntVector(0, 0, 1);
		PlaceBlockAt(Start, EBlockType::Gravel);
		const FIntPoint Coord = GridToChunk(Start);
		UnloadChunk(Coord);
		const bool bStashed = StashedBlockTicks.Contains(Coord);
		for (int32 i = 0; i < 10; i++)
		{
			StepBlockTick();
		}
		const bool bWaited = FallingBlocks.Num() == 0 && StashedBlockTicks.Contains(Coord);
		ApplyChunkVisuals(LoadChunkData(Coord));
		const bool bBack = GetBlockTypeAt(Start) == EBlockType::Gravel;
		for (int32 i = 0; i < 200 && GetBlockTypeAt(Landing) != EBlockType::Gravel; i++)
		{
			StepBlockTick();
		}
		Check(bStashed && bWaited && bBack && GetBlockTypeAt(Landing) == EBlockType::Gravel && !StashedBlockTicks.Contains(Coord),
			FString::Printf(TEXT("chunk izvan memorije: tick %s, dok ga nema %s, nakon povratka blok %s i %s"),
				bStashed ? TEXT("spremljen") : TEXT("NIJE spremljen"), bWaited ? TEXT("ceka") : TEXT("NE ceka"),
				bBack ? TEXT("na mjestu") : TEXT("NESTAO"), GetBlockTypeAt(Landing) == EBlockType::Gravel ? TEXT("pao") : TEXT("NIJE pao")));
		DestroyBlockAt(Landing, false);
		DestroyBlockAt(Floor, false);
	}

	// 6. Nasumicni tick: kamen privremeno reagira, a ostale vrste (lisce, sadnice) ne; broj tickova u
	// chunku mora odgovarati udjelu kamena (3 celije po odsjecku po ticku), a tick smije dobiti samo kamen
	{
		const FIntPoint Coord = GridToChunk(Base);
		FVoxelChunk* Chunk = FindChunk(Coord);
		TArray<bool> SavedRandomTicks(bRandomTicksByType, MaxBlockTypes);
		FMemory::Memzero(bRandomTicksByType, MaxBlockTypes * sizeof(bool));
		bRandomTicksByType[(uint16)EBlockType::Stone] = true;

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
				ExpectedPerTick += RandomTickSpeed * Stone / 4096.0;
			}
		}

		TMap<FIntVector, int32> Probe;
		RandomTickProbe = &Probe;
		const int32 Ticks = 4000;
		int64 Delivered = 0;
		int32 MaskBits = 0;
		if (Chunk)
		{
			Chunk->bRandomTickMaskValid = false;
			for (int32 i = 0; i < Ticks; i++)
			{
				Delivered += RunRandomTicksInChunk(*Chunk);
			}
			MaskBits = FMath::CountBits(Chunk->RandomTickMask);
		}
		RandomTickProbe = nullptr;
		FMemory::Memcpy(bRandomTicksByType, SavedRandomTicks.GetData(), MaxBlockTypes * sizeof(bool));
		if (Chunk)
		{
			Chunk->bRandomTickMaskValid = false;
		}

		int32 NotStone = 0;
		int64 ProbeTotal = 0;
		for (const TPair<FIntVector, int32>& Pair : Probe)
		{
			NotStone += GetBlockTypeAt(Pair.Key) == EBlockType::Stone ? 0 : 1;
			ProbeTotal += Pair.Value;
		}
		const double Expected = ExpectedPerTick * Ticks;
		const double Deviation = Expected > 0.0 ? FMath::Abs(Delivered - Expected) / Expected : 1.0;
		Check(Chunk && Expected > 1000.0 && Deviation < 0.03 && NotStone == 0 && ProbeTotal == Delivered && MaskBits == SectionsWithStone,
			FString::Printf(TEXT("nasumicni tick, %d tickova chunka (%d,%d): dobiveno %lld, ocekivano %.0f (odstupanje %.1f%%, dopusteno 3%%), tickova izvan kamena %d (0), odsjecaka u maski %d (%d)"),
				Ticks, Coord.X, Coord.Y, Delivered, Expected, Deviation * 100.0, NotStone, MaskBits, SectionsWithStone));

		// Bez ijedne vrste koja reagira nasumicni tick ne radi nista
		const int32 Idle = Chunk ? RunRandomTicksInChunk(*Chunk) : -1;
		Check(Idle == 0 && RandomTickSpeed == 3,
			FString::Printf(TEXT("nasumicni tick bez vrsta koje reagiraju: %d (0); brzina %d (3, Minecraftov randomTickSpeed)"), Idle, RandomTickSpeed));
	}

	UE_LOG(LogVoxelWorld, Log, TEXT("[TICK] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 1.0f;
}
