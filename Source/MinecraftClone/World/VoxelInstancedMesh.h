#pragma once

#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "VoxelInstancedMesh.generated.h"

/**
 * ISM komponenta jednog seta blokova u chunku. Jedina razlika od obicne: svijet prije
 * dodavanja instance izracuna navigacijske granice. Engine ih inace racuna tek pri
 * prvoj instanci, pa komponenta stvorena u istom frameu u kojem joj se instanca doda,
 * makne i opet doda (guljenje debla, ponovno postavljanje bloka) navigaciji predaje
 * granice koje jos nisu izracunate (ensure u FBoundsCacheElement::GetValue).
 */
UCLASS()
class MINECRAFTCLONE_API UVoxelInstancedMesh : public UInstancedStaticMeshComponent
{
	GENERATED_BODY()

public:
	void RefreshNavigationBounds() { CalcAndCacheNavigationBounds(); }
};
