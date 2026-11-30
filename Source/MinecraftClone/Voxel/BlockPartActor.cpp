#include "BlockPartActor.h"
#include "BlockLightReceiverComponent.h"
#include "Components/StaticMeshComponent.h"

ABlockPartActor::ABlockPartActor()
{
	PrimaryActorTick.bCanEverTick = false;

	PartMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PartMesh"));
	PartMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PartMesh->SetCanEverAffectNavigation(false);
	SetRootComponent(PartMesh);

	LightReceiver = CreateDefaultSubobject<UBlockLightReceiverComponent>(TEXT("LightReceiver"));
}

void ABlockPartActor::SetPartMesh(UStaticMesh* Mesh)
{
	PartMesh->SetStaticMesh(Mesh);
	if (LightReceiver)
	{
		LightReceiver->UpdateNow();
	}
}
