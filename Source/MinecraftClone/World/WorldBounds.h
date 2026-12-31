// Granice konacnog svijeta (Docs/PLAN_Stargate.md): dijele ih generator, streaming i AVoxelWorld.

#pragma once

#include "CoreMinimal.h"
#include "VoxelChunk.h"

/**
 * Granice konacnog svijeta u blokovima (Docs/PLAN_Stargate.md), ukljucivo, svaka os zasebno; os bez granice je
 * beskonacna. Izvan granica generator ne daje nista, streaming ne trazi chunkove, a blok se ne moze postaviti.
 */
struct FWorldBounds
{
	bool bLimitX = false;
	bool bLimitY = false;
	int32 MinX = 0;
	int32 MaxX = 0;
	int32 MinY = 0;
	int32 MaxY = 0;

	bool IsLimited() const { return bLimitX || bLimitY; }

	bool Contains(int32 X, int32 Y) const
	{
		return (!bLimitX || (X >= MinX && X <= MaxX)) && (!bLimitY || (Y >= MinY && Y <= MaxY));
	}

	/** Ima li chunk barem jedan stupac unutar granica */
	bool IntersectsChunk(const FIntPoint& Coord) const
	{
		const FIntVector Origin = VoxelGrid::ChunkOrigin(Coord);
		const int32 Last = VoxelGrid::ChunkSize - 1;
		return (!bLimitX || (Origin.X + Last >= MinX && Origin.X <= MaxX))
			&& (!bLimitY || (Origin.Y + Last >= MinY && Origin.Y <= MaxY));
	}
};
