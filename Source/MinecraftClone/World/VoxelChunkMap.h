// Pohrana chunkova po Minecraftovom ChunkMap (Docs/PLAN_Chunks.md, Docs/PLAN_Refactoring.md korak 12): ucitani
// chunkovi, podaci izmijenjenih chunkova sacuvani pri unloadu i generacija (sinkrona i na workeru). Ne zna za vizuale,
// svjetlo ni igraca; sto se dogada s chunkom kad mu podaci stignu odlucuje vlasnik (AVoxelWorld).

#pragma once

#include "CoreMinimal.h"
#include "Containers/Queue.h"
#include "ChunkGenerator.h"
#include "VoxelChunk.h"

class MINECRAFTCLONE_API FVoxelChunkMap
{
public:
	using FChunkTable = TMap<FIntPoint, TUniquePtr<FVoxelChunk>>;

	FVoxelChunkMap();
	UE_NONCOPYABLE(FVoxelChunkMap);

	/** Parametri generacije; vrijede za sve chunkove generirane nakon poziva */
	void SetGenParams(const FChunkGenParams& Params) { GenParams = Params; }
	const FChunkGenParams& GetGenParams() const { return GenParams; }

	FVoxelChunk* Find(const FIntPoint& Coord);
	const FVoxelChunk* Find(const FIntPoint& Coord) const;
	bool Contains(const FIntPoint& Coord) const { return Chunks.Contains(Coord); }
	int32 Num() const { return Chunks.Num(); }

	/** Chunk ciji su podaci gotovi (nije Generating) koji sadrzi celiju; nullptr izvan visine svijeta */
	FVoxelChunk* FindLoadedAt(const FIntVector& GridPosition);
	const FVoxelChunk* FindLoadedAt(const FIntVector& GridPosition) const;

	/** Vrsta, stanje i svjetlo celije; Air, 0 i 0 ako podaci chunka nisu gotovi */
	EBlockType GetBlockType(const FIntVector& GridPosition) const;
	uint16 GetState(const FIntVector& GridPosition) const;
	uint8 GetLight(const FIntVector& GridPosition) const;

	/** Upisi svjetlo celije; false ako podaci chunka nisu gotovi */
	bool SetLight(const FIntVector& GridPosition, uint8 Level);

	/** Imaju li sva cetiri susjeda gotove podatke */
	bool AreNeighborsDataReady(const FIntPoint& Coord) const;

	/**
	 * Podaci chunka odmah (bootstrap): postojeci, sacuvani izmijenjeni ili generirani na ovoj niti.
	 * bOutCreated = chunk je upravo nastao (vlasnik mu tada racuna svjetlo).
	 */
	FVoxelChunk& LoadSync(const FIntPoint& Coord, bool& bOutCreated);

	/** Zatrazi generaciju na workeru; chunk odmah postoji u stanju Generating. false = vec postoji. */
	bool RequestAsync(const FIntPoint& Coord);

	/** Preuzmi gotove rezultate workera; za svaki chunk koji je dobio podatke zove OnReady(chunk, ms generacije). */
	void DrainCompleted(TFunctionRef<void(FVoxelChunk&, double)> OnReady);

	/** Ukloni chunk; izmijenjenom se podaci cuvaju i vrate pri sljedecem LoadSync (samo u memoriji). */
	void Unload(const FIntPoint& Coord);

	int32 NumRetained() const { return RetainedModifiedChunks.Num(); }

	/** Sacuvani podaci izmijenjenih chunkova (putovanje u drugi svijet, Docs/PLAN_Stargate.md); mapa ostaje bez njih */
	TMap<FIntPoint, FRetainedChunkData> TakeRetained() { return MoveTemp(RetainedModifiedChunks); }

	/** Vrati sacuvane podatke iz prethodnog posjeta svijetu; vrijede za chunkove koji jos nisu ucitani */
	void AddRetained(TMap<FIntPoint, FRetainedChunkData>&& Retained) { RetainedModifiedChunks.Append(MoveTemp(Retained)); }
	bool IsRetained(const FIntPoint& Coord) const { return RetainedModifiedChunks.Contains(Coord); }

	FChunkTable::TRangedForIterator begin() { return Chunks.begin(); }
	FChunkTable::TRangedForIterator end() { return Chunks.end(); }
	FChunkTable::TRangedForConstIterator begin() const { return Chunks.begin(); }
	FChunkTable::TRangedForConstIterator end() const { return Chunks.end(); }

private:
	FChunkTable Chunks;

	/** Izmijenjeni chunkovi koji su izasli iz radijusa: podaci cekaju povratak igraca */
	TMap<FIntPoint, FRetainedChunkData> RetainedModifiedChunks;

	FChunkGenParams GenParams;

	/**
	 * Gotovi rezultati workera; worker dobiva kopiju parametara i shared pointer na red, pa mu ni unistenje
	 * svijeta usred rada ne smeta
	 */
	TSharedPtr<TQueue<FCompletedChunkData, EQueueMode::Mpsc>, ESPMode::ThreadSafe> CompletedQueue;

	/** Redni broj sljedeceg zahtjeva generacije (FVoxelChunk::GenRequestId) */
	uint64 NextGenRequestId = 1;
};
