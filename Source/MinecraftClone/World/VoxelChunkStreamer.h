// Odluke streaminga chunkova oko igraca (Docs/PLAN_Chunks.md, Docs/PLAN_Refactoring.md korak 12), kao udaljenosti
// Minecraftovog DistanceManagera: koji chunkovi izlaze iz memorije, kojima trebaju podaci i koji su na redu za vizuale.
// Ne mijenja chunkove; popise izvrsava AVoxelWorld. Uz to vodi [PERF] statistiku izgradnje vizuala.

#pragma once

#include "CoreMinimal.h"

class FVoxelChunkMap;

class MINECRAFTCLONE_API FVoxelChunkStreamer
{
public:
	/** Radijus vizuala u chunkovima; podaci su chunk dalje, a unload jos chunk dalje (histereza) */
	int32 VisualRadius = 6;

	int32 GetDataRadius() const { return VisualRadius + 1; }
	int32 GetUnloadRadius() const { return VisualRadius + 2; }

	/** Ucitani chunkovi dalji od GetUnloadRadius */
	void CollectUnload(const FVoxelChunkMap& Chunks, const FIntPoint& PlayerChunk, TArray<FIntPoint>& Out) const;

	/** Chunkovi unutar GetDataRadius koji jos ne postoje u memoriji */
	void CollectMissingData(const FVoxelChunkMap& Chunks, const FIntPoint& PlayerChunk, TArray<FIntPoint>& Out) const;

	/**
	 * Chunkovi unutar VisualRadius s gotovim podacima i podacima sva 4 susjeda koji jos nemaju vizuale, najblizi prvi.
	 * Uvjet su susjedi jer bi izlozenost na rubu inace vidjela zrak i ostavila visak instanci na granici.
	 */
	void CollectPendingVisuals(const FVoxelChunkMap& Chunks, TFunctionRef<bool(const FIntPoint&)> HasVisuals,
		const FIntPoint& PlayerChunk, TArray<FIntPoint>& Out) const;

	/** Zabiljezi jednu izgradnju vizuala chunka u streamingu */
	void RecordApply(const FIntPoint& Coord, double Ms, int32 Instances);

	/** Izgradnja sporija od ovoga broji se kao spora */
	static constexpr double SlowApplyMs = 8.0;

	/** Najsporija izgradnja vizuala u streamingu (bootstrap se ne broji) */
	double MaxApplyMs = 0.0;
	FIntPoint MaxApplyCoord = FIntPoint::ZeroValue;
	int32 MaxApplyInstances = 0;

	/** Broj izgradnji, zbroj ms i instanci, broj sporijih od SlowApplyMs */
	int32 ApplyCount = 0;
	double ApplyMsTotal = 0.0;
	int64 ApplyInstancesTotal = 0;
	int32 ApplySlowCount = 0;

	/** Broj izgradenih vizuala od zadnjeg streaming loga ("+N vizuala") */
	int32 AppliedSinceLog = 0;
};
