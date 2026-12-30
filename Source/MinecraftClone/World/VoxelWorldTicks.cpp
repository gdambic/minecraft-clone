// Tickovi blokova po Minecraftu (Docs/PLAN_AllBlocks.md, korak 2): odgodeni
// tick (red je FBlockTickScheduler), nasumicni tick (ServerLevel.tickChunk) i blokovi koji
// padaju (FallingBlock). Test je u Tests/TickTest.cpp. Dio AVoxelWorld-a
// izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "VoxelChunkMap.h"
#include "BlockTickScheduler.h"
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
			TickBlockEntities();
		}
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
	if (Type != EBlockType::Air)
	{
		BlockTicks->Schedule(Pos, Type, GetGameTime() + FMath::Max(DelayTicks, 1));
	}
}

void AVoxelWorld::RunDueScheduledTicks()
{
	BlockTicks->RunDue(GetGameTime(), [this](const FIntVector& Pos, EBlockType Type)
	{
		// ServerLevel.tickBlock: tick vrijedi samo ako je na mjestu jos uvijek ista vrsta bloka
		if (GetBlockTypeAt(Pos) != Type)
		{
			return false;
		}
		RunScheduledBlockTick(Pos, Type, GetBlockStateAt(Pos));
		return true;
	});
}

void AVoxelWorld::RunScheduledBlockTick(const FIntVector& Pos, EBlockType Type, uint16 State)
{
	BlockBehaviorByType[(uint16)Type]->Tick(*this, Pos, State);
}

void AVoxelWorld::RestoreStashedBlockTicks()
{
	BlockTicks->RestoreStashed(
		[this](const FIntPoint& Coord)
		{
			const FVoxelChunk* Chunk = FindChunk(Coord);
			return Chunk && Chunk->State == EChunkState::Applied;
		},
		[this](const FIntVector& Pos, EBlockType Type, int32 Remaining)
		{
			// Vrsta bloka se provjerava pri izvrsenju; chunk koji se vratio iz formule nema sto ticka
			if (GetBlockTypeAt(Pos) == Type)
			{
				ScheduleBlockTick(Pos, Remaining);
			}
		});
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
	for (const TPair<FIntPoint, TUniquePtr<FVoxelChunk>>& Pair : *ChunkMap)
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
