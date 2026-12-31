#include "VoxelChunkMap.h"
#include "Tasks/Task.h"

using namespace VoxelGrid;

FVoxelChunkMap::FVoxelChunkMap()
	: CompletedQueue(MakeShared<TQueue<FCompletedChunkData, EQueueMode::Mpsc>, ESPMode::ThreadSafe>())
{
}

FVoxelChunk* FVoxelChunkMap::Find(const FIntPoint& Coord)
{
	const TUniquePtr<FVoxelChunk>* Found = Chunks.Find(Coord);
	return Found ? Found->Get() : nullptr;
}

const FVoxelChunk* FVoxelChunkMap::Find(const FIntPoint& Coord) const
{
	const TUniquePtr<FVoxelChunk>* Found = Chunks.Find(Coord);
	return Found ? Found->Get() : nullptr;
}

FVoxelChunk* FVoxelChunkMap::FindLoadedAt(const FIntVector& GridPosition)
{
	FVoxelChunk* Chunk = IsValidZ(GridPosition.Z) ? Find(GridToChunk(GridPosition)) : nullptr;
	return Chunk && Chunk->State != EChunkState::Generating ? Chunk : nullptr;
}

const FVoxelChunk* FVoxelChunkMap::FindLoadedAt(const FIntVector& GridPosition) const
{
	const FVoxelChunk* Chunk = IsValidZ(GridPosition.Z) ? Find(GridToChunk(GridPosition)) : nullptr;
	return Chunk && Chunk->State != EChunkState::Generating ? Chunk : nullptr;
}

EBlockType FVoxelChunkMap::GetBlockType(const FIntVector& GridPosition) const
{
	const FVoxelChunk* Chunk = FindLoadedAt(GridPosition);
	return Chunk ? Chunk->GetBlock(GridToLocal(GridPosition)) : EBlockType::Air;
}

uint16 FVoxelChunkMap::GetState(const FIntVector& GridPosition) const
{
	const FVoxelChunk* Chunk = FindLoadedAt(GridPosition);
	return Chunk ? Chunk->GetState(GridToLocal(GridPosition)) : 0;
}

uint8 FVoxelChunkMap::GetLight(const FIntVector& GridPosition) const
{
	const FVoxelChunk* Chunk = FindLoadedAt(GridPosition);
	return Chunk ? Chunk->GetLight(GridToLocal(GridPosition)) : 0;
}

bool FVoxelChunkMap::SetLight(const FIntVector& GridPosition, uint8 Level)
{
	FVoxelChunk* Chunk = FindLoadedAt(GridPosition);
	if (!Chunk)
	{
		return false;
	}
	Chunk->SetLight(GridToLocal(GridPosition), Level);
	return true;
}

bool FVoxelChunkMap::AreNeighborsDataReady(const FIntPoint& Coord) const
{
	static const FIntPoint Sides[4] = {
		FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1)
	};
	for (const FIntPoint& Offset : Sides)
	{
		// Chunk izvan granica svijeta se ne ucitava; njegove celije su zrak
		if (!GenParams.Bounds.IntersectsChunk(Coord + Offset))
		{
			continue;
		}
		const FVoxelChunk* Neighbor = Find(Coord + Offset);
		if (!Neighbor || Neighbor->State == EChunkState::Generating)
		{
			return false;
		}
	}
	return true;
}

FVoxelChunk& FVoxelChunkMap::LoadSync(const FIntPoint& Coord, bool& bOutCreated)
{
	bOutCreated = false;
	if (FVoxelChunk* Existing = Find(Coord))
	{
		return *Existing;
	}

	TUniquePtr<FVoxelChunk> Chunk = MakeUnique<FVoxelChunk>(Coord);

	// Sacuvani izmijenjeni podaci POBJEDUJU regeneraciju (plan, rizik 6)
	if (FRetainedChunkData* Retained = RetainedModifiedChunks.Find(Coord))
	{
		Chunk->Blocks = MoveTemp(Retained->Blocks);
		Chunk->States = MoveTemp(Retained->States);
		Chunk->Biomes = FChunkGenerator::GenerateChunkBiomes(GenParams, Coord);
		Chunk->bModified = true;
		RetainedModifiedChunks.Remove(Coord);
	}
	else
	{
		TArray<uint16> States;
		Chunk->Blocks = FChunkGenerator::GenerateChunkData(GenParams, Coord, Chunk->Biomes, &States);
		if (States.Num() == BlocksPerChunk)
		{
			Chunk->States = MoveTemp(States);
		}
	}

	Chunk->State = EChunkState::DataReady;
	bOutCreated = true;
	return *Chunks.Add(Coord, MoveTemp(Chunk));
}

bool FVoxelChunkMap::RequestAsync(const FIntPoint& Coord)
{
	if (Chunks.Contains(Coord))
	{
		return false;
	}

	TUniquePtr<FVoxelChunk> NewChunk = MakeUnique<FVoxelChunk>(Coord);
	NewChunk->State = EChunkState::Generating;
	NewChunk->GenRequestId = NextGenRequestId++;
	const uint64 RequestId = NewChunk->GenRequestId;
	Chunks.Add(Coord, MoveTemp(NewChunk));

	// Worker dobiva KOPIJU parametara i shared pointer na queue - ne dira
	// actor ni UObjecte, pa mu ni smrt svijeta usred rada ne smeta (plan 3.4)
	const FChunkGenParams Params = GenParams;
	TSharedPtr<TQueue<FCompletedChunkData, EQueueMode::Mpsc>, ESPMode::ThreadSafe> Queue = CompletedQueue;

	UE::Tasks::Launch(UE_SOURCE_LOCATION, [Params, Coord, RequestId, Queue]()
	{
		FCompletedChunkData Done;
		Done.Coord = Coord;
		Done.RequestId = RequestId;

		const double Start = FPlatformTime::Seconds();
		Done.Blocks = FChunkGenerator::GenerateChunkData(Params, Coord, Done.Biomes, &Done.States);
		Done.GenMs = (FPlatformTime::Seconds() - Start) * 1000.0;

		Queue->Enqueue(MoveTemp(Done));
	});
	return true;
}

void FVoxelChunkMap::DrainCompleted(TFunctionRef<void(FVoxelChunk&, double)> OnReady)
{
	FCompletedChunkData Done;
	while (CompletedQueue->Dequeue(Done))
	{
		FVoxelChunk* Chunk = Find(Done.Coord);
		if (!Chunk || Chunk->State != EChunkState::Generating || Chunk->GenRequestId != Done.RequestId)
		{
			// Zastarjeli rezultat: chunk unloadan (i mozda ponovno zatrazen) dok
			// je worker radio - id se ne poklapa, rezultat se baca (plan, rizik 6)
			continue;
		}

		Chunk->Blocks = MoveTemp(Done.Blocks);
		Chunk->Biomes = MoveTemp(Done.Biomes);
		if (Done.States.Num() == BlocksPerChunk)
		{
			Chunk->States = MoveTemp(Done.States);
		}
		Chunk->State = EChunkState::DataReady;
		OnReady(*Chunk, Done.GenMs);
	}
}

void FVoxelChunkMap::Unload(const FIntPoint& Coord)
{
	FVoxelChunk* Chunk = Find(Coord);
	if (!Chunk)
	{
		return;
	}

	// "Samo memorija" perzistencija: izmijenjeni chunk ostavlja podatke,
	// neizmijenjeni se baca u cijelosti (formula ga vraca identicnog)
	if (Chunk->bModified)
	{
		FRetainedChunkData& Retained = RetainedModifiedChunks.Add(Coord);
		Retained.Blocks = MoveTemp(Chunk->Blocks);
		Retained.States = MoveTemp(Chunk->States);
	}
	Chunks.Remove(Coord);
}
