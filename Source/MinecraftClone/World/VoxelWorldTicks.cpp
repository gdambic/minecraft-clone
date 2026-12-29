// Tickovi blokova po Minecraftu (Docs/PLAN_AllBlocks.md, korak 2): odgodeni
// tick (LevelTicks), nasumicni tick (ServerLevel.tickChunk) i blokovi koji
// padaju (FallingBlock). Test je u Tests/TickTest.cpp. Dio AVoxelWorld-a
// izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockBehavior.h"
#include "BlockRegistry.h"
#include "Engine/World.h"
#include "FallingBlock.h"
#include "VoxelConstants.h"
#include "GameClockSubsystem.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace BSP = BlockStateProperties;

int64 AVoxelWorld::GetGameTime() const
{
	return Clock ? Clock->GetGameTime() : 0;
}

int64 AVoxelWorld::GetDayTime() const
{
	return Clock ? Clock->GetDayTime() : 0;
}

void AVoxelWorld::RegisterGameTicks()
{
	if (!Clock)
	{
		return;
	}
	// Snimac performansi: trajanje faze ide u njen dio i u ukupno vrijeme svijeta, kao dok je bila u AVoxelWorld::Tick
	const auto Timed = [this](float FPerfFrameSample::* Part, TFunction<void()> Step)
	{
		return [this, Part, Step = MoveTemp(Step)]()
		{
			const double Start = FPlatformTime::Seconds();
			Step();
			const float Ms = (float)((FPlatformTime::Seconds() - Start) * 1000.0);
			FPerfFrameSample& Perf = PerfRecorder.Current();
			Perf.*Part += Ms;
			Perf.WorldTickMs += Ms;
		};
	};

	// Faze ServerLevel.tick; vrijeme igre i doba dana pomakne sam sat prije prve faze
	Clock->Register(EGameTickPhase::ScheduledBlockTicks, this, Timed(&FPerfFrameSample::BlockTicksMs, [this]()
	{
		RestoreStashedBlockTicks();
		RunDueScheduledTicks();
	}));
	Clock->Register(EGameTickPhase::RandomTicks, this, Timed(&FPerfFrameSample::BlockTicksMs, [this]()
	{
		RunRandomTicks();
	}));
	Clock->Register(EGameTickPhase::Entities, this, Timed(&FPerfFrameSample::BlockTicksMs, [this]()
	{
		TickDripleafEntities();
		StepFallingBlocks();
	}));
	Clock->Register(EGameTickPhase::BlockEntities, this, Timed(&FPerfFrameSample::BlockTicksMs, [this]()
	{
		if (BlockEntities.Num() > 0)
		{
			StepLoadedFurnaces();
		}
		TickChestLids();
		TickBells();
	}));
	Clock->Register(EGameTickPhase::Client, this, Timed(&FPerfFrameSample::ParticlesMs, [this]()
	{
		// Gui.tick: natpis "Now Playing" traje 60 tickova
		if (NowPlayingTicks > 0)
		{
			NowPlayingTicks--;
		}
		StepParticleTick();
	}));
}

void AVoxelWorld::UpdateBlockTickVisuals(float Partial)
{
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

void AVoxelWorld::StepFallingBlocks()
{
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
	Tick.DueTick = GetGameTime() + FMath::Max(DelayTicks, 1);
	Tick.Order = NextScheduledTickOrder++;
	ScheduledTicks.HeapPush(Tick);
}

void AVoxelWorld::RunDueScheduledTicks()
{
	// Tickovi dospjeli u ovom ticku izvrsavaju se redom kojim su zatrazeni. Tick
	// zatrazen tijekom izvrsavanja dospijeva najranije u sljedecem ticku.
	while (ScheduledTicks.Num() > 0 && ScheduledTicks.HeapTop().DueTick <= GetGameTime())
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
	BlockBehaviorByType[(uint16)Type]->Tick(*this, Pos, State);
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
		Waiting.DueTick = FMath::Max<int64>(Tick.DueTick - GetGameTime(), 1);   // preostalo tickova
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
	BlockBehaviorByType[(uint16)Type]->OnPlace(*this, Pos, GetBlockStateAt(Pos));
}

void AVoxelWorld::OnNeighborChangedForTicks(const FIntVector& Pos, EBlockType Type, const FIntVector& From)
{
	BlockBehaviorByType[(uint16)Type]->OnNeighborChanged(*this, Pos, GetBlockStateAt(Pos), From);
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
	if (!StateCache->bAnyRandomTicks || RandomTickSpeed <= 0)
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

	BlockBehaviorByType[(uint16)Type]->RandomTick(*this, Pos, State, BlockTickRandom);
}
