#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ItemType.h"
#include "ShelfItemsActor.generated.h"

class UStaticMeshComponent;
class UProceduralMeshComponent;
class UBlockLightReceiverComponent;

/**
 * Predmeti na polici (Docs/PLAN_AllBlocks.md, dio 7e; Minecraftov ShelfRenderer): do tri predmeta,
 * svaki u izgledu kao drop (ravna slika ekstrudirana, blok kao kocka) u mjerilu 0.25. Actor stoji
 * u sredistu celije police, pa mu svjetlo baklji daje UBlockLightReceiverComponent iz te celije.
 * Stvara ga, smjesta i brise AVoxelWorld::SyncShelfItems.
 */
UCLASS(NotBlueprintable)
class MINECRAFTCLONE_API AShelfItemsActor : public AActor
{
	GENERATED_BODY()

public:
	static constexpr int32 NumSlots = 3;

	AShelfItemsActor();

	/**
	 * Predmet u polju: None sakrije polje. Location i Rotation su relativni prema actoru (sredistu celije)
	 * i vrijede za sredinu predmeta; mjerilo je ShelfRenderer.submitItem 0.25.
	 */
	void SetSlotItem(int32 Slot, EItemType Item, const FVector& Location, const FRotator& Rotation);

	/** Predmet u polju (None = prazno), za testove */
	EItemType GetSlotItem(int32 Slot) const { return Slot >= 0 && Slot < NumSlots ? Items[Slot] : EItemType::None; }

	/** Sredina vidljivog predmeta u svijetu (granice mesha); false = polje je prazno */
	bool GetSlotWorldCenter(int32 Slot, FVector& OutCenter) const;

	/** Za sto su predmeti postavljeni: inacica sadrzaja i stanje bloka (smjer) */
	int32 BuiltRevision = -1;
	uint16 BuiltState = 0;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> BlockMeshes[NumSlots];

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProceduralMeshComponent> SpriteMeshes[NumSlots];

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBlockLightReceiverComponent> LightReceiver;

	EItemType Items[NumSlots] = { EItemType::None, EItemType::None, EItemType::None };
};
