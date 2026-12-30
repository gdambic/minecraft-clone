#include "BlockLightEngine.h"
#include "BlockStateCache.h"
#include "VoxelChunkMap.h"

using namespace VoxelGrid;

namespace
{
	const FIntVector GPropagationDirections[6] = {
		FIntVector(1, 0, 0), FIntVector(0, 1, 0), FIntVector(0, 0, 1),
		FIntVector(-1, 0, 0), FIntVector(0, -1, 0), FIntVector(0, 0, -1)
	};

	const FIntPoint GChunkSides[4] = { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) };
}

FBlockLightEngine::FBlockLightEngine(FVoxelChunkMap& InChunks)
	: Chunks(InChunks)
	, StateCache(&FBlockStateCache::GetDefault())
{
}

int32 FBlockLightEngine::GetLight(const FIntVector& Pos) const
{
	return Chunks.GetLight(Pos);
}

void FBlockLightEngine::SetLight(const FIntVector& Pos, uint8 Level)
{
	if (Chunks.SetLight(Pos, Level))
	{
		ChangedCells.Add(Pos);
	}
}

uint8 FBlockLightEngine::GetEmissionAt(const FIntVector& Pos) const
{
	return StateCache->GetEmission(Chunks.GetBlockType(Pos), Chunks.GetState(Pos));
}

bool FBlockLightEngine::BlocksLight(EBlockType Type) const
{
	return StateCache->bBlocksLight[(uint16)Type];
}

void FBlockLightEngine::Propagate(TArray<FIntVector>& Queue)
{
	// Niz sluzi kao red: nove celije se dodaju na kraj dok Head ide naprijed
	for (int32 Head = 0; Head < Queue.Num(); Head++)
	{
		const FIntVector Cell = Queue[Head];
		const int32 Level = GetLight(Cell);
		if (Level <= 1)
		{
			continue;
		}

		for (const FIntVector& Direction : GPropagationDirections)
		{
			const FIntVector Neighbor = Cell + Direction;
			FVoxelChunk* Chunk = Chunks.FindLoadedAt(Neighbor);
			if (!Chunk)
			{
				continue;
			}
			const FIntVector Local = GridToLocal(Neighbor);
			if (BlocksLight(Chunk->GetBlock(Local)) || Chunk->GetLight(Local) >= Level - 1)
			{
				continue;
			}
			Chunk->SetLight(Local, (uint8)(Level - 1));
			ChangedCells.Add(Neighbor);
			Queue.Add(Neighbor);
		}
	}
}

void FBlockLightEngine::Remove(const FIntVector& Pos, TArray<FIntVector>& OutRelight)
{
	const int32 StartLevel = GetLight(Pos);
	if (StartLevel == 0)
	{
		return;
	}

	TArray<TPair<FIntVector, int32>> Queue;
	TArray<FIntVector> Emitters;
	SetLight(Pos, 0);
	Queue.Emplace(Pos, StartLevel);

	for (int32 Head = 0; Head < Queue.Num(); Head++)
	{
		const FIntVector Cell = Queue[Head].Key;
		const int32 Level = Queue[Head].Value;
		for (const FIntVector& Direction : GPropagationDirections)
		{
			const FIntVector Neighbor = Cell + Direction;
			const int32 NeighborLevel = GetLight(Neighbor);
			if (NeighborLevel == 0)
			{
				continue;
			}
			if (NeighborLevel < Level)
			{
				// Slabije svjetlo je moglo doci iz celije koja se gasi
				SetLight(Neighbor, 0);
				Queue.Emplace(Neighbor, NeighborLevel);
				if (GetEmissionAt(Neighbor) > 0)
				{
					Emitters.Add(Neighbor);
				}
			}
			else
			{
				// Jednako ili jace svjetlo ima drugi izvor - iz njega se praznina ponovno puni
				OutRelight.Add(Neighbor);
			}
		}
	}

	// Izvor koji je usput ugasen opet svijetli svojom razinom
	for (const FIntVector& Emitter : Emitters)
	{
		SetLight(Emitter, GetEmissionAt(Emitter));
		OutRelight.Add(Emitter);
	}
}

void FBlockLightEngine::UpdateForBlockChange(const FIntVector& Pos, EBlockType NewType, uint16 NewState)
{
	TArray<FIntVector> Relight;
	Remove(Pos, Relight);

	const uint8 Emission = StateCache->GetEmission(NewType, NewState);
	if (Emission > 0)
	{
		SetLight(Pos, Emission);
		Relight.Add(Pos);
	}

	// Celija koja propusta svjetlo puni se iz osvijetljenih susjeda
	if (!BlocksLight(NewType))
	{
		for (const FIntVector& Direction : GPropagationDirections)
		{
			if (GetLight(Pos + Direction) > 1)
			{
				Relight.Add(Pos + Direction);
			}
		}
	}

	if (Relight.Num() > 0)
	{
		Propagate(Relight);
	}
}

void FBlockLightEngine::InitChunk(FVoxelChunk& Chunk)
{
	TArray<FIntVector> Queue;
	const FIntVector Origin = ChunkOrigin(Chunk.Coord);

	// Izvori svjetla u chunku: baklje koje je postavio igrac (sacuvani chunk) i
	// blokovi koje stvori generator (izlozba blokova kod spawna)
	for (int32 Z = WorldMinZ; Z <= WorldMaxZ; Z++)
	{
		for (int32 LocalY = 0; LocalY < ChunkSize; LocalY++)
		{
			for (int32 LocalX = 0; LocalX < ChunkSize; LocalX++)
			{
				const FIntVector Local(LocalX, LocalY, Z);
				const uint8 Emission = StateCache->GetEmission(Chunk.Blocks[LocalIndex(Local)], Chunk.GetState(Local));
				if (Emission > 0)
				{
					Chunk.SetLight(Local, Emission);
					ChangedCells.Add(Origin + Local);
					Queue.Add(Origin + Local);
				}
			}
		}
	}

	// Svjetlo s ruba susjednih chunkova ulazi u ovaj
	for (const FIntPoint& Side : GChunkSides)
	{
		const FVoxelChunk* Neighbor = Chunks.Find(Chunk.Coord + Side);
		if (!Neighbor || Neighbor->State == EChunkState::Generating || Neighbor->BlockLight.Num() == 0)
		{
			continue;
		}
		const FIntVector NeighborOrigin = ChunkOrigin(Neighbor->Coord);
		for (int32 Z = WorldMinZ; Z <= WorldMaxZ; Z++)
		{
			for (int32 Along = 0; Along < ChunkSize; Along++)
			{
				// Ravnina susjeda koja dodiruje ovaj chunk
				const FIntVector Local(
					Side.X == 1 ? 0 : Side.X == -1 ? ChunkSize - 1 : Along,
					Side.Y == 1 ? 0 : Side.Y == -1 ? ChunkSize - 1 : Along,
					Z);
				if (Neighbor->BlockLight[LocalIndex(Local)] > 1)
				{
					Queue.Add(NeighborOrigin + Local);
				}
			}
		}
	}

	if (Queue.Num() > 0)
	{
		Propagate(Queue);
	}
}

bool FBlockLightEngine::ChunkMayHaveLight(const FVoxelChunk& Chunk) const
{
	if (Chunk.BlockLight.Num() > 0)
	{
		return true;
	}
	for (const FIntPoint& Side : GChunkSides)
	{
		const FVoxelChunk* Neighbor = Chunks.Find(Chunk.Coord + Side);
		if (Neighbor && Neighbor->BlockLight.Num() > 0)
		{
			return true;
		}
	}
	return false;
}
