#include "SignTextActor.h"
#include "BlockLightReceiverComponent.h"
#include "Components/StaticMeshComponent.h"

ASignTextActor::ASignTextActor()
{
	PrimaryActorTick.bCanEverTick = false;

	TextMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TextMesh"));
	TextMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TextMesh->SetCanEverAffectNavigation(false);
	TextMesh->CastShadow = false;
	SetRootComponent(TextMesh);

	LightReceiver = CreateDefaultSubobject<UBlockLightReceiverComponent>(TEXT("LightReceiver"));
}

void ASignTextActor::SetTextMesh(UStaticMesh* Mesh)
{
	TextMesh->SetStaticMesh(Mesh);
	if (LightReceiver)
	{
		LightReceiver->UpdateNow();
	}
}
