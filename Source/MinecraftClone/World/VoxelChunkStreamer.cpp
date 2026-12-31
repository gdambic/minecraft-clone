#include "VoxelChunkStreamer.h"
#include "VoxelChunkMap.h"

using namespace VoxelGrid;

void FVoxelChunkStreamer::CollectUnload(const FVoxelChunkMap& Chunks, const FIntPoint& PlayerChunk, TArray<FIntPoint>& Out) const
{
	for (const TPair<FIntPoint, TUniquePtr<FVoxelChunk>>& Pair : Chunks)
	{
		if (ChunkDistance(Pair.Key, PlayerChunk) > GetUnloadRadius())
		{
			Out.Add(Pair.Key);
		}
	}
}

void FVoxelChunkStreamer::CollectMissingData(const FVoxelChunkMap& Chunks, const FIntPoint& PlayerChunk, TArray<FIntPoint>& Out) const
{
	const int32 DataRadius = GetDataRadius();
	for (int32 DY = -DataRadius; DY <= DataRadius; DY++)
	{
		for (int32 DX = -DataRadius; DX <= DataRadius; DX++)
		{
			const FIntPoint Coord = PlayerChunk + FIntPoint(DX, DY);
			if (!Chunks.Contains(Coord) && Chunks.GetGenParams().Bounds.IntersectsChunk(Coord))
			{
				Out.Add(Coord);
			}
		}
	}
}

void FVoxelChunkStreamer::CollectPendingVisuals(const FVoxelChunkMap& Chunks, TFunctionRef<bool(const FIntPoint&)> HasVisuals,
	const FIntPoint& PlayerChunk, TArray<FIntPoint>& Out) const
{
	for (int32 DY = -VisualRadius; DY <= VisualRadius; DY++)
	{
		for (int32 DX = -VisualRadius; DX <= VisualRadius; DX++)
		{
			const FIntPoint Coord = PlayerChunk + FIntPoint(DX, DY);
			const FVoxelChunk* Chunk = Chunks.Find(Coord);
			if (Chunk && Chunk->State == EChunkState::DataReady && !HasVisuals(Coord) && Chunks.AreNeighborsDataReady(Coord))
			{
				Out.Add(Coord);
			}
		}
	}
	Out.Sort([&PlayerChunk](const FIntPoint& A, const FIntPoint& B)
	{
		return ChunkDistance(A, PlayerChunk) < ChunkDistance(B, PlayerChunk);
	});
}

void FVoxelChunkStreamer::RecordApply(const FIntPoint& Coord, double Ms, int32 Instances)
{
	ApplyCount++;
	ApplyMsTotal += Ms;
	ApplyInstancesTotal += Instances;
	ApplySlowCount += Ms > SlowApplyMs ? 1 : 0;
	if (Ms > MaxApplyMs)
	{
		MaxApplyMs = Ms;
		MaxApplyCoord = Coord;
		MaxApplyInstances = Instances;
	}
	AppliedSinceLog++;
}
