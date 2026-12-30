// Prikaz chunkova (Docs/PLAN_Chunks.md, Docs/PLAN_Refactoring.md korak 12), kao Minecraftov LevelRenderer i
// SectionRenderDispatcher: ISM instance izlozenih blokova po chunku i vrsti, odsjecci podzemlja koji se grade samo
// blizu igraca i veza pogodene komponente s celijom. Podatke blokova cita iz svijeta; chunk (FVoxelChunk) drzi samo
// podatke, a sve sto ovdje postoji za chunk zivi u FChunkRenderData.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BlockType.h"
#include "VoxelChunk.h"
#include "VoxelChunkRenderer.generated.h"

class AVoxelWorld;
struct FHitResult;

/** Prikaz jednog chunka: setovi instanci povrsine i podzemlja */
struct FChunkRenderData
{
	/**
	 * Vizuali povrsine - ISM set SAMO za tipove prisutne u chunku (lazy kreiranje). Sadrze izlozene blokove na ili
	 * iznad DeepThreshold stupca.
	 */
	TMap<FBlockVisualKey, FChunkInstanceSet> InstanceSets;

	/**
	 * Vizuali podzemlja po odsjeccima visine (SectionsPerChunk elemenata, prazno dok nijedan nije izgraden): izlozeni
	 * blokovi ISPOD DeepThreshold stupca. Odsjecak se gradi tek kad mu se igrac priblizi i uklanja kad se udalji, jer se
	 * spilja daleko od igraca ne moze ni vidjeti ni dotaknuti.
	 */
	TArray<TMap<FBlockVisualKey, FChunkInstanceSet>> DeepSets;

	/** Bit po odsjecku: jesu li njegovi vizuali podzemlja izgradeni. */
	uint32 DeepBuiltMask = 0;

	/**
	 * Po stupcu (ColumnIndex): Z ispod kojeg je blok "podzemlje" = najniza povrsina stupca i njegova 4 susjeda umanjena
	 * za SurfaceVisualDepth. Racuna se pri izgradnji vizuala povrsine.
	 */
	TArray<int16> DeepThreshold;

	/** Set u kojem je instanca bloka na Pos (povrsina ili odsjecak na njegovoj visini); nullptr ako je nema */
	FChunkInstanceSet* FindSetWithInstance(const FIntVector& Pos, int32*& OutIndex);
};

UCLASS()
class MINECRAFTCLONE_API UVoxelChunkRenderer : public UActorComponent
{
	GENERATED_BODY()

public:
	UVoxelChunkRenderer();

	/**
	 * Broj custom data floatova po instanci: 3 tint + 6 svjetlina stranica (+X +Y +Z -X -Y -Z, u prostoru instance) +
	 * inacica izgleda.
	 */
	static constexpr int32 NumBlockCustomFloats = 10;
	static constexpr int32 VariantCustomFloat = 9;

	/** Ima li chunk izgradene vizuale povrsine */
	bool HasVisuals(const FIntPoint& Coord) const { return ChunkData.Contains(Coord); }

	/** Prikaz chunka (nullptr dok vizuali nisu izgradeni) */
	FChunkRenderData* FindChunkData(const FIntPoint& Coord) { return ChunkData.Find(Coord); }
	const FChunkRenderData* FindChunkData(const FIntPoint& Coord) const { return ChunkData.Find(Coord); }

	/** Izgradi vizuale povrsine chunka (prag podzemlja po stupcu i instance izlozenih blokova iznad njega) */
	void BuildChunk(const FVoxelChunk& Chunk);

	/** Unisti sve instance chunka */
	void RemoveChunk(const FIntPoint& Coord);

	/**
	 * Odsjecci podzemlja oko igraca: uklanja one dalje od UndergroundVisualRadius + 1, gradi prsten po prsten do
	 * MaxDistance dok ima vremena do BudgetEnd.
	 */
	void UpdateDeepSections(const FIntVector& PlayerGrid, double BudgetEnd, int32 MaxDistance);

	/** Dodaj instancu bloka na Pos (no-op ako postoji ili mu odsjecak podzemlja nije izgraden) */
	void AddInstance(const FIntVector& Pos, EBlockType Type);

	/** Ukloni instancu bloka na Pos */
	void RemoveInstance(const FIntVector& Pos);

	/** Ima li blok na Pos instancu */
	bool HasInstance(const FIntVector& Pos) const;

	/** Je li celija ispod praga podzemlja svog stupca */
	bool IsDeepCell(const FIntVector& Pos) const;

	/** Upisi svjetline stranica u instancu bloka na Pos; ComputeLights (6 vrijednosti) se zove samo ako instanca postoji */
	void SetInstanceLight(const FIntVector& Pos, TFunctionRef<void(float*)> ComputeLights);

	/** Postavi transformaciju instance bloka na Pos (ljuljanje posude) */
	bool SetInstanceTransform(const FIntVector& Pos, const FTransform& Transform);

	/** Pogodak u ISM instancu -> celija i vrsta; false ako komponenta nije instanca bloka */
	bool ResolveHit(const FHitResult& Hit, FIntVector& OutPos, EBlockType& OutType) const;

	/** Broj instanci chunka u povrsini i/ili podzemlju */
	int32 CountInstances(const FIntPoint& Coord, bool bSurface, bool bDeep) const;

	/** Broj izgradenih odsjecaka podzemlja u svim chunkovima */
	int32 CountDeepSections() const;

	/** [PERF] odsjecci podzemlja od starta */
	int32 DeepSectionBuildCount = 0;
	double DeepSectionBuildMsTotal = 0.0;
	double DeepSectionBuildMsMax = 0.0;
	int32 DeepSectionRemoveCount = 0;

private:
	AVoxelWorld& GetVoxelWorld() const;

	void BuildDeepSection(const FVoxelChunk& Chunk, FChunkRenderData& Data, int32 Section);
	void RemoveDeepSection(FChunkRenderData& Data, int32 Section);

	/** Ima li blok barem jednu stranu prema celiji koja nije puna kocka; susjedi izvan chunka citaju se iz svijeta */
	bool IsBlockExposedInChunk(const FVoxelChunk& Chunk, const FIntVector& Local) const;

	/** Set instanci vrste i modela u povrsini (DeepSection = INDEX_NONE) ili odsjecku; stvara komponentu kad zatreba */
	FChunkInstanceSet* EnsureInstanceSet(const FIntPoint& Coord, FChunkRenderData& Data, FBlockVisualKey Key, int32 DeepSection);

	/** Dodaj instance svih Positions u jednom pozivu (izgradnja chunka i odsjecka) */
	void AddInstancesBatch(const FVoxelChunk& Chunk, FChunkRenderData& Data, FBlockVisualKey Key, const TArray<FIntVector>& Positions,
		int32 DeepSection = INDEX_NONE);

	TMap<FIntPoint, FChunkRenderData> ChunkData;

	/** Hit komponenta -> (chunk, tip) za ResolveHit. Unosi zive tocno koliko i komponente. */
	TMap<const UPrimitiveComponent*, TPair<FIntPoint, FBlockVisualKey>> ComponentToChunk;
};
