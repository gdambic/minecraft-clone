// Svjetlo blokova po Minecraftovom BlockLightEngine (Docs/PLAN_Torches.md, Docs/PLAN_Refactoring.md korak 12):
// razina 0..15 po celiji, sirenje iz izvora s padom od jedne razine po bloku, bez prolaska kroz blokove koji ne
// propustaju svjetlo. Razine zive u chunkovima (FVoxelChunk::BlockLight); prikaz ih cita kroz promijenjene celije.

#pragma once

#include "CoreMinimal.h"
#include "BlockType.h"

class FVoxelChunkMap;
struct FVoxelChunk;
struct FBlockStateCache;

class MINECRAFTCLONE_API FBlockLightEngine
{
public:
	explicit FBlockLightEngine(FVoxelChunkMap& InChunks);
	UE_NONCOPYABLE(FBlockLightEngine);

	/** Tablice vrsta (propusta li svjetlo, razina koju daje); vrijede do sljedeceg poziva */
	void BindStateCache(const FBlockStateCache& Cache) { StateCache = &Cache; }

	/** Razina svjetla celije; 0 ako podaci chunka nisu gotovi */
	int32 GetLight(const FIntVector& Pos) const;

	/** Celija je dobila vrstu NewType u stanju NewState: ugasi staro svjetlo i rasiri novo */
	void UpdateForBlockChange(const FIntVector& Pos, EBlockType NewType, uint16 NewState = 0);

	/** Chunk je dobio podatke: svijetle njegovi izvori i svjetlo s ruba susjeda ulazi u njega */
	void InitChunk(FVoxelChunk& Chunk);

	/** Ima li chunk ili neki susjed ikakvo svjetlo (inace izgradnja vizuala preskace racun svjetla) */
	bool ChunkMayHaveLight(const FVoxelChunk& Chunk) const;

	/** Celije kojima se svjetlo promijenilo od zadnjeg poziva; prikaz ih osvjezi */
	TSet<FIntVector> TakeChangedCells() { return MoveTemp(ChangedCells); }
	bool HasChangedCells() const { return ChangedCells.Num() > 0; }

private:
	void SetLight(const FIntVector& Pos, uint8 Level);
	uint8 GetEmissionAt(const FIntVector& Pos) const;
	bool BlocksLight(EBlockType Type) const;

	/** Rasiri svjetlo iz celija u redu (BFS, pad 1 po bloku) */
	void Propagate(TArray<FIntVector>& Queue);

	/** Ugasi svjetlo koje je dolazilo kroz Pos; celije iz kojih se praznina ponovno puni dodaje u OutRelight */
	void Remove(const FIntVector& Pos, TArray<FIntVector>& OutRelight);

	FVoxelChunkMap& Chunks;
	const FBlockStateCache* StateCache;
	TSet<FIntVector> ChangedCells;
};
