// More po Docs/PLAN_Water.md (Docs/PLAN_Refactoring.md korak 12): ploha mora po chunku, kutije koje more upisu u navmesh,
// pogled ispod vode, kutija vode oko igraca za plivanje i [WATER] dijagnostika. More je pravilo stupca
// (FChunkGenerator::IsSeaWater), ne blok, pa komponenta cita samo parametre generacije i razinu mora.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "VoxelWaterComponent.generated.h"

class AVoxelWaterVolume;
class FVoxelChunkMap;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPostProcessComponent;
class UProceduralMeshComponent;
struct FVoxelChunk;

UCLASS()
class MINECRAFTCLONE_API UVoxelWaterComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UVoxelWaterComponent();

	/** Materijal plohe mora: MI_Water (instanca M_Water) iz Scripts/build_water_material.py. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water")
	TSoftObjectPtr<UMaterialInterface> WaterMaterial;

	/** Broj kvadrata mreze vode po rubu bloka - valovi pomicu tocke, pa ih treba vise od jedne po bloku. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water", meta = (ClampMin = "1", ClampMax = "8"))
	int32 WaterSubdivisions = 2;

	/** Visina povrsine vode unutar bloka na razini mora (0 = dno bloka, 1 = vrh); Minecraft 14/16. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WaterSurfaceHeight = 0.875f;

	/** Post-process ispod vode: MI_Underwater (instanca M_Underwater) iz Scripts/build_water_material.py. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water")
	TSoftObjectPtr<UMaterialInterface> UnderwaterMaterial;

	/** Chunkovi (parametri generacije) i razina mora; zove vlasnik prije prvog chunka */
	void Init(const FVoxelChunkMap& InChunks, int32 InSeaLevel);

	/** Ucitaj materijal plohe (jednom) */
	void LoadMaterial();

	/** Stvori unbound post-process s MI_Underwater (iskljucen dok kamera nije blizu vode). */
	void SetupUnderwater();

	/**
	 * Izgradi plohu mora chunka: mreza na razini mora samo nad stupcima koje FChunkGenerator::IsSeaWater proglasi
	 * morem. Vertex color R = 1 na tockama uz kopno (materijal tamo stisava valove).
	 */
	void BuildChunk(const FVoxelChunk& Chunk);

	/** Unisti plohu i kutije navigacije chunka */
	void RemoveChunk(const FIntPoint& Coord);

	/** Svaki frame: kutija vode oko igraca, pogled ispod vode i [WATER] broj stvorenja u moru */
	void UpdateFrame(float DeltaSeconds);

	/** Z plohe mora u svijetu (prije valova) */
	float GetSurfaceZ() const;

	/** Je li stupac ispod WorldLocation more; OutSurfaceZ = Z plohe */
	bool GetSeaSurfaceAt(const FVector& WorldLocation, float& OutSurfaceZ) const;

	/** [WATER] dijagnostika: stupci s vodom iz mesha prema stupcima iz podataka chunkova s vizualima */
	void LogDiagnostics(TFunctionRef<bool(const FIntPoint&)> HasVisuals) const;

	bool IsPlayerSwimming() const { return bPlayerSwimming; }
	bool IsCameraUnderwater() const { return bUnderwaterActive; }

private:
	struct FChunkWater
	{
		TObjectPtr<UProceduralMeshComponent> Mesh = nullptr;
		TArray<TObjectPtr<UBoxComponent>> NavBoxes;
	};

	/**
	 * Stupce mora chunka (IsSea(CX, CY), lokalno 0..ChunkSize-1) pokrij sto manje pravokutnika i za svaki postavi
	 * kutiju - dinamicku prepreku s UNavArea_Water od dna mora do plohe. Mobovi s UNavFilter_NoWater tamo ne idu.
	 */
	void BuildChunkNav(const FVoxelChunk& Chunk, FChunkWater& Water, TFunctionRef<bool(int32, int32)> IsSea);

	/** Kutija vode oko igraca - ukljucena samo kad je ispod igraca more. */
	void UpdateWaterVolume();

	/**
	 * Ukljuci post-process kad je kamera nad stupcem mora i ispod najviseg vrha vala, i prepisi valove iz MI_Water
	 * u njega. Crtu vode piksel po piksel radi materijal.
	 */
	void UpdateUnderwater();

	/** [WATER] svakih 10 s: koliko stvorenja je u moru */
	void LogCreaturesInSea(float DeltaSeconds);

	bool IsSeaColumn(int32 X, int32 Y) const;
	FVector GetWorldOrigin() const;

	const FVoxelChunkMap* Chunks = nullptr;
	int32 SeaLevel = 0;

	/** Ploha i kutije po chunku; komponente od GC-a cuva OwnedComponents vlasnika */
	TMap<FIntPoint, FChunkWater> ChunkWater;

	/** Ucitani WaterMaterial - nullptr = default materijal + Error u logu. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> WaterMaterialLoaded = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UPostProcessComponent> UnderwaterPostProcess = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> UnderwaterMID = nullptr;

	bool bUnderwaterActive = false;

	UPROPERTY(Transient)
	TObjectPtr<AVoxelWaterVolume> WaterVolume = nullptr;

	/** Zadnje logirano stanje plivanja igraca ([WATER] igrac PLIVA). */
	bool bPlayerSwimming = false;

	float CreatureSeaLogTimer = 0.f;

	/** Ukupno vrijeme i broj izgradnji plohe mora od starta ([WATER] u logu). */
	double BuildMsTotal = 0.0;
	int32 BuildCount = 0;
};
