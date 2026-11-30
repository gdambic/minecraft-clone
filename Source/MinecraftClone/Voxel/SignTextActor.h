#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SignTextActor.generated.h"

class UStaticMeshComponent;
class UStaticMesh;
class UBlockLightReceiverComponent;

/**
 * Tekst jednog znaka u svijetu (Docs/PLAN_AllBlocks.md, dio 4f2): mesh slova obje strane u
 * materijalu M_SignText. Stoji u sredistu celije znaka, pa mu svjetlo baklji daje
 * UBlockLightReceiverComponent iz te celije, kao Minecraftov packedLight znaka.
 * Stvara ga i brise AVoxelWorld::SyncSignTexts.
 */
UCLASS(NotBlueprintable)
class MINECRAFTCLONE_API ASignTextActor : public AActor
{
	GENERATED_BODY()

public:
	ASignTextActor();

	/** Postavi mesh teksta (nullptr = nema teksta) */
	void SetTextMesh(UStaticMesh* Mesh);

	UStaticMeshComponent* GetTextComponent() const { return TextMesh; }

	/** Za sto je mesh izgraden: inacica teksta i stanje bloka (zakret) */
	int32 BuiltRevision = -1;
	uint16 BuiltState = 0;

	/** Broj slova u meshu (cetverokuti), za testove */
	int32 GlyphCount = 0;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> TextMesh;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBlockLightReceiverComponent> LightReceiver;
};
