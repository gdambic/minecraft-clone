#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SpawnerDisplayActor.generated.h"

class ACreatureBase;
class USkeletalMeshComponent;
class UBlockLightReceiverComponent;

/**
 * Stvorenje u kavezu stvaratelja (Docs/PLAN_AllBlocks.md, dio 7f; Minecraftov SpawnerRenderer i
 * TrialSpawnerRenderer.extractSpawnerData): mesh stvorenja bez logike, umanjen na 0.53125 / najveca
 * dimenzija (kad je veca od 1), nagnut 30 stupnjeva unatrag i zakrenut oko okomite osi za spin * 10.
 * Actor stoji u sredistu celije stvaratelja, pa mu svjetlo baklji daje UBlockLightReceiverComponent
 * iz te celije (lightCoords stvaratelja). Stvara ga i brise AVoxelWorld::UpdateSpawnerDisplay, a vrti UpdateBlockEntityDisplays.
 */
UCLASS(NotBlueprintable)
class MINECRAFTCLONE_API ASpawnerDisplayActor : public AActor
{
	GENERATED_BODY()

public:
	ASpawnerDisplayActor();

	/** Izgled stvorenja: mesh, materijali i animacija iz zadanog objekta klase; Width i Height u blokovima */
	void SetCreature(FName InEntity, TSubclassOf<ACreatureBase> Class, float Width, float Height, float BlockSize);

	/** Kut vrtnje u stupnjevima (SpawnerRenderState.spin = lerp(oSpin, spin) * 10) */
	void SetSpinDegrees(float Degrees);

	/** Vrsta koju actor prikazuje (None = jos nije postavljena) */
	FName GetEntity() const { return Entity; }

	/** SpawnerRenderState.scale: 0.53125, podijeljeno najvecom dimenzijom ako je veca od 1 */
	float GetDisplayScale() const { return DisplayScale; }

	/** Ime mesha stvorenja (za testove) */
	FString GetMeshName() const;

	/** Zadnji postavljeni kut vrtnje (za testove) */
	float GetSpinDegrees() const { return SpinDegrees; }

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;

	/** translate(0.5, 0.4, 0.5) i zakret oko okomite osi */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Pivot;

	/** translate(0, -0.2, 0), zakret -30 oko osi x i mjerilo */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Lean;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USkeletalMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBlockLightReceiverComponent> LightReceiver;

	FName Entity;
	float DisplayScale = 0.53125f;
	float SpinDegrees = 0.f;
	float CellSize = 100.f;
};
