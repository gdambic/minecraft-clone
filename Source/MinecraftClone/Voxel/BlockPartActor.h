#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BlockPartActor.generated.h"

class UStaticMeshComponent;
class UStaticMesh;
class UBlockLightReceiverComponent;

/**
 * Dio bloka koji se mice (Docs/PLAN_AllBlocks.md, dio 7a): poklopac skrinje dok je podignut.
 * Minecraft taj dio crta rendererom bloka entiteta, pa ga ni ovdje ne nosi instanca bloka.
 * Mesh u materijalu bloka; svjetlo baklji mu daje UBlockLightReceiverComponent s polozaja
 * actora, koji stoji u celiji bloka. Stvara ga i brise AVoxelWorld.
 */
UCLASS(NotBlueprintable)
class MINECRAFTCLONE_API ABlockPartActor : public AActor
{
	GENERATED_BODY()

public:
	ABlockPartActor();

	void SetPartMesh(UStaticMesh* Mesh);

	UStaticMeshComponent* GetPartComponent() const { return PartMesh; }

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> PartMesh;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBlockLightReceiverComponent> LightReceiver;
};
